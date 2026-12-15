#include <std_include.hpp>

#include "../include.hpp"
#include "comworld.hpp"
#include "gfximage.hpp"
#include "gfxworld.hpp"
#include "material.hpp"
#include "xmodel.hpp"

#include <iw8/xpak.hpp>
#include <iw9/zone/loader.hpp>

#include <formats/image_compress.hpp>
#include <formats/umbra_tome.hpp>

namespace zonetool::iw8::converter::iw9
{
	namespace
	{
		namespace target = zonetool::iw9;

		template <typename T>
		unsigned char* zeroed_bytes(const std::size_t count, utils::memory::allocator& allocator)
		{
			if (!count)
			{
				return nullptr;
			}

			return reinterpret_cast<unsigned char*>(allocator.allocate_array<T>(count));
		}

		template <typename T>
		unsigned char* copied_bytes(const T* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<T>(count);
			std::memcpy(result, source, sizeof(T) * count);
			return reinterpret_cast<unsigned char*>(result);
		}

		template <typename Target, typename Source>
		Target* copied_array(const Source* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			static_assert(sizeof(Target) == sizeof(Source));
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<Target>(count);
			std::memcpy(result, source, sizeof(Target) * count);
			return result;
		}

		unsigned short cluster_count(const GfxSurface& surface)
		{
			return static_cast<unsigned short>((surface.tris.triCount + 63) / 64);
		}

		template <typename T>
		T read_at(const char* data, const std::size_t offset)
		{
			T value;
			std::memcpy(&value, data + offset, sizeof(T));
			return value;
		}

		template <typename T>
		void append(std::vector<char>& data, const T& value)
		{
			const auto bytes = reinterpret_cast<const char*>(&value);
			data.insert(data.end(), bytes, bytes + sizeof(T));
		}

		unsigned int append_indexed_stream(std::vector<char>& data, const GfxWorldDrawVerts& verts, const unsigned int offset,
			const std::size_t source_stride, const std::size_t copy_size, const std::vector<unsigned short>& unique_verts)
		{
			if (!offset || !verts.auxData || unique_verts.empty())
			{
				return 0;
			}

			const auto max_vert = *std::ranges::max_element(unique_verts);
			if (offset + source_stride * (max_vert + 1ull) > verts.auxDataSize)
			{
				return 0;
			}

			const auto result = static_cast<unsigned int>(data.size());
			data.reserve(data.size() + copy_size * unique_verts.size());
			for (const auto index : unique_verts)
			{
				const auto* src = verts.auxData + offset + source_stride * index;
				data.insert(data.end(), src, src + copy_size);
			}

			return result;
		}

		unsigned int append_colors(std::vector<char>& data, const GfxWorldDrawVerts& verts, const GfxWorldSurfData& source,
			const std::vector<unsigned short>& unique_verts)
		{
			if (!source.colorOffset || !verts.auxData || unique_verts.empty())
			{
				return 0;
			}

			const auto stride = std::max(1u, (source.layerCount + 3u) / 4u) * 4ull;
			return append_indexed_stream(data, verts, source.colorOffset, stride, 4, unique_verts);
		}

		float to_block_units(const std::array<float, 3>& position, const gfxworld::zone_vertex_block& block, const int axis)
		{
			return (position[axis] - block.origin[axis]) / block.scale;
		}

		std::uint64_t pack_block_units(const std::array<float, 3>& units)
		{
			std::uint64_t packed = 0;
			for (auto axis = 0; axis < 3; axis++)
			{
				packed |= static_cast<std::uint64_t>(std::clamp(units[axis], 0.0f, 2097151.0f)) << (21 * axis);
			}

			return packed;
		}

		std::uint64_t pack_position(const std::array<float, 3>& position, const gfxworld::zone_vertex_block& block)
		{
			std::array<float, 3> units{};
			for (auto axis = 0; axis < 3; axis++)
			{
				units[axis] = std::round(to_block_units(position, block, axis));
			}

			return pack_block_units(units);
		}

		void build_vertex_block(const GfxWorldDrawVerts& verts, const GfxWorldSurfData& source, const std::vector<unsigned short>& unique_verts,
			gfxworld::zone_vertex_block& block, std::vector<char>& data)
		{
			if (!verts.posData || unique_verts.empty())
			{
				return;
			}

			const auto max_vert = *std::ranges::max_element(unique_verts);
			if (source.xyzOffset + 12ull * (max_vert + 1ull) > verts.posDataSize)
			{
				return;
			}

			std::array<float, 3> mins{}, maxs{};
			for (std::size_t i = 0; i < unique_verts.size(); i++)
			{
				const auto position = read_at<std::array<float, 3>>(verts.posData, source.xyzOffset + 12ull * unique_verts[i]);
				for (auto axis = 0; axis < 3; axis++)
				{
					mins[axis] = i ? std::min(mins[axis], position[axis]) : position[axis];
					maxs[axis] = i ? std::max(maxs[axis], position[axis]) : position[axis];
				}
			}

			auto extent = 0.0f;
			for (auto axis = 0; axis < 3; axis++)
			{
				block.origin[axis] = std::floor(mins[axis]);
				extent = std::max(extent, maxs[axis] - block.origin[axis]);
			}

			block.scale = 1.0f / 128.0f;
			while (extent / block.scale > 2097151.0f)
			{
				block.scale *= 2.0f;
			}

			block.vertex_count = static_cast<unsigned int>(unique_verts.size());
			block.xyz_offset = static_cast<unsigned int>(data.size());
			data.reserve(data.size() + 8ull * unique_verts.size());
			for (const auto index : unique_verts)
			{
				const auto position = read_at<std::array<float, 3>>(verts.posData, source.xyzOffset + 12ull * index);
				append(data, pack_position(position, block));
			}

			const auto layer_count = std::min(source.layerCount, 4u);
			block.tangent_frame_offset = append_indexed_stream(data, verts, source.tangentFrameOffset, 4, 4, unique_verts);
			block.lmap_coord_offset = append_indexed_stream(data, verts, source.lmapCoordOffset, 8, 8, unique_verts);
			block.color_offset = append_colors(data, verts, source, unique_verts);
			block.tex_coord_offset = layer_count
				? append_indexed_stream(data, verts, source.texCoordOffset, 8ull * source.layerCount, 8ull * layer_count, unique_verts)
				: 0;
			for (auto layer = 0u; layer + 1 < layer_count && layer < std::size(block.normal_transform_offset); layer++)
			{
				block.normal_transform_offset[layer] = append_indexed_stream(data, verts, source.normalTransformOffset[layer], 4, 4, unique_verts);
			}

			block.valid = true;
		}

		target::GfxWorldTriCluster build_tri_cluster(const GfxWorldDrawVerts& verts, const GfxSurface& surface, const GfxWorldSurfData& source,
			const gfxworld::zone_vertex_block& block, const unsigned int first_tri, const unsigned int tri_count)
		{
			target::GfxWorldTriCluster cluster{};
			cluster.cone = 0xE0080200;
			cluster.unknown14 = -std::numeric_limits<float>::max();
			cluster.unknown18 = -std::numeric_limits<float>::max();

			cluster.triOffset = static_cast<unsigned short>(first_tri);
			cluster.triCount = static_cast<unsigned short>(tri_count);

			const auto first_index = surface.tris.baseIndex + 3ull * first_tri;
			if (!block.valid || !verts.posData || !verts.indices || first_index + 3ull * tri_count > verts.indexCount)
			{
				return cluster;
			}

			std::array<float, 3> mins{}, maxs{};
			auto have_pos = false;
			for (auto i = 0u; i < 3 * tri_count; i++)
			{
				const auto index = verts.indices[first_index + i];
				if (source.xyzOffset + 12ull * (index + 1ull) > verts.posDataSize)
				{
					continue;
				}

				const auto position = read_at<std::array<float, 3>>(verts.posData, source.xyzOffset + 12ull * index);
				for (auto axis = 0; axis < 3; axis++)
				{
					mins[axis] = have_pos ? std::min(mins[axis], position[axis]) : position[axis];
					maxs[axis] = have_pos ? std::max(maxs[axis], position[axis]) : position[axis];
				}

				have_pos = true;
			}

			if (have_pos)
			{
				std::array<float, 3> lower{}, upper{};
				for (auto axis = 0; axis < 3; axis++)
				{
					lower[axis] = std::floor(to_block_units(mins, block, axis));
					upper[axis] = std::ceil(to_block_units(maxs, block, axis));
				}

				cluster.mins = pack_block_units(lower);
				cluster.maxs = pack_block_units(upper);
			}

			return cluster;
		}

		gfxworld::zone_geometry build_zone_geometry(const GfxWorld* world, const unsigned int zone_index, const GfxWorldDrawVerts& verts)
		{
			const auto& surfaces = world->surfaces;

			gfxworld::zone_geometry geometry;
			geometry.data.resize(4);
			geometry.blocks.resize(surfaces.count);
			if (verts.indices && verts.indexCount)
			{
				geometry.indices.assign(verts.indices, verts.indices + verts.indexCount);
			}

			std::vector<int> remap(65536, -1);
			std::vector<unsigned short> unique_verts;
			for (auto i = 0u; i < surfaces.count; i++)
			{
				const auto& surface = surfaces.surfaces[i];
				if (surface.transientZone != zone_index)
				{
					continue;
				}

				const auto valid = surface.surfDataIndex < surfaces.surfDataCount
					&& surfaces.surfData[surface.surfDataIndex].transientZone == zone_index;
				if (valid && surface.tris.triCount && verts.indices
					&& surface.tris.baseIndex + 3ull * surface.tris.triCount <= verts.indexCount)
				{
					unique_verts.clear();
					const auto index_count = 3u * surface.tris.triCount;
					for (auto k = 0u; k < index_count; k++)
					{
						const auto orig = verts.indices[surface.tris.baseIndex + k];
						auto mapped = remap[orig];
						if (mapped < 0)
						{
							mapped = static_cast<int>(unique_verts.size());
							remap[orig] = mapped;
							unique_verts.push_back(orig);
						}

						geometry.indices[surface.tris.baseIndex + k] = static_cast<unsigned short>(mapped);
					}

					build_vertex_block(verts, surfaces.surfData[surface.surfDataIndex], unique_verts, geometry.blocks[i], geometry.data);
					for (const auto orig : unique_verts)
					{
						remap[orig] = -1;
					}
				}

				const auto& block = geometry.blocks[i];
				const auto& source = surfaces.surfData[valid ? surface.surfDataIndex : 0];
				for (auto tri = 0u; tri < surface.tris.triCount; tri += 64)
				{
					geometry.clusters.emplace_back(build_tri_cluster(verts, surface, source, block, tri, std::min<unsigned int>(64, surface.tris.triCount - tri)));
				}
			}

			return geometry;
		}

		using transient_zone_list = std::array<const GfxWorldTransientZone*, 1536>;

		void rebase_vertex_block(gfxworld::zone_vertex_block& block, const unsigned int data_base)
		{
			const auto rebase = [&](unsigned int& offset)
			{
				offset += offset ? data_base : 0;
			};

			rebase(block.xyz_offset);
			rebase(block.tangent_frame_offset);
			rebase(block.lmap_coord_offset);
			rebase(block.color_offset);
			rebase(block.tex_coord_offset);
			for (auto& offset : block.normal_transform_offset)
			{
				rebase(offset);
			}
		}

		gfxworld::zone_geometry build_world_geometry(const GfxWorld* world, const transient_zone_list& zones)
		{
			const auto& surfaces = world->surfaces;

			gfxworld::zone_geometry merged;
			merged.data.resize(4);
			merged.blocks.resize(surfaces.count);
			merged.base_indices.resize(surfaces.count);
			merged.first_clusters.resize(surfaces.count);
			for (auto i = 0u; i < surfaces.count; i++)
			{
				merged.base_indices[i] = surfaces.surfaces[i].tris.baseIndex;
			}

			for (auto zone_index = 0u; zone_index < zones.size(); zone_index++)
			{
				if (!zones[zone_index])
				{
					continue;
				}

				const auto zone = build_zone_geometry(world, zone_index, zones[zone_index]->drawVerts);
				merged.data.resize(4 + ((merged.data.size() - 4 + 15) & ~15ull));

				const auto data_base = static_cast<unsigned int>(merged.data.size() - 4);
				const auto index_base = static_cast<unsigned int>(merged.indices.size());
				auto next_cluster = static_cast<unsigned int>(merged.clusters.size());
				merged.data.insert(merged.data.end(), zone.data.begin() + 4, zone.data.end());
				merged.indices.insert(merged.indices.end(), zone.indices.begin(), zone.indices.end());
				merged.clusters.insert(merged.clusters.end(), zone.clusters.begin(), zone.clusters.end());

				for (auto i = 0u; i < surfaces.count; i++)
				{
					const auto& surface = surfaces.surfaces[i];
					if (surface.transientZone != zone_index)
					{
						continue;
					}

					merged.base_indices[i] = surface.tris.baseIndex + index_base;
					merged.first_clusters[i] = next_cluster;
					next_cluster += cluster_count(surface);

					merged.blocks[i] = zone.blocks[i];
					if (merged.blocks[i].valid)
					{
						rebase_vertex_block(merged.blocks[i], data_base);
					}
				}
			}

			return merged;
		}

		std::vector<unsigned int> static_model_volume_bases(const transient_zone_list& zones)
		{
			std::vector<unsigned int> bases(zones.size());
			auto count = 0u;
			for (auto i = 0u; i < zones.size(); i++)
			{
				bases[i] = count;
				if (zones[i])
				{
					count += zones[i]->gpuLightGrid.staticModelVolumeCount;
				}
			}

			return bases;
		}

		target::XHash image_name(const char* name)
		{
			return std::string_view(name).find('*') != std::string_view::npos ? target::xhash(name) : target::xhash_named(name);
		}

		target::GfxImage* image_reference(GfxImage* image, utils::memory::allocator& allocator)
		{
			if (!image)
			{
				return nullptr;
			}

			gfximage::dump(image);
			const auto result = allocator.allocate<target::GfxImage>();
			result->name = image_name(image->name);
			return result;
		}

		bool is_world_transient_zone_name(const std::string_view map, const std::string_view zone_name)
		{
			return zone_name == map || (zone_name.size() > map.size() + 1 && zone_name.starts_with(map) && zone_name[map.size()] == '_');
		}

		transient_zone_list resolve_transient_zones(const GfxWorld* asset)
		{
			transient_zone_list zones{};
			for (auto i = 0u; i < std::size(asset->draw.transientZones) && i < zones.size(); i++)
			{
				zones[i] = asset->draw.transientZones[i];
			}

			const auto map = map_name(asset->name);
			db_enum_assets(ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE, [&](void* header)
			{
				const auto* zone = static_cast<const GfxWorldTransientZone*>(header);
				if (zone && zone->name && zone->transientZoneIndex < zones.size() && !zones[zone->transientZoneIndex]
					&& is_world_transient_zone_name(map, zone->name))
				{
					zones[zone->transientZoneIndex] = zone;
				}
			});

			return zones;
		}

		void add_bounds(const Bounds& bounds, vec3_t& mins, vec3_t& maxs)
		{
			for (auto i = 0; i < 3; i++)
			{
				mins[i] = std::min(mins[i], bounds.midPoint[i] - bounds.halfSize[i]);
				maxs[i] = std::max(maxs[i], bounds.midPoint[i] + bounds.halfSize[i]);
			}
		}

		void convert_bounds(const GfxWorld* asset, target::GfxWorld* result)
		{
			std::memcpy(&result->bounds, &asset->bounds, sizeof(result->bounds));

			vec3_t mins{};
			vec3_t maxs{};
			for (auto i = 0; i < 3; i++)
			{
				mins[i] = std::numeric_limits<float>::max();
				maxs[i] = std::numeric_limits<float>::lowest();
			}

			auto shadow_surface_count = 0u;
			for (auto i = 0u; i < asset->surfaces.count; i++)
			{
				const auto& surface = asset->surfaces.surfaces[i];
				const auto material = surface.material;
				const auto& surf_bounds = asset->surfaces.surfaceBounds[i].bounds;
				if ((surface.flags & GFX_SURFACE_CASTS_SUN_SHADOW) != 0
					&& (!material || (material->surfaceFlags & SURFACE_FLAG_SKY) == 0)
					&& surf_bounds.halfSize[0] <= 32768.0f && surf_bounds.halfSize[1] <= 32768.0f)
				{
					add_bounds(surf_bounds, mins, maxs);
					shadow_surface_count++;
				}
			}

			if (!shadow_surface_count)
			{
				for (auto i = 0u; i < asset->surfaces.count; i++)
				{
					const auto material = asset->surfaces.surfaces[i].material;
					const auto& surf_bounds = asset->surfaces.surfaceBounds[i].bounds;
					if ((!material || (material->surfaceFlags & SURFACE_FLAG_SKY) == 0)
						&& surf_bounds.halfSize[0] <= 32768.0f && surf_bounds.halfSize[1] <= 32768.0f)
					{
						add_bounds(surf_bounds, mins, maxs);
					}
				}
			}

			vec3_t brush_mins{};
			vec3_t brush_maxs{};
			std::memcpy(brush_mins, mins, sizeof(brush_mins));
			std::memcpy(brush_maxs, maxs, sizeof(brush_maxs));

			auto clipped = 0u;
			for (auto i = 0u; i < asset->smodels.collectionCount; i++)
			{
				if ((asset->smodels.collections[i].flags & target::STATIC_MODEL_COLLECTION_FLAG_UNKNOWN_80) != 0)
				{
					continue;
				}

				const auto& bounds = asset->smodels.collectionBounds[i];
				auto outside = false;
				for (auto j = 0; j < 3; j++)
				{
					const auto low = std::max(bounds.midPoint[j] - bounds.halfSize[j], brush_mins[j]);
					const auto high = std::min(bounds.midPoint[j] + bounds.halfSize[j], brush_maxs[j]);
					outside |= low != bounds.midPoint[j] - bounds.halfSize[j] || high != bounds.midPoint[j] + bounds.halfSize[j];
					mins[j] = std::min(mins[j], low);
					maxs[j] = std::max(maxs[j], high);
				}
				clipped += outside;
			}

			if (clipped)
			{
				ZONETOOL_INFO("%u static model collections are clipped to the brush bounds for the sun shadow range", clipped);
			}

			for (auto i = 0; i < 3; i++)
			{
				result->unknown3C.midPoint[i] = (mins[i] + maxs[i]) * 0.5f;
				result->unknown3C.halfSize[i] = (maxs[i] - mins[i]) * 0.5f;
			}
		}

		unsigned int world_surface_count(const GfxWorld* asset)
		{
			return asset->modelCount ? asset->models[0].startSurfIndex + asset->models[0].surfaceCount : asset->surfaces.count;
		}

		gfxworld::surface_order order_surfaces(const GfxWorld* asset)
		{
			const auto count = asset->surfaces.count;
			gfxworld::surface_order order;
			order.source_index.resize(count);
			std::iota(order.source_index.begin(), order.source_index.end(), 0u);

			std::unordered_map<const Material*, bool> trans_materials;
			const auto is_opaque = [&](const unsigned int index)
			{
				const auto* material = asset->surfaces.surfaces[index].material;
				const auto [entry, inserted] = trans_materials.try_emplace(material, false);
				if (inserted && material)
				{
					entry->second = material::camera_region(material) == 1;
				}

				return !entry->second;
			};

			const auto world_end = order.source_index.begin() + world_surface_count(asset);
			order.trans_begin = static_cast<unsigned int>(std::stable_partition(order.source_index.begin(), world_end, is_opaque) - order.source_index.begin());

			order.target_index.resize(count);
			for (auto i = 0u; i < count; i++)
			{
				order.target_index[order.source_index[i]] = i;
			}

			return order;
		}

		void convert_surfaces(const GfxWorld* asset, const gfxworld::surface_order& order, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto& source = asset->surfaces;
			auto& surfaces = result->surfaces;
			const auto count = source.count;

			std::vector<Material*> materials;
			std::unordered_map<const Material*, unsigned int> material_indices;
			for (auto i = 0u; i < count; i++)
			{
				const auto material = source.surfaces[order.source_index[i]].material;
				if (material_indices.emplace(material, static_cast<unsigned int>(materials.size())).second)
				{
					materials.emplace_back(material);
				}
			}

			const auto opaque_end = std::stable_partition(materials.begin(), materials.end(), material::world_surface_opaque_depth_merge);
			const auto opaque_material_count = static_cast<unsigned int>(opaque_end - materials.begin());
			material_indices.clear();
			for (auto i = 0u; i < materials.size(); i++)
			{
				material_indices.emplace(materials[i], i);
			}

			std::vector<unsigned char> material_unknown1C(materials.size());
			std::ranges::transform(materials, material_unknown1C.begin(), material::world_surface_unknown1C);

			surfaces.unknown0 = count;
			surfaces.unknown4 = world_surface_count(asset);
			surfaces.unknown8 = count;
			surfaces.unknownC = static_cast<unsigned int>(materials.size());
			surfaces.unknown14 = 0;
			surfaces.unknown18 = opaque_material_count;
			surfaces.unknown1C = surfaces.unknownC;
			surfaces.unknown20 = 0;
			surfaces.litOpaqueSurfsBegin = 0;
			surfaces.litOpaqueSurfsEnd = order.trans_begin; // 0x2205911
			surfaces.unknown2C = order.trans_begin; // 0x4b917e0
			std::fill(std::begin(surfaces.unknown30), std::end(surfaces.unknown30), surfaces.unknown4);
			surfaces.unknown50 = count;

			const auto records = allocator.allocate_array<target::GfxWorldSurface>(count);
			const auto indices = allocator.allocate_array<unsigned int>(count);
			const auto bounds = allocator.allocate_array<Bounds>(count);
			const auto zones = allocator.allocate_array<unsigned short>(count);
			const auto quantization = allocator.allocate_array<vec4_t>(count);
			const auto draw_data = allocator.allocate_array<target::GfxWorldUgbSurfData>(count);

			const auto resolved_zones = resolve_transient_zones(asset);
			const auto geometry = build_world_geometry(asset, resolved_zones);
			auto lost = 0u;
			for (auto i = 0u; i < count; i++)
			{
				const auto source_index = order.source_index[i];
				const auto& surface = source.surfaces[source_index];
				auto& record = records[i];
				record.baseIndex = geometry.base_indices[source_index];
				record.firstCluster = geometry.first_clusters[source_index];
				record.ugbIndex = i;
				record.materialIndex = material_indices[surface.material];
				record.triCount = surface.tris.triCount;
				record.clusterCount = cluster_count(surface);
				record.vertexCount = surface.tris.vertexCount;
				record.unknown1C = material_unknown1C[record.materialIndex];
				const auto is_sky = surface.material && (surface.material->surfaceFlags & SURFACE_FLAG_SKY) != 0;
				record.flags = is_sky ? static_cast<unsigned char>(surface.flags & ~1u) : surface.flags;
				record.unknown1E = 0xFFFF;

				indices[i] = i;
				bounds[i] = source.surfaceBounds[source_index].bounds;

				auto& data = draw_data[i];
				data.unknown14 = 0xFFFF;
				data.unknown18 = is_sky ? 0x1FE : surface.lightmapIndex; // TODO: stock values 0 to 6 and 0x1FE

				const auto zone = surface.transientZone < resolved_zones.size() ? resolved_zones[surface.transientZone] : nullptr;
				if (!zone || surface.surfDataIndex >= source.surfDataCount)
				{
					lost++;
					continue;
				}

				const auto& block = geometry.blocks[source_index];
				if (!block.valid)
				{
					lost++;
					continue;
				}

				record.vertexCount = static_cast<unsigned short>(block.vertex_count);
				record.xyzOffset = block.xyz_offset;
				std::memcpy(data.xyzOrigin, block.origin, sizeof(data.xyzOrigin));
				data.xyzScale = block.scale;
				data.layerCount = std::min(source.surfData[surface.surfDataIndex].layerCount, 4u);
				data.vertexCount = block.vertex_count;
				data.xyzOffset = block.xyz_offset;
				data.tangentFrameOffset = block.tangent_frame_offset;
				data.lmapCoordOffset = block.lmap_coord_offset;
				data.colorOffset = block.color_offset;
				data.texCoordOffset = block.tex_coord_offset;
				std::memcpy(data.normalTransformOffset, block.normal_transform_offset, sizeof(data.normalTransformOffset));
				std::memcpy(quantization[i], &data, sizeof(vec4_t));
			}

			if (lost)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u of %u surfaces have no vertex data", asset->name, lost, count);
			}

			surfaces.unknown60 = reinterpret_cast<unsigned char*>(indices);
			surfaces.unknown68 = reinterpret_cast<unsigned char*>(records);
			surfaces.unknown78 = reinterpret_cast<unsigned char*>(bounds);
			surfaces.unknown88 = reinterpret_cast<unsigned char*>(zones);
			surfaces.unknownA0 = reinterpret_cast<unsigned char*>(draw_data);
			surfaces.unknownA8 = reinterpret_cast<unsigned char*>(quantization);
			surfaces.unknownB8 = zeroed_bytes<char>(0x80 * count, allocator);
			surfaces.unknownC0 = zeroed_bytes<char>(0xC * count, allocator);

			surfaces.unknown90 = allocator.allocate_array<target::Material*>(materials.size());
			const auto material_flags = allocator.allocate_array<unsigned int>(materials.size());
			for (auto i = 0u; i < materials.size(); i++)
			{
				surfaces.unknown90[i] = material::reference(materials[i], allocator);
				material_flags[i] = 0xFFFFFFFF;
			}

			surfaces.unknown98 = zeroed_bytes<unsigned int>(materials.size(), allocator);
			surfaces.unknown138 = reinterpret_cast<unsigned char*>(material_flags);

			surfaces.unknown10 = asset->modelCount;
			surfaces.unknown58 = allocator.allocate_array<target::GfxWorldSurfaceGroup>(asset->modelCount);
			for (auto i = 0; i < asset->modelCount; i++)
			{
				const auto& model = asset->models[i];
				auto& group = surfaces.unknown58[i];
				std::memcpy(group.bounds.midPoint, model.bounds.midPoint, sizeof(group.bounds.midPoint));
				std::memcpy(group.bounds.halfSize, model.bounds.halfSize, sizeof(group.bounds.halfSize));
				group.startSurfIndex = model.startSurfIndex;
				group.endSurfIndex = model.startSurfIndex + model.surfaceCount;
			}

			auto& buffers = surfaces.unknownD0; // brush model texel density (0x36d33e4, 0x36cfa20)
			buffers.unknown8 = surfaces.unknown0 - surfaces.unknown4;
			buffers.unknownC = 1;
			buffers.unknown20 = zeroed_bytes<unsigned int>(buffers.unknown8, allocator);
			buffers.unknown28 = zeroed_bytes<float>(buffers.unknownC, allocator);

			ZONETOOL_WARNING("gfxworld \"%s\": the surface buffers are not converted", asset->name);
		}

		void convert_static_model_expansion(const GfxStaticModelExpansion& source, target::GfxWorldStaticModelExpansion& result)
		{
			result.firstStaticModelSurfaceIndex = source.firstStaticModelSurfaceIndex;
			result.numLods = static_cast<unsigned char>(source.numLods << 4);
			result.numSurfs = source.numSurfs;
			std::memcpy(&result.modelBounds, &source.modelBounds, sizeof(result.modelBounds));
			std::memcpy(result.lodInfo, source.lodInfo, sizeof(result.lodInfo));

			result.lodDist[0] = 0.0f;
			for (auto i = 0u; i < source.numLods && i < std::size(source.lodDist); i++)
			{
				result.lodDist[i + 1] = source.lodDist[i];
			}
		}

		void convert_static_models(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto& source = asset->smodels;
			auto& smodels = result->smodels;

			smodels.unknown0 = source.surfaceCount;
			smodels.unknown4 = source.modelCount;
			smodels.unknown8 = source.collectionCount;
			smodels.unknownC = source.instanceCount;
			smodels.unknown18 = source.lmapTransformsCount;
			smodels.unknown1C = source.materialCount;

			smodels.unknown50 = copied_bytes(source.surfaces, source.surfaceCount, allocator);

			smodels.unknown58 = allocator.allocate_array<target::GfxWorldStaticModelInst>(source.modelCount);
			for (auto i = 0u; i < source.modelCount; i++)
			{
				smodels.unknown58[i].unknown0 = xmodel::reference(source.models[i].model, allocator);
				smodels.unknown58[i].unknown8[0] = static_cast<char>(source.models[i].flags & ~target::STATIC_MODEL_FLAG_UNKNOWN_10); // TODO: needs smodels.unknown20..28 (0x2ede850)
			}

			auto queued_collections = 0u;
			const auto collections = allocator.allocate_array<target::GfxStaticModelCollection>(source.collectionCount);
			for (auto i = 0u; i < source.collectionCount; i++)
			{
				std::memcpy(&collections[i], &source.collections[i], sizeof(collections[i]));
				if (collections[i].instanceCount)
				{
					collections[i].pad = static_cast<char>(source.instanceFlags[collections[i].firstInstance]); // lod scale index (0x4b95d90)
				}
				queued_collections += (collections[i].flags & target::STATIC_MODEL_COLLECTION_FLAG_UNKNOWN_40) != 0;
				collections[i].flags &= ~target::STATIC_MODEL_COLLECTION_FLAG_UNKNOWN_40;
				collections[i].transientGfxWorldPlaced = 0;
			}
			smodels.unknown68 = reinterpret_cast<unsigned char*>(collections);

			if (queued_collections)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u static model collections lose the flag 0x40", asset->name, queued_collections);
			}
			smodels.unknown80 = copied_bytes(source.instanceFlags, source.instanceCount, allocator);
			smodels.unknown88 = copied_bytes(source.collectionBounds, source.collectionCount, allocator);

			smodels.unknown90 = allocator.allocate_array<target::Material*>(source.materialCount);
			for (auto i = 0u; i < source.materialCount; i++)
			{
				smodels.unknown90[i] = material::reference(source.materials[i], allocator);
			}

			const auto volume_bases = static_model_volume_bases(resolve_transient_zones(asset));
			const auto indirection = copied_array<target::GfxModelStaticIndirection>(source.modelStaticIndirection, source.instanceCount, allocator);
			for (auto i = 0u; indirection && i < source.instanceCount; i++)
			{
				auto& entry = indirection[i];
				if (entry.lightingInstanceIndirection != 0xFFFFFFFF && entry.worldTransient < volume_bases.size())
				{
					entry.lightingInstanceIndirection += volume_bases[entry.worldTransient];
				}
				entry.worldTransient = 0;
			}
			smodels.unknown98 = reinterpret_cast<unsigned char*>(indirection);

			const auto instances = allocator.allocate_array<target::GfxWorldSModelInstanceData>(source.instanceCount);
			for (auto i = 0u; i < source.instanceCount; i++)
			{
				const auto& instance = source.smodelInstanceData[i];
				std::memcpy(instances[i].translation, instance.translation, sizeof(instances[i].translation));
				std::memcpy(instances[i].orientation, instance.orientation, sizeof(instances[i].orientation));
				instances[i].scale = half_float::float_to_half(instance.scale);
			}
			smodels.unknownA8 = reinterpret_cast<unsigned char*>(instances);

			smodels.unknownB8 = copied_bytes(source.lmapTransforms, source.lmapTransformsCount, allocator);
			smodels.unknownC8 = copied_bytes(source.smodelSurfData, source.surfaceCount, allocator);

			const auto expansions = allocator.allocate_array<target::GfxWorldStaticModelExpansion>(source.modelCount);
			for (auto i = 0u; i < source.modelCount; i++)
			{
				convert_static_model_expansion(source.smodelExpansionData[i], expansions[i]);
			}
			smodels.unknownF8 = reinterpret_cast<unsigned char*>(expansions);

			smodels.unknown108 = copied_bytes(source.smodelSurfMatIndirection, source.surfaceCount, allocator);
			smodels.unknown120 = copied_bytes(source.smodelSurfUGBIndirection, source.surfaceCount, allocator);

			if (source.clutterCollectionCount)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u clutter collections are not converted, they need an IW9 terrain asset", asset->name, source.clutterCollectionCount);
			}

			if (source.splinedModelInstanceCount || source.clutterTintCount)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u splined models and %u clutter tints are not converted", asset->name,
					source.splinedModelInstanceCount, source.clutterTintCount);
			}
		}

		void convert_aabb_tree(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			auto& planes = result->dpvsPlanes;
			const auto surface_count = result->surfaces.unknown4;
			const auto smodel_count = std::min(result->smodels.unknown8, 0xFFFFu);

			const auto root = allocator.allocate<target::GfxWorldAabbNode>();
			std::memcpy(&root->bounds, &asset->bounds, sizeof(root->bounds));
			root->startSurfIndex = 0;
			root->endSurfIndex = surface_count;
			root->startSmodelIndex = 0;
			root->endSmodelIndex = static_cast<unsigned short>(smodel_count);

			const auto surface_indices = allocator.allocate_array<unsigned int>(surface_count);
			for (auto i = 0u; i < surface_count; i++)
			{
				surface_indices[i] = i;
			}

			const auto smodel_indices = allocator.allocate_array<unsigned short>(smodel_count);
			for (auto i = 0u; i < smodel_count; i++)
			{
				smodel_indices[i] = static_cast<unsigned short>(i);
			}

			planes.unknown10Count = 1; // 0x4c0b9dc
			planes.unknown18Count = surface_count;
			planes.unknown20Count = smodel_count;
			planes.unknown10 = root;
			planes.unknown18 = surface_indices;
			planes.unknown20 = smodel_indices;
		}

		unsigned int* remap_surface_indices(const unsigned int* indices, const unsigned int count, const gfxworld::surface_order& order, utils::memory::allocator& allocator)
		{
			if (!indices || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<unsigned int>(count);
			for (auto i = 0u; i < count; i++)
			{
				result[i] = indices[i] < order.target_index.size() ? order.target_index[indices[i]] : indices[i];
			}

			return result;
		}

		void convert_lights(const GfxWorld* asset, const gfxworld::surface_order& order, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			auto& cells = result->unknown1540;
			cells.lastSunPrimaryLightIndex = asset->lastSunPrimaryLightIndex;
			cells.primaryLightCount = asset->primaryLightCount;
			cells.firstMutablePrimaryLight = asset->firstMutablePrimaryLight;
			cells.mutablePrimaryLightCount = asset->mutablePrimaryLightCount;
			cells.firstStaticScriptablesPrimaryLight = asset->firstStaticScriptablesPrimaryLight;
			cells.staticScriptablesPrimaryLightCount = asset->staticScriptablesPrimaryLightCount;
			cells.firstStaticScriptablePrimaryLight = asset->firstStaticScriptablePrimaryLight;
			cells.staticScriptablePrimaryLightCount = asset->staticScriptablePrimaryLightCount;
			cells.firstMovingScriptablePrimaryLight = asset->firstMovingScriptablePrimaryLight;
			cells.movingScriptablePrimaryLightCount = asset->movingScriptablePrimaryLightCount;
			cells.staticSpotOmniPrimaryLightCountAligned = asset->staticSpotOmniPrimaryLightCountAligned;
			cells.shadowBitsArrayPitch = asset->shadowBitsArrayPitch;
			result->unknown20 = asset->lastSunPrimaryLightIndex;

			result->unknown2328 = allocator.allocate_array<target::GfxWorldUnknown2328>(asset->primaryLightCount);
			for (auto i = 0u; asset->shadowGeomOptimized && i < asset->primaryLightCount; i++)
			{
				const auto& geometry = asset->shadowGeomOptimized[i];
				auto& entry = result->unknown2328[i];
				entry.unknown0 = geometry.smodelCount;
				entry.unknown2 = geometry.surfaceCount;
				entry.unknown8 = copied_bytes(geometry.smodelIndex, geometry.smodelCount, allocator);
				entry.unknown10 = reinterpret_cast<unsigned char*>(remap_surface_indices(geometry.sortedSurfIndex, geometry.surfaceCount, order, allocator));
			}
		}

		float probe_radiance_scale(const GfxWorldReflectionProbeData& source, const unsigned int probe_index)
		{
			const auto count = source.reflectionProbeCount;
			if (!source.reflectionProbeSH || probe_index >= count)
			{
				return 1.0f;
			}

			const auto red = source.reflectionProbeSH[count + probe_index].coeffs[0];
			const auto green = source.reflectionProbeSH[2 * count + probe_index].coeffs[0];
			const auto blue = source.reflectionProbeSH[3 * count + probe_index].coeffs[0];
			return 0.282095f * (0.2126f * red + 0.7152f * green + 0.0722f * blue);
		}

		std::vector<unsigned short> order_probe_instances(const GfxWorldReflectionProbeData& source)
		{
			const auto instance_count = source.reflectionProbeInstanceCount;
			std::vector<unsigned short> ordered_instances;
			ordered_instances.reserve(instance_count);
			std::vector<bool> emitted(instance_count, false);

			for (auto i = 0u; source.reflectionProbes && i < source.reflectionProbeCount; i++)
			{
				const auto& probe = source.reflectionProbes[i];
				for (auto j = 0u; probe.probeInstances && j < probe.probeInstanceCount; j++)
				{
					const auto index = probe.probeInstances[j];
					if (index < instance_count)
					{
						ordered_instances.push_back(index);
						emitted[index] = true;
					}
				}
			}

			for (auto i = 0u; i < instance_count; i++)
			{
				if (!emitted[i])
				{
					ordered_instances.push_back(static_cast<unsigned short>(i));
				}
			}

			return ordered_instances;
		}

		void convert_reflection_probes(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto& source = asset->draw.reflectionProbeData;
			auto& probes = result->reflectionProbes;
			const auto probe_count = source.reflectionProbeCount;
			const auto instance_count = source.reflectionProbeInstanceCount;

			const auto array_image = source.reflectionProbeArrayImage_octahedron
				? source.reflectionProbeArrayImage_octahedron
				: source.reflectionProbeArrayImage;
			if (const auto image = image_reference(array_image, allocator))
			{
				probes.unknown20 = 1;
				probes.unknown28 = allocator.allocate_array<target::GfxImage*>(1);
				probes.unknown28[0] = image;
			}

			if (!probe_count)
			{
				return;
			}

			const auto out_probes = allocator.allocate_array<target::GfxWorldReflectionProbe>(probe_count);
			const auto ordered_instances = order_probe_instances(source);
			auto first_instance = 0u;

			for (auto i = 0u; i < probe_count; i++)
			{
				auto& out = out_probes[i];
				out.probeRelightingIndex = 0xFFFF; // 0x4dd4725
				out.probeImageIndirection = 0xFFF00000u | i;

				if (!source.reflectionProbes)
				{
					continue;
				}

				const auto& in = source.reflectionProbes[i];
				std::memcpy(out.origin, in.origin, sizeof(out.origin));
				std::memcpy(out.angles, in.angles, sizeof(out.angles));
				out.startInstance = static_cast<unsigned short>(first_instance);

				for (auto j = 0u; in.probeInstances && j < in.probeInstanceCount; j++)
				{
					first_instance += in.probeInstances[j] < instance_count;
				}

				out.endInstance = static_cast<unsigned short>(first_instance);
			}

			const auto out_instance_count = source.reflectionProbeInstances ? static_cast<unsigned int>(ordered_instances.size()) : 0u;
			const auto out_instances = out_instance_count
				? allocator.allocate_array<target::GfxWorldReflectionProbeInstance>(out_instance_count)
				: nullptr;

			for (auto i = 0u; i < out_instance_count; i++)
			{
				const auto& in = source.reflectionProbeInstances[ordered_instances[i]];
				auto& out = out_instances[i];
				std::memcpy(out.probePosition, in.probePosition, sizeof(out.probePosition));
				out.probeImageIndex = in.probeImageIndex;
				out.lodLevel = in.lodLevel;
				out.flags = in.flags;
				std::memcpy(out.probeRotation, in.probeRotation, sizeof(out.probeRotation));
				std::memcpy(&out.volumeObb, &in.volumeObb, sizeof(out.volumeObb));
				out.priority = in.priority;
				std::memcpy(out.feather, in.feather, sizeof(out.feather));
				std::memcpy(out.expandProjectionNeg, in.expandProjectionNeg, sizeof(out.expandProjectionNeg));
				std::memcpy(out.expandProjectionPos, in.expandProjectionPos, sizeof(out.expandProjectionPos));
				out.radianceScale = probe_radiance_scale(source, in.probeImageIndex);
				if (probe_count <= 4 || std::max(out.volumeObb.halfSize[0], out.volumeObb.halfSize[1]) >= 2000.0f)
				{
					out.flags |= target::REFLECTION_PROBE_INSTANCE_NO_PARALLAX;
				}
				if (out.radianceScale <= 0.0f)
				{
					out.flags |= target::REFLECTION_PROBE_INSTANCE_NO_PARALLAX;
					out.radianceScale = std::numeric_limits<float>::max(); // diffuse clamp only
				}
			}

			probes.unknown4 = probe_count;
			probes.unknown18 = out_probes;
			probes.unknown68 = out_instance_count;
			probes.unknown70 = out_instances;
			probes.unknown88 = source.reflectionProbeSH
				? copied_bytes(source.reflectionProbeSH, 4 * probe_count, allocator)
				: zeroed_bytes<unsigned char>(0x90 * probe_count, allocator);
		}

		void convert_heightfields(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			if (asset->heightfieldCount > 0 && asset->heightfields)
			{
				const auto count = static_cast<unsigned int>(asset->heightfieldCount);
				const auto entries = allocator.allocate_array<target::GfxWorldUnknown1A70>(count);
				for (auto i = 0u; i < count; i++)
				{
					const auto& in = asset->heightfields[i];
					auto& out = entries[i];
					std::memcpy(&out.bounds, &in.bounds, sizeof(out.bounds));
					std::memcpy(out.lookupMatrix, in.lookupMatrix, sizeof(out.lookupMatrix));
					out.unknown58 = image_reference(in.image, allocator);
				}

				result->unknown1A68 = count; // 0x4e55f4d
				result->unknown1A70 = entries;
				return;
			}

			const auto entry = allocator.allocate<target::GfxWorldUnknown1A70>();
			std::memcpy(&entry->bounds, &asset->bounds, sizeof(entry->bounds));
			std::memcpy(entry->lookupMatrix, asset->outdoorLookupMatrix, sizeof(entry->lookupMatrix));
			entry->unknown58 = image_reference(asset->outdoorImage, allocator);

			result->unknown1A68 = 1;
			result->unknown1A70 = entry;
		}

		void convert_voxel_trees(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			if (asset->voxelTreeCount <= 0 || !asset->voxelTree)
			{
				return;
			}

			const auto count = static_cast<unsigned int>(asset->voxelTreeCount);
			const auto entries = allocator.allocate_array<target::GfxWorldUnknown1A60>(count);
			for (auto i = 0u; i < count; i++)
			{
				const auto& in = asset->voxelTree[i];
				auto& out = entries[i];
				std::memcpy(out.unknown0, &in.zoneBound, sizeof(out.unknown0));
				out.topDownViewNodeCount = in.voxelTopDownViewNodeCount;
				out.internalNodeCount = in.voxelInternalNodeCount;
				out.treeHeader = copied_array<target::GfxVoxelTreeHeader>(in.voxelTreeHeader, 1, allocator);
				out.topDownViewNodes = copied_array<target::GfxVoxelTopDownViewNode>(in.voxelTopDownViewNodeArray, in.voxelTopDownViewNodeCount, allocator);
				out.internalNodes = copied_array<target::GfxVoxelInternalNode>(in.voxelInternalNodeArray, in.voxelInternalNodeCount, allocator);
			}

			result->unknown1A58 = count; // light grid voxel tree fallback (0x4b1c217)
			result->unknown1A60 = entries;
		}

		void convert_dpvs(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			auto& dpvs = result->dpvs;
			dpvs.unknown0 = (asset->smodels.instanceCount + 31) / 32;
			dpvs.unknown4 = (asset->surfaces.count + 31) / 32;

			for (std::size_t i = 0; i < std::size(dpvs.unknown48); i++)
			{
				if (i < 4 || i >= 36)
				{
					dpvs.unknown48[i] = zeroed_bytes<unsigned int>(dpvs.unknown0, allocator);
					dpvs.unknown248[i] = zeroed_bytes<unsigned int>(dpvs.unknown4, allocator);
				}
			}

			dpvs.unknown478 = zeroed_bytes<unsigned int>(dpvs.unknown4, allocator);

			dpvs.unknown18 = (result->unknown1540.primaryLightCount + 31) / 32;
			dpvs.unknown450 = zeroed_bytes<unsigned int>(dpvs.unknown18, allocator);
			dpvs.unknown1C = (result->reflectionProbes.unknown68 + 31) / 32;
			dpvs.unknown458 = zeroed_bytes<unsigned int>(dpvs.unknown1C, allocator);

			dpvs.unknown20 = 2 * result->unknown1540.staticSpotOmniPrimaryLightCountAligned;
			dpvs.unknown488 = zeroed_bytes<unsigned int>(dpvs.unknown20, allocator);
			dpvs.unknown24 = 64 * 0x56; // 0x4dc6460
			dpvs.unknown490 = zeroed_bytes<unsigned int>(dpvs.unknown24, allocator);
			dpvs.unknown28 = dpvs.unknown24 * dpvs.unknown18;
			dpvs.unknown498 = zeroed_bytes<unsigned int>(dpvs.unknown28, allocator);

			const auto* map_ents = static_cast<MapEnts*>(db_find_asset(ASSET_TYPE_MAP_ENTS, asset->name));
			if (!map_ents)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": mapents not loaded, dynents get no visibility data", asset->name);
				return;
			}

			const auto dynent_count = map_ents->dynEntCount[0];
			dpvs.unknown4A8 = dynent_count; // 0x4E6090F
			dpvs.unknown4A0 = 2 * ((dynent_count + 31) / 32);
			dpvs.unknown4B0 = 32 * dpvs.unknown4A0; // TODO: re-verify
			dpvs.unknown4B8 = 2 * dynent_count * dpvs.unknown18; // TODO: re-verify
			dpvs.unknown4C0 = zeroed_bytes<unsigned int>(dpvs.unknown4A0, allocator);
			dpvs.unknown4D0 = zeroed_bytes<unsigned int>(dpvs.unknown4B0, allocator);
			dpvs.unknown4E0 = zeroed_bytes<unsigned int>(dpvs.unknown4B8, allocator);

			for (std::size_t i = 0; i < std::size(dpvs.unknown618); i++)
			{
				if (i != 3)
				{
					dpvs.unknown618[i] = zeroed_bytes<unsigned short>(dynent_count, allocator);
				}
			}

			dpvs.unknown870 = zeroed_bytes<unsigned short>(dynent_count, allocator);
			dpvs.unknown878 = zeroed_bytes<char>(0x10 * dynent_count, allocator);
		}

		std::vector<unsigned char> build_single_cell_umbra_tome(const GfxWorld* asset, const target::GfxWorld* world)
		{
			umbra_tome::object scene{};
			for (auto i = 0; i < 3; i++)
			{
				scene.minimum[i] = asset->bounds.midPoint[i] - asset->bounds.halfSize[i];
				scene.maximum[i] = asset->bounds.midPoint[i] + asset->bounds.halfSize[i];
			}

			for (auto i = 0u; i < asset->smodels.collectionCount; i++)
			{
				const auto& bounds = asset->smodels.collectionBounds[i];
				for (auto axis = 0; axis < 3; axis++)
				{
					scene.minimum[axis] = std::min(scene.minimum[axis], bounds.midPoint[axis] - bounds.halfSize[axis]);
					scene.maximum[axis] = std::max(scene.maximum[axis], bounds.midPoint[axis] + bounds.halfSize[axis]);
				}
			}

			const auto surface_count = world->surfaces.unknown4;
			const auto collection_count = world->smodels.unknown8;
			const auto probe_instance_count = world->reflectionProbes.unknown68;
			const auto primary_light_count = world->unknown1540.primaryLightCount;
			const auto first_primary_light = std::min(world->unknown1540.lastSunPrimaryLightIndex + 1, primary_light_count);
			const auto light_count = primary_light_count - first_primary_light;

			std::vector<umbra_tome::object> objects(surface_count + collection_count + probe_instance_count + light_count, scene);
			auto* object = objects.data();
			for (auto i = 0u; i < surface_count; i++)
			{
				(object++)->user_id = target::UMBRA_USER_ID_SURFACE | i;
			}

			for (auto i = 0u; i < collection_count; i++)
			{
				(object++)->user_id = target::UMBRA_USER_ID_SMODEL_COLLECTION | i;
			}

			for (auto i = 0u; i < probe_instance_count; i++)
			{
				(object++)->user_id = target::UMBRA_USER_ID_REFLECTION_PROBE | i;
			}

			for (auto i = first_primary_light; i < primary_light_count; i++)
			{
				(object++)->user_id = target::UMBRA_USER_ID_PRIMARY_LIGHT | i;
			}

			const auto tome = umbra_tome::build_single_cell(scene.minimum, scene.maximum, objects);
			if (tome.empty())
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %zu umbra objects cannot be represented", asset->name, objects.size());
			}

			return tome;
		}

		std::unordered_map<const GfxWorld*, gfxworld::terrain_surfaces>& baked_terrain_surfaces()
		{
			static std::unordered_map<const GfxWorld*, gfxworld::terrain_surfaces> worlds;
			return worlds;
		}

		unsigned int convert_umbra_user_id(const target::GfxWorld* world, const gfxworld::terrain_surfaces& terrain, const gfxworld::surface_order& order,
			const std::vector<unsigned int>& probe_instances, const unsigned int id)
		{
			auto index = id & UMBRA_USER_ID_INDEX_MASK;
			switch (id & UMBRA_USER_ID_TYPE_MASK)
			{
			case UMBRA_USER_ID_SURFACE:
				index += index >= terrain.first ? terrain.count : 0;
				return index < world->surfaces.unknown4 ? target::UMBRA_USER_ID_SURFACE | order.target_index[index] : target::UMBRA_USER_ID_UNUSED;
			case UMBRA_USER_ID_SMODEL_COLLECTION:
				return index < world->smodels.unknown8 ? target::UMBRA_USER_ID_SMODEL_COLLECTION | index : target::UMBRA_USER_ID_UNUSED;
			case UMBRA_USER_ID_PRIMARY_LIGHT:
				return index < world->unknown1540.primaryLightCount ? target::UMBRA_USER_ID_PRIMARY_LIGHT | index : target::UMBRA_USER_ID_UNUSED;
			case UMBRA_USER_ID_REFLECTION_PROBE:
				return index < probe_instances.size() && probe_instances[index] < world->reflectionProbes.unknown68
					? target::UMBRA_USER_ID_REFLECTION_PROBE | probe_instances[index]
					: target::UMBRA_USER_ID_UNUSED;
			default:
				return target::UMBRA_USER_ID_UNUSED;
			}
		}

		std::vector<std::vector<unsigned int>> find_terrain_hosts(const GfxWorld* asset, const std::vector<unsigned char>& tome, const gfxworld::terrain_surfaces& terrain)
		{
			umbra_tome::UmbraTomeHeader header{};
			std::memcpy(&header, tome.data(), sizeof(header));

			std::vector<std::vector<unsigned int>> hosts(header.objectCount);
			if (!terrain.count)
			{
				return hosts;
			}

			for (auto i = 0u; i < header.objectCount; i++)
			{
				float bounds[6]{};
				std::memcpy(bounds, tome.data() + header.objectBounds + 24ull * i, sizeof(bounds));

				for (auto surface = terrain.first; surface < terrain.first + terrain.count; surface++)
				{
					const auto& surface_bounds = asset->surfaces.surfaceBounds[surface].bounds;
					auto touches = true;
					for (auto axis = 0; axis < 3; axis++)
					{
						touches &= bounds[axis] <= surface_bounds.midPoint[axis] + surface_bounds.halfSize[axis] + 256.0f
							&& bounds[3 + axis] >= surface_bounds.midPoint[axis] - surface_bounds.halfSize[axis] - 256.0f;
					}

					if (touches)
					{
						hosts[i].push_back(surface);
					}
				}
			}

			return hosts;
		}

		std::vector<unsigned char> convert_source_umbra_tome(const GfxWorld* asset, const gfxworld::surface_order& order, const target::GfxWorld* world)
		{
			if (!asset->umbraTomeData || asset->umbraTomeSize < sizeof(umbra_tome::UmbraTomeHeader))
			{
				return {};
			}

			std::vector<unsigned char> tome(asset->umbraTomeData, asset->umbraTomeData + asset->umbraTomeSize);
			umbra_tome::UmbraTomeHeader header{};
			std::memcpy(&header, tome.data(), sizeof(header));

			const auto object_count = static_cast<std::uint64_t>(header.objectCount);
			const auto fits = [&](const std::uint64_t offset, const std::uint64_t size)
			{
				return offset && offset + size <= tome.size();
			};

			if (header.version != 0xD6000014 || header.size != tome.size() || !fits(header.objectBounds, 24 * object_count)
				|| (header.objectDistances && !fits(header.objectDistances, 32 * object_count))
				|| (header.userIDStarts && !fits(header.userIDStarts, 4 * (object_count + 1))))
			{
				ZONETOOL_WARNING("gfxworld \"%s\": the umbra tome header does not match its data", asset->name);
				return {};
			}

			std::vector<unsigned int> starts(object_count + 1);
			for (auto i = 0u; i <= object_count; i++)
			{
				starts[i] = i;
				if (header.userIDStarts)
				{
					std::memcpy(&starts[i], tome.data() + header.userIDStarts + 4ull * i, sizeof(unsigned int));
				}
			}

			if (!fits(header.userIDs, 4ull * starts[object_count]))
			{
				ZONETOOL_WARNING("gfxworld \"%s\": the umbra tome user ids do not fit the tome", asset->name);
				return {};
			}

			const auto& probe_data = asset->draw.reflectionProbeData;
			const auto ordered_instances = order_probe_instances(probe_data);
			std::vector<unsigned int> probe_instances(probe_data.reflectionProbeInstanceCount, 0xFFFFFFFF);
			for (auto i = ordered_instances.size(); i-- > 0;)
			{
				probe_instances[ordered_instances[i]] = static_cast<unsigned int>(i);
			}

			const auto terrain_entry = baked_terrain_surfaces().find(asset);
			const auto terrain = terrain_entry != baked_terrain_surfaces().end() ? terrain_entry->second : gfxworld::terrain_surfaces{};
			const auto hosts = find_terrain_hosts(asset, tome, terrain);

			std::vector<unsigned int> new_starts;
			std::vector<unsigned int> new_ids;
			new_starts.reserve(object_count + 1);
			auto unused = 0u;
			auto host_count = 0u;
			for (auto i = 0u; i < object_count; i++)
			{
				new_starts.push_back(static_cast<unsigned int>(new_ids.size()));
				for (auto j = starts[i]; j < starts[i + 1]; j++)
				{
					unsigned int id{};
					std::memcpy(&id, tome.data() + header.userIDs + 4ull * j, sizeof(id));
					new_ids.push_back(convert_umbra_user_id(world, terrain, order, probe_instances, id));
					unused += new_ids.back() == target::UMBRA_USER_ID_UNUSED;
				}

				host_count += !hosts[i].empty();
				for (const auto surface : hosts[i])
				{
					new_ids.push_back(target::UMBRA_USER_ID_SURFACE | order.target_index[surface]);
				}

				if (new_ids.size() - new_starts.back() > 0x1000)
				{
					ZONETOOL_WARNING("gfxworld \"%s\": umbra object %u has %zu user ids, the game reads 4096", asset->name, i, new_ids.size() - new_starts.back());
				}
			}

			new_starts.push_back(static_cast<unsigned int>(new_ids.size()));

			const auto append = [&](const std::vector<unsigned int>& values)
			{
				tome.resize((tome.size() + 15) & ~std::size_t(15));
				const auto offset = static_cast<unsigned int>(tome.size());
				tome.resize(tome.size() + 4 * values.size());
				std::memcpy(tome.data() + offset, values.data(), 4 * values.size());
				return offset;
			};

			header.userIDStarts = append(new_starts);
			header.userIDs = append(new_ids);
			tome.resize((tome.size() + 15) & ~std::size_t(15));
			header.size = static_cast<unsigned int>(tome.size());
			std::memcpy(tome.data(), &header, sizeof(header));

			if (unused)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u of %u umbra user ids have no IW9 target", asset->name, unused, starts[object_count]);
			}

			std::vector<bool> hosted(terrain.count);
			for (const auto& object_surfaces : hosts)
			{
				for (const auto surface : object_surfaces)
				{
					hosted[surface - terrain.first] = true;
				}
			}

			const auto unhosted = static_cast<unsigned int>(std::count(hosted.begin(), hosted.end(), false));
			if (unhosted)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": no umbra object holds %u of %u baked terrain surfaces, they do not draw", asset->name, unhosted, terrain.count);
			}

			ZONETOOL_INFO("gfxworld \"%s\": umbra tome %u objects, %zu user ids, %u terrain hosts", asset->name, header.objectCount, new_ids.size(), host_count);
			return tome;
		}

		target::GfxUmbraTome* make_umbra_tome(const GfxWorld* asset, const std::vector<unsigned char>& tome, utils::memory::allocator& allocator)
		{
			target::GfxUmbraTomeData header{};
			header.tomeSize = tome.size();
			header.tome = -4;

			const auto result = allocator.allocate<target::GfxUmbraTome>();
			result->name = target::xhash_named(map_name(asset->name));
			result->data.size = static_cast<unsigned int>(sizeof(header) + tome.size());
			result->data.flags = 0x80000000; // resident
			result->data.data = allocator.allocate_array<std::uint8_t>(result->data.size);
			std::memcpy(result->data.data, &header, sizeof(header));
			std::memcpy(result->data.data + sizeof(header), tome.data(), tome.size());
			return result;
		}

		void convert_umbra(const GfxWorld* asset, const gfxworld::surface_order& order, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			auto data = convert_source_umbra_tome(asset, order, result);
			if (data.empty())
			{
				data = build_single_cell_umbra_tome(asset, result);
				if (data.empty())
				{
					return;
				}

				ZONETOOL_WARNING("gfxworld \"%s\": the umbra tome is one cell, every surface, static model, reflection probe and primary light is visible", asset->name);
			}

			const auto tome = make_umbra_tome(asset, data, allocator);
			zonetool::iw9::gfx_umbra_tome::dump(tome);
			add_csv_row("gfxumbratome", map_name(asset->name));

			result->umbra.tomeCount = 1;
			result->umbra.tomes = allocator.allocate_array<target::GfxUmbraTome*>(1);
			result->umbra.tomes[0] = tome;
		}

		void convert_transient_zones(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto resolved_zones = resolve_transient_zones(asset);
			const auto zone = resolved_zones[0];
			if (!zone || !zone->name)
			{
				ZONETOOL_WARNING("gfxworld \"%s\" has no transient zone 0", asset->name);
				return;
			}

			result->transientZones[0] = allocator.allocate<target::GfxWorldTransientZone>();
			result->transientZones[0]->name = target::xhash_named(zone->name);
			result->transientZoneCount = 1;

			if (const auto* lg = zone->gpuLightGrid.gpuLightGrid; lg && lg->probeCount)
			{
				result->unknown25B8[0] = 1;
				result->unknown25B8[1] = 1;
			}

			const auto merged = std::ranges::count_if(resolved_zones, [](const auto* entry) { return entry != nullptr; }) - 1;
			if (merged)
			{
				ZONETOOL_INFO("gfxworld \"%s\": %td transient zones are merged into zone 0", asset->name, merged);
			}
		}

		target::GfxLightmapType convert_lightmap_type(const GfxLightmapType type)
		{
			return type == GFX_LIGHTMAP_TYPE_AB_LIGHTING ? target::GFX_LIGHTMAP_TYPE_REGULAR_UNCOMPRESSED : static_cast<target::GfxLightmapType>(type);
		}

		void convert_lightmap_binding(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto& draw = asset->draw;
			auto& binding = result->unknown15C8;
			binding.lightmapType = convert_lightmap_type(draw.lightmapType); // 0x4e56c4d
			binding.lightmapCount = draw.lightmapCount;
			binding.unknown8 = draw.bakedLightScale > 0.0f ? draw.bakedLightScale : 1.0f;
			binding.lightmapTransientIndex = allocator.allocate_array<unsigned int>(draw.lightmapCount);
		}

		struct light_tree_builder
		{
			std::vector<target::Bounds> bounds;
			std::vector<target::GfxWorldLightTreeNode> nodes;
			std::vector<target::GfxWorldLightTreeLeaf> leaves;
			std::vector<unsigned short> light_indices;

			unsigned short add_leaf(const std::vector<unsigned int>& lights)
			{
				auto& leaf = this->leaves.emplace_back();
				leaf.firstLight = static_cast<unsigned int>(this->light_indices.size());
				leaf.lightCount = static_cast<unsigned int>(lights.size());
				for (const auto light : lights)
				{
					this->light_indices.emplace_back(static_cast<unsigned short>(light));
				}

				return static_cast<unsigned short>(0x8000 | (this->leaves.size() - 1));
			}

			unsigned short add_node(const std::vector<unsigned int>& lights, const bool root)
			{
				if (!root && lights.size() <= 4)
				{
					return this->add_leaf(lights);
				}

				vec3_t mins{FLT_MAX, FLT_MAX, FLT_MAX};
				vec3_t maxs{-FLT_MAX, -FLT_MAX, -FLT_MAX};
				for (const auto light : lights)
				{
					for (auto i = 0; i < 3; i++)
					{
						mins[i] = std::min(mins[i], this->bounds[light].midPoint[i] - this->bounds[light].halfSize[i]);
						maxs[i] = std::max(maxs[i], this->bounds[light].midPoint[i] + this->bounds[light].halfSize[i]);
					}
				}

				auto axis = 0;
				for (auto i = 1; i < 3; i++)
				{
					if (maxs[i] - mins[i] > maxs[axis] - mins[axis])
					{
						axis = i;
					}
				}

				std::vector<float> centers;
				for (const auto light : lights)
				{
					centers.emplace_back(this->bounds[light].midPoint[axis]);
				}

				std::ranges::nth_element(centers, centers.begin() + centers.size() / 2);
				const auto split = centers.empty() ? 0.0f : std::round(centers[centers.size() / 2]);

				std::vector<unsigned int> low;
				std::vector<unsigned int> high;
				for (const auto light : lights)
				{
					const auto& light_bounds = this->bounds[light];
					if (light_bounds.midPoint[axis] - light_bounds.halfSize[axis] <= split)
					{
						low.emplace_back(light);
					}

					if (light_bounds.midPoint[axis] + light_bounds.halfSize[axis] > split)
					{
						high.emplace_back(light);
					}
				}

				if (!root && (low.size() == lights.size() || high.size() == lights.size()))
				{
					return this->add_leaf(lights);
				}

				const auto index = this->nodes.size();
				auto& node = this->nodes.emplace_back();
				node.split = static_cast<unsigned int>(static_cast<int>(split) + 0x80000);
				node.axis = axis;

				const auto low_child = root && low.size() == lights.size() ? this->add_leaf(low) : this->add_node(low, false);
				const auto high_child = root && high.size() == lights.size() ? this->add_leaf(high) : this->add_node(high, false);
				this->nodes[index].children[0] = low_child;
				this->nodes[index].children[1] = high_child;
				return static_cast<unsigned short>(index);
			}
		};

		void convert_light_tree(const GfxWorld* asset, const ComWorld* com_world, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto lights = com_world ? comworld::light_tree_lights(com_world, asset) : std::vector<unsigned int>{};

			light_tree_builder builder;
			builder.bounds.resize(com_world ? com_world->primaryLightCount : 0);
			vec3_t mins{FLT_MAX, FLT_MAX, FLT_MAX};
			vec3_t maxs{-FLT_MAX, -FLT_MAX, -FLT_MAX};
			for (const auto light : lights)
			{
				builder.bounds[light] = comworld::light_mesh_bounds(asset, light);
				for (auto i = 0; i < 3; i++)
				{
					mins[i] = std::min(mins[i], builder.bounds[light].midPoint[i] - builder.bounds[light].halfSize[i]);
					maxs[i] = std::max(maxs[i], builder.bounds[light].midPoint[i] + builder.bounds[light].halfSize[i]);
				}
			}

			builder.add_node(lights, true);

			auto& tree = result->lightTree;
			tree.nodeCount = static_cast<unsigned short>(builder.nodes.size());
			tree.leafCount = static_cast<unsigned short>(builder.leaves.size());
			tree.lightIndexCount = static_cast<unsigned int>(builder.light_indices.size());
			if (lights.empty())
			{
				std::memcpy(&tree.bounds, &asset->bounds, sizeof(tree.bounds));
			}
			else
			{
				for (auto i = 0; i < 3; i++)
				{
					tree.bounds.midPoint[i] = (mins[i] + maxs[i]) * 0.5f;
					tree.bounds.halfSize[i] = (maxs[i] - mins[i]) * 0.5f;
				}
			}

			tree.nodes = allocator.allocate_array<target::GfxWorldLightTreeNode>(builder.nodes.size());
			tree.leaves = allocator.allocate_array<target::GfxWorldLightTreeLeaf>(builder.leaves.size());
			tree.lightIndices = allocator.allocate_array<unsigned short>(builder.light_indices.size());
			std::ranges::copy(builder.nodes, tree.nodes);
			std::ranges::copy(builder.leaves, tree.leaves);
			std::ranges::copy(builder.light_indices, tree.lightIndices);

			ZONETOOL_INFO("gfxworld \"%s\": light tree has %zu lights, %u nodes, %u leaves, %u indices", asset->name, lights.size(),
				tree.nodeCount, tree.leafCount, tree.lightIndexCount);
		}

		void convert_ies_profiles(const GfxWorld* asset, const ComWorld* com_world, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			auto& ies = result->iesProfiles;
			ies.lookupImage = image_reference(asset->draw.iesLookupTexture, allocator); // 0x4bad541

			const auto defs = comworld::ies_light_defs(com_world);
			ies.profileCount = static_cast<unsigned int>(defs.size());
			ies.profiles = allocator.allocate_array<target::GfxIesProfile>(defs.size());
			for (auto i = 0u; i < defs.size(); i++)
			{
				ies.profiles[i].firstPixel = defs[i]->firstPixel;
				ies.profiles[i].unknown4 = 256;
				ies.profiles[i].coordOffset = defs[i]->coordOffset;
				ies.profiles[i].coordScale = defs[i]->coordScale;
			}
		}

		std::uint32_t pack_tangent_frame(const std::array<float, 3>& normal_in)
		{
			auto normalize = [](std::array<float, 3> v)
			{
				const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
				if (len > 1e-6f)
				{
					v[0] /= len;
					v[1] /= len;
					v[2] /= len;
				}
				return v;
			};

			const auto n = normalize(normal_in);
			std::array<float, 3> ref = std::abs(n[2]) < 0.99f ? std::array<float, 3>{0.0f, 0.0f, 1.0f} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
			auto t = normalize({
				ref[1] * n[2] - ref[2] * n[1],
				ref[2] * n[0] - ref[0] * n[2],
				ref[0] * n[1] - ref[1] * n[0],
			});
			std::array<float, 3> b = {
				n[1] * t[2] - n[2] * t[1],
				n[2] * t[0] - n[0] * t[2],
				n[0] * t[1] - n[1] * t[0],
			};

			// Rotation matrix [t, b, n] -> quaternion (x, y, z, w)
			float q[4]{};
			const float trace = t[0] + b[1] + n[2];
			if (trace > 0.0f)
			{
				const float s = std::sqrt(trace + 1.0f) * 2.0f;
				q[3] = 0.25f * s;
				q[0] = (b[2] - n[1]) / s;
				q[1] = (n[0] - t[2]) / s;
				q[2] = (t[1] - b[0]) / s;
			}
			else if (t[0] > b[1] && t[0] > n[2])
			{
				const float s = std::sqrt(1.0f + t[0] - b[1] - n[2]) * 2.0f;
				q[3] = (b[2] - n[1]) / s;
				q[0] = 0.25f * s;
				q[1] = (b[0] + t[1]) / s;
				q[2] = (n[0] + t[2]) / s;
			}
			else if (b[1] > n[2])
			{
				const float s = std::sqrt(1.0f + b[1] - t[0] - n[2]) * 2.0f;
				q[3] = (n[0] - t[2]) / s;
				q[0] = (b[0] + t[1]) / s;
				q[1] = 0.25f * s;
				q[2] = (n[1] + b[2]) / s;
			}
			else
			{
				const float s = std::sqrt(1.0f + n[2] - t[0] - b[1]) * 2.0f;
				q[3] = (t[1] - b[0]) / s;
				q[0] = (n[0] + t[2]) / s;
				q[1] = (n[1] + b[2]) / s;
				q[2] = 0.25f * s;
			}

			int max_idx = 0;
			for (int i = 1; i < 4; i++)
			{
				if (std::abs(q[i]) > std::abs(q[max_idx]))
				{
					max_idx = i;
				}
			}

			if (q[max_idx] < 0.0f)
			{
				for (float& c : q)
				{
					c = -c;
				}
			}

			float kept[3]{};
			for (int i = 0, k = 0; i < 4; i++)
			{
				if (i != max_idx)
				{
					kept[k++] = q[i];
				}
			}

			constexpr float inv_sqrt2 = 0.70710678f;
			const auto q10 = [&](const float v) -> std::uint32_t
			{
				const float norm = std::clamp(v / inv_sqrt2, -1.0f, 1.0f) * 0.5f + 0.5f;
				return static_cast<std::uint32_t>(std::round(norm * 1023.0f)) & 0x3FFu;
			};
			const auto q9 = [&](const float v) -> std::uint32_t
			{
				const float norm = std::clamp(v / inv_sqrt2, -1.0f, 1.0f) * 0.5f + 0.5f;
				return static_cast<std::uint32_t>(std::round(norm * 511.0f)) & 0x1FFu;
			};

			return q10(kept[0]) | (q10(kept[1]) << 10) | (q9(kept[2]) << 20) | (static_cast<std::uint32_t>(max_idx) << 30);
		}

		std::size_t streamed_mesh_size(const StMesh& mesh)
		{
			const auto align = [](const std::size_t value) { return (value + 15) & ~std::size_t(15); };
			const auto gpu_generate = (mesh.flags & ST_MESH_GPU_GENERATE) != 0;
			auto size = gpu_generate ? 0 : align(6ull * mesh.triCount);
			size += align((gpu_generate ? 4ull : 8ull) * mesh.vertexCount);
			if ((mesh.flags & ST_MESH_LAYER_MASK) != 0)
			{
				size += align(4ull * (mesh.triCount - mesh.cutoutTriCount));
			}

			return size;
		}

		std::unordered_map<const StMesh*, std::size_t> streamed_mesh_offsets(const StTerrainGridLevel& level)
		{
			std::unordered_map<std::uint64_t, std::size_t> group_ends;
			std::unordered_map<const StMesh*, std::size_t> offsets;
			for (auto n = 0u; level.nodes && n < level.width * level.height; n++)
			{
				const auto& mesh = level.nodes[n].mesh;
				if (!mesh.streamKey)
				{
					continue;
				}

				auto& end = group_ends[mesh.streamKey->xpakInfo.key];
				const auto start = (end + 63) & ~std::size_t(63);
				offsets[&mesh] = start;
				end = start + streamed_mesh_size(mesh);
			}

			return offsets;
		}

		void clip_cutout_triangle(std::vector<std::array<float, 3>>& verts, std::vector<unsigned short>& tris,
			std::unordered_map<std::uint32_t, unsigned short>& midpoints, const std::function<bool(float, float)>& terrain_kept,
			const float origin_x, const float origin_y, const float texel_size, const unsigned short a, const unsigned short b, const unsigned short c)
		{
			const auto pa = verts[a];
			const auto pb = verts[b];
			const auto pc = verts[c];
			const float area = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0]);
			if (area == 0.0f)
			{
				return;
			}

			const float min_x = std::min({pa[0], pb[0], pc[0]});
			const float max_x = std::max({pa[0], pb[0], pc[0]});
			const float min_y = std::min({pa[1], pb[1], pc[1]});
			const float max_y = std::max({pa[1], pb[1], pc[1]});
			const float center_x = (pa[0] + pb[0] + pc[0]) / 3.0f;
			const float center_y = (pa[1] + pb[1] + pc[1]) / 3.0f;

			auto kept = 0u;
			auto removed = 0u;
			const auto sample = [&](const float x, const float y)
			{
				(terrain_kept(x, y) ? kept : removed)++;
			};

			sample(center_x, center_y);
			sample(pa[0], pa[1]);
			sample(pb[0], pb[1]);
			sample(pc[0], pc[1]);
			const float first_x = origin_x + (std::floor((min_x - origin_x) / texel_size) + 0.5f) * texel_size;
			const float first_y = origin_y + (std::floor((min_y - origin_y) / texel_size) + 0.5f) * texel_size;
			for (auto x = first_x; x <= max_x; x += texel_size)
			{
				for (auto y = first_y; y <= max_y; y += texel_size)
				{
					const float wa = ((pb[0] - x) * (pc[1] - y) - (pb[1] - y) * (pc[0] - x)) / area;
					const float wb = ((pc[0] - x) * (pa[1] - y) - (pc[1] - y) * (pa[0] - x)) / area;
					if (wa >= 0.0f && wb >= 0.0f && wa + wb <= 1.0f)
					{
						sample(x, y);
					}
				}
			}

			if (!removed)
			{
				tris.insert(tris.end(), {a, b, c});
				return;
			}

			if (!kept)
			{
				return;
			}

			if (std::max(max_x - min_x, max_y - min_y) <= texel_size || verts.size() + 3 > 0xFFFF)
			{
				if (terrain_kept(center_x, center_y))
				{
					tris.insert(tris.end(), {a, b, c});
				}
				return;
			}

			const auto midpoint = [&](const unsigned short i, const unsigned short j)
			{
				const auto key = (static_cast<std::uint32_t>(std::min(i, j)) << 16) | std::max(i, j);
				const auto [entry, added] = midpoints.try_emplace(key, static_cast<unsigned short>(verts.size()));
				if (added)
				{
					const std::array<float, 3> mid = {
						(verts[i][0] + verts[j][0]) * 0.5f,
						(verts[i][1] + verts[j][1]) * 0.5f,
						(verts[i][2] + verts[j][2]) * 0.5f,
					};
					verts.push_back(mid);
				}

				return entry->second;
			};

			const auto ab = midpoint(a, b);
			const auto bc = midpoint(b, c);
			const auto ca = midpoint(c, a);
			clip_cutout_triangle(verts, tris, midpoints, terrain_kept, origin_x, origin_y, texel_size, a, ab, ca);
			clip_cutout_triangle(verts, tris, midpoints, terrain_kept, origin_x, origin_y, texel_size, ab, b, bc);
			clip_cutout_triangle(verts, tris, midpoints, terrain_kept, origin_x, origin_y, texel_size, ca, bc, c);
			clip_cutout_triangle(verts, tris, midpoints, terrain_kept, origin_x, origin_y, texel_size, ab, bc, ca);
		}

		void ensure_stterrain_baked(GfxWorld* asset)
		{
			static utils::memory::allocator terrain_alloc;
			if (!asset || !baked_terrain_surfaces().emplace(asset, gfxworld::terrain_surfaces{}).second)
			{
				return;
			}

			const auto map = map_name(asset->name);
			auto* terrain = static_cast<const StTerrain*>(db_find_asset(ASSET_TYPE_ST_TERRAIN, map.data()));
			if (!terrain || !terrain->surfaceCount || !terrain->surfaces)
			{
				ZONETOOL_INFO("stterrain \"%s\": skipped (terrain=%p, count=%u)", map.data(), terrain, terrain ? terrain->surfaceCount : 0u);
				return;
			}

			GfxWorldTransientZone* zone0 = nullptr;
			if (asset->draw.transientZones[0] && asset->draw.transientZones[0]->transientZoneIndex == 0)
			{
				zone0 = asset->draw.transientZones[0];
			}
			else
			{
				db_enum_assets(ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE, [&](void* header)
				{
					auto* tz = static_cast<GfxWorldTransientZone*>(header);
					if (!zone0 && tz && tz->name && tz->transientZoneIndex == 0 && is_world_transient_zone_name(map, tz->name))
					{
						zone0 = tz;
					}
				});
			}

			if (!zone0)
			{
				ZONETOOL_INFO("stterrain \"%s\": skipped (no zone0)", map.data());
				return;
			}

			auto& dv = zone0->drawVerts;
			std::vector<char> pos_data;
			std::vector<char> aux_data;
			std::vector<unsigned short> indices;
			if (dv.posData && dv.posDataSize)
			{
				pos_data.assign(dv.posData, dv.posData + dv.posDataSize);
			}
			else
			{
				pos_data.resize(12, 0);
			}
			if (dv.auxData && dv.auxDataSize)
			{
				aux_data.assign(dv.auxData, dv.auxData + dv.auxDataSize);
			}
			else
			{
				aux_data.resize(8, 0);
			}
			if (dv.indices && dv.indexCount)
			{
				indices.assign(dv.indices, dv.indices + dv.indexCount);
			}

			std::vector<GfxSurface> new_surfaces;
			std::vector<GfxSurfaceBounds> new_bounds;
			std::vector<GfxWorldSurfData> new_surf_data;
			auto next_surf_data_idx = asset->surfaces.surfDataCount;

			for (auto s = 0u; s < terrain->surfaceCount; s++)
			{
				const auto& surf = terrain->surfaces[s];
				if (!surf.grid.numLevels || !surf.grid.levels || !surf.heightMap
					|| surf.heightMap->format != GFX_PF_R16 || surf.heightMap->width < 6 || surf.heightMap->height < 6)
				{
					ZONETOOL_INFO("stterrain \"%s\" surf[%u]: skipped (levels=%u, hm=%p, fmt=%d, w=%u, h=%u)",
						map.data(), s, surf.grid.numLevels, surf.heightMap,
						surf.heightMap ? static_cast<int>(surf.heightMap->format) : -1,
						surf.heightMap ? surf.heightMap->width : 0u,
						surf.heightMap ? surf.heightMap->height : 0u);
					continue;
				}

				const auto hm_w = static_cast<int>(surf.heightMap->width);
				const auto hm_h = static_cast<int>(surf.heightMap->height);
				const auto hm_pixels = get_image_pixels(surf.heightMap);
				if (!hm_pixels || hm_pixels->size() < static_cast<std::size_t>(hm_w) * static_cast<std::size_t>(hm_h) * 2ull)
				{
					ZONETOOL_INFO("stterrain \"%s\" surf[%u]: skipped (no pixels, got=%zu)",
						map.data(), s, hm_pixels ? hm_pixels->size() : 0ull);
					continue;
				}

				const auto* hm = reinterpret_cast<const unsigned short*>(hm_pixels->data());
				const float map_span = 2.0f * surf.halfWldSize;
				const auto sample_hm = [&](const float wx, const float wy) -> float
				{
					const float inv_span = 1.0f / map_span;
					const float u = (wx - surf.surfaceMapOrigin[0]) * inv_span;
					const float v = (wy - surf.surfaceMapOrigin[1]) * inv_span;
					const float fx = std::clamp(2.0f + u * static_cast<float>(hm_w - 4), 0.0f, static_cast<float>(hm_w - 1));
					const float fy = std::clamp(2.0f + v * static_cast<float>(hm_h - 4), 0.0f, static_cast<float>(hm_h - 1));
					const int x0 = static_cast<int>(fx);
					const int y0 = static_cast<int>(fy);
					const int x1 = std::min(hm_w - 1, x0 + 1);
					const int y1 = std::min(hm_h - 1, y0 + 1);
					const float tx = fx - static_cast<float>(x0);
					const float ty = fy - static_cast<float>(y0);
					const float h00 = static_cast<float>(hm[y0 * hm_w + x0]);
					const float h10 = static_cast<float>(hm[y0 * hm_w + x1]);
					const float h01 = static_cast<float>(hm[y1 * hm_w + x0]);
					const float h11 = static_cast<float>(hm[y1 * hm_w + x1]);
					const float hv = (h00 * (1.0f - tx) * (1.0f - ty) + h10 * tx * (1.0f - ty)
						+ h01 * (1.0f - tx) * ty + h11 * tx * ty) / 65535.0f;
					return surf.heightOffset + hv * surf.heightScale;
				};

				auto* techset = terrain_alloc.allocate<MaterialTechniqueSet>();
				techset->name = "m/lit_1_world";
				auto* textures = terrain_alloc.allocate_array<MaterialTextureDef>(surf.combinedNogMap ? 2 : 1);
				textures[0].index = MATERIAL_TEXTURE_LAYER_COLOR;
				textures[0].image = surf.combinedAlbedoMap;
				if (surf.combinedNogMap)
				{
					textures[1].index = MATERIAL_TEXTURE_LAYER_NORMAL;
					textures[1].image = surf.combinedNogMap;
				}
				auto* mat = terrain_alloc.allocate<Material>();
				mat->name = terrain_alloc.duplicate_string(std::format("tw/stterrain_{}_{}", map, s));
				mat->contents = 1;
				mat->materialType = MTL_TYPE_WORLD_VERTCOL;
				mat->cameraRegion = CAMERA_REGION_LIT_OPAQUE;
				mat->sortKey = 2;
				mat->textureCount = surf.combinedNogMap ? 2 : 1;
				mat->textureAtlasRowCount = 1;
				mat->textureAtlasColumnCount = 1;
				mat->techniqueSet = techset;
				mat->textureTable = textures;
				material::dump(mat);

				const auto cutout_pixels = surf.cutoutMap ? get_image_pixels(surf.cutoutMap) : std::optional<std::string>{};
				const auto cutout_w = surf.cutoutMap ? static_cast<unsigned int>(surf.cutoutMap->width) : 0u;
				const auto cutout_h = surf.cutoutMap ? static_cast<unsigned int>(surf.cutoutMap->height) : 0u;
				const auto* cutout_words = cutout_pixels && cutout_w > 1 && cutout_h > 1 && cutout_pixels->size() >= 4ull * cutout_w * cutout_h
					? reinterpret_cast<const std::uint32_t*>(cutout_pixels->data())
					: nullptr;
				const float cutout_texel = cutout_words ? map_span / static_cast<float>(8 * (cutout_w - 1)) : map_span;
				const std::function<bool(float, float)> terrain_kept = [&](const float wx, const float wy)
				{
					if (!cutout_words)
					{
						return true;
					}

					const auto px = static_cast<int>(std::floor((wx - surf.surfaceMapOrigin[0]) / cutout_texel));
					const auto py = static_cast<int>(std::floor((wy - surf.surfaceMapOrigin[1]) * static_cast<float>(4 * (cutout_h - 1)) / map_span));
					if (px < 0 || py < 0 || px >= static_cast<int>(8 * cutout_w) || py >= static_cast<int>(4 * cutout_h))
					{
						return false;
					}

					const auto word = cutout_words[(py / 4) * cutout_w + px / 8];
					return ((word >> ((py % 4) * 8 + px % 8)) & 1) != 0;
				};

				float surf_zmin = FLT_MAX;
				float surf_zmax = -FLT_MAX;
				float node_zmin = FLT_MAX;
				float node_zmax = -FLT_MAX;
				float max_z_err = 0.0f;
				auto baked_nodes = 0u;

				const auto& lvl0 = surf.grid.levels[0];
				const auto node_count = lvl0.width * lvl0.height;
				const auto stream_offsets = streamed_mesh_offsets(lvl0);
				std::unordered_map<std::uint64_t, std::string> stream_blobs;
				auto unread_nodes = 0u;
				auto cutout_tris = 0u;
				auto clipped_tris = 0u;
				for (auto n = 0u; n < node_count; n++)
				{
					const auto& node = lvl0.nodes[n];
					const bool gpu_gen = (node.mesh.flags & ST_MESH_GPU_GENERATE) != 0;
					const auto grid_n = surf.tileVertXCount ? surf.tileVertXCount : 33u;
					const auto vert_count = gpu_gen
						? (node.mesh.vertexCount ? static_cast<unsigned int>(node.mesh.vertexCount) : (grid_n * grid_n))
						: static_cast<unsigned int>(node.mesh.vertexCount);
					if (!vert_count || !node.mesh.triCount || node.mesh.cutoutTriCount > node.mesh.triCount)
					{
						continue;
					}

					const auto* vertex_data = node.mesh.vd0.data;
					const auto* mesh_indices = node.mesh.indices;
					if (!gpu_gen && !vertex_data && node.mesh.streamKey)
					{
						const auto key = node.mesh.streamKey->xpakInfo.key;
						auto blob = stream_blobs.find(key);
						if (blob == stream_blobs.end())
						{
							blob = stream_blobs.emplace(key, zonetool::iw8::xpak::read(key, node.mesh.streamKey->dataSize).value_or(std::string{})).first;
						}

						const auto offset = stream_offsets.at(&node.mesh);
						if (offset + streamed_mesh_size(node.mesh) <= blob->second.size())
						{
							mesh_indices = reinterpret_cast<const unsigned short*>(blob->second.data() + offset);
							vertex_data = blob->second.data() + offset + ((6ull * node.mesh.triCount + 15) & ~15ull);
						}
					}

					if (!gpu_gen && !vertex_data)
					{
						unread_nodes++;
						continue;
					}

					const auto* node_indices = gpu_gen ? surf.highLODIndices : mesh_indices;
					if (!node_indices)
					{
						continue;
					}

					const auto stride = gpu_gen ? 4u : 8u;
					std::vector<std::array<float, 3>> verts(vert_count);
					for (auto v = 0u; v < vert_count; v++)
					{
						float wx = 0.0f;
						float wy = 0.0f;
						if (gpu_gen)
						{
							const auto col = v % grid_n;
							const auto row = v / grid_n;
							const float min_x = node.wldBounds.midPoint[0] - node.wldBounds.halfSize[0];
							const float min_y = node.wldBounds.midPoint[1] - node.wldBounds.halfSize[1];
							const float span_x = 2.0f * node.wldBounds.halfSize[0];
							const float span_y = 2.0f * node.wldBounds.halfSize[1];
							const float denom = static_cast<float>(std::max(1u, grid_n - 1u));
							wx = min_x + (static_cast<float>(col) / denom) * span_x;
							wy = min_y + (static_cast<float>(row) / denom) * span_y;
						}
						else
						{
							unsigned short vx = 0, vy = 0;
							std::memcpy(&vx, vertex_data + v * stride, 2);
							std::memcpy(&vy, vertex_data + v * stride + 2, 2);
							wx = surf.objToWld.origin[0] + node.compressBase[0] + (static_cast<float>(vx) / 65535.0f) * node.compressScale[0];
							wy = surf.objToWld.origin[1] + node.compressBase[1] + (static_cast<float>(vy) / 65535.0f) * node.compressScale[1];
						}
						verts[v] = {wx, wy, sample_hm(wx, wy)};
					}

					const auto kept_tri_count = static_cast<unsigned int>(node.mesh.triCount - node.mesh.cutoutTriCount);
					std::vector<unsigned short> node_tris(node_indices, node_indices + 3u * kept_tri_count);
					std::unordered_map<std::uint32_t, unsigned short> midpoints;
					for (auto t = kept_tri_count; t < node.mesh.triCount; t++)
					{
						clip_cutout_triangle(verts, node_tris, midpoints, terrain_kept, surf.surfaceMapOrigin[0], surf.surfaceMapOrigin[1], cutout_texel,
							node_indices[3 * t], node_indices[3 * t + 1], node_indices[3 * t + 2]);
					}

					cutout_tris += node.mesh.cutoutTriCount;
					clipped_tris += static_cast<unsigned int>(node_tris.size() / 3) - kept_tri_count;
					const auto tri_count = static_cast<unsigned int>(node_tris.size() / 3);
					if (!tri_count)
					{
						continue;
					}

					const auto out_vert_count = static_cast<unsigned int>(verts.size());
					const auto xyz_off = static_cast<unsigned int>(pos_data.size());
					const auto tf_off = static_cast<unsigned int>(aux_data.size());
					const auto col_off = tf_off + 4u * out_vert_count;
					const auto uv_off = col_off + 4u * out_vert_count;
					const auto base_idx = static_cast<unsigned int>(indices.size());

					pos_data.resize(xyz_off + 12u * out_vert_count);
					aux_data.resize(uv_off + 8u * out_vert_count);

					vec3_t bmin{FLT_MAX, FLT_MAX, FLT_MAX};
					vec3_t bmax{-FLT_MAX, -FLT_MAX, -FLT_MAX};
					for (auto v = 0u; v < out_vert_count; v++)
					{
						const auto& pos = verts[v];
						const float wx = pos[0];
						const float wy = pos[1];
						std::memcpy(pos_data.data() + xyz_off + 12u * v, pos.data(), 12);
						for (int a = 0; a < 3; a++)
						{
							bmin[a] = std::min(bmin[a], pos[a]);
							bmax[a] = std::max(bmax[a], pos[a]);
						}

						const float eps = map_span / static_cast<float>(hm_w - 4);
						const float dzdx = (sample_hm(wx + eps, wy) - sample_hm(wx - eps, wy)) / (2.0f * eps);
						const float dzdy = (sample_hm(wx, wy + eps) - sample_hm(wx, wy - eps)) / (2.0f * eps);
						const auto tf = pack_tangent_frame({-dzdx, -dzdy, 1.0f});
						std::memcpy(aux_data.data() + tf_off + 4u * v, &tf, 4);

						const std::uint32_t white = 0xFFFFFFFFu;
						std::memcpy(aux_data.data() + col_off + 4u * v, &white, 4);

						const float uv[2] = {
							(wx - surf.surfaceMapOrigin[0]) / map_span,
							(wy - surf.surfaceMapOrigin[1]) / map_span,
						};
						std::memcpy(aux_data.data() + uv_off + 8u * v, uv, 8);
					}

					const float nz_min = node.wldBounds.midPoint[2] - node.wldBounds.halfSize[2];
					const float nz_max = node.wldBounds.midPoint[2] + node.wldBounds.halfSize[2];
					surf_zmin = std::min(surf_zmin, bmin[2]);
					surf_zmax = std::max(surf_zmax, bmax[2]);
					node_zmin = std::min(node_zmin, nz_min);
					node_zmax = std::max(node_zmax, nz_max);
					max_z_err = std::max(max_z_err, std::max(std::abs(bmin[2] - nz_min), std::abs(bmax[2] - nz_max)));
					baked_nodes++;

					indices.insert(indices.end(), node_tris.begin(), node_tris.end());

					GfxWorldSurfData sd{};
					sd.transientZone = 0;
					sd.layerCount = 1;
					sd.xyzOffset = xyz_off;
					sd.tangentFrameOffset = tf_off;
					sd.colorOffset = col_off;
					sd.texCoordOffset = uv_off;
					new_surf_data.push_back(sd);

					GfxSurface gs{};
					gs.tris.vertexCount = static_cast<unsigned short>(out_vert_count);
					gs.tris.triCount = static_cast<unsigned short>(tri_count);
					gs.tris.baseIndex = base_idx;
					gs.surfDataIndex = next_surf_data_idx++;
					gs.material = mat;
					gs.lightmapIndex = 0x1FE;
					gs.transientZone = 0;
					gs.flags = GFX_SURFACE_CASTS_SUN_SHADOW;
					new_surfaces.push_back(gs);

					GfxSurfaceBounds gb{};
					for (int a = 0; a < 3; a++)
					{
						gb.bounds.midPoint[a] = (bmin[a] + bmax[a]) * 0.5f;
						gb.bounds.halfSize[a] = (bmax[a] - bmin[a]) * 0.5f;
					}
					new_bounds.push_back(gb);
				}

				if (unread_nodes)
				{
					ZONETOOL_WARNING("stterrain \"%s\" surface %u: %u streamed level 0 nodes cannot be read from the xpak files, they leave holes", map.data(), s, unread_nodes);
				}

				ZONETOOL_INFO("surf[%u]: origin=(%.1f,%.1f) mapSize=%.1f halfWld=%.1f hOff=%.1f hScale=%.1f nodes=%u cutout_tris=%u clipped_tris=%u baked_z=[%.1f,%.1f] node_bounds_z=[%.1f,%.1f] max_z_err=%.1f",
					s, surf.surfaceMapOrigin[0], surf.surfaceMapOrigin[1], surf.surfaceMapWorldSize, surf.halfWldSize,
					surf.heightOffset, surf.heightScale, baked_nodes, cutout_tris, clipped_tris, surf_zmin, surf_zmax, node_zmin, node_zmax, max_z_err);
			}

			if (new_surfaces.empty())
			{
				return;
			}

			dv.posDataSize = static_cast<unsigned int>(pos_data.size());
			dv.posData = terrain_alloc.allocate_array<char>(dv.posDataSize);
			std::memcpy(dv.posData, pos_data.data(), dv.posDataSize);
			dv.auxDataSize = static_cast<unsigned int>(aux_data.size());
			dv.auxData = terrain_alloc.allocate_array<char>(dv.auxDataSize);
			std::memcpy(dv.auxData, aux_data.data(), dv.auxDataSize);
			dv.indexCount = static_cast<unsigned int>(indices.size());
			dv.indices = terrain_alloc.allocate_array<unsigned short>(dv.indexCount);
			std::memcpy(dv.indices, indices.data(), sizeof(unsigned short) * dv.indexCount);

			const auto added = static_cast<unsigned int>(new_surfaces.size());
			const auto old_count = asset->surfaces.count;
			const auto insert_at = asset->modelCount ? asset->models[0].startSurfIndex + asset->models[0].surfaceCount : old_count;

			auto* merged_surfaces = terrain_alloc.allocate_array<GfxSurface>(old_count + added);
			auto* merged_bounds = terrain_alloc.allocate_array<GfxSurfaceBounds>(old_count + added);
			std::memcpy(merged_surfaces, asset->surfaces.surfaces, sizeof(GfxSurface) * insert_at);
			std::memcpy(merged_surfaces + insert_at, new_surfaces.data(), sizeof(GfxSurface) * added);
			std::memcpy(merged_surfaces + insert_at + added, asset->surfaces.surfaces + insert_at, sizeof(GfxSurface) * (old_count - insert_at));
			std::memcpy(merged_bounds, asset->surfaces.surfaceBounds, sizeof(GfxSurfaceBounds) * insert_at);
			std::memcpy(merged_bounds + insert_at, new_bounds.data(), sizeof(GfxSurfaceBounds) * added);
			std::memcpy(merged_bounds + insert_at + added, asset->surfaces.surfaceBounds + insert_at, sizeof(GfxSurfaceBounds) * (old_count - insert_at));

			asset->surfaces.count = old_count + added;
			asset->surfaces.surfaces = merged_surfaces;
			asset->surfaces.surfaceBounds = merged_bounds;

			const auto old_sd_count = asset->surfaces.surfDataCount;
			auto* merged_sd = terrain_alloc.allocate_array<GfxWorldSurfData>(old_sd_count + added);
			std::memcpy(merged_sd, asset->surfaces.surfData, sizeof(GfxWorldSurfData) * old_sd_count);
			std::memcpy(merged_sd + old_sd_count, new_surf_data.data(), sizeof(GfxWorldSurfData) * added);
			asset->surfaces.surfDataCount = old_sd_count + added;
			asset->surfaces.surfData = merged_sd;

			if (asset->modelCount)
			{
				asset->models[0].surfaceCount += added;
				for (int m = 1; m < asset->modelCount; m++)
				{
					if (asset->models[m].startSurfIndex >= insert_at)
					{
						asset->models[m].startSurfIndex += added;
					}
				}
			}

			for (auto l = 0u; asset->shadowGeomOptimized && l < asset->primaryLightCount; l++)
			{
				auto& geom = asset->shadowGeomOptimized[l];
				for (auto j = 0u; geom.sortedSurfIndex && j < geom.surfaceCount; j++)
				{
					if (geom.sortedSurfIndex[j] >= insert_at)
					{
						geom.sortedSurfIndex[j] += added;
					}
				}
			}

			baked_terrain_surfaces()[asset] = { insert_at, added };
			ZONETOOL_INFO("gfxworld \"%s\": baked %u StTerrain level-0 surface(s) into zone 0", asset->name, added);
		}

		void set_water_height(target::WaterSystem& water, const float height)
		{
			auto& world = water.world;
			const auto offset = height - world.mins[2];
			world.mins[2] += offset;
			world.maxs[2] += offset;

			for (auto i = 0u; i < world.tileCount; i++)
			{
				world.tiles[i].center[2] += offset;
			}

			auto* cells = reinterpret_cast<target::WaterWorldCell*>(world.unknown50);
			auto* infos = reinterpret_cast<target::WaterWorldCellInfo*>(world.unknown68);
			for (auto i = 0u; i < world.cellCount; i++)
			{
				cells[i].height += offset;
				infos[i].height += offset;
				infos[i].unknown10 += offset;
				infos[i].unknown18 += offset;
			}
		}

		void dump_stock_image(target::GfxImage* image)
		{
			if (image)
			{
				zonetool::iw9::gfx_image::dump(image);
			}
		}

		void convert_ocean(const GfxWorld* asset, target::GfxWorld* result, utils::memory::allocator& allocator)
		{
			const auto sea_level = gfxworld::find_sea_level(asset);
			if (!sea_level)
			{
				return;
			}

			with_stock_ocean([&](const target::loaded_zone& zone)
			{
				const auto* donor = static_cast<const target::GfxWorld*>(find_zone_asset(zone, target::ASSET_TYPE_GFXWORLD));
				auto* water = donor ? donor->unknown24C8.unknown18 : nullptr;
				if (!water || !donor->unknown24C8.unknown10)
				{
					ZONETOOL_WARNING("gfxworld \"%s\": the donor zone has no water system, the ocean does not animate", asset->name);
					return;
				}

				set_water_height(*water, *sea_level);
				water->name = target::xhash_named(map_name(asset->name));

				auto& world = water->world;
				for (auto i = 0u; i < world.tileCount; i++)
				{
					for (auto j = 0u; j < world.tiles[i].imageCount; j++)
					{
						dump_stock_image(world.tiles[i].images[j]);
					}
				}

				for (auto i = 0u; i < world.unknown58Count; i++)
				{
					dump_stock_image(world.unknown58[i]);
				}

				for (auto i = 0u; i < world.unknown60Count; i++)
				{
					dump_stock_image(world.unknown60[i]);
				}

				dump_stock_image(donor->unknown24C8.unknown10);
				zonetool::iw9::water_system::dump(water);

				result->unknown24C8.unknown0 = donor->unknown24C8.unknown0;
				result->unknown24C8.unknown10 = allocator.allocate<target::GfxImage>();
				result->unknown24C8.unknown10->name = donor->unknown24C8.unknown10->name;
				result->unknown24C8.unknown18 = allocator.allocate<target::WaterSystem>();
				result->unknown24C8.unknown18->name = water->name;
				ZONETOOL_INFO("gfxworld \"%s\": stock water system at height %.1f, %u tiles, %u cells", asset->name, *sea_level, world.tileCount, world.cellCount);
			});
		}

		void warn_dropped_data(const GfxWorld* asset)
		{
			ZONETOOL_WARNING("gfxworld \"%s\": cells, brush models, decal volumes and volumetrics are not converted", asset->name);
		}
	}

	namespace gfxworld
	{
		std::optional<float> find_sea_level(const GfxWorld* asset)
		{
			std::optional<float> sea_level;
			auto largest_area = 0.0f;
			for (auto i = 0u; i < asset->surfaces.count; i++)
			{
				const auto* material = asset->surfaces.surfaces[i].material;
				const auto& bounds = asset->surfaces.surfaceBounds[i].bounds;
				const auto area = bounds.halfSize[0] * bounds.halfSize[1];
				const auto ocean = material && material->techniqueSet && material->techniqueSet->name
					&& std::string_view(material->techniqueSet->name).find("_ocean") != std::string_view::npos;
				if (material && ((material->contents & PHYSICS_CONTENTS_WATER) || ocean) && bounds.halfSize[2] <= 1.0f && area > largest_area)
				{
					largest_area = area;
					sea_level = bounds.midPoint[2];
				}
			}

			return sea_level;
		}

		target::GfxWorld* convert(const GfxWorld* asset, utils::memory::allocator& allocator)
		{
			const auto* com_world = static_cast<ComWorld*>(db_find_asset(ASSET_TYPE_COMWORLD, asset->name));
			const auto result = allocator.allocate<target::GfxWorld>();
			result->name = target::xhash_named(map_name(asset->name));
			result->baseName = asset->baseName;

			const auto order = order_surfaces(asset);
			convert_bounds(asset, result);
			convert_surfaces(asset, order, result, allocator);
			convert_static_models(asset, result, allocator);
			convert_aabb_tree(asset, result, allocator);
			convert_lights(asset, order, result, allocator);

			result->unknown1990 = 1;
			result->unknown1998 = copied_bytes(&asset->outdoorLookupMatrix[0][0], 16, allocator);

			convert_reflection_probes(asset, result, allocator);
			convert_ies_profiles(asset, com_world, result, allocator);
			convert_heightfields(asset, result, allocator);
			convert_voxel_trees(asset, result, allocator);
			convert_dpvs(asset, result, allocator);
			convert_light_tree(asset, com_world, result, allocator);
			convert_umbra(asset, order, result, allocator);
			convert_transient_zones(asset, result, allocator);
			convert_lightmap_binding(asset, result, allocator);
			convert_ocean(asset, result, allocator);
			warn_dropped_data(asset);
			return result;
		}

		void dump(GfxWorld* asset)
		{
			ensure_stterrain_baked(asset);
			utils::memory::allocator allocator;
			const auto converted = convert(asset, allocator);
			zonetool::iw9::gfx_world::dump(converted);
			add_csv_row("gfx_map", map_name(asset->name));
		}
	}

	namespace gfxworldtransientzone
	{
		namespace
		{
			const GfxWorld* find_world(const GfxWorldTransientZone* asset)
			{
				const GfxWorld* result = nullptr;
				db_enum_assets(ASSET_TYPE_GFXWORLD, [&](void* header)
				{
					const auto world = static_cast<const GfxWorld*>(header);
					const auto index = asset->transientZoneIndex;
					if (result)
					{
						return;
					}

					if (index < std::size(world->draw.transientZones) && world->draw.transientZones[index]
						&& world->draw.transientZones[index]->name && !std::strcmp(world->draw.transientZones[index]->name, asset->name))
					{
						result = world;
					}
					else if (asset->name && world->name && is_world_transient_zone_name(map_name(world->name), asset->name))
					{
						result = world;
					}
				});

				return result;
			}

			transient_zone_list merged_zones(const GfxWorldTransientZone* asset, const GfxWorld* world)
			{
				transient_zone_list zones{};
				if (world && !asset->transientZoneIndex)
				{
					zones = resolve_transient_zones(world);
				}

				if (asset->transientZoneIndex < zones.size())
				{
					zones[asset->transientZoneIndex] = asset;
				}

				return zones;
			}

			void convert_draw_verts(const GfxWorldTransientZone* asset, const GfxWorld* world, const transient_zone_list& zones,
				target::GfxWorldTransientZone* result, utils::memory::allocator& allocator)
			{
				if (!world)
				{
					ZONETOOL_WARNING("transient zone \"%s\": no gfxworld is loaded, the vertex data and the tri clusters are not written", asset->name);
					return;
				}

				const auto geometry = build_world_geometry(world, zones);
				auto& verts = result->drawVerts;
				verts.indexCount = static_cast<unsigned int>(geometry.indices.size());
				verts.indices = allocator.allocate_array<unsigned short>((geometry.indices.size() + 1) & ~1ull);
				std::memcpy(verts.indices, geometry.indices.data(), sizeof(unsigned short) * geometry.indices.size());

				verts.posDataSize = static_cast<unsigned int>(geometry.data.size());
				verts.posData = allocator.allocate_array<char>((geometry.data.size() + 3) & ~3ull);
				std::memcpy(verts.posData, geometry.data.data(), geometry.data.size());

				verts.unknown20Count = static_cast<unsigned int>(geometry.clusters.size());
				verts.unknown20 = allocator.allocate_array<char>(sizeof(target::GfxWorldTriCluster) * geometry.clusters.size());
				std::memcpy(verts.unknown20, geometry.clusters.data(), sizeof(target::GfxWorldTriCluster) * geometry.clusters.size());
			}

			void convert_raw_image(const GfxImageRaw& source, target::GfxImageRaw& result)
			{
				const auto format = gfximage::convert_format(source.desc.format);
				const auto flags = gfximage::convert_flags(source.desc.flags);
				if (!format || !flags)
				{
					return;
				}

				result.desc.format = static_cast<target::GfxPixelFormat>(*format);
				result.desc.flags = *flags;
				result.desc.totalSize = source.desc.totalSize;
				result.desc.width = source.desc.width;
				result.desc.height = source.desc.height;
				result.desc.depth = source.desc.depth;
				result.desc.numElements = source.desc.numElements;
				result.desc.levelCount = source.desc.levelCount;
				result.pixels = source.pixels;
			}

			bool compress_lightmap_direction(const GfxImageRaw& source, target::GfxImageRaw& result, utils::memory::allocator& allocator)
			{
				if (source.desc.format != GFX_PF_R8G8B8A8 || source.desc.levelCount != 1 || source.desc.depth != 1 || source.desc.numElements != 1)
				{
					return false;
				}

				DirectX::ScratchImage direction;
				if (FAILED(direction.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM, source.desc.width, source.desc.height, 1, 1))
					|| direction.GetPixelsSize() != source.desc.totalSize)
				{
					return false;
				}

				std::memcpy(direction.GetPixels(), source.pixels, source.desc.totalSize);
				const auto compressed = image_compress::compress(direction, DXGI_FORMAT_BC5_UNORM, DirectX::TEX_COMPRESS_DEFAULT);
				if (!compressed)
				{
					return false;
				}

				convert_raw_image(source, result);
				result.desc.format = target::GFX_PF_BC5;
				result.desc.totalSize = static_cast<unsigned int>(compressed->GetPixelsSize());
				result.pixels = allocator.allocate_array<char>(result.desc.totalSize);
				std::memcpy(result.pixels, compressed->GetPixels(), result.desc.totalSize);
				return true;
			}

			void convert_lightmap(const GfxLightmapRaw& source, const GfxLightmapType type, const unsigned int index, target::GfxLightmapRaw& result,
				utils::memory::allocator& allocator)
			{
				for (auto t = 0u; t < std::size(source.textures); t++)
				{
					convert_raw_image(source.textures[t], result.textures[t]);
				}

				if (type == GFX_LIGHTMAP_TYPE_AB_LIGHTING && !compress_lightmap_direction(source.textures[2], result.textures[2], allocator))
				{
					ZONETOOL_WARNING("lightmap %u: AB_LIGHTING direction texture not converted to BC5", index);
				}
			}

			target::GfxLightmapAtlasDataTemp* convert_lightmaps(const transient_zone_list& zones, utils::memory::allocator& allocator)
			{
				const auto first = std::ranges::find_if(zones, [](const auto* zone) { return zone && zone->tempLightmapData; });
				if (first == zones.end())
				{
					return nullptr;
				}

				const auto type = (*first)->tempLightmapData->lightmapType;
				const auto result = allocator.allocate<target::GfxLightmapAtlasDataTemp>();
				result->lightmapType = convert_lightmap_type(type);

				auto dropped = 0u;
				for (const auto* zone : zones)
				{
					const auto* source = zone ? zone->tempLightmapData : nullptr;
					if (!source)
					{
						continue;
					}

					if (source->lightmapType != type)
					{
						ZONETOOL_WARNING("transient zone \"%s\": lightmap type %d is not the type %d of zone 0", zone->name, source->lightmapType, type);
					}

					for (auto i = 0u; i < source->numLightmaps && i < std::size(source->lightmaps); i++)
					{
						const auto index = source->firstLightmapIndex + i;
						if (index >= std::size(result->lightmaps))
						{
							dropped++;
							continue;
						}

						convert_lightmap(source->lightmaps[i], type, index, result->lightmaps[index], allocator);
						result->numLightmaps = std::max(result->numLightmaps, index + 1);
					}
				}

				if (dropped)
				{
					ZONETOOL_WARNING("%u lightmaps are dropped, one transient zone holds %zu lightmaps", dropped, std::size(result->lightmaps));
				}

				if (type == GFX_LIGHTMAP_TYPE_AB_LIGHTING)
				{
					ZONETOOL_WARNING("AB_LIGHTING lightmaps converted to type 1, baked sun visibility dropped");
				}

				return result;
			}

			target::GfxLightGridVolume* convert_light_grid_volume(const GfxGpuLightGrid* source, utils::memory::allocator& allocator)
			{
				if (!source || !source->probeCount)
				{
					return nullptr;
				}

				static_assert(sizeof(GfxSHCompressedProbeData) == 0x20);
				static_assert(sizeof(GfxGpuLightGridTetrahedron) == 0x10);
				static_assert(sizeof(GfxGpuLightGridTetrahedronNeighbors) == 0x10);
				static_assert(sizeof(GfxGpuLightGridTetrahedronVisibility) == 0x40);
				static_assert(sizeof(GfxGpuLightGridVoxelStartTetrahedron) == 0x4);
				static_assert(sizeof(GfxVoxelTreeHeader) == 0x40);
				static_assert(sizeof(GfxVoxelTopDownViewNode) == 0xC);
				static_assert(sizeof(GfxVoxelInternalNode) == 0x10);

				const auto volume = allocator.allocate<target::GfxLightGridVolume>();
				volume->unknown70Count = source->probeCount;
				volume->fallbackProbeUseCustomSample = source->fallbackProbeUseCustomSample ? 1 : 0;
				std::memcpy(volume->fallbackProbeCustomSamplePos, source->fallbackProbeCustomSamplePos, sizeof(vec3_t));
				volume->volumeCount = source->zoneCount;

				if (source->zoneCount && source->zones)
				{
					volume->unknown18 = allocator.allocate_array<char>(0x1C * source->zoneCount);
					for (auto i = 0u; i < source->zoneCount; i++)
					{
						std::memcpy(volume->unknown18 + 0x1C * i, &source->zones[i], 0x1C);
					}
				}

				if (source->zoneCount && source->zoneVoxelTrees)
				{
					volume->voxelTrees = allocator.allocate_array<target::GfxLightGridVoxelTree>(source->zoneCount);
					for (auto i = 0u; i < source->zoneCount; i++)
					{
						const auto& in = source->zoneVoxelTrees[i];
						auto& out = volume->voxelTrees[i];
						out.unknown28Count = in.topDownViewNodeCount;
						out.unknown30Count = in.internalNodeCount;
						out.unknown20 = reinterpret_cast<char*>(in.treeHeader);
						out.unknown28 = reinterpret_cast<char*>(in.topDownViewNodes);
						out.unknown30 = reinterpret_cast<char*>(in.internalNodes);
					}
				}

				volume->tetrahedronCount = source->tetrahedronCount;
				volume->tetrahedronCountVisible = source->tetrahedronCountVisible;
				volume->voxelStartTetrahedronCount = source->voxelStartTetrahedronCount;
				volume->unknown70 = reinterpret_cast<char*>(source->probes);

				const auto geom = allocator.allocate<target::GfxLightGridVolumeUnknown80>();
				geom->unknown10Count = source->probeCount;
				geom->unknown18Count = source->tetrahedronCount;
				geom->unknown28Count = source->tetrahedronCountVisible;
				geom->unknown30Count = source->voxelStartTetrahedronCount;
				geom->unknown10 = reinterpret_cast<char*>(source->probePositions);
				geom->unknown18 = reinterpret_cast<char*>(source->tetrahedrons);
				geom->unknown20 = reinterpret_cast<char*>(source->tetrahedronNeighbors);
				geom->unknown28 = reinterpret_cast<char*>(source->tetrahedronVisibility);
				geom->unknown30 = reinterpret_cast<char*>(source->voxelStartTetrahedron);
				volume->unknown80 = geom;

				std::memcpy(volume->boundingVolume, source->boundingVolume, sizeof(volume->boundingVolume));
				return volume;
			}

			bool copy_atlas_texture(const GfxImageRaw& source, const unsigned int tiles_x, const unsigned int tiles_y, const unsigned int size,
				const unsigned int depth, const unsigned int width, const unsigned int first_slice, char* pixels)
			{
				const auto source_width = tiles_x * size;
				const auto source_height = tiles_y * size;
				if (!source.pixels || source.desc.width != source_width || source.desc.height != source_height || source.desc.depth != depth
					|| source.desc.levelCount != 1 || source.desc.totalSize != 4ull * source_width * source_height * depth)
				{
					return false;
				}

				for (auto z = 0u; z < depth; z++)
				{
					for (auto y = 0u; y < source_height; y++)
					{
						const auto target_y = (y / size) * width + y % size;
						for (auto tile = 0u; tile < tiles_x; tile++)
						{
							const auto* src = source.pixels + 4ull * ((z * source_height + y) * source_width + tile * size);
							auto* dst = pixels + 4ull * (((first_slice + z) * tiles_y * width + target_y) * tiles_x * width + tile * width);
							std::memcpy(dst, src, 4ull * size);
						}
					}
				}

				return true;
			}

			void make_atlas_texture(const GfxImageRaw& source, const unsigned int tiles_x, const unsigned int tiles_y, const unsigned int width,
				const unsigned int depth, target::GfxImageRaw& result, utils::memory::allocator& allocator)
			{
				convert_raw_image(source, result);
				result.desc.width = static_cast<unsigned short>(tiles_x * width);
				result.desc.height = static_cast<unsigned short>(tiles_y * width);
				result.desc.depth = static_cast<unsigned short>(depth);
				result.desc.totalSize = 4 * tiles_x * width * tiles_y * width * depth;
				result.pixels = allocator.allocate_array<char>(result.desc.totalSize);
			}

			void rescale_packing(LightGridVolumePackingParams& params, const GfxLightGridVolumeAtlasDataTemp& atlas, const unsigned int width,
				const unsigned int depth, const unsigned int first_slice)
			{
				const auto xy = static_cast<float>(atlas.m_widthAndHeight) / static_cast<float>(width);
				const auto z = static_cast<float>(atlas.m_depth) / static_cast<float>(depth);
				params.m_uvScale[0] *= xy;
				params.m_uvScale[1] *= xy;
				params.m_uvScale[2] *= z;
				params.m_uvBias[0] *= xy;
				params.m_uvBias[1] *= xy;
				params.m_uvBias[2] = (params.m_uvBias[2] * static_cast<float>(atlas.m_depth) + static_cast<float>(first_slice)) / static_cast<float>(depth);
			}

			target::GfxLightGridAtlas* merge_light_grid_atlases(const transient_zone_list& zones, const unsigned int volume_count, utils::memory::allocator& allocator)
			{
				static_assert(sizeof(LightGridVolumePackingParams) == 0x20);
				static_assert(sizeof(LightGridVolumeTransformParams) == 0x40);

				const GfxLightGridVolumeAtlasDataTemp* first = nullptr;
				auto width = 0u;
				auto depth = 0u;
				for (const auto* zone : zones)
				{
					if (const auto* atlas = zone ? zone->gpuLightGrid.tempLightGridVolumeData : nullptr)
					{
						first = first ? first : atlas;
						width = std::max(width, atlas->m_widthAndHeight);
						depth += atlas->m_depth;
					}
				}

				if (!first || !width || !depth)
				{
					return nullptr;
				}

				const auto result = allocator.allocate<target::GfxLightGridAtlas>();
				result->widthAndHeight = width;
				result->depth = depth;
				result->entryCount = volume_count;
				make_atlas_texture(first->m_textures[0], 1, 1, width, depth, result->images[0], allocator);
				make_atlas_texture(first->m_textures[1], 2, 3, width, depth, result->images[1], allocator);

				const auto packing = allocator.allocate_array<LightGridVolumePackingParams>(volume_count);
				const auto transforms = allocator.allocate_array<LightGridVolumeTransformParams>(volume_count);
				auto first_volume = 0u;
				auto first_slice = 0u;
				for (const auto* zone : zones)
				{
					if (!zone)
					{
						continue;
					}

					const auto count = zone->gpuLightGrid.staticModelVolumeCount;
					const auto* atlas = zone->gpuLightGrid.tempLightGridVolumeData;
					if (!atlas)
					{
						if (count)
						{
							ZONETOOL_WARNING("transient zone \"%s\": %u static model light grid volumes have no atlas", zone->name, count);
						}

						first_volume += count;
						continue;
					}

					const auto size = atlas->m_widthAndHeight;
					if (!copy_atlas_texture(atlas->m_textures[0], 1, 1, size, atlas->m_depth, width, first_slice, result->images[0].pixels)
						|| !copy_atlas_texture(atlas->m_textures[1], 2, 3, size, atlas->m_depth, width, first_slice, result->images[1].pixels))
					{
						ZONETOOL_WARNING("transient zone \"%s\": the light grid atlas textures have an unknown layout and are not merged", zone->name);
					}

					if (atlas->m_numVolumes == count && atlas->m_packingParams && atlas->m_transformParams)
					{
						for (auto i = 0u; i < count; i++)
						{
							packing[first_volume + i] = atlas->m_packingParams[i];
							rescale_packing(packing[first_volume + i], *atlas, width, depth, first_slice);
							transforms[first_volume + i] = atlas->m_transformParams[i];
						}
					}
					else
					{
						ZONETOOL_WARNING("transient zone \"%s\": %u light grid atlas entries for %u static model volumes", zone->name, atlas->m_numVolumes, count);
					}

					first_volume += count;
					first_slice += atlas->m_depth;
				}

				result->unknown60 = reinterpret_cast<char*>(packing);
				result->unknown70 = reinterpret_cast<char*>(transforms);
				return result;
			}

			void convert_light_grid(const transient_zone_list& zones, target::GfxTransientLightGrid& result, utils::memory::allocator& allocator)
			{
				static_assert(sizeof(GfxStaticModelLightGridVolume) == 0x40);

				result.volume = zones[0] ? convert_light_grid_volume(zones[0]->gpuLightGrid.gpuLightGrid, allocator) : nullptr;

				auto volume_count = 0u;
				for (auto i = 0u; i < zones.size(); i++)
				{
					if (!zones[i])
					{
						continue;
					}

					volume_count += zones[i]->gpuLightGrid.staticModelVolumeCount;
					if (const auto* grid = zones[i]->gpuLightGrid.gpuLightGrid; i && grid && grid->probeCount)
					{
						ZONETOOL_WARNING("transient zone \"%s\": the light grid volume is dropped, only zone 0 keeps one", zones[i]->name);
					}
				}

				if (!volume_count)
				{
					return;
				}

				const auto volumes = allocator.allocate_array<GfxStaticModelLightGridVolume>(volume_count);
				auto next = 0u;
				for (const auto* zone : zones)
				{
					if (!zone)
					{
						continue;
					}

					const auto& grid = zone->gpuLightGrid;
					if (grid.staticModelVolumes)
					{
						std::memcpy(volumes + next, grid.staticModelVolumes, sizeof(GfxStaticModelLightGridVolume) * grid.staticModelVolumeCount);
					}

					next += grid.staticModelVolumeCount;
				}

				result.unknown18Count = volume_count;
				result.unknown18 = reinterpret_cast<char*>(volumes);
				result.atlas = merge_light_grid_atlases(zones, volume_count, allocator);
			}

			target::GfxTransientReflectionProbes* convert_reflection_probes(const transient_zone_list& zones, utils::memory::allocator& allocator)
			{
				std::vector<unsigned short> instances;
				std::vector<const GfxImageReflectionProbe*> buckets;
				auto found = false;
				for (const auto* zone : zones)
				{
					const auto* source = zone ? zone->reflectionProbes : nullptr;
					if (!source)
					{
						continue;
					}

					found = true;
					if (source->reflectionProbeInstances)
					{
						instances.insert(instances.end(), source->reflectionProbeInstances, source->reflectionProbeInstances + source->reflectionProbeInstanceCount);
					}

					for (auto i = 0u; source->exclusiveProbeBuckets && i < source->exclusiveProbeBucketCount; i++)
					{
						buckets.emplace_back(&source->exclusiveProbeBuckets[i]);
					}
				}

				if (!found)
				{
					return nullptr;
				}

				const auto result = allocator.allocate<target::GfxTransientReflectionProbes>();
				result->probeCount = static_cast<unsigned short>(instances.size());
				result->bucketCount = static_cast<unsigned short>(buckets.size());
				result->instances = allocator.allocate_array<unsigned short>(instances.size());
				std::memcpy(result->instances, instances.data(), sizeof(unsigned short) * instances.size());
				result->probes = allocator.allocate_array<char>(0x9C * instances.size());

				result->buckets = allocator.allocate_array<target::GfxImageReflectionProbe>(buckets.size());
				for (auto i = 0u; i < buckets.size(); i++)
				{
					result->buckets[i].totalSize = buckets[i]->totalSize;
					result->buckets[i].elementCount = buckets[i]->elementCount;
					result->buckets[i].pixels = buckets[i]->pixels;
				}

				return result;
			}

			target::GfxTransientCollections* convert_collections(const transient_zone_list& zones, utils::memory::allocator& allocator)
			{
				std::vector<unsigned short> collections;
				for (const auto* zone : zones)
				{
					if (zone && zone->collections)
					{
						collections.insert(collections.end(), zone->collections, zone->collections + zone->collectionCount);
					}
				}

				if (collections.empty())
				{
					return nullptr;
				}

				const auto result = allocator.allocate<target::GfxTransientCollections>();
				result->collectionCount = static_cast<unsigned int>(collections.size());
				result->collections = allocator.allocate_array<unsigned short>(collections.size());
				std::memcpy(result->collections, collections.data(), sizeof(unsigned short) * collections.size());
				return result;
			}
		}

		target::GfxWorldTransientZone* convert(const GfxWorldTransientZone* asset, utils::memory::allocator& allocator)
		{
			const auto world = find_world(asset);
			const auto zones = merged_zones(asset, world);

			const auto result = allocator.allocate<target::GfxWorldTransientZone>();
			result->name = target::xhash_named(asset->name);
			result->unknown8 = allocator.allocate_array<char>(0x10);
			result->unknown10 = 0x9072F15F;
			result->transientZoneIndex = asset->transientZoneIndex;

			convert_draw_verts(asset, world, zones, result, allocator);
			result->collections = convert_collections(zones, allocator);
			result->tempLightmapData = convert_lightmaps(zones, allocator);
			convert_light_grid(zones, result->lightGrid, allocator);
			result->reflectionProbes = convert_reflection_probes(zones, allocator);

			ZONETOOL_WARNING("transient zone \"%s\": decal volumes and the sun shadow are not converted", asset->name);
			return result;
		}

		void dump(GfxWorldTransientZone* asset)
		{
			if (asset->transientZoneIndex)
			{
				ZONETOOL_INFO("transient zone \"%s\" is merged into zone 0", asset->name);
				return;
			}

			if (const auto* world = find_world(asset))
			{
				ensure_stterrain_baked(const_cast<GfxWorld*>(world));
			}

			utils::memory::allocator allocator;
			const auto converted = convert(asset, allocator);
			zonetool::iw9::gfx_world_transient_zone::dump(converted);
			add_csv_row("gfx_map_trzone", asset->name);
		}
	}
}
