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

		// TODO: stock T10 techsets by name; replace with a native techset port
		class donor_table
		{
		public:
			donor_table()
				: zone_(load_t10_zone("mp_t10_nuketown"))
			{
				std::unordered_map<std::uint64_t, const target::Material*> t10_materials;
				for (const auto& asset : this->zone_.zone->assets)
				{
					if (!asset.referenced && asset.type == target::ASSET_TYPE_IMAGE)
					{
						this->owned_images_.emplace(static_cast<const target::GfxImage*>(asset.header)->name.value);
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
				return this->owned_images_.contains(name);
			}

			database& db() const
			{
				return *this->zone_.db;
			}

		private:
			t10_zone zone_;
			std::unordered_set<std::uint64_t> owned_images_;
			std::unordered_map<std::uint64_t, donor> donors_;
			std::unordered_map<std::uint64_t, std::set<unsigned char>> slot_sets_;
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

		std::optional<unsigned char> find_source_index(const slot_table& control, const unsigned char control_index, const slot_table& source)
		{
			const auto slots = control.slots_of_index.find(control_index);
			if (slots == control.slots_of_index.end())
			{
				return {};
			}

			for (const auto slot : slots->second)
			{
				const auto entry = source.index_of_slot.find(slot);
				if (entry != source.index_of_slot.end())
				{
					return entry->second;
				}
			}

			return {};
		}

		std::optional<unsigned char> find_control_texture(const Material* control, const std::uint64_t image)
		{
			for (auto i = 0; i < control->textureCount; i++)
			{
				if (control->textureTable[i] && control->textureTable[i]->name.value == image)
				{
					return static_cast<unsigned char>(i);
				}
			}

			return {};
		}

		std::optional<unsigned char> find_control_constant(const Material* control, const vec4_t& value)
		{
			std::optional<unsigned char> found;
			for (auto i = 0; i < control->constantCount; i++)
			{
				if (!std::memcmp(control->constantTable[i], value, sizeof(vec4_t)))
				{
					if (found)
					{
						return {};
					}

					found = static_cast<unsigned char>(i);
				}
			}

			return found;
		}

		void dump_lit(const Material* asset, utils::memory::allocator& allocator)
		{
			const auto name = get_asset_name(ASSET_TYPE_MATERIAL, asset);
			const auto entry = asset->techniqueSet ? donors().find(asset->techniqueSet) : std::nullopt;
			if (!entry)
			{
				ZONETOOL_WARNING("material \"%s\" has no T10 donor techset", name.data());
				return;
			}

			const auto* control = entry->control;
			const auto* donor_material = entry->material;

			target::Material converted;
			std::memcpy(&converted, donor_material, sizeof(converted));
			copy_common_fields(asset, converted);
			converted.techniqueSet = name_reference<target::MaterialTechniqueSet>(donor_material->techniqueSet->name.value, allocator);
			used_techsets.emplace(donor_material->techniqueSet->name.value);

			const auto source_textures = read_slots(asset->unknown28, asset->unknown18Count);
			const auto control_textures = read_slots(control->unknown28, control->unknown18Count);
			converted.unknown30 = allocator.allocate_array<unsigned short>(donor_material->unknown30Count);
			std::memcpy(converted.unknown30, donor_material->unknown30, sizeof(unsigned short) * donor_material->unknown30Count);
			converted.textureTable = allocator.allocate_array<target::GfxImage*>(donor_material->textureCount);
			for (auto i = 0; i < donor_material->textureCount; i++)
			{
				auto image = donor_material->textureTable[i] ? donor_material->textureTable[i]->name.value : 0;
				if (const auto control_index = find_control_texture(control, image))
				{
					if (const auto source_index = find_source_index(control_textures, *control_index, source_textures))
					{
						image = asset->textureTable[*source_index] ? asset->textureTable[*source_index]->name.value : 0;
					}
				}
				else if (image)
				{
					donor_images.try_emplace(image, donor_material->textureTable[i]);
				}

				converted.textureTable[i] = image ? name_reference<target::GfxImage>(image, allocator) : nullptr;
			}

			const auto source_constants = read_slots(asset->unknown38, asset->unknown38Count);
			const auto control_constants = read_slots(control->unknown38, control->unknown38Count);
			converted.unknown40 = allocator.allocate_array<unsigned short>(donor_material->unknown40Count);
			std::memcpy(converted.unknown40, donor_material->unknown40, sizeof(unsigned short) * donor_material->unknown40Count);
			converted.constantTable = allocator.allocate_array<vec4_t>(donor_material->constantCount);
			for (auto i = 0; i < donor_material->constantCount; i++)
			{
				std::memcpy(converted.constantTable[i], donor_material->constantTable[i], sizeof(vec4_t));
				if (const auto control_index = find_control_constant(control, donor_material->constantTable[i]))
				{
					if (const auto source_index = find_source_index(control_constants, *control_index, source_constants))
					{
						std::memcpy(converted.constantTable[i], asset->constantTable[*source_index], sizeof(vec4_t));
					}
				}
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
		db_scope scope(table.db());

		for (const auto& [name, image] : donor_images)
		{
			const auto image_name = target::get_asset_name(target::ASSET_TYPE_IMAGE, image);
			if (!table.owns_image(name))
			{
				add_csv_row(target::type_to_string(target::ASSET_TYPE_IMAGE), "," + image_name);
				continue;
			}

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

		const auto techsets = load_t10_zone("techsets_mp_t10_nuketown");
		std::string csv;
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
