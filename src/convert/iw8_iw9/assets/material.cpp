#include <std_include.hpp>

#include "../include.hpp"
#include "material.hpp"

#include "gfximage.hpp"

#include <iw9/zone/loader.hpp>

#include <game.hpp>
#include <io/game_files.hpp>

#include <DirectXPackedVector.h>
#include <objidl.h>
#include <dxcapi.h>
#include <wrl/client.h>

#include <bit>
#include <filesystem>

namespace zonetool::iw9
{
	const game& definition();
}

namespace zonetool::iw8::converter::iw9::material
{
	namespace
	{
		namespace target = zonetool::iw9;

		// TODO: replace the stock IW9 techsets with a native techset port
		const char* const map_techset_zones[] = {"techsets_global", "techsets_global_shared_mp", "techsets_global_stream_mp", "techsets_ingame",
			"techsets_ingame_base_mp", "techsets_ingame_mp", "techsets_ingame_shared_mp"};
		const char* const global_techset_zones[] = {"techsets_global", "techsets_global_shared_mp", "techsets_global_stream_mp"};

		const char* stock_material_zone = "mp_fort";
		const char* stock_techset_zone = "techsets_mp_fort";
		std::span<const char* const> common_techset_zones = map_techset_zones;

		const std::uint64_t identity_normal_image = 0x5C2D1C3E952CB190;
		constexpr std::uint64_t effect_donor_techset = 0x0E918D0B921DDBDD;
		constexpr std::uint64_t h1_ocean_donor_techset = 0x401193ED2EA6EDC1;
		constexpr std::uint64_t world_blend_vc_donor_techset = 0x638D04C8B8BC19CA;
		constexpr std::uint64_t world_color_vs_hash = 0x5CCEA9D68177E139;
		constexpr std::uint64_t world_vertex_alpha_donor_techset = 0x59C5334F86F88AB4;
		constexpr std::uint64_t world_decal_color_vs_hash = 0x71251378B4FE35CA;
		constexpr std::uint64_t flare_techset = 0x62F3C14E916AD3E0;
		constexpr std::uint64_t masked_flare_techset = 0x649DA555B5E9BAB2;

		std::unordered_set<std::uint64_t> donor_techsets;
		std::unordered_map<std::uint64_t, const char*> donor_techset_zones;
		bool needs_smodel_effect_techset = false;
		bool needs_h1_ocean_techset = false;
		bool needs_h1_ocean_foam_techset = false;
		bool needs_world_blend_vc_techset = false;
		bool needs_world_vertex_alpha_techset = false;
		bool needs_world_vertex_add_techset = false;
		bool needs_world_vertex_add_2s_techset = false;
		std::unordered_set<std::uint64_t> common_techsets;
		std::unordered_set<std::uint64_t> alpha_test_techsets;
		std::unordered_set<std::uint64_t> wind_techsets;
		std::unordered_set<std::uint64_t> two_sided_techsets;
		std::unordered_set<std::uint64_t> opaque_depth_merge_techsets;
		std::unordered_set<std::string> dumped_materials;

		std::uint64_t hash_value(const target::XHash hash)
		{
			return hash.value & 0x7FFFFFFFFFFFFFFF;
		}

		std::uint64_t builtin_image(const std::string_view name)
		{
			return target::xhash(name).value;
		}

		int popcount_layers(const unsigned char mask)
		{
			return std::popcount(static_cast<unsigned int>(mask & 0xF));
		}

		bool is_unused_layer_image(const std::uint64_t image)
		{
			return image == builtin_image("$white");
		}

		std::unordered_set<std::uint64_t> inline_hashes(const target::loaded_zone& zone, const target::XAssetType type)
		{
			std::unordered_set<std::uint64_t> hashes;
			for (const auto& asset : zone.assets)
			{
				if (!asset.referenced && asset.type == type)
				{
					hashes.emplace(hash_value(*target::get_asset_loader(type).hash(asset.header)));
				}
			}

			return hashes;
		}

		std::unordered_set<std::uint64_t> inline_techset_hashes(const target::loaded_zone& zone)
		{
			std::unordered_set<std::uint64_t> hashes;
			for (const auto& asset : zone.assets)
			{
				if (asset.referenced || asset.type != target::ASSET_TYPE_TECHNIQUE_SET)
				{
					continue;
				}

				const auto* techset = static_cast<const target::MaterialTechniqueSet*>(asset.header);
				if (techset->unknown8 & 0x1001)
				{
					continue;
				}

				hashes.emplace(hash_value(techset->name));
				if (techset->unknown8 & target::TECHSET_FLAG_ALPHA_TEST)
				{
					alpha_test_techsets.emplace(hash_value(techset->name));
				}

				if (techset->unknown8 & target::TECHSET_FLAG_WIND)
				{
					wind_techsets.emplace(hash_value(techset->name));
				}

				if (techset->maskedTechniques && target::get_technique_count(techset) && techset->maskedTechniques[0]
					&& (techset->maskedTechniques[0]->unknown88 & 1) == 0)
				{
					two_sided_techsets.emplace(hash_value(techset->name));
				}

				if ((techset->unknown8 & 0x400) != 0 && (techset->unknown10 >> 32) == 2)
				{
					opaque_depth_merge_techsets.emplace(hash_value(techset->name));
				}
			}

			return hashes;
		}

		stock_material make_stock_material(const target::Material* material, const std::unordered_set<std::uint64_t>& map_images)
		{
			stock_material stock{};
			stock.techset = hash_value(material->techniqueSet->name);
			stock.techset_common = common_techsets.contains(stock.techset);
			stock.material_type = material->unknown10;
			stock.contents = material->contents;
			stock.surface_flags = material->surfaceFlags;
			stock.camera_region = material->cameraRegion;
			stock.sort_key = material->sortKey;
			stock.unknown17 = material->unknown17;
			stock.unknown1A = material->unknown1A;
			std::memcpy(stock.unknown40, material->unknown40, sizeof(stock.unknown40));
			stock.layer_count = popcount_layers(static_cast<unsigned char>(material->unknown40[3]));

			for (auto i = 0; material->textureTable && i < material->textureCount; i++)
			{
				const auto& texture = material->textureTable[i];
				const auto image = texture.image ? hash_value(texture.image->name) : 0;
				stock.textures.push_back({texture.index, image, !map_images.contains(image)});
				if (texture.index < 4 && !is_unused_layer_image(image))
				{
					stock.used_layer_count++;
				}

				stock.alpha |= texture.index == target::MATERIAL_TEXTURE_LAYER_ALPHA;
				stock.sky |= texture.index == target::MATERIAL_TEXTURE_SKY;
			}

			stock.no_cull = (material->surfaceFlags & 0x10000u) != 0;
			stock.two_sided = stock.no_cull || two_sided_techsets.contains(stock.techset);
			stock.opaque_depth_merge = stock.camera_region == 0 && stock.sort_key == 2
				&& opaque_depth_merge_techsets.contains(stock.techset);
			stock.atlas = material->textureAtlasRowCount > 1 || material->textureAtlasColumnCount > 1;
			for (auto i = 0; material->constantTable && i < material->constantCount; i++)
			{
				const auto& constant = material->constantTable[i];
				if (constant.index == target::MATERIAL_CONSTANT_LAYER_FLAGS)
				{
					const auto* flags = reinterpret_cast<const target::MaterialLayerFlagsConstant*>(constant.literal);
					stock.alpha_test |= (flags->flags & target::MATERIAL_LAYER_ALPHA_TEST) != 0 && alpha_test_techsets.contains(stock.techset);
				}

				if (constant.index == target::MATERIAL_CONSTANT_FLAG_PARMS)
				{
					stock.wind |= wind_techsets.contains(stock.techset);
				}

				if (constant.index == 56)
				{
					stock.has_fade = true;
				}

				if (constant.index >= 40 && constant.index <= 42)
				{
					stock.has_glass_parms = true;
				}

				stock.constants.push_back(constant);
			}

			return stock;
		}

		std::unordered_map<std::uint64_t, unsigned char> stock_world_surface_unknown1C(const target::loaded_zone& zone)
		{
			std::unordered_map<std::uint64_t, unsigned char> values;
			for (const auto& asset : zone.assets)
			{
				if (asset.referenced || asset.type != target::ASSET_TYPE_GFXWORLD)
				{
					continue;
				}

				const auto& surfaces = static_cast<const target::GfxWorld*>(asset.header)->surfaces;
				const auto* records = reinterpret_cast<const target::GfxWorldSurface*>(surfaces.unknown68);
				for (auto i = 0u; records && surfaces.unknown90 && i < surfaces.unknown0; i++)
				{
					const auto* material = surfaces.unknown90[records[i].materialIndex];
					if (material && material->techniqueSet)
					{
						values.emplace(hash_value(material->techniqueSet->name), records[i].unknown1C);
					}
				}
			}

			return values;
		}

		bool has_source_world()
		{
			auto found = false;
			db_enum_assets(ASSET_TYPE_GFXWORLD, [&found](void*) { found = true; });
			return found;
		}

		std::vector<stock_material> load_stock_materials()
		{
			std::vector<stock_material> materials;

			const auto source_world = has_source_world();
			if (!source_world)
			{
				stock_material_zone = "global_stream_mp";
				stock_techset_zone = "techsets_global_stream_mp";
				common_techset_zones = global_techset_zones;
			}

			auto previous_files = game_files::exchange(target::definition().open_files(iw9_folder()));
			const auto _ = gsl::finally([&previous_files] { game_files::set(std::move(previous_files)); });

			for (const auto* zone_name : common_techset_zones)
			{
				const auto database = db_create();
				db_scope scope(*database);
				if (const auto zone = load_iw9_zone(zone_name))
				{
					common_techsets.merge(inline_techset_hashes(*zone));
				}
			}

			std::unordered_set<std::uint64_t> donor_available;
			{
				const auto database = db_create();
				db_scope scope(*database);
				if (const auto zone = load_iw9_zone(stock_techset_zone))
				{
					donor_available = inline_techset_hashes(*zone);
				}
			}

			const auto database = db_create();
			db_scope scope(*database);
			const auto zone = load_iw9_zone(stock_material_zone);
			if (!zone)
			{
				return materials;
			}

			const auto map_images = inline_hashes(*zone, target::ASSET_TYPE_IMAGE);
			const auto surface_unknown1C = stock_world_surface_unknown1C(*zone);
			for (const auto& asset : zone->assets)
			{
				const auto* material = static_cast<const target::Material*>(asset.header);
				if (asset.referenced || asset.type != target::ASSET_TYPE_MATERIAL || material->unknown10 == target::MATERIAL_UNKNOWN10_DECAL_VOLUME
					|| !material->techniqueSet)
				{
					continue;
				}

				const auto techset = hash_value(material->techniqueSet->name);
				if (common_techsets.contains(techset) || donor_available.contains(techset))
				{
					auto& stock = materials.emplace_back(make_stock_material(material, map_images));
					const auto unknown1C = surface_unknown1C.find(techset);
					stock.world_surface_unknown1C = unknown1C != surface_unknown1C.end() ? unknown1C->second : 63;
					if (!stock.techset_common)
					{
						donor_techset_zones.emplace(techset, stock_techset_zone);
					}
				}
			}

			const auto has_world_alpha_test = std::ranges::any_of(materials, [](const stock_material& stock)
			{
				return (stock.material_type & 0xFFF00000) == 0x200000 && stock.alpha_test;
			});
			if (source_world && !has_world_alpha_test)
			{
				constexpr const char* alpha_test_material_zone = "mp_m_king";
				constexpr const char* alpha_test_techset_zone = "techsets_mp_m_king";
				std::unordered_set<std::uint64_t> extra_available;
				{
					const auto extra_ts_db = db_create();
					db_scope extra_ts_scope(*extra_ts_db);
					if (const auto extra_ts = load_iw9_zone(alpha_test_techset_zone))
					{
						extra_available = inline_techset_hashes(*extra_ts);
					}
				}

				const auto extra_db = db_create();
				db_scope extra_scope(*extra_db);
				if (const auto extra_zone = load_iw9_zone(alpha_test_material_zone))
				{
					const auto extra_images = inline_hashes(*extra_zone, target::ASSET_TYPE_IMAGE);
					const auto extra_unknown1C = stock_world_surface_unknown1C(*extra_zone);
					for (const auto& asset : extra_zone->assets)
					{
						const auto* material = static_cast<const target::Material*>(asset.header);
						if (asset.referenced || asset.type != target::ASSET_TYPE_MATERIAL
							|| material->unknown10 == target::MATERIAL_UNKNOWN10_DECAL_VOLUME
							|| !material->techniqueSet
							|| (material->unknown10 & 0xFFF00000) != 0x200000)
						{
							continue;
						}

						const auto techset = hash_value(material->techniqueSet->name);
						if (!common_techsets.contains(techset) && !extra_available.contains(techset))
						{
							continue;
						}

						auto stock = make_stock_material(material, extra_images);
						if (!stock.alpha_test)
						{
							continue;
						}

						const auto unknown1C = extra_unknown1C.find(techset);
						stock.world_surface_unknown1C = unknown1C != extra_unknown1C.end() ? unknown1C->second : 62;
						if (!stock.techset_common)
						{
							donor_techset_zones.emplace(techset, alpha_test_techset_zone);
						}
						materials.emplace_back(std::move(stock));
					}
				}
			}

			std::unordered_map<std::uint64_t, int> uses;
			for (const auto& stock : materials)
			{
				uses[stock.techset]++;
			}

			std::ranges::stable_sort(materials, [&uses](const stock_material& a, const stock_material& b) { return uses[a.techset] > uses[b.techset]; });
			return materials;
		}

		const std::vector<stock_material>& stock_materials()
		{
			static const auto materials = load_stock_materials();
			return materials;
		}

		int convert_texture_index(const unsigned char index)
		{
			const std::pair<int, int> layer_textures[] =
			{
				{MATERIAL_TEXTURE_LAYER_COLOR, target::MATERIAL_TEXTURE_LAYER_COLOR},
				{MATERIAL_TEXTURE_LAYER_NORMAL, target::MATERIAL_TEXTURE_LAYER_NORMAL},
				{MATERIAL_TEXTURE_LAYER_EMISSIVE, target::MATERIAL_TEXTURE_LAYER_EMISSIVE},
				{MATERIAL_TEXTURE_LAYER_MASK, target::MATERIAL_TEXTURE_LAYER_MASK},
				{MATERIAL_TEXTURE_LAYER_TINT_MASK, target::MATERIAL_TEXTURE_LAYER_TINT_MASK},
				{MATERIAL_TEXTURE_LAYER_ALPHA, target::MATERIAL_TEXTURE_LAYER_ALPHA},
			};

			for (const auto& [source, converted] : layer_textures)
			{
				if (index >= source && index < source + 4)
				{
					return converted + index - source;
				}
			}

			switch (index)
			{
			case 142: return 77;
			case 143: return 78;
			case MATERIAL_TEXTURE_UNKNOWN145: return target::MATERIAL_TEXTURE_LAYER_MASK;
			case MATERIAL_TEXTURE_SKY: return target::MATERIAL_TEXTURE_SKY;
			case MATERIAL_TEXTURE_SKY_THERMAL: return target::MATERIAL_TEXTURE_SKY_THERMAL;
			case MATERIAL_TEXTURE_PROXY_UNKNOWN159: return target::MATERIAL_TEXTURE_PROXY_UNKNOWN79;
			case MATERIAL_TEXTURE_PROXY_UNKNOWN160: return target::MATERIAL_TEXTURE_PROXY_UNKNOWN80;
			case MATERIAL_TEXTURE_PROXY_UNKNOWN161: return target::MATERIAL_TEXTURE_PROXY_UNKNOWN81;
			case MATERIAL_TEXTURE_PROXY_SPECULAR: return target::MATERIAL_TEXTURE_PROXY_SPECULAR;
			case MATERIAL_TEXTURE_PROXY_UNKNOWN163: return target::MATERIAL_TEXTURE_PROXY_UNKNOWN83;
			case MATERIAL_TEXTURE_PROXY_UNKNOWN164: return target::MATERIAL_TEXTURE_PROXY_UNKNOWN84;
			default: return -1;
			}
		}

		int convert_constant_index(const unsigned char index)
		{
			switch (index)
			{
			case MATERIAL_CONSTANT_FLAG_PARMS:
			case MATERIAL_CONSTANT_FLAG_WAVE_0:
			case MATERIAL_CONSTANT_FLAG_WAVE_1:
			case MATERIAL_CONSTANT_FLAG_WAVE_2:
				return index - 48;
			case 87:
			case 88:
			case 89:
			case 94:
			case 95:
				return index - 47;
			case 107:
			case 108:
			case 109:
				return index - 46;
			case 128:
				return target::MATERIAL_CONSTANT_SKY;
			case 130:
			case 131:
				return index - 50;
			default:
				return -1;
			}
		}

		unsigned int convert_material_type(const unsigned int type)
		{
			auto base = type & 0xFFFF0000;
			if (base == 0xB0000)
			{
				base = 0x90000;
			}

			return base | ((type & 0x0C) >> 1);
		}

		unsigned char convert_camera_region(const CameraRegion region)
		{
			switch (region)
			{
			case CAMERA_REGION_LIT_TRANS:
				return 1;
			case CAMERA_REGION_EMISSIVE:
				return 2;
			default:
				return 0;
			}
		}

		unsigned int convert_contents(const Material* asset)
		{
			if (asset->contents == 0x2010)
			{
				return 0x810;
			}

			if (asset->contents & 1)
			{
				return 0x2C73B6C0;
			}

			if (asset->contents)
			{
				ZONETOOL_WARNING("material \"%s\": contents 0x%X have no IW9 value", asset->name, asset->contents);
			}

			return 0;
		}

		std::optional<std::uint64_t> default_image(const unsigned char index)
		{
			if (index < 4 || (index >= 12 && index < 16) || (index >= 34 && index < 42))
			{
				return builtin_image("$white");
			}

			if (index < 8)
			{
				return identity_normal_image;
			}

			if (index < 12 || (index >= 16 && index < 20) || (index >= 30 && index < 34) || index == 50)
			{
				return builtin_image("$black");
			}

			return {};
		}

		void warn_dropped_textures(const Material* asset)
		{
			std::string indexes;
			for (auto i = 0; asset->textureTable && i < asset->textureCount; i++)
			{
				const auto& texture = asset->textureTable[i];
				if (texture.image && texture.image->name && texture.image->name[0] != '$' && convert_texture_index(texture.index) < 0)
				{
					indexes += std::format(" {}", texture.index);
				}
			}

			if (!indexes.empty())
			{
				ZONETOOL_WARNING("material \"%s\": IW8 texture slots%s have no IW9 slot", asset->name, indexes.data());
			}
		}

		std::map<int, const GfxImage*> get_textures(const Material* asset)
		{
			std::map<int, const GfxImage*> textures;
			for (auto i = 0; asset->textureTable && i < asset->textureCount; i++)
			{
				const auto& texture = asset->textureTable[i];
				if (!texture.image || !texture.image->name)
				{
					continue;
				}

				if (const auto index = convert_texture_index(texture.index); index >= 0)
				{
					textures[index] = texture.image;
				}
			}

			if ((asset->surfaceFlags & SURFACE_FLAG_SKY) != 0 && !textures.contains(target::MATERIAL_TEXTURE_SKY))
			{
				if (const auto it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR); it != textures.end())
				{
					textures[target::MATERIAL_TEXTURE_SKY] = it->second;
					textures.erase(it);
				}
			}

			return textures;
		}

		int get_layer_count(const std::map<int, const GfxImage*>& textures)
		{
			auto count = 0;
			for (auto index = 0; index < 4; index++)
			{
				count += textures.contains(index);
			}

			return count;
		}

		int count_foreign_textures(const stock_material& stock, const std::map<int, const GfxImage*>& textures)
		{
			auto count = 0;
			for (const auto& texture : stock.textures)
			{
				count += !texture.common && !textures.contains(texture.index) && !default_image(texture.index);
			}

			return count;
		}

		int count_missing_textures(const stock_material& stock, const std::map<int, const GfxImage*>& textures)
		{
			auto count = 0;
			for (const auto& [index, image] : textures)
			{
				count += image->name[0] != '$'
					&& std::ranges::none_of(stock.textures, [index](const stock_texture& texture) { return texture.index == index; });
			}

			return count;
		}

		int get_sort_class(const unsigned char sort_key)
		{
			return sort_key < 7 ? 0 : sort_key < 24 ? 1 : 2; // opaque, decal, blend
		}

		std::uint64_t get_techset_features(const Material* asset)
		{
			if (!asset->techniqueSet || !asset->techniqueSet->name)
			{
				return 0;
			}

			const std::string_view name = asset->techniqueSet->name;
			for (const auto* alpha : {"_ta0_", "_ta1_", "_tca_", "_tom_"})
			{
				if (const auto pos = name.find(alpha); pos != std::string_view::npos)
				{
					auto features = 0ull;
					std::from_chars(name.data() + pos + 5, name.data() + name.size(), features, 16);
					return features;
				}
			}

			return 0;
		}

		bool has_flag_wind(const Material* asset, const std::uint64_t features)
		{
			if (!(features & TECHSET_FEATURE_WIND))
			{
				return false;
			}

			for (auto i = 0; asset->constantTable && i < asset->constantCount; i++)
			{
				if (asset->constantTable[i].index == MATERIAL_CONSTANT_FLAG_PARMS)
				{
					return true;
				}
			}

			return false;
		}

		bool has_techset_substring(const Material* asset, const std::string_view token)
		{
			return asset && asset->techniqueSet && asset->techniqueSet->name
				&& std::string_view(asset->techniqueSet->name).find(token) != std::string_view::npos;
		}

		bool is_multiply_material(const Material* asset)
		{
			return has_techset_substring(asset, "_multiply_");
		}

		bool is_water_material(const Material* asset)
		{
			return (asset->contents & 0x20u) != 0
				|| (asset->surfaceFlags & 0x0FF00000u) == 0x00AC0000u
				|| (asset->name && std::string_view(asset->name).find("water_ocean") != std::string_view::npos)
				|| has_techset_substring(asset, "_ocean");
		}

		bool is_unlit_additive_material(const Material* asset)
		{
			return has_techset_substring(asset, "_unlit_add_");
		}

		bool is_unlit_opaque_material(const Material* asset)
		{
			return has_techset_substring(asset, "_unlit_opaque");
		}

		bool is_smodel_unlit_add_effect(const Material* asset)
		{
			return asset && convert_material_type(asset->materialType) == 0x00090000
				&& has_techset_substring(asset, "_unlit_add_effect");
		}

		bool is_h1_ocean_material(const Material* asset)
		{
			return has_techset_substring(asset, "iw7_h1_ocean");
		}

		bool is_h1_ocean_foam_material(const Material* asset)
		{
			return has_techset_substring(asset, "iw7_h1_ocean_foam");
		}

		bool is_world_lit_blend_vc_material(const Material* asset)
		{
			return has_techset_substring(asset, "iw7_lit_blend_vc");
		}

		struct world_vertex_alpha_state
		{
			std::unordered_set<std::string> present;
			std::unordered_set<std::string> has_alpha;
		};

		const world_vertex_alpha_state& get_world_vertex_alpha_state()
		{
			static const auto state = []()
			{
				world_vertex_alpha_state result;
				db_enum_assets(ASSET_TYPE_GFXWORLD, [&](void* header)
				{
					const auto* world = static_cast<const GfxWorld*>(header);
					if (!world || !world->surfaces.surfaces || !world->surfaces.surfData)
					{
						return;
					}

					std::array<const GfxWorldTransientZone*, 1536> zones{};
					for (auto i = 0u; i < std::size(world->draw.transientZones) && i < zones.size(); i++)
					{
						zones[i] = world->draw.transientZones[i];
					}
					db_enum_assets(ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE, [&](void* tz_header)
					{
						const auto* tz = static_cast<const GfxWorldTransientZone*>(tz_header);
						if (tz && tz->transientZoneIndex < zones.size() && (!zones[tz->transientZoneIndex] || !zones[tz->transientZoneIndex]->drawVerts.auxData))
						{
							zones[tz->transientZoneIndex] = tz;
						}
					});

					for (auto i = 0u; i < world->surfaces.count; i++)
					{
						const auto& surface = world->surfaces.surfaces[i];
						if (!surface.material || !surface.material->name)
						{
							continue;
						}

						result.present.emplace(surface.material->name);
						if (result.has_alpha.contains(surface.material->name) || surface.transientZone >= zones.size()
							|| surface.surfDataIndex >= world->surfaces.surfDataCount)
						{
							continue;
						}

						const auto* tz = zones[surface.transientZone];
						const auto& source = world->surfaces.surfData[surface.surfDataIndex];
						if (!tz || source.transientZone != surface.transientZone || !source.colorOffset
							|| !tz->drawVerts.auxData || !tz->drawVerts.indices || !surface.tris.triCount
							|| surface.tris.baseIndex + 3ull * surface.tris.triCount > tz->drawVerts.indexCount)
						{
							continue;
						}

						const auto stride = std::max(1u, (source.layerCount + 3u) / 4u) * 4ull;
						const auto index_count = 3u * surface.tris.triCount;
						for (auto k = 0u; k < index_count; k++)
						{
							const auto vert_index = tz->drawVerts.indices[surface.tris.baseIndex + k];
							const auto offset = source.colorOffset + stride * vert_index;
							if (offset + 4 <= tz->drawVerts.auxDataSize
								&& static_cast<unsigned char>(tz->drawVerts.auxData[offset + 3]) < 255)
							{
								result.has_alpha.emplace(surface.material->name);
								break;
							}
						}
					}
				});
				return result;
			}();
			return state;
		}

		bool is_world_lit_bad_techset(const Material* asset)
		{
			if (!asset || !asset->techniqueSet || !asset->techniqueSet->name || is_water_material(asset))
			{
				return false;
			}

			const std::string_view name = asset->techniqueSet->name;
			const auto slash = name.find('/');
			if (slash == std::string_view::npos)
			{
				return false;
			}

			const auto prefix = name.substr(0, slash);
			return prefix.find('w') != std::string_view::npos && prefix.find('c') != std::string_view::npos
				&& name.substr(slash + 1).starts_with("lit_") && name.find("_bad_") != std::string_view::npos;
		}

		bool has_non_default_mask_texture(const Material* asset)
		{
			for (auto i = 0; asset && asset->textureTable && i < asset->textureCount; i++)
			{
				const auto& texture = asset->textureTable[i];
				if (texture.index == MATERIAL_TEXTURE_LAYER_MASK && texture.image && texture.image->name
					&& std::string_view(texture.image->name) != "$white")
				{
					return true;
				}
			}

			return false;
		}

		bool is_opaque_world_lit_bad_material(const Material* asset)
		{
			if (!is_world_lit_bad_techset(asset) || !asset->name || has_non_default_mask_texture(asset))
			{
				return false;
			}

			const auto& state = get_world_vertex_alpha_state();
			return state.present.contains(asset->name) && !state.has_alpha.contains(asset->name);
		}

		bool is_world_lit_vertex_alpha_material(const Material* asset)
		{
			return is_world_lit_bad_techset(asset) && !is_opaque_world_lit_bad_material(asset);
		}

		bool is_world_unlit_vertex_color_material(const Material* asset)
		{
			if (!has_techset_substring(asset, "tw/iw7_unlit_"))
			{
				return false;
			}

			const std::string_view name = asset->techniqueSet->name;
			return name.ends_with("_vc") || name.find("_vc_") != std::string_view::npos;
		}

		bool is_world_vertex_add_two_sided(const Material* asset)
		{
			return (get_techset_features(asset) & TECHSET_FEATURE_TWO_SIDED) != 0 || has_techset_substring(asset, "_2s");
		}

		bool uses_world_vertex_add_techset(const Material* asset, const std::uint64_t stock_techset)
		{
			return stock_techset == world_vertex_alpha_donor_techset
				&& is_world_unlit_vertex_color_material(asset) && is_unlit_additive_material(asset);
		}

		bool uses_world_vertex_alpha_techset(const Material* asset, const std::uint64_t stock_techset)
		{
			return stock_techset == world_vertex_alpha_donor_techset
				&& (is_world_lit_vertex_alpha_material(asset)
					|| (is_world_unlit_vertex_color_material(asset) && !is_unlit_additive_material(asset)));
		}

		unsigned char converted_sort_key(const Material* asset, const stock_material& stock, const bool world_blend_vc)
		{
			if (world_blend_vc || (stock.material_type & 0xFFFF0000) == 0x400000 || !asset->techniqueSet)
			{
				return stock.sort_key;
			}

			if (stock.camera_region == 0 && stock.sort_key == 2 && is_opaque_world_lit_bad_material(asset))
			{
				return stock.sort_key;
			}

			if (stock.camera_region == 1 && asset->sortKey < 24)
			{
				return stock.sort_key >= 24 ? stock.sort_key : static_cast<unsigned char>(26);
			}

			return asset->sortKey;
		}

		bool has_distance_fade(const Material* asset)
		{
			for (auto i = 0; asset->constantTable && i < asset->constantCount; i++)
			{
				if (asset->constantTable[i].index == 109)
				{
					return true;
				}
			}
			return false;
		}

		std::uint64_t smodel_effect_techset_hash()
		{
			return hash_value(target::xhash("iw8_iw9_smodel_effect_add_2s"));
		}

		std::uint64_t smodel_effect_ps_hash()
		{
			return hash_value(target::xhash("iw8_iw9_smodel_effect_add_ps"));
		}

		std::uint64_t h1_ocean_techset_hash(const bool foam)
		{
			return hash_value(target::xhash(foam ? "iw8_iw9_h1_ocean_foam" : "iw8_iw9_h1_ocean"));
		}

		std::uint64_t h1_ocean_ps_hash(const bool foam, const std::size_t slot)
		{
			return hash_value(target::xhash((foam ? "iw8_iw9_h1_ocean_foam_ps_"s : "iw8_iw9_h1_ocean_ps_"s) + std::to_string(slot)));
		}

		std::uint64_t world_blend_vc_techset_hash()
		{
			return hash_value(target::xhash("iw8_iw9_world_blend_vc"));
		}

		std::uint64_t world_vertex_alpha_techset_hash()
		{
			return hash_value(target::xhash("iw8_iw9_world_vertex_alpha"));
		}

		std::uint64_t world_vertex_add_techset_hash(const bool two_sided)
		{
			return hash_value(target::xhash(two_sided ? "iw8_iw9_world_vertex_add_2s" : "iw8_iw9_world_vertex_add"));
		}

		const stock_material* find_stock_material(const Material* asset, const std::map<int, const GfxImage*>& textures)
		{
			if (is_smodel_unlit_add_effect(asset))
			{
				for (const auto& stock : stock_materials())
				{
					if (stock.techset == effect_donor_techset && stock.constants.size() == 22 && stock.textures.size() == 30
						&& stock.textures[8].index == target::MATERIAL_TEXTURE_LAYER_EMISSIVE)
					{
						return &stock;
					}
				}
			}

			if (is_h1_ocean_material(asset))
			{
				for (const auto& stock : stock_materials())
				{
					if (stock.techset == h1_ocean_donor_techset && stock.constants.size() == 21 && stock.textures.size() == 28)
					{
						return &stock;
					}
				}
			}

			if (is_world_lit_blend_vc_material(asset))
			{
				for (const auto& stock : stock_materials())
				{
					if (stock.techset == world_blend_vc_donor_techset && stock.constants.size() == 9 && stock.textures.size() == 9)
					{
						return &stock;
					}
				}
			}

			if (is_world_lit_vertex_alpha_material(asset)
				|| (is_world_unlit_vertex_color_material(asset) && is_unlit_additive_material(asset)))
			{
				for (const auto& stock : stock_materials())
				{
					if (stock.techset == world_vertex_alpha_donor_techset && stock.constants.size() == 6 && stock.textures.size() == 9)
					{
						return &stock;
					}
				}
			}

			const auto type = convert_material_type(asset->materialType);
			const auto multiply = is_multiply_material(asset);
			const auto unlit_add = is_unlit_additive_material(asset);
			const auto opaque_world_bad = is_opaque_world_lit_bad_material(asset);
			const auto region = (unlit_add || multiply) ? static_cast<unsigned char>(1)
				: convert_camera_region(asset->cameraRegion);
			const auto alpha_it = textures.find(target::MATERIAL_TEXTURE_LAYER_ALPHA);
			const auto color_it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR);
			const auto alpha = !opaque_world_bad && (unlit_add || (alpha_it != textures.end()
				&& (color_it == textures.end() || std::string_view(alpha_it->second->name) != color_it->second->name)));
			const auto alpha_test = has_techset_substring(asset, "_alt_");
			const auto features = get_techset_features(asset);
			const auto wind = has_flag_wind(asset, features);
			const auto two_sided = (features & TECHSET_FEATURE_TWO_SIDED) != 0 || has_techset_substring(asset, "_2s");
			const auto layers = get_layer_count(textures);
			const auto sort_class = opaque_world_bad ? 0 : (unlit_add || multiply) ? 2 : get_sort_class(asset->sortKey);
			const auto sky = textures.contains(target::MATERIAL_TEXTURE_SKY);
			const auto atlas = asset->textureAtlasRowCount > 1 || asset->textureAtlasColumnCount > 1;
			const auto has_fade = has_distance_fade(asset);

			using filter = std::function<bool(const stock_material&)>;
			const filter filters[] =
			{
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!wind || s.wind) && s.two_sided == two_sided && s.alpha == alpha; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!wind || s.wind) && s.two_sided == two_sided; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && s.two_sided == two_sided && s.alpha == alpha; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && s.two_sided == two_sided; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!wind || s.wind) && (!two_sided || s.two_sided) && s.alpha == alpha; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!wind || s.wind) && (!two_sided || s.two_sided); },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!two_sided || s.two_sided) && s.alpha == alpha; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && (!two_sided || s.two_sided); },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region && s.alpha == alpha; },
				[&](const stock_material& s) { return s.material_type == type && s.camera_region == region; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!wind || s.wind) && s.two_sided == two_sided && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!wind || s.wind) && s.two_sided == two_sided; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && s.two_sided == two_sided && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && s.two_sided == two_sided; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!wind || s.wind) && (!two_sided || s.two_sided) && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!wind || s.wind) && (!two_sided || s.two_sided); },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!two_sided || s.two_sided) && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && (!two_sided || s.two_sided); },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && s.camera_region == region; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000) && (!two_sided || s.two_sided) && s.alpha == alpha; },
				[&](const stock_material& s) { return (s.material_type & 0xFFFF0000) == (type & 0xFFFF0000); },
			};

			const auto glass = asset->name && std::string_view(asset->name).find("glass") != std::string_view::npos;
			const auto score = [&](const stock_material& s)
			{
				return std::tuple(!textures.empty() && s.textures.empty(), !glass && s.has_glass_parms, s.wind != wind, !has_fade && s.has_fade, s.sort_key != asset->sortKey,
					count_missing_textures(s, textures), count_foreign_textures(s, textures),
					std::abs(s.used_layer_count - layers), std::abs(s.layer_count - layers));
			};

			if (is_water_material(asset))
			{
				for (const auto same_family : {true, false})
				{
					const stock_material* best{};
					for (const auto& stock : stock_materials())
					{
						if (stock.contents == 0x20u && stock.camera_region == 0
							&& (!same_family || (stock.material_type & 0xFFF00000) == (type & 0xFFF00000))
							&& (!best || score(stock) < score(*best)))
						{
							best = &stock;
						}
					}

					if (best)
					{
						return best;
					}
				}
			}

			if ((type & 0xFFFF0004) == 0x00090004)
			{
				for (const auto same_alpha_test : {true, false})
				{
					for (const auto same_sort_class : {true, false})
					{
						const stock_material* best{};
						for (const auto& stock : stock_materials())
						{
							if (stock.sky == sky && (stock.material_type & 0xFFFF0004) == 0x00090004 && stock.camera_region == region
								&& (!same_alpha_test || stock.alpha_test == alpha_test)
								&& (!same_sort_class || get_sort_class(stock.sort_key) == sort_class)
								&& (!best || score(stock) < score(*best)))
							{
								best = &stock;
							}
						}

						if (best)
						{
							return best;
						}
					}
				}
			}

			for (const auto same_atlas : {true, false})
			{
				for (const auto same_alpha_test : {true, false})
				{
					for (const auto same_sort_class : {true, false})
					{
						for (const auto& accept : filters)
						{
							const stock_material* best{};
							for (const auto& stock : stock_materials())
							{
								if (stock.sky == sky && (!same_atlas || stock.atlas == atlas)
									&& (!same_alpha_test || stock.alpha_test == alpha_test)
									&& (!same_sort_class || get_sort_class(stock.sort_key) == sort_class)
									&& (!unlit_add || stock.alpha) && accept(stock)
									&& (!best || score(stock) < score(*best)))
								{
									best = &stock;
								}
							}

							if (best)
							{
								return best;
							}
						}
					}
				}
			}

			for (const auto same_alpha_test : {true, false})
			{
				for (const auto same_sort_class : {true, false})
				{
					const stock_material* best{};
					for (const auto& stock : stock_materials())
					{
						if (stock.sky == sky && stock.camera_region == region
							&& (!same_alpha_test || stock.alpha_test == alpha_test)
							&& (!same_sort_class || get_sort_class(stock.sort_key) == sort_class)
							&& (!best || score(stock) < score(*best)))
						{
							best = &stock;
						}
					}

					if (best)
					{
						return best;
					}
				}
			}

			return nullptr;
		}

		target::GfxImage* image_reference(const std::uint64_t hash, utils::memory::allocator& allocator)
		{
			const auto image = allocator.allocate<target::GfxImage>();
			image->name.value = hash;
			add_csv_row(target::type_to_string(target::ASSET_TYPE_IMAGE), ","s + target::xhash_name(image->name));
			return image;
		}

		target::GfxImage* convert_image(const GfxImage* image, utils::memory::allocator& allocator)
		{
			if (image->name[0] == '$')
			{
				return image_reference(builtin_image(image->name), allocator);
			}

			if (auto* loaded = static_cast<GfxImage*>(db_find_asset(ASSET_TYPE_IMAGE, image->name)))
			{
				gfximage::dump(loaded);
			}

			const auto result = allocator.allocate<target::GfxImage>();
			result->name = name(image->name);
			return result;
		}

		bool is_scope_ui_stencil_material(const Material* asset)
		{
			return has_techset_substring(asset, "scope_ui_stencil") && asset->textureCount == 0;
		}

		target::Material* convert_scope_ui_stencil(const Material* asset, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::Material>();
			result->name = name(asset->name);
			result->contents = 0x2C73B6C0;
			result->surfaceFlags = 0x01380000;
			result->unknown10 = static_cast<target::MaterialUnknown10>(0x80000);
			result->cameraRegion = 0;
			result->sortKey = 6;
			result->textureAtlasRowCount = 1;
			result->textureAtlasColumnCount = 1;
			result->unknown58 = 0x18;

			constexpr std::uint64_t techset_scope_ui_stencil = 0x5DE6A58CCCBD61BE;
			result->techniqueSet = allocator.allocate<target::MaterialTechniqueSet>();
			result->techniqueSet->name.value = techset_scope_ui_stencil;
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), ","s + target::xhash_name(result->techniqueSet->name));
			return result;
		}

		constexpr unsigned int shadow_caster_surface_flags = 0xC0A0;

		bool is_shadow_caster_material(const Material* asset)
		{
			return has_techset_substring(asset, "shadowcaster");
		}

		bool is_compass_material(const Material* asset)
		{
			return asset->name && std::string_view(asset->name).starts_with("compass_map_") && asset->textureTable && asset->textureCount
				&& asset->textureTable[0].image && asset->textureTable[0].image->name;
		}

		bool is_2d_material(const Material* asset)
		{
			return asset->techniqueSet && asset->techniqueSet->name && std::string_view(asset->techniqueSet->name).find("_2d_rpl_") != std::string_view::npos
				&& asset->textureCount == 1 && asset->textureTable && asset->textureTable[0].image && asset->textureTable[0].image->name;
		}

		target::Material* convert_2d(const char* material_name, const GfxImage* image, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::Material>();
			result->name = name(material_name);
			result->contents = 0x2C73B6C0;
			result->surfaceFlags = 0x00010000;
			result->cameraRegion = 1;
			result->sortKey = 0x1E;
			result->textureAtlasRowCount = 1;
			result->textureAtlasColumnCount = 1;
			result->unknown40[10] = 0x08;
			result->unknown40[22] = 0x04;
			result->unknown58 = 0x2C;

			constexpr std::uint64_t techset_2d = 0x64804A97DAD66DC8;
			result->techniqueSet = allocator.allocate<target::MaterialTechniqueSet>();
			result->techniqueSet->name.value = techset_2d;
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), ","s + target::xhash_name(result->techniqueSet->name));

			result->textureCount = 1;
			result->textureTable = allocator.allocate_array<target::MaterialTextureDef>(1);
			result->textureTable[0].index = 0x4D;
			result->textureTable[0].image = convert_image(image, allocator);

			result->constantCount = 1;
			result->constantTable = allocator.allocate_array<target::MaterialConstantDef>(1);
			result->constantTable[0].index = 0x4C;
			std::fill_n(result->constantTable[0].literal, 4, 1.0f);
			return result;
		}

		bool is_iw7_sky_material(const Material* asset)
		{
			if (!asset || (asset->surfaceFlags & SURFACE_FLAG_SKY) == 0 || !asset->textureTable)
			{
				return false;
			}

			auto has_color = false;
			auto has_sky = false;
			for (auto i = 0; i < asset->textureCount; i++)
			{
				const auto& texture = asset->textureTable[i];
				if (!texture.image || !texture.image->name)
				{
					continue;
				}

				has_color |= texture.index == MATERIAL_TEXTURE_LAYER_COLOR;
				has_sky |= texture.index == MATERIAL_TEXTURE_SKY;
			}

			return has_color && !has_sky;
		}

		target::MaterialTextureDef* convert_textures(const Material* asset, const stock_material& stock, const std::map<int, const GfxImage*>& textures,
			utils::memory::allocator& allocator)
		{
			const auto iw7_sky = is_iw7_sky_material(asset);
			const auto multiply = is_multiply_material(asset);
			const auto smodel_effect = is_smodel_unlit_add_effect(asset) && stock.techset == effect_donor_techset;
			const auto world_vertex_add = uses_world_vertex_add_techset(asset, stock.techset);
			const auto unlit_add = is_unlit_additive_material(asset) && !smodel_effect && !world_vertex_add;
			const auto unlit_opaque = is_unlit_opaque_material(asset);
			const auto water = is_water_material(asset) && stock.contents == 0x20u;
			std::pair<target::GfxImage*, target::GfxImage*> add_images{};
			if (unlit_add)
			{
				const auto color_it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR);
				if (color_it != textures.end())
				{
					add_images = gfximage::dump_additive_emissive_mask(color_it->second, allocator);
				}
			}

			const auto result = allocator.allocate_array<target::MaterialTextureDef>(stock.textures.size());
			for (std::size_t i = 0; i < stock.textures.size(); i++)
			{
				const auto& texture = stock.textures[i];
				result[i].index = texture.index;
				if (smodel_effect)
				{
					if (texture.index == target::MATERIAL_TEXTURE_LAYER_EMISSIVE)
					{
						const auto color_it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR);
						result[i].image = color_it != textures.end() ? convert_image(color_it->second, allocator)
							: image_reference(builtin_image("$black"), allocator);
					}
					else if (const auto image = default_image(texture.index))
					{
						result[i].image = image_reference(*image, allocator);
					}
					else if (texture.common)
					{
						result[i].image = image_reference(texture.image, allocator);
					}
					else
					{
						result[i].image = image_reference(builtin_image("$white"), allocator);
					}
				}
				else if (multiply && texture.index == target::MATERIAL_TEXTURE_LAYER_COLOR)
				{
					result[i].image = image_reference(builtin_image("$black"), allocator);
				}
				else if (multiply && texture.index == target::MATERIAL_TEXTURE_LAYER_MASK)
				{
					const auto color_it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR);
					const auto alpha_img = color_it != textures.end() ? gfximage::dump_multiply_alpha(color_it->second, allocator) : nullptr;
					result[i].image = alpha_img ? alpha_img : image_reference(builtin_image("$black"), allocator);
				}
				else if (unlit_add && texture.index == target::MATERIAL_TEXTURE_LAYER_COLOR)
				{
					result[i].image = image_reference(builtin_image("$black"), allocator);
				}
				else if (unlit_add && texture.index == target::MATERIAL_TEXTURE_LAYER_MASK)
				{
					result[i].image = add_images.second ? add_images.second : image_reference(builtin_image("$black"), allocator);
				}
				else if (unlit_add && texture.index == target::MATERIAL_TEXTURE_LAYER_ALPHA)
				{
					result[i].image = image_reference(builtin_image("$white"), allocator);
				}
				else if (unlit_add && texture.index == target::MATERIAL_TEXTURE_LAYER_EMISSIVE)
				{
					result[i].image = add_images.first ? add_images.first : image_reference(builtin_image("$black"), allocator);
				}
				else if (water && texture.index == target::MATERIAL_TEXTURE_LAYER_NORMAL)
				{
					const auto normal_it = textures.find(target::MATERIAL_TEXTURE_LAYER_NORMAL);
					const auto normal = normal_it != textures.end() ? gfximage::dump_water_normal(normal_it->second, allocator) : nullptr;
					result[i].image = normal ? normal : image_reference(builtin_image("$identitynormalmap"), allocator);
				}
				else if (water && texture.index != target::MATERIAL_TEXTURE_LAYER_COLOR)
				{
					result[i].image = texture.common ? image_reference(texture.image, allocator)
						: image_reference(builtin_image("$white"), allocator);
				}
				else if (unlit_opaque && texture.index == target::MATERIAL_TEXTURE_LAYER_EMISSIVE)
				{
					const auto color_it = textures.find(target::MATERIAL_TEXTURE_LAYER_COLOR);
					result[i].image = color_it != textures.end() ? convert_image(color_it->second, allocator)
						: image_reference(builtin_image("$black"), allocator);
				}
				else if (const auto found = textures.find(texture.index); found != textures.end())
				{
					if (iw7_sky && texture.index == target::MATERIAL_TEXTURE_SKY)
					{
						if (auto* loaded = static_cast<GfxImage*>(db_find_asset(ASSET_TYPE_IMAGE, found->second->name)))
						{
							gfximage::dump_octahedron_sky(loaded);
						}
					}

					result[i].image = convert_image(found->second, allocator);
				}
				else if (const auto image = default_image(texture.index))
				{
					result[i].image = image_reference(*image, allocator);
				}
				else if (texture.common)
				{
					result[i].image = image_reference(texture.image, allocator);
				}
				else
				{
					ZONETOOL_WARNING("material \"%s\": IW9 texture slot %d has no image, it uses $white", asset->name, texture.index);
					result[i].image = image_reference(builtin_image("$white"), allocator);
				}
			}

			return result;
		}

		template <typename T>
		const T* find_constant(const Material* asset, const int index)
		{
			for (auto i = 0; asset->constantTable && i < asset->constantCount; i++)
			{
				if (asset->constantTable[i].index == index)
				{
					return reinterpret_cast<const T*>(asset->constantTable[i].literal);
				}
			}

			return nullptr;
		}

		template <typename T>
		T* find_constant(const target::Material* material, const int index)
		{
			for (auto i = 0; i < material->constantCount; i++)
			{
				if (material->constantTable[i].index == index)
				{
					return reinterpret_cast<T*>(material->constantTable[i].literal);
				}
			}

			return nullptr;
		}

		bool has_texture(const target::Material* material, const int index)
		{
			for (auto i = 0; i < material->textureCount; i++)
			{
				const auto& texture = material->textureTable[i];
				if (texture.index == index)
				{
					return hash_value(texture.image->name) != default_image(texture.index);
				}
			}

			return false;
		}

		bool has_texture_slot(const target::Material* material, const int index)
		{
			for (auto i = 0; i < material->textureCount; i++)
			{
				if (material->textureTable[i].index == index)
				{
					return true;
				}
			}

			return false;
		}

		unsigned int get_layer_texture_flags(const target::Material* material, const int layer)
		{
			const std::pair<int, unsigned int> textures[] =
			{
				{target::MATERIAL_TEXTURE_LAYER_COLOR, target::MATERIAL_LAYER_HAS_COLOR},
				{target::MATERIAL_TEXTURE_LAYER_NORMAL, target::MATERIAL_LAYER_HAS_NORMAL},
				{target::MATERIAL_TEXTURE_LAYER_EMISSIVE, target::MATERIAL_LAYER_HAS_EMISSIVE},
				{target::MATERIAL_TEXTURE_LAYER_MASK, target::MATERIAL_LAYER_HAS_MASK},
				{target::MATERIAL_TEXTURE_LAYER_HEIGHT, target::MATERIAL_LAYER_HAS_HEIGHT},
				{target::MATERIAL_TEXTURE_LAYER_TINT_MASK, target::MATERIAL_LAYER_HAS_TINT_MASK},
				{target::MATERIAL_TEXTURE_LAYER_ALPHA, target::MATERIAL_LAYER_HAS_ALPHA},
				{target::MATERIAL_TEXTURE_LAYER_UNKNOWN38, target::MATERIAL_LAYER_HAS_UNKNOWN38},
			};

			auto flags = 0u;
			for (const auto& [index, flag] : textures)
			{
				flags |= has_texture(material, index + layer) ? flag : 0;
			}

			return flags;
		}

		unsigned int pack_r11g11b10f(const float x, const float y, const float z)
		{
			DirectX::PackedVector::XMFLOAT3PK packed;
			DirectX::PackedVector::XMStoreFloat3PK(&packed, DirectX::XMVectorSet(x, y, z, 0.0f));
			return packed.v;
		}

		unsigned char linear_to_srgb(const unsigned char value)
		{
			const auto linear = value / 255.0f;
			const auto srgb = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
			return static_cast<unsigned char>(std::lround(srgb * 255.0f));
		}

		unsigned char srgb_to_gamma2(const unsigned char value)
		{
			const auto srgb = value / 255.0f;
			const auto linear = srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
			return static_cast<unsigned char>(std::lround(std::sqrt(linear) * 255.0f));
		}

		std::optional<std::array<unsigned char, 4>> get_average_color(const std::map<int, const GfxImage*>& textures, const int index)
		{
			const auto texture = textures.find(index);
			return texture != textures.end() ? gfximage::get_average_color(texture->second) : std::optional<std::array<unsigned char, 4>>{};
		}

		void clear_layer_constants(const target::Material* material, const int layer)
		{
			for (const auto index : {target::MATERIAL_CONSTANT_LAYER_FLAGS, target::MATERIAL_CONSTANT_LAYER_RANGES, target::MATERIAL_CONSTANT_LAYER_EMISSIVE,
				target::MATERIAL_CONSTANT_LAYER_COLOR, target::MATERIAL_CONSTANT_LAYER_GLOSS})
			{
				if (const auto literal = find_constant<vec4_t>(material, index + layer))
				{
					std::memset(literal, 0, sizeof(vec4_t));
				}
			}
		}

		void set_default_layer_constants(const target::Material* material, const int layer)
		{
			if (const auto ranges = find_constant<target::MaterialLayerRangesConstant>(material, target::MATERIAL_CONSTANT_LAYER_RANGES + layer))
			{
				*ranges = {.unknown0 = 0x0A, .unknown2 = 0x0101, .glossScale = 0xFF, .normalScale = 0xFF, .revealSharpness = pack_r11g11b10f(1.0f, 0.5f, 0.0f)};
			}

			if (const auto emissive = find_constant<target::MaterialLayerEmissiveConstant>(material, target::MATERIAL_CONSTANT_LAYER_EMISSIVE + layer))
			{
				*emissive = {.tint = {0xFF, 0xFF, 0xFF}, .color = 0x781E03C0, .unknown8 = 0x781E03C0, .unknownC = 0x3C00};
			}

			if (const auto color = find_constant<target::MaterialLayerColorConstant>(material, target::MATERIAL_CONSTANT_LAYER_COLOR + layer))
			{
				*color = {.tint = {0xFF, 0xFF, 0xFF}, .unknown7 = 0x0A, .unknown8 = {0x3C00, 0x3C00, 0x3C00, 0x3C00}};
			}

			if (const auto gloss = find_constant<target::MaterialLayerGlossConstant>(material, target::MATERIAL_CONSTANT_LAYER_GLOSS + layer))
			{
				*gloss = {.unknownC = {0x3C00, 0x3C00}};
			}
		}

		void convert_layer_ranges(const Material* asset, const target::Material* material, const int layer, const bool has_normal)
		{
			const auto ranges = find_constant<target::MaterialLayerRangesConstant>(material, target::MATERIAL_CONSTANT_LAYER_RANGES + layer);
			if (!ranges)
			{
				return;
			}

			if (const auto source = find_constant<MaterialLayerRangesConstant>(asset, MATERIAL_CONSTANT_LAYER_RANGES + layer))
			{
				ranges->unknown0 = source->unknown0 == 9 ? 0x0A : source->unknown0; // stock default
				ranges->glossScale = source->glossScale;
				ranges->glossOffset = source->glossOffset;
				ranges->normalScale = source->normalScale;
				ranges->unknown7 = source->unknown7;
			}

			if (!has_normal)
			{
				ranges->glossScale = 0;
				ranges->glossOffset = 0;
				ranges->normalScale = 0;
				ranges->unknown7 = 0;
			}

			if (layer == 0 && is_unlit_additive_material(asset))
			{
				ranges->unknown0 = 0;
				ranges->unknown2 = 0x0101;
			}

			if (const auto tint = find_constant<MaterialLayerTintConstant>(asset, MATERIAL_CONSTANT_LAYER_TINT + layer))
			{
				ranges->unknown8 = tint->unknown4;
				ranges->revealSharpness = pack_r11g11b10f(tint->revealSharpness / 255.0f, 0.5f, 0.0f);
			}
		}

		void convert_layer_color(const Material* asset, const target::Material* material, const std::map<int, const GfxImage*>& textures, const int layer)
		{
			const auto color = find_constant<target::MaterialLayerColorConstant>(material, target::MATERIAL_CONSTANT_LAYER_COLOR + layer);
			if (!color)
			{
				return;
			}

			if (layer == 0 && (is_multiply_material(asset) || is_unlit_additive_material(asset)))
			{
				color->tint[0] = color->tint[1] = color->tint[2] = 0xFF;
				color->averageColor[0] = color->averageColor[1] = color->averageColor[2] = 0;
				if (is_unlit_additive_material(asset))
				{
					color->unknown7 = 0;
				}
				return;
			}

			if (const auto tint = find_constant<MaterialLayerTintConstant>(asset, MATERIAL_CONSTANT_LAYER_TINT + layer))
			{
				std::ranges::transform(tint->tint, color->tint, linear_to_srgb);
			}

			if (const auto average = get_average_color(textures, target::MATERIAL_TEXTURE_LAYER_COLOR + layer))
			{
				std::transform(average->begin(), average->begin() + 3, color->averageColor, srgb_to_gamma2);
			}
		}

		void convert_layer_emissive(const Material* asset, const target::Material* material, const int layer)
		{
			const auto emissive = find_constant<target::MaterialLayerEmissiveConstant>(material, target::MATERIAL_CONSTANT_LAYER_EMISSIVE + layer);
			if (!emissive)
			{
				return;
			}

			if (layer == 0 && (is_unlit_additive_material(asset) || is_unlit_opaque_material(asset)))
			{
				const auto* tint = find_constant<vec4_t>(asset, 36);
				const auto* falloff = is_unlit_additive_material(asset) ? find_constant<vec4_t>(asset, 227) : nullptr;
				const auto r = (tint ? (*tint)[0] : 1.0f) * (falloff ? (*falloff)[0] : 1.0f);
				const auto g = (tint ? (*tint)[1] : 1.0f) * (falloff ? (*falloff)[1] : 1.0f);
				const auto b = (tint ? (*tint)[2] : 1.0f) * (falloff ? (*falloff)[2] : 1.0f);
				emissive->tint[0] = emissive->tint[1] = emissive->tint[2] = 0xFF;
				emissive->color = pack_r11g11b10f(r, g, b);
				return;
			}

			if (const auto source = find_constant<vec4_t>(asset, MATERIAL_CONSTANT_LAYER_EMISSIVE + layer))
			{
				const auto& color = *source;
				emissive->color = pack_r11g11b10f(color[0] * color[3], color[1] * color[3], color[2] * color[3]);
			}
		}

		void convert_layer_gloss(const target::Material* material, const std::map<int, const GfxImage*>& textures, const int layer, const bool has_normal)
		{
			const auto gloss = find_constant<target::MaterialLayerGlossConstant>(material, target::MATERIAL_CONSTANT_LAYER_GLOSS + layer);
			if (!gloss)
			{
				return;
			}

			if (!has_normal)
			{
				gloss->unknown0 = 0;
				gloss->averageGloss = 0;
				return;
			}

			const auto ranges = find_constant<target::MaterialLayerRangesConstant>(material, target::MATERIAL_CONSTANT_LAYER_RANGES + layer);
			const auto average = get_average_color(textures, target::MATERIAL_TEXTURE_LAYER_NORMAL + layer);
			if (ranges && average)
			{
				gloss->averageGloss = half_float::float_to_half((*average)[0] / 255.0f * ranges->glossScale / 255.0f + ranges->glossOffset / 255.0f);
			}
		}

		bool is_micro_detail_layer(const Material* asset, const int layer)
		{
			if (layer <= 0 || !asset->techniqueSet || !asset->techniqueSet->name)
			{
				return false;
			}

			const std::string_view name = asset->techniqueSet->name;
			auto marker = std::string_view::npos;
			for (std::size_t search = 4; (marker = name.find("_1_0_0_", search)) != std::string_view::npos; search = marker + 1)
			{
				if (name[marker - 4] == '_' && name[marker - 3] == '0' && name[marker - 2] == '_' &&
					name[marker - 1] >= '1' && name[marker - 1] <= '4')
				{
					break;
				}
			}

			if (marker == std::string_view::npos)
			{
				return false;
			}

			auto pos = marker + 7;
			const auto target_token = static_cast<std::size_t>(layer) * 8;
			for (std::size_t token = 0; token < target_token; token++)
			{
				const auto sep = name.find('_', pos);
				if (sep == std::string_view::npos)
				{
					return false;
				}
				pos = sep + 1;
			}

			const auto end = name.find('_', pos);
			const auto hex = name.substr(pos, end == std::string_view::npos ? name.size() - pos : end - pos);
			unsigned int value = 0;
			const auto [ptr, ec] = std::from_chars(hex.data(), hex.data() + hex.size(), value, 16);
			return ec == std::errc{} && ptr == hex.data() + hex.size() && (value & 0x04000000u) != 0;
		}

		unsigned int convert_layer_blend_flags(const MaterialLayerFlagsConstant* source)
		{
			auto result = 0u;
			if (source->blendNormal)
			{
				result |= target::MATERIAL_LAYER_BLEND_NORMAL;
			}

			if (source->blendOcclusion)
			{
				result |= target::MATERIAL_LAYER_BLEND_OCCLUSION;
			}

			if (source->blendGloss)
			{
				result |= target::MATERIAL_LAYER_BLEND_GLOSS;
			}

			switch (source->colorBlendMode)
			{
			case MATERIAL_LAYER_BLEND_MULTIPLY:
				result |= target::MATERIAL_LAYER_COLOR_BLEND_MULTIPLY;
				break;
			case MATERIAL_LAYER_BLEND_OVERLAY:
				result |= target::MATERIAL_LAYER_COLOR_BLEND_OVERLAY;
				break;
			case MATERIAL_LAYER_BLEND_NONE:
				result |= target::MATERIAL_LAYER_COLOR_BLEND_NONE;
				break;
			}

			switch (source->normalBlendMode)
			{
			case MATERIAL_LAYER_NORMAL_BLEND_ADD:
				result |= target::MATERIAL_LAYER_NORMAL_BLEND_ADD;
				break;
			case MATERIAL_LAYER_NORMAL_BLEND_NONE:
				result |= target::MATERIAL_LAYER_NORMAL_BLEND_NONE;
				break;
			}

			return result;
		}

		bool uses_vertex_color_blend(const Material* asset)
		{
			if (!asset)
			{
				return false;
			}

			const auto has_c = [](const char* value)
			{
				if (!value)
				{
					return false;
				}
				const std::string_view text(value);
				const auto slash = text.find('/');
				return slash != std::string_view::npos && text.substr(0, slash).find('c') != std::string_view::npos;
			};

			return has_c(asset->name) || (asset->techniqueSet && has_c(asset->techniqueSet->name))
				|| has_techset_substring(asset, "_vc");
		}

		void convert_layer_constants(const Material* asset, const target::Material* material, const std::map<int, const GfxImage*>& textures)
		{
			const auto alpha_test = asset->techniqueSet && asset->techniqueSet->name
				&& std::string_view(asset->techniqueSet->name).find("_alt_") != std::string_view::npos;
			auto layer_count = 0u;
			for (auto layer = 0; layer < 4; layer++)
			{
				const auto flags = find_constant<target::MaterialLayerFlagsConstant>(material, target::MATERIAL_CONSTANT_LAYER_FLAGS + layer);
				if (!flags)
				{
					continue;
				}

				auto texture_flags = get_layer_texture_flags(material, layer);
				if (layer == 0 && is_unlit_additive_material(asset))
				{
					if (has_texture_slot(material, target::MATERIAL_TEXTURE_LAYER_MASK))
					{
						texture_flags |= target::MATERIAL_LAYER_HAS_MASK;
					}
					if (has_texture_slot(material, target::MATERIAL_TEXTURE_LAYER_ALPHA))
					{
						texture_flags |= target::MATERIAL_LAYER_HAS_ALPHA;
					}
				}
				if (layer && !(texture_flags & (target::MATERIAL_LAYER_HAS_COLOR | target::MATERIAL_LAYER_HAS_NORMAL)))
				{
					clear_layer_constants(material, layer);
					continue;
				}

				if (!flags->flags)
				{
					*flags = {.uvScale = pack_r11g11b10f(1.0f, 1.0f, 0.0f)};
					set_default_layer_constants(material, layer);
				}

				const auto blend_channels = target::MATERIAL_LAYER_BLEND_NORMAL | target::MATERIAL_LAYER_BLEND_OCCLUSION | target::MATERIAL_LAYER_BLEND_GLOSS;
				auto unknown_flags = flags->flags & ~(target::MATERIAL_LAYER_BLEND_MODES | blend_channels | target::MATERIAL_LAYER_HAS_COLOR
					| target::MATERIAL_LAYER_HAS_NORMAL | target::MATERIAL_LAYER_HAS_EMISSIVE | target::MATERIAL_LAYER_HAS_MASK
					| target::MATERIAL_LAYER_HAS_HEIGHT | target::MATERIAL_LAYER_HAS_TINT_MASK | target::MATERIAL_LAYER_HAS_ALPHA
					| target::MATERIAL_LAYER_HAS_UNKNOWN38 | target::MATERIAL_LAYER_USE_SECONDARY_UV);
				if (!alpha_test && (material->unknown10 & 0xFFFF0004) == 0x00090004)
				{
					unknown_flags &= ~target::MATERIAL_LAYER_ALPHA_TEST;
				}
				flags->flags = unknown_flags | target::MATERIAL_LAYER_ACTIVE | texture_flags;
				const auto source = find_constant<MaterialLayerFlagsConstant>(asset, MATERIAL_CONSTANT_LAYER_FLAGS + layer);
				if (layer && is_micro_detail_layer(asset, layer))
				{
					flags->flags |= target::MATERIAL_LAYER_COLOR_BLEND_OVERLAY | target::MATERIAL_LAYER_NORMAL_BLEND_ADD_COMBINE_GLOSS | blend_channels;
				}
				else
				{
					flags->flags |= source ? convert_layer_blend_flags(source) : blend_channels;
				}
				if (source)
				{
					flags->uvScale = pack_r11g11b10f(half_float::half_to_float(source->uvScale[0]), half_float::half_to_float(source->uvScale[1]), 0.0f);
				}
				else if (layer == 0 && (is_multiply_material(asset) || is_unlit_additive_material(asset) || is_unlit_opaque_material(asset)))
				{
					flags->uvScale = pack_r11g11b10f(1.0f, 1.0f, 0.0f);
				}

				const auto has_normal = (texture_flags & target::MATERIAL_LAYER_HAS_NORMAL) != 0;
				convert_layer_ranges(asset, material, layer, has_normal);
				convert_layer_color(asset, material, textures, layer);
				if (texture_flags & target::MATERIAL_LAYER_HAS_EMISSIVE)
				{
					convert_layer_emissive(asset, material, layer);
				}
				convert_layer_gloss(material, textures, layer, has_normal);
				layer_count++;
			}

			if (const auto count = find_constant<target::MaterialLayerCountConstant>(material, target::MATERIAL_CONSTANT_LAYER_COUNT); count && layer_count)
			{
				count->layerCount = layer_count;
				if (!textures.contains(target::MATERIAL_TEXTURE_UNKNOWN50) && uses_vertex_color_blend(asset))
				{
					count->flags &= ~target::MATERIAL_LAYER_COUNT_USE_BLEND_MAP;
				}
				if (!has_distance_fade(asset))
				{
					count->flags &= ~0xC000u;
				}
			}
		}

		target::MaterialConstantDef* convert_constants(const Material* asset, const stock_material& stock, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate_array<target::MaterialConstantDef>(stock.constants.size());
			std::memcpy(result, stock.constants.data(), stock.constants.size() * sizeof(target::MaterialConstantDef));
			std::vector<bool> converted(stock.constants.size());
			for (auto i = 0; asset->constantTable && i < asset->constantCount; i++)
			{
				const auto& constant = asset->constantTable[i];
				const auto index = convert_constant_index(constant.index);
				for (std::size_t j = 0; index >= 0 && j < stock.constants.size(); j++)
				{
					if (result[j].index == index)
					{
						converted[j] = true;
						if (index == target::MATERIAL_CONSTANT_SKY)
						{
							result[j].literal[0] = constant.literal[0];
						}
						else
						{
							std::memcpy(result[j].literal, constant.literal, sizeof(constant.literal));
						}
					}
				}
			}

			for (std::size_t j = 0; j < stock.constants.size(); j++)
			{
				if (!converted[j] && result[j].index >= target::MATERIAL_CONSTANT_FLAG_PARMS && result[j].index <= target::MATERIAL_CONSTANT_FLAG_UNKNOWN35)
				{
					std::memset(result[j].literal, 0, sizeof(result[j].literal));
				}
				else if (!converted[j] && result[j].index == target::MATERIAL_CONSTANT_SKY)
				{
					result[j].literal[0] = 1.0f; // iw7_sky uses 1.0 multiplier
				}
			}

			return result;
		}

		unsigned char get_decal_size_log2(const Material* asset)
		{
			const auto* channel = asset->decalVolumeMaterial->channels[0];
			const auto* loaded = channel ? static_cast<const GfxImage*>(db_find_asset(ASSET_TYPE_IMAGE, channel->name)) : nullptr;
			if (!loaded || !loaded->width || !loaded->height)
			{
				ZONETOOL_WARNING("material \"%s\": the decal color image size is not known, it uses 1024", asset->name);
				return 10;
			}

			return static_cast<unsigned char>(std::bit_width(static_cast<unsigned int>(std::max(loaded->width, loaded->height))) - 1);
		}

		target::GfxDecalVolumeMaterial* convert_decal_volume_material(const Material* asset, const target::XHash name, utils::memory::allocator& allocator)
		{
			const auto* source = asset->decalVolumeMaterial;
			const auto result = allocator.allocate<target::GfxDecalVolumeMaterial>();
			result->name = name;
			for (auto i = 0; i < 6; i++)
			{
				if (source->channels[i])
				{
					result->channels[i] = convert_image(source->channels[i], allocator);
				}
				else if (i == 1)
				{
					result->channels[i] = image_reference(identity_normal_image, allocator); // 0x4ac607c
				}
				else
				{
					result->channels[i] = image_reference(builtin_image(i % 2 ? "$black" : "$white"), allocator);
				}
			}

			result->flags = source->flags & 0xFF;
			std::memcpy(result->colorTint, source->colorTint, sizeof(result->colorTint));
			result->alphaDissolveParms = source->alphaDissolveParms;
			result->emissiveScale = half_float::float_to_half(source->emissiveScale);
			result->packedDisplacementScaleAndBias = source->packedDisplacementScaleAndBias;
			result->displacementCutoffDistance = source->displacementCutoffDistance;
			result->displacementCutoffFalloff = source->displacementCutoffFalloff;
			result->packedTemperatureBaseAndScale = source->packedTemperatureBaseAndScale;
			result->textureAtlasRowCount = source->textureAtlasRowCount;
			result->textureAtlasColumnCount = source->textureAtlasColumnCount;
			result->unknown86 = get_decal_size_log2(asset);
			return result;
		}

		target::Material* convert_decal_volume(const Material* asset, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::Material>();
			result->name = name(asset->name);
			result->unknown10 = target::MATERIAL_UNKNOWN10_DECAL_VOLUME;
			result->sortKey = 43;
			result->textureAtlasRowCount = 1;
			result->textureAtlasColumnCount = 1;
			result->decalVolumeMaterial = convert_decal_volume_material(asset, result->name, allocator);
			target::decal_volume_material::dump(result->decalVolumeMaterial);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_DECAL_VOLUME_MATERIAL), target::xhash_name(result->name));
			return result;
		}

		void apply_smodel_effect_constants(const Material* asset, target::Material* material)
		{
			const auto set_vec4 = [material](const std::size_t slot, const vec4_t* value, const std::array<float, 4>& fallback)
			{
				if (slot < material->constantCount)
				{
					std::memcpy(material->constantTable[slot].literal, value ? *value : fallback.data(), sizeof(vec4_t));
				}
			};

			if (const auto flags = find_constant<target::MaterialLayerFlagsConstant>(material, target::MATERIAL_CONSTANT_LAYER_FLAGS))
			{
				flags->flags = 0x00F008D0u;
				flags->unknown4 = 0;
				flags->uvScale = pack_r11g11b10f(1.0f, 1.0f, 0.0f);
				flags->unknownC = 0;
			}

			if (const auto count = find_constant<target::MaterialLayerCountConstant>(material, target::MATERIAL_CONSTANT_LAYER_COUNT))
			{
				count->layerCount = 1;
				count->flags = 0x00300001u;
			}

			set_vec4(1, find_constant<vec4_t>(asset, 226), {0.0f, 0.0f, 0.0f, 1.0f});
			set_vec4(2, find_constant<vec4_t>(asset, 227), {1.0f, 1.0f, 1.0f, 1.0f});
			set_vec4(3, find_constant<vec4_t>(asset, 228), {0.0f, 0.0f, 0.0f, 1.0f});
			set_vec4(4, has_techset_substring(asset, "_fade") ? find_constant<vec4_t>(asset, 229) : nullptr, {0.0f, 0.0f, 0.0f, 0.0f});
			set_vec4(5, find_constant<vec4_t>(asset, 36), {1.0f, 1.0f, 1.0f, 1.0f});
		}

		void apply_h1_ocean_constants(const Material* asset, target::Material* material)
		{
			for (std::size_t i = 0; i < 17; i++)
			{
				const auto slot = 1 + i;
				if (slot >= material->constantCount)
				{
					break;
				}
				if (const auto source = find_constant<vec4_t>(asset, static_cast<unsigned char>(0xE7 + i)))
				{
					std::memcpy(material->constantTable[slot].literal, *source, sizeof(vec4_t));
				}
				else
				{
					std::memset(material->constantTable[slot].literal, 0, sizeof(vec4_t));
				}
			}
		}

		void apply_h1_ocean_textures(const Material* asset, target::Material* material, utils::memory::allocator& allocator)
		{
			const auto find_iw8_tex = [asset](const unsigned char index) -> const GfxImage*
			{
				for (auto i = 0; asset->textureTable && i < asset->textureCount; i++)
				{
					if (asset->textureTable[i].index == index)
					{
						return asset->textureTable[i].image;
					}
				}
				return nullptr;
			};

			constexpr unsigned char src_slots[5] = {0, 9, 18, 27, 68};
			for (std::size_t j = 0; j < std::size(src_slots) && j < material->textureCount; j++)
			{
				const auto* image = find_iw8_tex(src_slots[j]);
				material->textureTable[j].image = image && image->name
					? convert_image(image, allocator)
					: image_reference(builtin_image("$black"), allocator);
			}
		}

		void apply_world_blend_vc_constants(const Material* asset, target::Material* material)
		{
			if (material->constantCount <= 1)
			{
				return;
			}
			if (const auto source = find_constant<vec4_t>(asset, MATERIAL_CONSTANT_UV_ANIM))
			{
				std::memcpy(material->constantTable[1].literal, *source, sizeof(vec4_t));
			}
			else
			{
				std::memset(material->constantTable[1].literal, 0, sizeof(vec4_t));
			}
		}

		void apply_world_blend_vc_textures(const Material* asset, target::Material* material, utils::memory::allocator& allocator)
		{
			if (!material->textureCount)
			{
				return;
			}
			const GfxImage* color{};
			for (auto i = 0; asset->textureTable && i < asset->textureCount; i++)
			{
				if (asset->textureTable[i].index == 0)
				{
					color = asset->textureTable[i].image;
					break;
				}
			}
			material->textureTable[0].image = color && color->name
				? convert_image(color, allocator)
				: image_reference(builtin_image("$white"), allocator);
		}

		void apply_world_vertex_add_constants(const Material* asset, target::Material* material)
		{
			if (material->constantCount > 1)
			{
				const auto* tint = find_constant<vec4_t>(asset, 36);
				const auto* falloff = find_constant<vec4_t>(asset, 227);
				for (auto i = 0; i < 4; i++)
				{
					material->constantTable[1].literal[i] = (tint ? (*tint)[i] : 1.0f) * (falloff ? (*falloff)[i] : 1.0f);
				}
			}
			if (material->constantCount > 2)
			{
				if (const auto* uv_anim = find_constant<vec4_t>(asset, MATERIAL_CONSTANT_UV_ANIM))
				{
					std::memcpy(material->constantTable[2].literal, *uv_anim, sizeof(vec4_t));
				}
				else
				{
					std::memset(material->constantTable[2].literal, 0, sizeof(vec4_t));
				}
			}
		}

		target::Material* convert(const Material* asset, const stock_material& stock, const std::map<int, const GfxImage*>& textures,
			utils::memory::allocator& allocator)
		{
			const auto smodel_effect = is_smodel_unlit_add_effect(asset) && stock.techset == effect_donor_techset;
			const auto h1_ocean = is_h1_ocean_material(asset) && stock.techset == h1_ocean_donor_techset;
			const auto h1_ocean_foam = h1_ocean && is_h1_ocean_foam_material(asset);
			const auto world_blend_vc = is_world_lit_blend_vc_material(asset) && stock.techset == world_blend_vc_donor_techset;
			const auto world_vertex_alpha = uses_world_vertex_alpha_techset(asset, stock.techset);
			const auto world_vertex_add = uses_world_vertex_add_techset(asset, stock.techset);
			const auto world_vertex_add_2s = world_vertex_add && is_world_vertex_add_two_sided(asset);
			const auto result = allocator.allocate<target::Material>();
			result->name = name(asset->name);
			result->contents = convert_contents(asset);
			result->surfaceFlags = (stock.no_cull || smodel_effect || world_vertex_add_2s) ? (asset->surfaceFlags | 0x10000u) : (asset->surfaceFlags & ~0x10000u);
			if (is_shadow_caster_material(asset))
			{
				result->surfaceFlags |= shadow_caster_surface_flags;
			}
			if (!h1_ocean && is_water_material(asset) && stock.contents == 0x20u)
			{
				result->contents = stock.contents;
				result->surfaceFlags = (result->surfaceFlags & 0x10000u) | (stock.surface_flags & ~0x10000u);
			}
			result->unknown10 = static_cast<target::MaterialUnknown10>(stock.material_type);
			result->cameraRegion = stock.camera_region;
			result->sortKey = converted_sort_key(asset, stock, world_blend_vc);
			result->unknown16 = asset->flags & 0x10 ? 2 : 0;
			result->unknown17 = stock.unknown17;
			result->unknown1A = stock.unknown1A;
			result->textureAtlasRowCount = asset->textureAtlasRowCount;
			result->textureAtlasColumnCount = asset->textureAtlasColumnCount;
			result->techniqueSet = allocator.allocate<target::MaterialTechniqueSet>();
			result->techniqueSet->name.value = smodel_effect ? smodel_effect_techset_hash()
				: h1_ocean ? h1_ocean_techset_hash(h1_ocean_foam)
				: world_blend_vc ? world_blend_vc_techset_hash()
				: world_vertex_add ? world_vertex_add_techset_hash(world_vertex_add_2s)
				: world_vertex_alpha ? world_vertex_alpha_techset_hash()
				: stock.techset;
			result->textureCount = static_cast<unsigned char>(stock.textures.size());
			result->textureTable = convert_textures(asset, stock, textures, allocator);
			if (h1_ocean)
			{
				apply_h1_ocean_textures(asset, result, allocator);
			}
			else if (world_blend_vc || world_vertex_add)
			{
				apply_world_blend_vc_textures(asset, result, allocator);
			}
			result->constantCount = static_cast<unsigned char>(stock.constants.size());
			result->constantTable = convert_constants(asset, stock, allocator);
			if (smodel_effect)
			{
				apply_smodel_effect_constants(asset, result);
			}
			else if (h1_ocean)
			{
				apply_h1_ocean_constants(asset, result);
			}
			else if (world_blend_vc)
			{
				apply_world_blend_vc_constants(asset, result);
			}
			else if (world_vertex_add)
			{
				apply_world_vertex_add_constants(asset, result);
			}
			else
			{
				convert_layer_constants(asset, result, textures);
			}
			std::memcpy(result->unknown40, stock.unknown40, sizeof(result->unknown40));
			result->unknown58 = 24 + 16 * result->constantCount + 4 * result->textureCount;
			return result;
		}

		void dump_shaders(const target::loaded_zone& zone, const std::unordered_set<std::string>& shaders)
		{
			for (const auto& asset : zone.assets)
			{
				if (asset.type != target::ASSET_TYPE_VERTEXSHADER && asset.type != target::ASSET_TYPE_HULLSHADER
					&& asset.type != target::ASSET_TYPE_DOMAINSHADER && asset.type != target::ASSET_TYPE_PIXELSHADER)
				{
					continue;
				}

				const auto shader = target::get_asset_name(asset.type, asset.header);
				if (!shaders.contains(shader))
				{
					continue;
				}

				if (asset.referenced)
				{
					add_csv_row(target::type_to_string(asset.type), ","s + shader);
					continue;
				}

				switch (asset.type)
				{
				case target::ASSET_TYPE_VERTEXSHADER:
					target::vertex_shader::dump(static_cast<target::MaterialVertexShader*>(asset.header));
					break;
				case target::ASSET_TYPE_HULLSHADER:
					target::hull_shader::dump(static_cast<target::MaterialHullShader*>(asset.header));
					break;
				case target::ASSET_TYPE_DOMAINSHADER:
					target::domain_shader::dump(static_cast<target::MaterialDomainShader*>(asset.header));
					break;
				default:
					target::pixel_shader::dump(static_cast<target::MaterialPixelShader*>(asset.header));
					break;
				}

				add_csv_row(target::type_to_string(asset.type), shader);
			}
		}

		const char* const smodel_effect_add_ps_hlsl = R"(
cbuffer StableConsts : register(b2)
{
	float4 stable_data[12];
};

cbuffer SceneConsts : register(b3)
{
	float4 scene_data[260];
};

SamplerState material_samplers[4] : register(s7);
Texture2D<float4> bindless_textures[] : register(t0, space3);
ByteAddressBuffer material_data : register(t37, space1);

struct ps_input
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float4 texcoords : TEXCOORDS0;
	float3 normal : NORMAL0;
	float4 tangent : TANGENT0;
	float4 sh_red : SH_RED0;
	float4 sh_green : SH_GREEN0;
	float4 sh_blue : SH_BLUE0;
	float2 secondary_texcoords : SECONDARY_TEXCOORDS0;
	float4 secondary_normal : SCEONDARY_NORMAL0;
	nointerpolation uint4 packed_tri_data : PACKED_TRI_DATA0;
};

float4 ps_main(ps_input input) : SV_Target0
{
	const uint base = input.packed_tri_data.x;
	const float4 falloff_parms = asfloat(material_data.Load4(base + 40));
	const float4 falloff_begin_color = asfloat(material_data.Load4(base + 56));
	const float4 falloff_end_color = asfloat(material_data.Load4(base + 72));
	const float4 feather_parms = asfloat(material_data.Load4(base + 88));
	const float4 color_tint = asfloat(material_data.Load4(base + 104));
	const uint tex_index = material_data.Load(base + 408);

	const float2 screen_uv = input.position.xy * stable_data[7].x;
	const float2 ndc = 1.0 - 2.0 * screen_uv * stable_data[6].zw;
	const float3 view_ray = ndc.x * scene_data[93].xyz + ndc.y * scene_data[94].xyz + scene_data[95].xyz;
	const float3 view_dir = normalize(view_ray);
	const float3 normal = normalize(input.normal);

	const float n_dot_v = dot(normal, view_dir);
	const float falloff = saturate(n_dot_v * n_dot_v * falloff_parms.z + falloff_parms.w);
	const float3 falloff_color = falloff * lerp(falloff_end_color.rgb, falloff_begin_color.rgb, falloff);
	const float near_fade = feather_parms.x > 0.0 ? saturate(input.position.w * feather_parms.x) : 1.0;
	const float alpha = falloff * near_fade;

	const float3 albedo = bindless_textures[tex_index].Sample(material_samplers[1], input.texcoords.xy).rgb;
	const float exposure = scene_data[15].x;
	const float3 color = albedo * falloff_color * falloff_color * color_tint.rgb * exposure;
	if (max(color.r, max(color.g, color.b)) * alpha <= 0.000061)
	{
		discard;
	}

	return float4(min(color * alpha, 32255.0), 0.0);
}
)";

		std::uint32_t fnv1a_32(const void* data, const std::size_t size)
		{
			auto hash = 0x811C9DC5u;
			const auto* bytes = static_cast<const unsigned char*>(data);
			for (std::size_t i = 0; i < size; i++)
			{
				hash ^= bytes[i];
				hash *= 0x01000193u;
			}
			return hash ? hash : 1u;
		}

		HMODULE load_dxcompiler()
		{
			if (const auto loaded = LoadLibraryW(L"dxcompiler.dll"))
			{
				LoadLibraryW(L"dxil.dll");
				return loaded;
			}

			std::filesystem::path kits_root;
			wchar_t reg_path[MAX_PATH]{};
			DWORD reg_size = sizeof(reg_path);
			if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots", L"KitsRoot10",
					RRF_RT_REG_SZ, nullptr, reg_path, &reg_size) == ERROR_SUCCESS)
			{
				kits_root = reg_path;
			}
			else if (wchar_t pf86[MAX_PATH]{}; GetEnvironmentVariableW(L"ProgramFiles(x86)", pf86, MAX_PATH))
			{
				kits_root = std::filesystem::path(pf86) / L"Windows Kits" / L"10";
			}

			const auto bin_dir = kits_root / L"bin";
			std::vector<std::filesystem::path> versions;
			std::error_code ec;
			for (const auto& entry : std::filesystem::directory_iterator(bin_dir, ec))
			{
				if (entry.is_directory(ec))
				{
					const auto candidate = entry.path() / L"x64" / L"dxcompiler.dll";
					if (std::filesystem::exists(candidate, ec))
					{
						versions.push_back(entry.path() / L"x64");
					}
				}
			}

			std::ranges::sort(versions, [](const auto& a, const auto& b) { return a.parent_path().filename() > b.parent_path().filename(); });
			for (const auto& dir : versions)
			{
				const auto dxil_path = dir / L"dxil.dll";
				if (std::filesystem::exists(dxil_path, ec))
				{
					LoadLibraryW(dxil_path.c_str());
				}

				if (const auto handle = LoadLibraryW((dir / L"dxcompiler.dll").c_str()))
				{
					return handle;
				}
			}

			return nullptr;
		}

		const std::vector<std::uint8_t>& compile_smodel_effect_ps_dxil()
		{
			static const auto bytecode = []() -> std::vector<std::uint8_t>
			{
				const auto module = load_dxcompiler();
				if (!module)
				{
					throw std::runtime_error("cannot load dxcompiler.dll for IW9 effect shader compilation");
				}

				const auto create_instance = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(module, "DxcCreateInstance"));
				if (!create_instance)
				{
					throw std::runtime_error("dxcompiler.dll has no DxcCreateInstance");
				}

				IDxcUtils* utils{};
				IDxcCompiler3* compiler{};
				if (FAILED(create_instance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) || FAILED(create_instance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))))
				{
					if (utils) utils->Release();
					if (compiler) compiler->Release();
					throw std::runtime_error("cannot create DXC compiler instances");
				}

				DxcBuffer source{};
				source.Ptr = smodel_effect_add_ps_hlsl;
				source.Size = std::strlen(smodel_effect_add_ps_hlsl);
				source.Encoding = DXC_CP_UTF8;

				const wchar_t* args[] = {L"-E", L"ps_main", L"-T", L"ps_6_1", L"-O3"};
				IDxcResult* result{};
				const auto hr = compiler->Compile(&source, args, static_cast<UINT32>(std::size(args)), nullptr, IID_PPV_ARGS(&result));
				compiler->Release();
				utils->Release();

				if (FAILED(hr) || !result)
				{
					if (result) result->Release();
					throw std::runtime_error("DXC Compile call failed for IW9 effect shader");
				}

				HRESULT status = E_FAIL;
				result->GetStatus(&status);
				if (FAILED(status))
				{
					IDxcBlobUtf8* errors{};
					std::string err_msg;
					if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors)
					{
						err_msg.assign(errors->GetStringPointer(), errors->GetStringLength());
						errors->Release();
					}
					result->Release();
					throw std::runtime_error("IW9 effect shader compilation failed: " + err_msg);
				}

				IDxcBlob* dxil{};
				if (FAILED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&dxil), nullptr)) || !dxil)
				{
					result->Release();
					throw std::runtime_error("cannot retrieve compiled DXIL object for IW9 effect shader");
				}

				const auto* ptr = static_cast<const std::uint8_t*>(dxil->GetBufferPointer());
				std::vector<std::uint8_t> out(ptr, ptr + dxil->GetBufferSize());
				dxil->Release();
				result->Release();

				if (out.size() < 20 || std::memcmp(out.data(), "DXBC", 4) != 0
					|| std::all_of(out.begin() + 4, out.begin() + 20, [](const std::uint8_t b) { return b == 0; }))
				{
					throw std::runtime_error("compiled IW9 effect DXIL is unsigned (dxil.dll missing or failed to sign)");
				}

				return out;
			}();
			return bytecode;
		}

		void dump_smodel_effect_techset(const target::loaded_zone& zone, std::unordered_set<std::string>& shaders)
		{
			const target::MaterialTechniqueSet* donor_ts{};
			for (const auto& asset : zone.assets)
			{
				if (!asset.referenced && asset.type == target::ASSET_TYPE_TECHNIQUE_SET
					&& hash_value(static_cast<const target::MaterialTechniqueSet*>(asset.header)->name) == effect_donor_techset)
				{
					donor_ts = static_cast<const target::MaterialTechniqueSet*>(asset.header);
					break;
				}
			}

			if (!donor_ts || !donor_ts->maskedTechniques)
			{
				ZONETOOL_WARNING("IW9 effect donor techset \"%s\" is missing from \"%s\"",
					target::xhash_name({effect_donor_techset}).data(), stock_techset_zone);
				return;
			}

			const auto& dxil = compile_smodel_effect_ps_dxil();
			const auto dxil_hash = fnv1a_32(dxil.data(), dxil.size());

			utils::memory::allocator allocator;
			auto* custom_ps = allocator.allocate<target::MaterialPixelShader>();
			const target::MaterialPixelShader* donor_ps{};
			const auto count = target::get_technique_count(donor_ts);
			for (std::size_t i = 0; i < count; i++)
			{
				if (donor_ts->maskedTechniques[i] && donor_ts->maskedTechniques[i]->pixelShader)
				{
					donor_ps = donor_ts->maskedTechniques[i]->pixelShader;
					break;
				}
			}

			if (donor_ps)
			{
				std::memcpy(custom_ps, donor_ps, sizeof(target::MaterialPixelShader));
			}

			custom_ps->name.value = smodel_effect_ps_hash();
			custom_ps->debugName = const_cast<char*>("");
			custom_ps->prog.shader = nullptr;
			custom_ps->prog.loadDef.program = reinterpret_cast<char*>(const_cast<std::uint8_t*>(dxil.data()));
			custom_ps->prog.loadDef.programSize = static_cast<unsigned int>(dxil.size());
			std::memcpy(reinterpret_cast<unsigned char*>(&custom_ps->prog.loadDef) + 12, &dxil_hash, sizeof(dxil_hash));
			target::pixel_shader::dump(custom_ps);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_PIXELSHADER), target::xhash_name(custom_ps->name));

			auto* custom_ts = allocator.allocate<target::MaterialTechniqueSet>();
			*custom_ts = *donor_ts;
			custom_ts->name.value = smodel_effect_techset_hash();
			custom_ts->maskedTechniques = allocator.allocate_array<target::MaterialTechnique*>(count);
			for (std::size_t i = 0; i < count; i++)
			{
				const auto* src_tech = donor_ts->maskedTechniques[i];
				if (!src_tech)
				{
					continue;
				}

				auto* dst_tech = allocator.allocate<target::MaterialTechnique>();
				*dst_tech = *src_tech;
				dst_tech->name.value = hash_value(target::xhash("iw8_iw9_smodel_effect_add_t" + std::to_string(i)));
				dst_tech->unknown88 &= ~3u; // GFX_RASTERIZER_CULL_NONE (two-sided)
				dst_tech->pixelShader = custom_ps;

				const auto pso_count = static_cast<std::size_t>(dst_tech->pipelineStateInputLayoutCount) * dst_tech->renderTargetFormatCount;
				if (pso_count)
				{
					dst_tech->pipelineStates = allocator.allocate_array<target::Packed128>(pso_count);
					for (std::size_t p = 0; p < pso_count; p++)
					{
						dst_tech->pipelineStates[p].p0 = hash_value(target::xhash("iw8_iw9_smodel_effect_pso_" + std::to_string(i) + "_" + std::to_string(p)));
						dst_tech->pipelineStates[p].p1 = 0;
					}
				}

				if (dst_tech->vertexShader)
				{
					shaders.emplace(target::get_asset_name(target::ASSET_TYPE_VERTEXSHADER, dst_tech->vertexShader));
				}

				custom_ts->maskedTechniques[i] = dst_tech;
			}

			target::technique_set::dump(custom_ts);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), target::xhash_name(custom_ts->name));
		}

		const char* const h1_ocean_ps_hlsl = R"(
cbuffer StableConsts : register(b2)
{
	float4 stable_data[9];
};

cbuffer SceneConsts : register(b3)
{
	float4 scene_data[364];
};

SamplerState material_samplers[4] : register(s7);
Texture2D<float4> bindless_textures[] : register(t0, space3);
ByteAddressBuffer material_data : register(t37, space1);

struct ps_input
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float4 texcoords0 : TEXCOORDS0;
	float4 texcoords1 : TEXCOORDS1;
	float3 lmapcoords : LMAPCOORDS0;
	float3 normal : NORMAL0;
	float4 tangent : TANGENT0;
	float4 normal_transform1 : NORMAL_TRANSFORM1;
	float4 normal_transform2 : NORMAL_TRANSFORM2;
	float4 normal_transform3 : NORMAL_TRANSFORM3;
	nointerpolation uint material_data_offset : MATERIAL_DATA_OFFSET0;
	nointerpolation uint transient_index : TRANSIENT_INDEX0;
};

struct ps_output
{
	float4 target0 : SV_Target0;
#ifdef TWO_RT
	float4 target1 : SV_Target1;
#endif
};

float2 h1_ocean_scroll_uv(float2 position, float4 uv_parms, float4 image_size, float game_time_w)
{
	const float2 scale = select(abs(uv_parms.xy) > 1e-6, uv_parms.xy, float2(1.0, 1.0));
	return position * uv_parms.xy + game_time_w * uv_parms.zw * image_size.xy / scale;
}

float2 h1_ocean_detail_normal(float4 texel)
{
	const float g = texel.y * 2.0 - 1.0;
	const float a = texel.w * 2.0 - 1.0;
	const float2 xy = float2(a + g, g - a) * 0.5;
	return normalize(float3(xy, max(1.0 - abs(xy.x) - abs(xy.y), 0.0))).xy;
}

float2 octahedron_uv(float3 direction)
{
	float2 uv = direction.xy / dot(abs(direction), 1.0);
	if (direction.z < 0.0)
	{
		uv = (1.0 - abs(uv.yx)) * select(uv >= 0.0, float2(1.0, 1.0), float2(-1.0, -1.0));
	}
	return uv * 0.5 + 0.5;
}

float3 h1_ocean_sky(uint sky_tex, float3 direction, float4 hdr_color_parms)
{
	const float3 sample_rgb = bindless_textures[NonUniformResourceIndex(sky_tex)].SampleLevel(material_samplers[1], octahedron_uv(direction), 0).rgb;
	return max(sample_rgb * hdr_color_parms.x + hdr_color_parms.y, 0.0) * 10.0;
}

ps_output ps_main(ps_input input)
{
	const uint base = input.material_data_offset;
	const float4 ocean_uv_foam = asfloat(material_data.Load4(base + 40));
	const float4 env_map_parms = asfloat(material_data.Load4(base + 56));
	const float4 ocean_spec_parms = asfloat(material_data.Load4(base + 72));
	const float4 ocean_foam_parms = asfloat(material_data.Load4(base + 88));
	const float4 ocean_uv_wave0 = asfloat(material_data.Load4(base + 104));
	const float4 ocean_uv_wave1 = asfloat(material_data.Load4(base + 120));
	const float4 ocean_uv_detail0 = asfloat(material_data.Load4(base + 136));
	const float4 ocean_uv_detail1 = asfloat(material_data.Load4(base + 152));
	const float4 ocean_amplitude = asfloat(material_data.Load4(base + 168));
	const float4 ocean_misc_parms = asfloat(material_data.Load4(base + 200));
	const float4 ocean_img_size_detail = asfloat(material_data.Load4(base + 216));
	const float4 ocean_vtx_disp = asfloat(material_data.Load4(base + 232));
	const float4 ocean_img_size_wave = asfloat(material_data.Load4(base + 248));
	const float4 hdr_color_parms = asfloat(material_data.Load4(base + 264));
	const float4 ocean_img_size_foam = asfloat(material_data.Load4(base + 280));
	const float4 ocean_foam_weights = asfloat(material_data.Load4(base + 296));

	const uint color_tex = material_data.Load(base + 360);
	const uint detail_tex = material_data.Load(base + 364);
	const uint foam_tex = material_data.Load(base + 368);
	const uint wave_tex = material_data.Load(base + 372);
	const uint sky_tex = material_data.Load(base + 376);

	const float2 screen_uv = input.position.xy * stable_data[8].x;
	const float2 ndc = 1.0 - 2.0 * screen_uv * stable_data[7].zw;
	const float3 view = (ndc.x * scene_data[93].xyz + ndc.y * scene_data[94].xyz + scene_data[95].xyz) * input.position.w;
	const float2 xy = view.xy + stable_data[5].xy;
	const float game_time_w = scene_data[360].w;
	const float exposure_x = scene_data[15].x;
	const float3 sun_dir = normalize(scene_data[54].xyz);
	const float3 sun_col = scene_data[54].w != 0.0 ? scene_data[55].xyz : float3(0.0, 0.0, 0.0);

	const float2 mask = saturate(1.0 - ocean_vtx_disp.xy) + input.color.z * ocean_vtx_disp.xy;
	const float4 wave0 = (bindless_textures[NonUniformResourceIndex(wave_tex)].Sample(material_samplers[1], h1_ocean_scroll_uv(xy, ocean_uv_wave0, ocean_img_size_wave, game_time_w)) * 2.0 - 1.0) * ocean_amplitude.x;
	const float4 wave1 = (bindless_textures[NonUniformResourceIndex(wave_tex)].Sample(material_samplers[1], h1_ocean_scroll_uv(xy, ocean_uv_wave1, ocean_img_size_wave, game_time_w)) * 2.0 - 1.0) * ocean_amplitude.y;
	const float2 detail0 = h1_ocean_detail_normal(bindless_textures[NonUniformResourceIndex(detail_tex)].Sample(material_samplers[1], h1_ocean_scroll_uv(xy, ocean_uv_detail0, ocean_img_size_detail, game_time_w))) * ocean_misc_parms.w;
	const float2 detail1 = h1_ocean_detail_normal(bindless_textures[NonUniformResourceIndex(detail_tex)].Sample(material_samplers[1], h1_ocean_scroll_uv(xy, ocean_uv_detail1, ocean_img_size_detail, game_time_w))) * ocean_misc_parms.z;

	const float4 waves = wave0 * mask.x + wave1 * mask.y;
	const float3 base_normal = dot(waves.xyz, waves.xyz) > 1e-8 ? normalize(waves.xyz) : float3(0.0, 0.0, 1.0);
	float detail_fade = saturate(1.0 + waves.w * ocean_misc_parms.y);
	detail_fade *= detail_fade;
	const float3 normal = normalize(float3(base_normal.xy + (detail0 + detail1) * 0.25 * detail_fade, max(base_normal.z, 0.05)));

	const float3 to_surface = normalize(view);
	const float3 view_dir = -to_surface;
	const float3 half_vector = normalize(sun_dir + view_dir);
	const float n_dot_l = saturate(dot(normal, sun_dir));
	const float n_dot_v = saturate(dot(normal, view_dir));
	const float n_dot_h = saturate(dot(normal, half_vector));
	const float v_dot_h = saturate(dot(view_dir, half_vector));
	const float grazing = saturate(dot(to_surface, normal) + 1.0);

	float crest = saturate((wave0.w * mask.x * ocean_foam_weights.x + wave1.w * mask.y * ocean_foam_weights.y - ocean_foam_parms.x) * ocean_foam_parms.y);
	crest *= crest;
	#ifdef FOAM
	const float foam_amount = crest * ocean_foam_parms.w;
	#else
	const float foam_amount = 0.0;
	#endif

	uint lut_width, lut_height;
	bindless_textures[NonUniformResourceIndex(color_tex)].GetDimensions(lut_width, lut_height);
	const float lut_border = 0.5 / float(max(lut_width, 1));
	float3 water = bindless_textures[NonUniformResourceIndex(color_tex)].Sample(material_samplers[1], float2(clamp(lerp(grazing * grazing, 1.0, foam_amount), lut_border, 1.0 - lut_border), 0.5)).rgb;
	water *= water;

	float3 reflected = reflect(to_surface, normal);
	reflected.z = max(reflected.z, 0.02);
	const float3 sky = h1_ocean_sky(sky_tex, normalize(reflected), hdr_color_parms);
	const float3 sky_ambient = h1_ocean_sky(sky_tex, float3(0.0, 0.0, 1.0), hdr_color_parms) * 0.25;

	const float sun_fresnel = lerp(0.02, max(env_map_parms.y, 0.02), pow(saturate(1.0 - v_dot_h), max(env_map_parms.z, 1.0)));
	const float env_fresnel = saturate(lerp(0.02, 1.0, pow(1.0 - n_dot_v, max(env_map_parms.z, 1.0))) * max(env_map_parms.x * 0.25, 0.25));
	const float roughness = 2.0 / (exp2(saturate(ocean_spec_parms.w) * 16.0) + 2.0);
	const float distribution = n_dot_h * n_dot_h * (roughness - 1.0) + 1.0;
	const float3 specular = (sky * env_fresnel + sun_col * (roughness / (3.14159265 * distribution * distribution) * 0.25 * n_dot_l * sun_fresnel)) * ocean_spec_parms.rgb;

	float3 albedo = water;
	#ifdef FOAM
	const float4 foam_texel = bindless_textures[NonUniformResourceIndex(foam_tex)].Sample(material_samplers[1], h1_ocean_scroll_uv(xy, ocean_uv_foam, ocean_img_size_foam, game_time_w) + wave0.xy * mask.x * ocean_foam_parms.z);
	albedo = lerp(water, foam_texel.rgb * foam_texel.rgb, saturate(crest * foam_texel.a));
	#endif

	ps_output output;
	output.target0 = float4(min((albedo * (n_dot_l * sun_col * 0.35 + sky_ambient) + specular) * exposure_x, 32255.0), 0.0);
#ifdef TWO_RT
	output.target1 = float4(0.0, 0.0, 0.0, 0.0);
#endif
	return output;
}
)";

		const char* const world_blend_vc_ps_hlsl = R"(
cbuffer SceneConsts : register(b3)
{
	float4 scene_data[364];
};

SamplerState material_samplers[4] : register(s7);
Texture2D<float4> bindless_textures[] : register(t0, space3);
ByteAddressBuffer material_data : register(t37, space1);

struct ps_input
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float4 texcoords0 : TEXCOORDS0;
	float4 texcoords1 : TEXCOORDS1;
	float3 lmapcoords : LMAPCOORDS0;
	float3 normal : NORMAL0;
	float4 tangent : TANGENT0;
	float4 normal_transform1 : NORMAL_TRANSFORM1;
	float4 normal_transform2 : NORMAL_TRANSFORM2;
	float4 normal_transform3 : NORMAL_TRANSFORM3;
	nointerpolation uint material_data_offset : MATERIAL_DATA_OFFSET0;
	nointerpolation uint transient_index : TRANSIENT_INDEX0;
};

float4 ps_main(ps_input input) : SV_Target0
{
	const uint base = input.material_data_offset;
	const float4 uv_anim = asfloat(material_data.Load4(base + 40));
	const uint color_tex = material_data.Load(base + 168);

	const float t = scene_data[360].w;
	float s, c;
	sincos(t * uv_anim.z, s, c);
	const float2 offset = input.texcoords0.xy - 0.5;
	const float2 uv = float2(c * offset.x - s * offset.y, c * offset.y + s * offset.x) + 0.5 + uv_anim.xy * t;

	const float4 texel = bindless_textures[NonUniformResourceIndex(color_tex)].Sample(material_samplers[1], uv);
	const float alpha = saturate(texel.a * input.color.a);
	if (alpha <= 0.000061)
	{
		discard;
	}

	const float3 base_color = texel.rgb * input.color.rgb;
	const float3 albedo = base_color * base_color;
	const float3 normal = dot(input.normal, input.normal) > 1e-8 ? normalize(input.normal) : float3(0.0, 0.0, 1.0);
	const float3 sun_dir = normalize(scene_data[54].xyz);
	const float3 sun_col = scene_data[54].w != 0.0 ? scene_data[55].xyz : float3(0.0, 0.0, 0.0);
	const float n_dot_l = saturate(dot(normal, sun_dir)) * 0.5 + 0.5;
	const float3 lighting = sun_col * (n_dot_l * 0.25) + scene_data[4].x * 0.35;
	const float3 color = albedo * lighting * scene_data[15].x;
	return float4(min(color * alpha, 32255.0), alpha);
}
)";

		std::vector<std::uint8_t> compile_hlsl_ps_dxil(const char* source_text, const std::initializer_list<const wchar_t*> extra_args)
		{
			const auto module = load_dxcompiler();
			if (!module)
			{
				throw std::runtime_error("cannot load dxcompiler.dll for IW9 custom shader compilation");
			}

			const auto create_instance = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(module, "DxcCreateInstance"));
			if (!create_instance)
			{
				throw std::runtime_error("dxcompiler.dll has no DxcCreateInstance");
			}

			IDxcUtils* utils{};
			IDxcCompiler3* compiler{};
			if (FAILED(create_instance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) || FAILED(create_instance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))))
			{
				if (utils) utils->Release();
				if (compiler) compiler->Release();
				throw std::runtime_error("cannot create DXC compiler instances");
			}

			DxcBuffer source{};
			source.Ptr = source_text;
			source.Size = std::strlen(source_text);
			source.Encoding = DXC_CP_UTF8;

			std::vector<const wchar_t*> args{L"-E", L"ps_main", L"-T", L"ps_6_1", L"-O3"};
			args.insert(args.end(), extra_args.begin(), extra_args.end());
			IDxcResult* result{};
			const auto hr = compiler->Compile(&source, args.data(), static_cast<UINT32>(args.size()), nullptr, IID_PPV_ARGS(&result));
			compiler->Release();
			utils->Release();

			if (FAILED(hr) || !result)
			{
				if (result) result->Release();
				throw std::runtime_error("DXC Compile call failed for IW9 custom shader");
			}

			HRESULT status = E_FAIL;
			result->GetStatus(&status);
			if (FAILED(status))
			{
				IDxcBlobUtf8* errors{};
				std::string err_msg;
				if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors)
				{
					err_msg.assign(errors->GetStringPointer(), errors->GetStringLength());
					errors->Release();
				}
				result->Release();
				throw std::runtime_error("IW9 custom shader compilation failed: " + err_msg);
			}

			IDxcBlob* dxil{};
			if (FAILED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&dxil), nullptr)) || !dxil)
			{
				result->Release();
				throw std::runtime_error("cannot retrieve compiled DXIL object for IW9 custom shader");
			}

			const auto* ptr = static_cast<const std::uint8_t*>(dxil->GetBufferPointer());
			std::vector<std::uint8_t> out(ptr, ptr + dxil->GetBufferSize());
			dxil->Release();
			result->Release();

			if (out.size() < 20 || std::memcmp(out.data(), "DXBC", 4) != 0
				|| std::all_of(out.begin() + 4, out.begin() + 20, [](const std::uint8_t b) { return b == 0; }))
			{
				throw std::runtime_error("compiled IW9 custom DXIL is unsigned (dxil.dll missing or failed to sign)");
			}

			return out;
		}

		const std::vector<std::uint8_t>& compile_h1_ocean_ps_dxil(const bool foam, const bool two_rt)
		{
			static const auto base_1rt = compile_hlsl_ps_dxil(h1_ocean_ps_hlsl, {});
			static const auto base_2rt = compile_hlsl_ps_dxil(h1_ocean_ps_hlsl, {L"-DTWO_RT=1"});
			static const auto foam_1rt = compile_hlsl_ps_dxil(h1_ocean_ps_hlsl, {L"-DFOAM=1"});
			static const auto foam_2rt = compile_hlsl_ps_dxil(h1_ocean_ps_hlsl, {L"-DFOAM=1", L"-DTWO_RT=1"});
			if (foam)
			{
				return two_rt ? foam_2rt : foam_1rt;
			}
			return two_rt ? base_2rt : base_1rt;
		}

		const char* const world_vertex_add_ps_hlsl = R"(
cbuffer SceneConsts : register(b3)
{
	float4 scene_data[364];
};

SamplerState material_samplers[4] : register(s7);
Texture2D<float4> bindless_textures[] : register(t0, space3);
ByteAddressBuffer material_data : register(t37, space1);

struct ps_input
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float2 texcoords : TEXCOORDS0;
	float3 lmapcoords : LMAPCOORDS0;
	float3 normal : NORMAL0;
	float4 tangent : TANGENT0;
	nointerpolation uint material_data_offset : MATERIAL_DATA_OFFSET0;
	nointerpolation uint transient_index : TRANSIENT_INDEX0;
};

struct ps_output
{
	float4 target0 : SV_Target0;
	float4 target1 : SV_Target1;
};

ps_output ps_main(ps_input input)
{
	const uint base = input.material_data_offset;
	const float4 tint = asfloat(material_data.Load4(base + 40));
	const float4 uv_anim = asfloat(material_data.Load4(base + 56));
	const uint color_tex = material_data.Load(base + 120);

	const float t = scene_data[360].w;
	float s, c;
	sincos(t * uv_anim.z, s, c);
	const float2 offset = input.texcoords - 0.5;
	const float2 uv = float2(c * offset.x - s * offset.y, c * offset.y + s * offset.x) + 0.5 + uv_anim.xy * t;

	const float4 texel = bindless_textures[NonUniformResourceIndex(color_tex)].Sample(material_samplers[1], uv);
	const float3 vrgb = input.color.yzw * input.color.yzw;
	const float3 col = texel.rgb * texel.a * vrgb * input.color.x * tint.rgb * scene_data[15].x;
	if (max(col.r, max(col.g, col.b)) <= 0.000061)
	{
		discard;
	}

	ps_output output;
	output.target0 = float4(min(col, 32255.0), 0.0);
	output.target1 = float4(0.0, 0.0, 0.0, 0.0);
	return output;
}
)";

		const std::vector<std::uint8_t>& compile_world_vertex_add_ps_dxil()
		{
			static const auto bytecode = compile_hlsl_ps_dxil(world_vertex_add_ps_hlsl, {});
			return bytecode;
		}

		const std::vector<std::uint8_t>& compile_world_blend_vc_ps_dxil()
		{
			static const auto bytecode = compile_hlsl_ps_dxil(world_blend_vc_ps_hlsl, {});
			return bytecode;
		}

		void dump_h1_ocean_techset(const target::loaded_zone& zone, std::unordered_set<std::string>& shaders, const bool foam)
		{
			const target::MaterialTechniqueSet* donor_ts{};
			for (const auto& asset : zone.assets)
			{
				if (!asset.referenced && asset.type == target::ASSET_TYPE_TECHNIQUE_SET
					&& hash_value(static_cast<const target::MaterialTechniqueSet*>(asset.header)->name) == h1_ocean_donor_techset)
				{
					donor_ts = static_cast<const target::MaterialTechniqueSet*>(asset.header);
					break;
				}
			}

			if (!donor_ts || !donor_ts->maskedTechniques)
			{
				ZONETOOL_WARNING("IW9 ocean donor techset \"%s\" is missing from \"%s\"",
					target::xhash_name({h1_ocean_donor_techset}).data(), stock_techset_zone);
				return;
			}

			const auto is_shade_ps = [](const target::MaterialPixelShader* ps)
			{
				if (!ps)
				{
					return false;
				}
				const auto h = hash_value(ps->name);
				return h == 0x573B7D9BDB28778Bull || h == 0x071F37D8FC92D5E0ull || h == 0x40E9E3F9374D1306ull;
			};

			const auto is_two_rt_ps = [](const target::MaterialPixelShader* ps)
			{
				return ps && hash_value(ps->name) == 0x573B7D9BDB28778Bull;
			};

			utils::memory::allocator allocator;
			const auto count = target::get_technique_count(donor_ts);
			const std::string tag = foam ? "iw8_iw9_h1_ocean_foam" : "iw8_iw9_h1_ocean";
			auto* custom_ts = allocator.allocate<target::MaterialTechniqueSet>();
			*custom_ts = *donor_ts;
			custom_ts->name.value = h1_ocean_techset_hash(foam);
			custom_ts->maskedTechniques = allocator.allocate_array<target::MaterialTechnique*>(count);
			for (std::size_t i = 0; i < count; i++)
			{
				const auto* src_tech = donor_ts->maskedTechniques[i];
				if (!src_tech)
				{
					continue;
				}

				if (src_tech->vertexShader)
				{
					shaders.emplace(target::get_asset_name(target::ASSET_TYPE_VERTEXSHADER, src_tech->vertexShader));
				}

				if (!is_shade_ps(src_tech->pixelShader))
				{
					if (src_tech->pixelShader)
					{
						shaders.emplace(target::get_asset_name(target::ASSET_TYPE_PIXELSHADER, src_tech->pixelShader));
					}
					custom_ts->maskedTechniques[i] = const_cast<target::MaterialTechnique*>(src_tech);
					continue;
				}

				const auto& dxil = compile_h1_ocean_ps_dxil(foam, is_two_rt_ps(src_tech->pixelShader));
				const auto dxil_hash = fnv1a_32(dxil.data(), dxil.size());
				auto* custom_ps = allocator.allocate<target::MaterialPixelShader>();
				std::memcpy(custom_ps, src_tech->pixelShader, sizeof(target::MaterialPixelShader));
				custom_ps->name.value = h1_ocean_ps_hash(foam, i);
				custom_ps->debugName = const_cast<char*>("");
				custom_ps->prog.shader = nullptr;
				custom_ps->prog.loadDef.program = reinterpret_cast<char*>(const_cast<std::uint8_t*>(dxil.data()));
				custom_ps->prog.loadDef.programSize = static_cast<unsigned int>(dxil.size());
				std::memcpy(reinterpret_cast<unsigned char*>(&custom_ps->prog.loadDef) + 12, &dxil_hash, sizeof(dxil_hash));
				target::pixel_shader::dump(custom_ps);
				add_csv_row(target::type_to_string(target::ASSET_TYPE_PIXELSHADER), target::xhash_name(custom_ps->name));

				auto* dst_tech = allocator.allocate<target::MaterialTechnique>();
				*dst_tech = *src_tech;
				dst_tech->name.value = hash_value(target::xhash(tag + "_t" + std::to_string(i)));
				dst_tech->pixelShader = custom_ps;

				const auto pso_count = static_cast<std::size_t>(dst_tech->pipelineStateInputLayoutCount) * dst_tech->renderTargetFormatCount;
				if (pso_count)
				{
					dst_tech->pipelineStates = allocator.allocate_array<target::Packed128>(pso_count);
					for (std::size_t p = 0; p < pso_count; p++)
					{
						dst_tech->pipelineStates[p].p0 = hash_value(target::xhash(tag + "_pso_" + std::to_string(i) + "_" + std::to_string(p)));
						dst_tech->pipelineStates[p].p1 = 0;
					}
				}

				custom_ts->maskedTechniques[i] = dst_tech;
			}

			target::technique_set::dump(custom_ts);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), target::xhash_name(custom_ts->name));
		}

		std::vector<std::string> metadata_refs(const std::string& line)
		{
			std::vector<std::string> refs;
			auto pos = line.find('{');
			while (pos != std::string::npos && (pos = line.find('!', pos)) != std::string::npos)
			{
				auto end = pos + 1;
				while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end])))
				{
					end++;
				}

				if (end > pos + 1)
				{
					refs.emplace_back(line.substr(pos, end - pos));
				}
				pos = end;
			}

			return refs;
		}

		std::vector<std::string> metadata_fields(const std::string& line)
		{
			const auto begin = line.find("!{") + 2;
			std::vector<std::string> fields;
			for (auto& field : utils::string::split(line.substr(begin, line.rfind('}') - begin), ','))
			{
				fields.emplace_back(field.substr(field.find_first_not_of(' ')));
			}

			return fields;
		}

		std::string join_fields(const std::vector<std::string>& fields)
		{
			std::string result;
			for (const auto& field : fields)
			{
				result += (result.empty() ? "" : ", ") + field;
			}

			return result;
		}

		std::string add_vertex_color_input_ir(const std::string& ir, const bool additive_pure)
		{
			auto lines = utils::string::split(ir, '\n');
			std::unordered_map<std::string, std::size_t> metadata;
			auto next_id = 0;
			for (std::size_t i = 0; i < lines.size(); i++)
			{
				if (lines[i].size() > 1 && lines[i][0] == '!' && std::isdigit(static_cast<unsigned char>(lines[i][1])))
				{
					const auto id = lines[i].substr(0, lines[i].find(' '));
					metadata[id] = i;
					next_id = std::max(next_id, std::stoi(id.substr(1)) + 1);
				}
			}

			const auto node = [&](const std::string& id) -> std::string&
			{
				const auto found = metadata.find(id);
				if (found == metadata.end())
				{
					throw std::runtime_error("DXIL metadata " + id + " is missing");
				}
				return lines[found->second];
			};

			const auto named_node = [&](const std::string& name) -> std::string&
			{
				for (const auto& line : lines)
				{
					if (line.starts_with("!" + name + " = !{!"))
					{
						return node(metadata_refs(line).at(0));
					}
				}
				throw std::runtime_error("DXIL metadata " + name + " is missing");
			};

			const auto signatures = metadata_refs(node(metadata_refs(named_node("dx.entryPoints")).at(0)));
			const auto inputs = signatures.at(0);
			const auto elements = metadata_refs(node(inputs));
			std::string semantic_index;
			for (const auto& element : elements)
			{
				auto fields = metadata_fields(node(element));
				if (fields.size() < 11)
				{
					throw std::runtime_error("DXIL signature element " + element + " has an unknown layout");
				}

				const auto row = std::stoi(fields[8].substr(4));
				if (row >= 1)
				{
					fields[8] = "i32 " + std::to_string(row + 1);
				}

				semantic_index = semantic_index.empty() ? fields[4] : semantic_index;
				node(element) = element + " = !{" + join_fields(fields) + "}";
			}

			const auto color_id = std::to_string(elements.size());
			const auto usage = "!" + std::to_string(next_id);
			const auto color = "!" + std::to_string(next_id + 1);
			auto& input_list = node(inputs);
			input_list.insert(input_list.rfind('}'), ", " + color);
			lines.emplace_back(usage + " = !{i32 3, i32 15}");
			lines.emplace_back(color + " = !{i32 " + color_id + ", !\"COLOR\", i8 9, i8 0, " + semantic_index + ", i8 2, i32 1, i8 4, i32 1, i8 0, " + usage + "}");

			auto& view_state = named_node("dx.viewIdState");
			std::vector<std::int64_t> values;
			for (auto pos = view_state.find("i32 ", view_state.find("[i32 ")); pos != std::string::npos; pos = view_state.find("i32 ", pos + 4))
			{
				values.emplace_back(std::stoll(view_state.substr(pos + 4)));
			}

			const auto input_count = values.at(0);
			const auto output_count = values.at(1);
			const auto words = (output_count + 31) / 32;
			if (static_cast<std::int64_t>(values.size()) != 2 + input_count * words)
			{
				throw std::runtime_error("DXIL view id state has an unknown layout");
			}

			std::vector<std::int64_t> color_row(4 * words);
			for (auto word = 0; word < words; word++)
			{
				const auto bits = std::min<std::int64_t>(32, output_count - 32 * word);
				const auto all_mask = static_cast<std::int32_t>(bits == 32 ? 0xFFFFFFFFu : (1u << bits) - 1);
				color_row[word] = (additive_pure && word == 0) ? 0xFu : all_mask;
			}
			if (words > 0)
			{
				color_row[1 * words] = 1;
				color_row[2 * words] = 2;
				color_row[3 * words] = 4;
			}

			values.insert(values.begin() + 2 + 4 * words, color_row.begin(), color_row.end());
			values[0] += 4;
			std::vector<std::string> value_fields;
			for (const auto value : values)
			{
				value_fields.emplace_back("i32 " + std::to_string(value));
			}
			view_state = view_state.substr(0, view_state.find(" = ")) + " = !{[" + std::to_string(values.size()) + " x i32] [" + join_fields(value_fields) + "]}";

			std::unordered_map<std::string, int> targets;
			for (const auto& element : metadata_refs(node(signatures.at(1))))
			{
				const auto fields = metadata_fields(node(element));
				if (fields.size() > 8 && fields[1] == "!\"SV_Target\"")
				{
					targets.emplace(fields[0].substr(4), std::stoi(fields[8].substr(4)));
				}
			}

			if (ir.find("declare float @dx.op.loadInput.f32(") == std::string::npos)
			{
				throw std::runtime_error("DXIL pixel shader reads no inputs");
			}

			const std::string store = "call void @dx.op.storeOutput.f32(i32 5, i32 ";
			std::string result;
			auto stores = 0;
			auto entry_found = false;
			for (const auto& line : lines)
			{
				const auto pos = line.find(store);
				if (pos == std::string::npos)
				{
					result += line + "\n";
					if (line.starts_with("define void @"))
					{
						result += "  %zt.vc.a = call float @dx.op.loadInput.f32(i32 4, i32 " + color_id + ", i32 0, i8 0, i32 undef)\n";
						result += "  %zt.vc.r = call float @dx.op.loadInput.f32(i32 4, i32 " + color_id + ", i32 0, i8 1, i32 undef)\n";
						result += "  %zt.vc.g = call float @dx.op.loadInput.f32(i32 4, i32 " + color_id + ", i32 0, i8 2, i32 undef)\n";
						result += "  %zt.vc.b = call float @dx.op.loadInput.f32(i32 4, i32 " + color_id + ", i32 0, i8 3, i32 undef)\n";
						result += "  %zt.vc.r2 = fmul fast float %zt.vc.r, %zt.vc.r\n";
						result += "  %zt.vc.g2 = fmul fast float %zt.vc.g, %zt.vc.g\n";
						result += "  %zt.vc.b2 = fmul fast float %zt.vc.b, %zt.vc.b\n";
						result += "  %zt.vc.ar = fmul fast float %zt.vc.a, %zt.vc.r2\n";
						result += "  %zt.vc.ag = fmul fast float %zt.vc.a, %zt.vc.g2\n";
						result += "  %zt.vc.ab = fmul fast float %zt.vc.a, %zt.vc.b2\n";
						entry_found = true;
					}
					continue;
				}

				const auto element_end = line.find(',', pos + store.size());
				const auto target_it = targets.find(line.substr(pos + store.size(), element_end - pos - store.size()));
				if (target_it == targets.end())
				{
					result += line + "\n";
					continue;
				}

				const auto col_begin = line.find(", i8 ", element_end) + 5;
				const auto col_end = line.find(',', col_begin);
				const auto col = std::stoi(line.substr(col_begin, col_end - col_begin));
				const auto value_begin = line.find(", float ", col_end) + 8;
				const auto value_end = line.find(')', value_begin);

				if (additive_pure && target_it->second == 1)
				{
					stores++;
					result += line.substr(0, value_begin) + "0.000000e+00" + line.substr(value_end) + "\n";
					continue;
				}

				const char* factor = "%zt.vc.a";
				if (target_it->second == 0)
				{
					if (col == 0) factor = "%zt.vc.ar";
					else if (col == 1) factor = "%zt.vc.ag";
					else if (col == 2) factor = "%zt.vc.ab";
				}

				const auto scaled = "%zt.vc." + std::to_string(stores++);
				result += line.substr(0, pos) + scaled + " = fmul fast float " + line.substr(value_begin, value_end - value_begin) + ", " + factor + "\n";
				result += line.substr(0, value_begin) + scaled + line.substr(value_end) + "\n";
			}

			if (!entry_found || !stores)
			{
				throw std::runtime_error("DXIL pixel shader has no entry point or no render target output");
			}

			return result;
		}

		std::string remap_vs_camera_const_ir(const std::string& ir, const unsigned int target_reg)
		{
			auto lines = utils::string::split(ir, '\n');
			const std::string from_reg = ", i32 5)";
			const std::string to_reg = ", i32 " + std::to_string(target_reg) + ")";
			auto replaced = 0;
			for (auto& line : lines)
			{
				if (line.find("@dx.op.cbufferLoadLegacy.f32") != std::string::npos)
				{
					const auto pos = line.find(from_reg);
					if (pos != std::string::npos)
					{
						line.replace(pos, from_reg.size(), to_reg);
						replaced++;
					}
				}
				else if (target_reg == 4 && line.starts_with("%hostlayout.stable = type { [4 x <4 x float>], <4 x float>, <4 x float>, <4 x float>, <4 x float>, <4 x float> }"))
				{
					line = "%hostlayout.stable = type { [4 x <4 x float>], <4 x float>, <4 x float>, <4 x float>, <4 x float> }";
				}
				else if (target_reg == 4 && line.find("%hostlayout.stable* undef") != std::string::npos)
				{
					const auto pos = line.find(", i32 144, null}");
					if (pos != std::string::npos)
					{
						line.replace(pos, 16, ", i32 128, null}");
					}
				}
			}

			if (!replaced)
			{
				throw std::runtime_error("DXIL vertex shader has no cb2[5] camera offset load to remap");
			}

			std::string result;
			for (const auto& line : lines)
			{
				result += line + "\n";
			}
			return result;
		}

		std::string dxc_errors(IDxcOperationResult* result)
		{
			Microsoft::WRL::ComPtr<IDxcBlobEncoding> errors;
			if (FAILED(result->GetErrorBuffer(&errors)) || !errors)
			{
				return {};
			}

			return {static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()};
		}

		std::vector<std::uint8_t> patch_dxil_shader(const void* program_data, const unsigned int program_size, const std::string& label,
			const std::function<std::string(const std::string&)>& patch_ir)
		{
			const auto compiler_module = load_dxcompiler();
			const auto validator_module = GetModuleHandleW(L"dxil.dll");
			if (!compiler_module || !validator_module)
			{
				throw std::runtime_error("cannot load dxcompiler.dll and dxil.dll for IW9 shader patching");
			}

			const auto create_instance = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(compiler_module, "DxcCreateInstance"));
			const auto create_validator = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(validator_module, "DxcCreateInstance"));
			Microsoft::WRL::ComPtr<IDxcUtils> dxc_utils;
			Microsoft::WRL::ComPtr<IDxcCompiler3> compiler;
			Microsoft::WRL::ComPtr<IDxcOptimizer> optimizer;
			Microsoft::WRL::ComPtr<IDxcAssembler> assembler;
			Microsoft::WRL::ComPtr<IDxcValidator> validator;
			if (!create_instance || !create_validator
				|| FAILED(create_instance(CLSID_DxcUtils, IID_PPV_ARGS(&dxc_utils)))
				|| FAILED(create_instance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)))
				|| FAILED(create_instance(CLSID_DxcOptimizer, IID_PPV_ARGS(&optimizer)))
				|| FAILED(create_instance(CLSID_DxcAssembler, IID_PPV_ARGS(&assembler)))
				|| FAILED(create_validator(CLSID_DxcValidator, IID_PPV_ARGS(&validator))))
			{
				throw std::runtime_error("cannot create the DXC instances for IW9 shader patching");
			}

			const DxcBuffer program{program_data, program_size, 0};
			Microsoft::WRL::ComPtr<IDxcResult> disassembly;
			Microsoft::WRL::ComPtr<IDxcBlobUtf8> text;
			if (FAILED(compiler->Disassemble(&program, IID_PPV_ARGS(&disassembly)))
				|| FAILED(disassembly->GetOutput(DXC_OUT_DISASSEMBLY, IID_PPV_ARGS(&text), nullptr)) || !text)
			{
				throw std::runtime_error("cannot disassemble IW9 shader \"" + label + "\"");
			}

			const auto patched = patch_ir(std::string(text->GetStringPointer(), text->GetStringLength()));
			Microsoft::WRL::ComPtr<IDxcBlobEncoding> source;
			Microsoft::WRL::ComPtr<IDxcBlob> bitcode;
			Microsoft::WRL::ComPtr<IDxcBlobEncoding> optimizer_text;
			if (FAILED(dxc_utils->CreateBlob(patched.data(), static_cast<UINT32>(patched.size()), DXC_CP_UTF8, &source))
				|| FAILED(optimizer->RunOptimizer(source.Get(), nullptr, 0, &bitcode, &optimizer_text)) || !bitcode)
			{
				throw std::runtime_error("cannot parse the patched DXIL of \"" + label + "\"");
			}

			Microsoft::WRL::ComPtr<IDxcOperationResult> assembled;
			Microsoft::WRL::ComPtr<IDxcBlob> container;
			HRESULT status = E_FAIL;
			if (FAILED(assembler->AssembleToContainer(bitcode.Get(), &assembled)) || FAILED(assembled->GetStatus(&status)) || FAILED(status)
				|| FAILED(assembled->GetResult(&container)) || !container)
			{
				throw std::runtime_error("cannot assemble the patched DXIL of \"" + label + "\": "
					+ (assembled ? dxc_errors(assembled.Get()) : ""));
			}

			Microsoft::WRL::ComPtr<IDxcOperationResult> validation;
			if (FAILED(validator->Validate(container.Get(), DxcValidatorFlags_InPlaceEdit, &validation)) || FAILED(validation->GetStatus(&status)) || FAILED(status))
			{
				throw std::runtime_error("the patched DXIL of \"" + label + "\" is not valid: "
					+ (validation ? dxc_errors(validation.Get()) : ""));
			}

			const auto* bytes = static_cast<const std::uint8_t*>(container->GetBufferPointer());
			std::vector<std::uint8_t> result(bytes, bytes + container->GetBufferSize());
			if (result.size() < 20 || std::all_of(result.begin() + 4, result.begin() + 20, [](const std::uint8_t b) { return b == 0; }))
			{
				throw std::runtime_error("the patched DXIL of \"" + label + "\" is unsigned");
			}

			return result;
		}

		std::vector<std::uint8_t> add_vertex_color_input(const target::MaterialPixelShader* shader, const bool additive_pure)
		{
			return patch_dxil_shader(shader->prog.loadDef.program, shader->prog.loadDef.programSize,
				target::xhash_name(shader->name), [additive_pure](const std::string& ir)
				{
					return add_vertex_color_input_ir(ir, additive_pure);
				});
		}

		std::vector<std::uint8_t> remap_vs_camera_const(const target::MaterialVertexShader* shader, const unsigned int target_reg)
		{
			return patch_dxil_shader(shader->prog.loadDef.program, shader->prog.loadDef.programSize,
				target::xhash_name(shader->name), [target_reg](const std::string& ir)
				{
					return remap_vs_camera_const_ir(ir, target_reg);
				});
		}

		std::optional<unsigned int> find_camera_const_dest(const target::MaterialTechniqueSet* techset)
		{
			const auto count = target::get_technique_count(techset);
			for (std::size_t i = 0; techset->maskedTechniques && i < count; i++)
			{
				const auto* tech = techset->maskedTechniques[i];
				if (!tech || !tech->args)
				{
					continue;
				}
				for (auto a = 0; a < tech->argCount; a++)
				{
					const auto& arg = tech->args[a];
					if (arg.type == target::MTL_ARG_CODE_PERSISTENT_TEXTURE && arg.index == 0)
					{
						return arg.dest;
					}
				}
			}
			return std::nullopt;
		}

		template <typename T>
		const T* find_stock_asset(const target::loaded_zone& zone, const target::XAssetType type, const std::uint64_t hash)
		{
			for (const auto& asset : zone.assets)
			{
				if (!asset.referenced && asset.type == type && hash_value(static_cast<const T*>(asset.header)->name) == hash)
				{
					return static_cast<const T*>(asset.header);
				}
			}

			return nullptr;
		}

		void dump_color_techset(const target::loaded_zone& zone, std::unordered_set<std::string>& shaders, const std::uint64_t donor_techset,
			const std::uint64_t color_vs_hash, const std::string& name, const std::function<std::vector<std::uint8_t>(const target::MaterialPixelShader*)>& make_ps,
			const bool two_sided = false)
		{
			const auto* donor_ts = find_stock_asset<target::MaterialTechniqueSet>(zone, target::ASSET_TYPE_TECHNIQUE_SET, donor_techset);
			const auto* color_vs = find_stock_asset<target::MaterialVertexShader>(zone, target::ASSET_TYPE_VERTEXSHADER, color_vs_hash);
			if (!donor_ts || !donor_ts->maskedTechniques || !color_vs)
			{
				ZONETOOL_WARNING("IW9 %s donor techset \"%s\" or VS \"%s\" is missing from \"%s\"", name.data(),
					target::xhash_name({donor_techset}).data(), target::xhash_name({color_vs_hash}).data(), stock_techset_zone);
				return;
			}

			utils::memory::allocator allocator;
			auto* bound_vs = const_cast<target::MaterialVertexShader*>(color_vs);
			if (const auto cam_dest = find_camera_const_dest(donor_ts); cam_dest && *cam_dest != 5)
			{
				const auto vs_dxil = remap_vs_camera_const(color_vs, *cam_dest);
				const auto vs_hash = fnv1a_32(vs_dxil.data(), vs_dxil.size());
				auto* vs_program = allocator.allocate_array<char>(vs_dxil.size());
				std::memcpy(vs_program, vs_dxil.data(), vs_dxil.size());

				auto* custom_vs = allocator.allocate<target::MaterialVertexShader>();
				std::memcpy(custom_vs, color_vs, sizeof(target::MaterialVertexShader));
				custom_vs->name.value = hash_value(target::xhash(name + "_vs"));
				custom_vs->debugName = const_cast<char*>("");
				custom_vs->prog.shader = nullptr;
				custom_vs->prog.loadDef.program = vs_program;
				custom_vs->prog.loadDef.programSize = static_cast<unsigned int>(vs_dxil.size());
				std::memcpy(reinterpret_cast<unsigned char*>(&custom_vs->prog.loadDef) + 12, &vs_hash, sizeof(vs_hash));
				target::vertex_shader::dump(custom_vs);
				add_csv_row(target::type_to_string(target::ASSET_TYPE_VERTEXSHADER), target::xhash_name(custom_vs->name));
				bound_vs = custom_vs;
			}
			else
			{
				shaders.emplace(target::get_asset_name(target::ASSET_TYPE_VERTEXSHADER, color_vs));
			}

			const auto count = target::get_technique_count(donor_ts);
			auto* custom_ts = allocator.allocate<target::MaterialTechniqueSet>();
			*custom_ts = *donor_ts;
			custom_ts->name.value = hash_value(target::xhash(name));
			custom_ts->maskedTechniques = allocator.allocate_array<target::MaterialTechnique*>(count);
			for (std::size_t i = 0; i < count; i++)
			{
				const auto* src_tech = donor_ts->maskedTechniques[i];
				if (!src_tech || !src_tech->pixelShader)
				{
					continue;
				}

				const auto dxil = make_ps(src_tech->pixelShader);
				const auto dxil_hash = fnv1a_32(dxil.data(), dxil.size());
				auto* program = allocator.allocate_array<char>(dxil.size());
				std::memcpy(program, dxil.data(), dxil.size());

				auto* custom_ps = allocator.allocate<target::MaterialPixelShader>();
				std::memcpy(custom_ps, src_tech->pixelShader, sizeof(target::MaterialPixelShader));
				custom_ps->name.value = hash_value(target::xhash(name + "_ps_" + std::to_string(i)));
				custom_ps->debugName = const_cast<char*>("");
				custom_ps->prog.shader = nullptr;
				custom_ps->prog.loadDef.program = program;
				custom_ps->prog.loadDef.programSize = static_cast<unsigned int>(dxil.size());
				std::memcpy(reinterpret_cast<unsigned char*>(&custom_ps->prog.loadDef) + 12, &dxil_hash, sizeof(dxil_hash));
				target::pixel_shader::dump(custom_ps);
				add_csv_row(target::type_to_string(target::ASSET_TYPE_PIXELSHADER), target::xhash_name(custom_ps->name));

				auto* dst_tech = allocator.allocate<target::MaterialTechnique>();
				*dst_tech = *src_tech;
				dst_tech->name.value = hash_value(target::xhash(name + "_t" + std::to_string(i)));
				dst_tech->vertexShader = bound_vs;
				dst_tech->pixelShader = custom_ps;
				if (two_sided)
				{
					dst_tech->unknown88 &= ~1u;
				}

				const auto pso_count = static_cast<std::size_t>(dst_tech->pipelineStateInputLayoutCount) * dst_tech->renderTargetFormatCount;
				if (pso_count)
				{
					dst_tech->pipelineStates = allocator.allocate_array<target::Packed128>(pso_count);
					for (std::size_t p = 0; p < pso_count; p++)
					{
						dst_tech->pipelineStates[p].p0 = hash_value(target::xhash(name + "_pso_" + std::to_string(i) + "_" + std::to_string(p)));
						dst_tech->pipelineStates[p].p1 = 0;
					}
				}

				custom_ts->maskedTechniques[i] = dst_tech;
			}

			target::technique_set::dump(custom_ts);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), target::xhash_name(custom_ts->name));
		}

		void dump_zone_donor_techsets(const target::loaded_zone& zone)
		{
			std::unordered_set<std::string> shaders;
			if (needs_smodel_effect_techset)
			{
				dump_smodel_effect_techset(zone, shaders);
				needs_smodel_effect_techset = false;
			}
			if (needs_h1_ocean_techset)
			{
				dump_h1_ocean_techset(zone, shaders, false);
				needs_h1_ocean_techset = false;
			}
			if (needs_h1_ocean_foam_techset)
			{
				dump_h1_ocean_techset(zone, shaders, true);
				needs_h1_ocean_foam_techset = false;
			}
			if (needs_world_blend_vc_techset)
			{
				dump_color_techset(zone, shaders, world_blend_vc_donor_techset, world_color_vs_hash, "iw8_iw9_world_blend_vc",
					[](const target::MaterialPixelShader*) { return compile_world_blend_vc_ps_dxil(); });
				needs_world_blend_vc_techset = false;
			}
			if (needs_world_vertex_alpha_techset)
			{
				dump_color_techset(zone, shaders, world_vertex_alpha_donor_techset, world_decal_color_vs_hash, "iw8_iw9_world_vertex_alpha",
					[](const target::MaterialPixelShader* ps) { return add_vertex_color_input(ps, false); });
				needs_world_vertex_alpha_techset = false;
			}
			if (needs_world_vertex_add_techset)
			{
				dump_color_techset(zone, shaders, world_vertex_alpha_donor_techset, world_decal_color_vs_hash, "iw8_iw9_world_vertex_add",
					[](const target::MaterialPixelShader*) { return compile_world_vertex_add_ps_dxil(); }, false);
				needs_world_vertex_add_techset = false;
			}
			if (needs_world_vertex_add_2s_techset)
			{
				dump_color_techset(zone, shaders, world_vertex_alpha_donor_techset, world_decal_color_vs_hash, "iw8_iw9_world_vertex_add_2s",
					[](const target::MaterialPixelShader*) { return compile_world_vertex_add_ps_dxil(); }, true);
				needs_world_vertex_add_2s_techset = false;
			}

			for (const auto& asset : zone.assets)
			{
				auto* techset = static_cast<target::MaterialTechniqueSet*>(asset.header);
				if (asset.referenced || asset.type != target::ASSET_TYPE_TECHNIQUE_SET || !donor_techsets.erase(hash_value(techset->name)))
				{
					continue;
				}

				target::technique_set::dump(techset);
				add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), target::xhash_name(techset->name));
				for (std::size_t i = 0; techset->maskedTechniques && i < target::get_technique_count(techset); i++)
				{
					const auto* technique = techset->maskedTechniques[i];
					if (!technique)
					{
						continue;
					}

					const std::pair<target::XAssetType, const void*> stages[] =
					{
						{target::ASSET_TYPE_VERTEXSHADER, technique->vertexShader},
						{target::ASSET_TYPE_HULLSHADER, technique->hullShader},
						{target::ASSET_TYPE_DOMAINSHADER, technique->domainShader},
						{target::ASSET_TYPE_PIXELSHADER, technique->pixelShader},
					};

					for (const auto& [type, shader] : stages)
					{
						if (shader)
						{
							shaders.emplace(target::get_asset_name(type, shader));
						}
					}
				}
			}

			dump_shaders(zone, shaders);
		}
	}

	namespace
	{
		const Material* loaded_material(const Material* asset)
		{
			const auto* loaded = static_cast<const Material*>(db_find_asset(ASSET_TYPE_MATERIAL, asset->name));
			return loaded ? loaded : asset;
		}

		const stock_material* find_stock_template(const Material* asset)
		{
			if (asset->decalVolumeMaterial || is_2d_material(asset) || is_compass_material(asset) || is_scope_ui_stencil_material(asset))
			{
				return nullptr;
			}

			return find_stock_material(asset, get_textures(asset));
		}
	}

	target::XHash name(const char* name)
	{
		return std::string_view(name).find('*') != std::string_view::npos ? target::xhash(name) : target::xhash_named(name);
	}

	target::Material* reference(const Material* asset, utils::memory::allocator& allocator)
	{
		if (!asset)
		{
			return nullptr;
		}

		if (auto* loaded = static_cast<Material*>(db_find_asset(ASSET_TYPE_MATERIAL, asset->name)))
		{
			dump(loaded);
		}

		const auto result = allocator.allocate<target::Material>();
		result->name = name(asset->name);
		return result;
	}

	unsigned char camera_region(const Material* asset)
	{
		if (!asset)
		{
			return 0;
		}

		asset = loaded_material(asset);
		if (is_2d_material(asset) || is_compass_material(asset))
		{
			return 1;
		}

		const auto* stock = find_stock_template(asset);
		return stock ? stock->camera_region : 0;
	}

	unsigned char world_surface_unknown1C(const Material* asset)
	{
		const auto* stock = asset ? find_stock_template(loaded_material(asset)) : nullptr;
		return stock ? stock->world_surface_unknown1C : 63;
	}

	bool world_surface_opaque_depth_merge(const Material* asset)
	{
		if (!asset)
		{
			return false;
		}

		asset = loaded_material(asset);
		const auto* stock = find_stock_template(asset);
		if (!stock || !stock->opaque_depth_merge)
		{
			return false;
		}

		const auto world_blend_vc = is_world_lit_blend_vc_material(asset) && stock->techset == world_blend_vc_donor_techset;
		const auto world_vertex_alpha = uses_world_vertex_alpha_techset(asset, stock->techset)
			|| uses_world_vertex_add_techset(asset, stock->techset);
		return !world_blend_vc && !world_vertex_alpha && converted_sort_key(asset, *stock, world_blend_vc) == 2;
	}

	target::Material* convert(const Material* asset, utils::memory::allocator& allocator)
	{
		if (asset->decalVolumeMaterial)
		{
			return convert_decal_volume(asset, allocator);
		}

		if (is_2d_material(asset) || is_compass_material(asset))
		{
			return convert_2d(asset->name, asset->textureTable[0].image, allocator);
		}

		if (is_scope_ui_stencil_material(asset))
		{
			return convert_scope_ui_stencil(asset, allocator);
		}

		if (!asset->techniqueSet)
		{
			ZONETOOL_WARNING("material \"%s\": the source material is not loaded, it uses a stock template without textures", asset->name);
		}

		warn_dropped_textures(asset);
		const auto textures = get_textures(asset);
		const auto* stock = find_stock_material(asset, textures);
		if (!stock)
		{
			ZONETOOL_WARNING("material \"%s\": no stock IW9 techset for \"%s\"", asset->name,
				asset->techniqueSet && asset->techniqueSet->name ? asset->techniqueSet->name : "");
			return nullptr;
		}

		stock_material masked_flare{};
		if (stock->techset == flare_techset && textures.contains(target::MATERIAL_TEXTURE_LAYER_MASK))
		{
			masked_flare = *stock;
			masked_flare.techset = masked_flare_techset;
			masked_flare.techset_common = common_techsets.contains(masked_flare_techset);
			masked_flare.textures.push_back({target::MATERIAL_TEXTURE_LAYER_MASK, 0, false});
			stock = &masked_flare;
		}

		if (is_smodel_unlit_add_effect(asset) && stock->techset == effect_donor_techset)
		{
			needs_smodel_effect_techset = true;
		}
		else if (is_h1_ocean_material(asset) && stock->techset == h1_ocean_donor_techset)
		{
			if (is_h1_ocean_foam_material(asset))
			{
				needs_h1_ocean_foam_techset = true;
			}
			else
			{
				needs_h1_ocean_techset = true;
			}
		}
		else if (is_world_lit_blend_vc_material(asset) && stock->techset == world_blend_vc_donor_techset)
		{
			needs_world_blend_vc_techset = true;
		}
		else if (uses_world_vertex_add_techset(asset, stock->techset))
		{
			if (is_world_vertex_add_two_sided(asset))
			{
				needs_world_vertex_add_2s_techset = true;
			}
			else
			{
				needs_world_vertex_add_techset = true;
			}
		}
		else if (uses_world_vertex_alpha_techset(asset, stock->techset))
		{
			needs_world_vertex_alpha_techset = true;
		}
		else if (stock->techset_common)
		{
			add_csv_row(target::type_to_string(target::ASSET_TYPE_TECHNIQUE_SET), ","s + target::xhash_name({stock->techset}));
		}
		else
		{
			donor_techsets.emplace(stock->techset);
		}

		return convert(asset, *stock, textures, allocator);
	}

	void dump(Material* asset)
	{
		if (!dumped_materials.emplace(asset->name).second)
		{
			return;
		}

		utils::memory::allocator allocator;
		const auto converted = convert(asset, allocator);
		if (!converted)
		{
			return;
		}

		target::material::dump(converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_MATERIAL), target::xhash_name(converted->name));
	}

	void dump_compass_material(GfxImage* image)
	{
		if (!image || !image->name || !dumped_materials.emplace(image->name).second)
		{
			return;
		}

		utils::memory::allocator allocator;
		const auto result = convert_2d(image->name, image, allocator);
		target::material::dump(result);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_MATERIAL), target::xhash_name(result->name));
	}

	target::Material* dump_sky_material(GfxImage* image, utils::memory::allocator& allocator, const Material* source_sky)
	{
		if (!image || !image->name)
		{
			return nullptr;
		}

		if (dumped_materials.emplace(image->name).second)
		{
			utils::memory::allocator dump_alloc;
			const auto result = dump_alloc.allocate<target::Material>();
			result->name = name(image->name);
			result->contents = 0x2871B6C0;
			result->surfaceFlags = 0x34;
			result->cameraRegion = 0;
			result->sortKey = 3;
			result->unknown16 = 2;
			result->textureAtlasRowCount = 1;
			result->textureAtlasColumnCount = 1;
			result->unknown40[10] = 0x01;
			result->unknown40[23] = 0x03;
			result->unknown58 = 0x30;

			constexpr std::uint64_t sky_techset = 0x0BCEC1A222D7854D;
			result->techniqueSet = dump_alloc.allocate<target::MaterialTechniqueSet>();
			result->techniqueSet->name.value = sky_techset;
			donor_techsets.emplace(sky_techset);

			auto sky_intensity = 128.0f;
			const auto* sky_mat = source_sky ? source_sky : static_cast<const Material*>(db_find_asset(ASSET_TYPE_MATERIAL, ("tw/"s + image->name).data()));
			if (sky_mat)
			{
				if (is_iw7_sky_material(sky_mat))
				{
					gfximage::dump_octahedron_sky(image);
				}

				if (const auto* sky_const = find_constant<vec4_t>(sky_mat, 128))
				{
					sky_intensity = (*sky_const)[0];
				}
				else
				{
					sky_intensity = 1.0f; // iw7_sky has no const[128] and uses 1.0 multiplier
				}
			}

			result->textureCount = 2;
			result->textureTable = dump_alloc.allocate_array<target::MaterialTextureDef>(2);
			result->textureTable[0].index = 0x46;
			result->textureTable[0].image = convert_image(image, dump_alloc);
			result->textureTable[1].index = 0x47;
			result->textureTable[1].image = image_reference(builtin_image("$black"), dump_alloc);

			result->constantCount = 1;
			result->constantTable = dump_alloc.allocate_array<target::MaterialConstantDef>(1);
			result->constantTable[0].index = target::MATERIAL_CONSTANT_SKY;
			result->constantTable[0].literal[0] = sky_intensity;
			const auto mode = 3u;
			std::memcpy(&result->constantTable[0].literal[1], &mode, sizeof(mode));

			target::material::dump(result);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_MATERIAL), target::xhash_name(result->name));
		}

		const auto ref = allocator.allocate<target::Material>();
		ref->name = name(image->name);
		return ref;
	}

	void dump_donor_techsets()
	{
		if (donor_techsets.empty() && !needs_smodel_effect_techset && !needs_h1_ocean_techset
			&& !needs_h1_ocean_foam_techset && !needs_world_blend_vc_techset && !needs_world_vertex_alpha_techset
			&& !needs_world_vertex_add_techset && !needs_world_vertex_add_2s_techset)
		{
			return;
		}

		auto previous_files = game_files::exchange(target::definition().open_files(iw9_folder()));
		const auto _ = gsl::finally([&previous_files] { game_files::set(std::move(previous_files)); });

		{
			const auto database = db_create();
			db_scope scope(*database);
			if (const auto zone = load_iw9_zone(stock_techset_zone))
			{
				dump_zone_donor_techsets(*zone);
			}
		}

		if (!donor_techsets.empty())
		{
			std::vector<const char*> extra_zones;
			for (const auto techset : donor_techsets)
			{
				const auto it = donor_techset_zones.find(techset);
				if (it != donor_techset_zones.end() && std::strcmp(it->second, stock_techset_zone) != 0
					&& std::ranges::find(extra_zones, it->second) == extra_zones.end())
				{
					extra_zones.push_back(it->second);
				}
			}

			for (const auto* extra_zone_name : extra_zones)
			{
				const auto database = db_create();
				db_scope scope(*database);
				if (const auto zone = load_iw9_zone(extra_zone_name))
				{
					dump_zone_donor_techsets(*zone);
				}
			}
		}

		for (const auto techset : donor_techsets)
		{
			ZONETOOL_WARNING("IW9 techset \"%s\" is not in \"%s\"", target::xhash_name({techset}).data(), stock_techset_zone);
		}

		donor_techsets.clear();
	}
}
