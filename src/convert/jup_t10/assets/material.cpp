#include <std_include.hpp>

#include "../include.hpp"
#include "gfximage.hpp"
#include "material.hpp"

#include <formats/xpak.hpp>
#include <io/game_files.hpp>
#include <t10/xpak.hpp>
#include <utils/io.hpp>

namespace zonetool::jup::converter::t10::material
{
	namespace
	{
		namespace target = zonetool::t10;

		struct slot_table
		{
			std::map<unsigned char, unsigned char> index_of_slot;
			std::map<unsigned char, std::vector<unsigned char>> slots_of_index;
		};

		slot_table read_slots(const unsigned short* entries, const unsigned char count)
		{
			slot_table table;
			for (auto i = 0; entries && i < count; i++)
			{
				const auto index = static_cast<unsigned char>(entries[i] >> 8);
				const auto slot = static_cast<unsigned char>(entries[i] & 0xFF);
				table.index_of_slot.try_emplace(slot, index);
				table.slots_of_index[index].emplace_back(slot);
			}

			return table;
		}

		std::set<unsigned char> slot_set(const Material* asset)
		{
			std::set<unsigned char> slots;
			for (const auto& [slot, index] : read_slots(asset->unknown28, asset->unknown18Count).index_of_slot)
			{
				slots.emplace(slot);
			}

			return slots;
		}

		bool is_decal_volume(const Material* asset)
		{
			return asset->unknown10 == MATERIAL_UNKNOWN10_DECAL_VOLUME;
		}

		struct donor
		{
			const Material* control;
			const target::Material* material;
		};

		const std::array<std::string, 2> donor_zones = {"mp_t10_nuketown", "mp_t10_sm_eclipse"};

		// TODO: stock T10 techsets by name; replace with a native techset port
		class donor_table
		{
		public:
			donor_table()
			{
				std::unordered_map<std::uint64_t, const target::Material*> t10_materials;
				for (const auto& zone_name : donor_zones)
				{
					const auto& zone = this->zones_.emplace_back(load_t10_zone(zone_name));
					for (const auto& asset : zone.zone->assets)
					{
						if (!asset.referenced && asset.type == target::ASSET_TYPE_IMAGE)
						{
							this->image_owners_.try_emplace(static_cast<const target::GfxImage*>(asset.header)->name.value, zone.db.get());
						}

						if (!asset.referenced && asset.type == target::ASSET_TYPE_MATERIAL)
						{
							const auto* material = static_cast<const target::Material*>(asset.header);
							if (material->unknown10 != target::MATERIAL_UNKNOWN10_DECAL_VOLUME && material->techniqueSet)
							{
								t10_materials.try_emplace(material->name.value, material);
							}
						}
					}
				}

				std::map<std::uint64_t, std::map<std::uint64_t, std::vector<donor>>> votes;
				db_enum_assets(ASSET_TYPE_MATERIAL, [&](void* header)
				{
					const auto* material = static_cast<const Material*>(header);
					if (is_decal_volume(material) || !material->techniqueSet)
					{
						return;
					}

					auto& slots = this->slot_sets_[material->techniqueSet->name.value];
					slots.merge(slot_set(material));

					const auto entry = t10_materials.find(material->name.value);
					if (entry != t10_materials.end())
					{
						votes[material->techniqueSet->name.value][entry->second->techniqueSet->name.value].emplace_back(donor{material, entry->second});
					}
				});

				for (auto& [techset, targets] : votes)
				{
					const auto best = std::ranges::max_element(targets, {}, [](const auto& entry) { return entry.second.size(); });
					auto donors = best->second;
					std::ranges::sort(donors, {}, [](const donor& entry) { return entry.control->name.value; });
					this->donors_.emplace(techset, donors.front());
				}

				for (const auto& [name, material] : t10_materials)
				{
					this->candidates_.emplace_back(material);
				}

				this->materials_ = std::move(t10_materials);

				std::ranges::sort(this->candidates_, {}, [](const target::Material* material) { return material->name.value; });
			}

			std::optional<donor> find_same_name(const std::uint64_t name) const
			{
				const auto entry = this->materials_.find(name);
				if (entry != this->materials_.end())
				{
					return donor{nullptr, entry->second};
				}

				return {};
			}

			std::optional<donor> find_direct(const MaterialTechniqueSet* techset) const
			{
				const auto direct = this->donors_.find(techset->name.value);
				if (direct != this->donors_.end())
				{
					return direct->second;
				}

				return {};
			}

			const std::vector<const target::Material*>& candidates() const
			{
				return this->candidates_;
			}

			std::optional<donor> find(const MaterialTechniqueSet* techset) const
			{
				const auto direct = this->donors_.find(techset->name.value);
				if (direct != this->donors_.end())
				{
					return direct->second;
				}

				const auto slots_entry = this->slot_sets_.find(techset->name.value);
				if (slots_entry == this->slot_sets_.end())
				{
					return {};
				}

				const auto& slots = slots_entry->second;
				std::optional<donor> best;
				auto best_score = -1.0;
				for (const auto& [covered, entry] : this->donors_)
				{
					const auto& covered_slots = this->slot_sets_.at(covered);
					std::vector<unsigned char> common;
					std::vector<unsigned char> all;
					std::ranges::set_intersection(slots, covered_slots, std::back_inserter(common));
					std::ranges::set_union(slots, covered_slots, std::back_inserter(all));
					const auto score = all.empty() ? 1.0 : static_cast<double>(common.size()) / all.size();
					if (score > best_score)
					{
						best_score = score;
						best = entry;
					}
				}

				return best;
			}

			bool owns_image(const std::uint64_t name) const
			{
				return this->image_owners_.contains(name);
			}

			database* image_owner(const std::uint64_t name) const
			{
				const auto entry = this->image_owners_.find(name);
				return entry != this->image_owners_.end() ? entry->second : nullptr;
			}

		private:
			std::vector<t10_zone> zones_;
			std::unordered_map<std::uint64_t, database*> image_owners_;
			std::unordered_map<std::uint64_t, donor> donors_;
			std::unordered_map<std::uint64_t, std::set<unsigned char>> slot_sets_;
			std::vector<const target::Material*> candidates_;
			std::unordered_map<std::uint64_t, const target::Material*> materials_;
		};

		const donor_table& donors()
		{
			static const donor_table table;
			return table;
		}

		std::set<std::uint64_t> used_techsets;
		std::map<std::uint64_t, target::GfxImage*> donor_images;

		template <typename T>
		T* name_reference(const std::uint64_t name, utils::memory::allocator& allocator)
		{
			auto* reference = allocator.allocate<T>();
			reference->name.value = name;
			return reference;
		}

		void copy_common_fields(const Material* asset, target::Material& converted)
		{
			converted.name.value = asset->name.value;
			converted.unknown8 = convert_contents(asset->contents);
			converted.unknownC = asset->surfaceFlags;
			converted.unknown18[0] = asset->cameraRegion;
			converted.unknown18[1] = asset->sortKey;
			converted.unknown18[2] = asset->unknown16;
			converted.unknown18[3] = asset->unknown17;
			std::memcpy(converted.unknown25, asset->unknown1D, sizeof(converted.unknown25));
		}

		void dump_decal_volume(const Material* asset, utils::memory::allocator& allocator)
		{
			target::Material converted{};
			copy_common_fields(asset, converted);
			converted.unknown10 = target::MATERIAL_UNKNOWN10_DECAL_VOLUME;
			converted.unknown1E[0] = asset->unknown1A;
			std::memcpy(converted.unknown50, asset->unknown48, sizeof(converted.unknown50));
			if (asset->decalVolumeMaterial)
			{
				converted.decalVolumeMaterial = name_reference<target::GfxDecalVolumeMaterial>(asset->decalVolumeMaterial->name.value, allocator);
			}

			target::material::dump(&converted);
		}

		std::optional<unsigned char> convert_texture_slot(const unsigned char slot)
		{
			if (slot < 0x14)
			{
				return static_cast<unsigned char>(0x52 + 0x0E * (slot & 3) + (slot >> 2));
			}

			if (slot >= 0x1E && slot < 0x2A)
			{
				const auto layered = slot - 0x1E;
				return static_cast<unsigned char>(0x52 + 0x0E * (layered & 3) + 5 + (layered >> 2));
			}

			if (slot == 0x4A || slot == 0x55 || (slot >= 0x57 && slot <= 0x5C))
			{
				return static_cast<unsigned char>(slot - 0x2C);
			}

			switch (slot)
			{
			case 0x14:
				return 0x00;
			case 0x1B:
				return 0x03;
			case 0x1C:
				return 0x04;
			case 0x1D:
				return 0x05;
			case 0x2E:
				return 0x06;
			}

			return {};
		}

		std::optional<unsigned char> convert_constant_slot(const unsigned char slot)
		{
			if (slot < 0x1C)
			{
				return static_cast<unsigned char>(0x67 + 0x0A * (slot & 3) + (slot >> 2));
			}

			if (slot == 0x63 || (slot >= 0x66 && slot <= 0x6A))
			{
				return static_cast<unsigned char>(slot - 0x2A);
			}

			switch (slot)
			{
			case 0x20:
				return 0x04;
			case 0x27:
				return 0x0B;
			case 0x28:
				return 0x0D;
			case 0x29:
				return 0x0E;
			case 0x2A:
				return 0x0F;
			case 0x30:
				return 0x15;
			case 0x31:
				return 0x16;
			case 0x32:
				return 0x17;
			case 0x34:
				return 0x19;
			case 0x37:
				return 0x1B;
			case 0x38:
				return 0x1C;
			case 0x3A:
				return 0x1E;
			case 0x40:
				return 0x24;
			case 0x60:
				return 0x35;
			}

			return {};
		}

		std::array<std::uint32_t, 4> target_only_bits(const unsigned char slot)
		{
			if (slot == 0x15)
			{
				return {0, 0, 0, 0xFFFFFFFF};
			}

			if (slot < 0x67 || slot >= 0x67 + 0x0A * 4)
			{
				return {};
			}

			switch ((slot - 0x67) % 0x0A)
			{
			case 0:
				return {0, 0x404, 0, 0};
			case 2:
				return {0x80000000, 0, 0, 0};
			case 6:
				return {0, 0, 0, 0xFFFFFFFF};
			}

			return {};
		}

		void convert_constant(const unsigned char slot, const vec4_t& source, const vec4_t& donor, vec4_t& converted)
		{
			std::array<std::uint32_t, 4> source_bits;
			std::array<std::uint32_t, 4> donor_bits;
			std::memcpy(source_bits.data(), source, sizeof(vec4_t));
			std::memcpy(donor_bits.data(), donor, sizeof(vec4_t));

			const auto mask = target_only_bits(slot);
			for (auto i = 0u; i < source_bits.size(); i++)
			{
				source_bits[i] = (source_bits[i] & ~mask[i]) | (donor_bits[i] & mask[i]);
			}

			std::memcpy(converted, source_bits.data(), sizeof(vec4_t));
		}

		std::set<unsigned char> slot_set(const unsigned short* entries, const unsigned char count)
		{
			std::set<unsigned char> slots;
			for (const auto& [slot, index] : read_slots(entries, count).index_of_slot)
			{
				slots.emplace(slot);
			}

			return slots;
		}

		std::set<unsigned char> converted_slot_set(const unsigned short* entries, const unsigned char count,
			std::optional<unsigned char>(*convert_slot)(unsigned char))
		{
			std::set<unsigned char> slots;
			for (const auto slot : slot_set(entries, count))
			{
				if (const auto target_slot = convert_slot(slot))
				{
					slots.emplace(*target_slot);
				}
			}

			return slots;
		}

		std::optional<donor> find_slot_match(const Material* asset)
		{
			const auto textures = converted_slot_set(asset->unknown28, asset->unknown18Count, convert_texture_slot);
			const auto constants = converted_slot_set(asset->unknown38, asset->unknown38Count, convert_constant_slot);
			if (textures.empty())
			{
				return {};
			}

			const auto sky = (asset->surfaceFlags & SURFACE_FLAG_SKY) != 0;
			for (const auto* candidate : donors().candidates())
			{
				if (((candidate->unknownC & target::SURFACE_FLAG_SKY) != 0) == sky
					&& slot_set(candidate->unknown30, candidate->unknown30Count) == textures
					&& slot_set(candidate->unknown40, candidate->unknown40Count) == constants)
				{
					return donor{nullptr, candidate};
				}
			}

			return {};
		}

		std::optional<donor> find_donor(const Material* asset)
		{
			if (!asset->techniqueSet)
			{
				return {};
			}

			if (const auto same = donors().find_same_name(asset->name.value))
			{
				return same;
			}

			if (const auto direct = donors().find_direct(asset->techniqueSet))
			{
				return direct;
			}

			if (const auto match = find_slot_match(asset))
			{
				return match;
			}

			return donors().find(asset->techniqueSet);
		}

		void dump_lit(const Material* asset, utils::memory::allocator& allocator)
		{
			const auto name = get_asset_name(ASSET_TYPE_MATERIAL, asset);
			const auto entry = find_donor(asset);
			if (!entry)
			{
				ZONETOOL_WARNING("material \"%s\" has no T10 donor techset", name.data());
				return;
			}

			const auto* donor_material = entry->material;

			target::Material converted;
			std::memcpy(&converted, donor_material, sizeof(converted));
			copy_common_fields(asset, converted);
			converted.techniqueSet = name_reference<target::MaterialTechniqueSet>(donor_material->techniqueSet->name.value, allocator);
			used_techsets.emplace(donor_material->techniqueSet->name.value);

			std::map<unsigned char, const GfxImage*> source_textures;
			for (const auto& [slot, index] : read_slots(asset->unknown28, asset->unknown18Count).index_of_slot)
			{
				const auto target_slot = convert_texture_slot(slot);
				if (target_slot && index < asset->textureCount)
				{
					source_textures.try_emplace(*target_slot, asset->textureTable[index]);
				}
			}

			std::vector<std::uint64_t> images;
			converted.unknown30 = allocator.allocate_array<unsigned short>(donor_material->unknown30Count);
			for (auto i = 0; i < donor_material->unknown30Count; i++)
			{
				const auto slot = static_cast<unsigned char>(donor_material->unknown30[i] & 0xFF);
				auto* donor_image = donor_material->textureTable[donor_material->unknown30[i] >> 8];
				auto image = donor_image ? donor_image->name.value : 0;

				const auto source = source_textures.find(slot);
				if (source != source_textures.end())
				{
					image = source->second ? source->second->name.value : 0;
				}
				else if (image)
				{
					if (donors().owns_image(image))
					{
						ZONETOOL_WARNING("material \"%s\" keeps donor image hash_%016llx in slot 0x%02X", name.data(), image, slot);
					}

					donor_images.try_emplace(image, donor_image);
				}

				auto index = std::ranges::find(images, image) - images.begin();
				if (index == static_cast<std::ptrdiff_t>(images.size()))
				{
					images.emplace_back(image);
				}

				converted.unknown30[i] = static_cast<unsigned short>(index << 8 | slot);
			}

			converted.textureCount = static_cast<unsigned char>(images.size());
			converted.textureTable = allocator.allocate_array<target::GfxImage*>(images.size());
			for (auto i = 0u; i < images.size(); i++)
			{
				converted.textureTable[i] = images[i] ? name_reference<target::GfxImage>(images[i], allocator) : nullptr;
			}

			std::map<unsigned char, const vec4_t*> source_constants;
			for (const auto& [slot, index] : read_slots(asset->unknown38, asset->unknown38Count).index_of_slot)
			{
				const auto target_slot = convert_constant_slot(slot);
				if (target_slot && index < asset->constantCount)
				{
					source_constants.try_emplace(*target_slot, &asset->constantTable[index]);
				}
			}

			std::vector<std::array<float, 4>> constants;
			converted.unknown40 = allocator.allocate_array<unsigned short>(donor_material->unknown40Count);
			for (auto i = 0; i < donor_material->unknown40Count; i++)
			{
				const auto slot = static_cast<unsigned char>(donor_material->unknown40[i] & 0xFF);
				const auto& donor_constant = donor_material->constantTable[donor_material->unknown40[i] >> 8];

				std::array<float, 4> value;
				std::memcpy(value.data(), donor_constant, sizeof(vec4_t));
				const auto source = source_constants.find(slot);
				if (source != source_constants.end())
				{
					vec4_t converted_constant;
					convert_constant(slot, *source->second, donor_constant, converted_constant);
					std::memcpy(value.data(), converted_constant, sizeof(vec4_t));
				}

				const auto existing = std::ranges::find_if(constants, [&](const std::array<float, 4>& entry)
				{
					return !std::memcmp(entry.data(), value.data(), sizeof(vec4_t));
				});
				const auto index = existing - constants.begin();
				if (existing == constants.end())
				{
					constants.emplace_back(value);
				}

				converted.unknown40[i] = static_cast<unsigned short>(index << 8 | slot);
			}

			converted.constantCount = static_cast<unsigned char>(constants.size());
			converted.constantTable = allocator.allocate_array<vec4_t>(constants.size());
			for (auto i = 0u; i < constants.size(); i++)
			{
				std::memcpy(converted.constantTable[i], constants[i].data(), sizeof(vec4_t));
			}

			target::material::dump(&converted);
		}
	}

	unsigned int convert_contents(const unsigned int contents)
	{
		return contents == 0x2C73B6C0 ? 0x2E73B6C0 : contents;
	}

	void dump(Material* asset)
	{
		utils::memory::allocator allocator;
		if (is_decal_volume(asset))
		{
			dump_decal_volume(asset, allocator);
		}
		else
		{
			dump_lit(asset, allocator);
		}

		add_csv_row(target::type_to_string(target::ASSET_TYPE_MATERIAL), get_asset_name(ASSET_TYPE_MATERIAL, asset));
	}

	void dump_donor_images()
	{
		if (donor_images.empty())
		{
			return;
		}

		const auto& table = donors();
		auto previous_files = game_files::exchange(target::definition().open_files(t10_folder()));
		const auto _ = gsl::finally([&previous_files] { game_files::set(std::move(previous_files)); });

		for (const auto& [name, image] : donor_images)
		{
			const auto image_name = target::get_asset_name(target::ASSET_TYPE_IMAGE, image);
			auto* owner = table.image_owner(name);
			if (!owner)
			{
				add_csv_row(target::type_to_string(target::ASSET_TYPE_IMAGE), "," + image_name);
				continue;
			}

			db_scope scope(*owner);

			auto converted = *image;
			if ((converted.flags & target::IMG_FLAG_STREAMED) && converted.streams)
			{
				gfximage::trim_to_present_streams(converted, image_name, target::xpak::read);
			}

			target::gfx_image::dump(&converted);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_IMAGE), image_name);
		}

		donor_images.clear();
	}

	void dump_donor_techsets(const std::string& zone_name)
	{
		dump_donor_images();
		if (used_techsets.empty())
		{
			return;
		}

		std::string csv;
		for (const auto& donor_zone : donor_zones)
		{
			const auto techsets = load_t10_zone("techsets_" + donor_zone);
			for (const auto& loaded : techsets.zone->assets)
			{
				if (loaded.referenced || loaded.type != target::ASSET_TYPE_TECHNIQUE_SET)
				{
					continue;
				}

				auto* techset = static_cast<target::MaterialTechniqueSet*>(loaded.header);
				if (used_techsets.erase(techset->name.value))
				{
					db_scope scope(*techsets.db);
					target::technique_set::dump(techset);
					csv += std::format("techset,{}\n", target::get_asset_name(target::ASSET_TYPE_TECHNIQUE_SET, techset));
				}
			}
		}

		for (const auto techset : used_techsets)
		{
			csv += std::format("techset,,hash_{:016x}\n", techset);
		}

		used_techsets.clear();
		filesystem::file file("techsets_" + zone_name + ".csv");
		file.open("wb");
		file.write(csv);
		file.close();
	}
}
