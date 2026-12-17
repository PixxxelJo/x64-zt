#include <std_include.hpp>

#include "../include.hpp"
#include "gfxworld.hpp"
#include "gfximage.hpp"
#include "xsurface.hpp"
#include "xmodel.hpp"

namespace zonetool::jup::converter::t10::gfxworld
{
	namespace
	{
		namespace target = zonetool::t10;

		struct packed_surface
		{
			unsigned int offset;
			unsigned int size;
		};

		struct packed_draw_verts
		{
			std::vector<target::XSurfaceTriCluster> clusters;
			std::string stream;
			std::unordered_map<unsigned int, packed_surface> surfaces;
		};

		using packed_zones = std::unordered_map<unsigned int, std::optional<packed_draw_verts>>;

		template <typename T>
		T* copy_array(const T* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<T>(count);
			std::memcpy(result, source, count * sizeof(T));
			return result;
		}

		template <typename T, typename S>
		T* copy_bytes(const S* source, const std::size_t size, utils::memory::allocator& allocator)
		{
			if (!source || !size)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<unsigned char>(size);
			std::memcpy(result, source, size);
			return reinterpret_cast<T*>(result);
		}

		const GfxWorldSurface* world_surfaces(const GfxWorld* world)
		{
			return reinterpret_cast<const GfxWorldSurface*>(world->surfaces.surfaces);
		}

		const unsigned short* world_surface_zones(const GfxWorld* world)
		{
			return reinterpret_cast<const unsigned short*>(world->surfaces.surfaceTransientZones);
		}

		const GfxWorld* find_world()
		{
			const GfxWorld* world{};
			db_enum_assets(ASSET_TYPE_GFXWORLD, [&](void* header)
			{
				world = static_cast<const GfxWorld*>(header);
			});
			return world;
		}

		std::optional<unsigned int> find_zone_index(const GfxWorld* world, const GfxWorldTransientZone* zone)
		{
			for (auto i = 0u; i < world->transientZoneCount && i < std::size(world->transientZones); i++)
			{
				if (world->transientZones[i] && world->transientZones[i]->name.value == zone->name.value)
				{
					return i;
				}
			}
			return {};
		}

		std::optional<packed_draw_verts> pack_draw_verts(const GfxWorld* world, const unsigned int zone_index, const GfxWorldTransientZone* zone)
		{
			const auto& verts = zone->drawVerts;
			const auto infos = world_surfaces(world);
			const auto zones = world_surface_zones(world);
			const auto clusters = reinterpret_cast<const XSurfaceTriCluster*>(verts.unknown20);
			if (!infos || !zones || !clusters || !verts.unknown28)
			{
				return {};
			}

			const auto name = xhash_name(zone->name);
			const std::string packed(verts.unknown28, verts.unknown28Size);
			packed_draw_verts result;
			result.clusters.resize(verts.unknown20Count);
			for (auto surface = 0u; surface < world->surfaces.count; surface++)
			{
				const auto& info = infos[surface];
				if (zones[surface] != zone_index || !info.clusterCount)
				{
					continue;
				}

				const auto base = static_cast<unsigned int>(result.stream.size());
				for (auto c = info.firstCluster; c < info.firstCluster + info.clusterCount; c++)
				{
					if (c >= verts.unknown20Count)
					{
						ZONETOOL_ERROR("gfxworldtransientzone \"%s\": surface %u has cluster %u of %u", name.data(), surface, c, verts.unknown20Count);
						return {};
					}

					const auto& cluster = clusters[c];
					const auto triangles = xsurface::unpack_cluster(packed, static_cast<std::size_t>(info.packedIndexOffset) + cluster.packedIndexOffset,
						cluster.vertCount, cluster.triCount);
					if (!triangles || !cluster.vertCount || !cluster.triCount)
					{
						ZONETOOL_ERROR("gfxworldtransientzone \"%s\": cluster %u has bad packed indices", name.data(), c);
						return {};
					}

					auto& converted = result.clusters[c];
					converted.mins = cluster.mins;
					converted.maxs = cluster.maxs;
					converted.triOffset = cluster.triOffset;
					converted.lastTri = cluster.triCount - 1u;
					converted.vertListOffset = cluster.vertListOffset;
					converted.lastVert = cluster.vertCount - 1u;
					converted.packedIndexOffset = static_cast<unsigned int>(result.stream.size()) - base;
					result.stream += xsurface::pack_cluster(*triangles, cluster.vertCount, converted.indexDeltaBits);
				}

				result.surfaces[surface] = {base, static_cast<unsigned int>(result.stream.size()) - base};
			}

			return result;
		}

		packed_zones pack_world_zones(const GfxWorld* world)
		{
			packed_zones result;
			const auto zones = world_surface_zones(world);
			for (auto i = 0u; zones && i < world->surfaces.count; i++)
			{
				const auto zone_index = zones[i];
				if (result.contains(zone_index) || zone_index >= std::size(world->transientZones) || !world->transientZones[zone_index])
				{
					continue;
				}

				const auto zone = static_cast<const GfxWorldTransientZone*>(db_find_asset(ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE,
					xhash_name(world->transientZones[zone_index]->name)));
				result.emplace(zone_index, zone ? pack_draw_verts(world, zone_index, zone) : std::nullopt);
			}
			return result;
		}

		const packed_surface* find_packed_surface(const GfxWorld* world, const packed_zones& packed, const unsigned int surface)
		{
			const auto entry = packed.find(world_surface_zones(world)[surface]);
			if (entry == packed.end() || !entry->second)
			{
				return nullptr;
			}

			const auto found = entry->second->surfaces.find(surface);
			return found != entry->second->surfaces.end() ? &found->second : nullptr;
		}

		unsigned short convert_surface_mask(const unsigned short mask)
		{
			auto result = static_cast<unsigned short>(mask | 0x80);
			if (mask & 0x8)
			{
				result |= 0x100;
			}
			return result;
		}

		unsigned char* convert_surface_records(const GfxWorld* world, const packed_zones& packed, utils::memory::allocator& allocator)
		{
			const auto infos = world_surfaces(world);
			const auto count = world->surfaces.count;
			if (!infos || !world->surfaces.surfaceTransientZones || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldSurface>(count);
			for (auto i = 0u; i < count; i++)
			{
				const auto& info = infos[i];
				auto& converted = result[i];
				converted.xyzOffset = info.xyzOffset;
				converted.vertListOffset = info.vertListOffset;
				converted.firstCluster = info.firstCluster;
				converted.ugbIndex = info.ugbIndex;
				converted.materialIndex = info.materialIndex;
				converted.triCount = info.triCount;
				converted.clusterCount = info.clusterCount;
				converted.vertexCount = info.vertexCount;
				converted.transientZone = info.transientZone;
				converted.unknown1C = convert_surface_mask(info.unknown1C);
				converted.flags = static_cast<unsigned short>(info.flags & ~0x40);
				converted.unknown20 = info.unknown20;
				converted.unknown22 = info.unknown22;
				converted.packedIndexOffset = info.packedIndexOffset;

				if (const auto packed_info = find_packed_surface(world, packed, i))
				{
					converted.packedIndexOffset = packed_info->offset;
				}
				else if (info.clusterCount)
				{
					ZONETOOL_WARNING("gfxworld: surface %u has no repacked indices", i);
				}
			}

			return reinterpret_cast<unsigned char*>(result);
		}

		unsigned char* convert_ugb_surf_data(const GfxWorld* world, const packed_zones& packed, utils::memory::allocator& allocator)
		{
			const auto count = world->surfaces.ugbSurfDataCount;
			const auto source = reinterpret_cast<const GfxWorldUgbSurfData*>(world->surfaces.ugbSurfData);
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldUgbSurfData>(count);
			static_assert(sizeof(target::GfxWorldUgbSurfData) == sizeof(GfxWorldUgbSurfData));
			std::memcpy(result, source, count * sizeof(target::GfxWorldUgbSurfData));

			const auto infos = world_surfaces(world);
			for (auto i = 0u; infos && i < world->surfaces.count; i++)
			{
				const auto packed_info = find_packed_surface(world, packed, i);
				if (!packed_info || infos[i].ugbIndex >= count)
				{
					continue;
				}

				auto& ugb = result[infos[i].ugbIndex];
				ugb.packedIndexOffset = packed_info->offset;
				ugb.packedIndexSize = packed_info->size;
			}

			return reinterpret_cast<unsigned char*>(result);
		}

		unsigned char* convert_surface_groups(const GfxWorldSurfaces& surfaces, utils::memory::allocator& allocator)
		{
			if (!surfaces.surfaceGroups || !surfaces.surfaceGroupCount)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldSurfaceGroup>(surfaces.surfaceGroupCount);
			for (auto i = 0u; i < surfaces.surfaceGroupCount; i++)
			{
				const auto& group = surfaces.surfaceGroups[i];
				auto& converted = result[i];
				std::memcpy(converted.unknown0, group.unknown0, sizeof(converted.unknown0));
				std::memcpy(&converted.bounds, &group.bounds, sizeof(converted.bounds));
				converted.startSurfIndex = group.startSurfIndex;
				converted.endSurfIndex = group.endSurfIndex;
			}

			return reinterpret_cast<unsigned char*>(result);
		}

		void convert_surfaces(const GfxWorld* world, target::GfxWorldSurfaces& result, utils::memory::allocator& allocator)
		{
			const auto& surfaces = world->surfaces;
			const auto packed = pack_world_zones(world);
			const auto count = surfaces.count;

			result.count = count;
			std::memcpy(result.unknown4, &surfaces.worldSurfaceCount, sizeof(result.unknown4));
			result.ugbSurfDataCount = surfaces.ugbSurfDataCount;
			result.materialCount = surfaces.materialCount;
			result.unknownB0Size = (surfaces.materialCount + 3) & ~3u;
			result.surfaceGroupCount = surfaces.surfaceGroupCount;
			std::memcpy(result.unknown18, surfaces.unknown14, sizeof(result.unknown18));

			result.surfaceGroups = convert_surface_groups(surfaces, allocator);
			result.surfaceIndices = copy_bytes<unsigned int>(surfaces.surfaceIndices, count * sizeof(unsigned int), allocator);
			result.surfaces = convert_surface_records(world, packed, allocator);
			result.surfaceBounds = copy_bytes<unsigned char>(surfaces.surfaceBounds, count * sizeof(Bounds), allocator);
			result.surfaceTransientZones = copy_bytes<unsigned short>(surfaces.surfaceTransientZones, count * sizeof(unsigned short), allocator);

			if (surfaces.materials && surfaces.materialCount)
			{
				result.materials = allocator.allocate_array<target::Material*>(surfaces.materialCount);
				for (auto i = 0u; i < surfaces.materialCount; i++)
				{
					result.materials[i] = surfaces.materials[i] ? name_reference<target::Material>(surfaces.materials[i]->name.value, allocator) : nullptr;
				}
			}

			result.unknownB0 = allocator.allocate_array<unsigned char>(result.unknownB0Size);
			result.ugbSurfData = convert_ugb_surf_data(world, packed, allocator);
			result.vertexQuantization = copy_bytes<unsigned char>(surfaces.vertexQuantization, surfaces.ugbSurfDataCount * 0x10, allocator);
			std::memcpy(result.unknownD0, surfaces.unknownB8, sizeof(result.unknownD0));

			std::memcpy(result.unknownF0.unknown0, surfaces.unknownD8.unknown0, sizeof(result.unknownF0.unknown0));
			result.unknownF0.unknown8Count = surfaces.unknownD8.unknown8;
			result.unknownF0.unknownCCount = surfaces.unknownD8.unknownC;
			std::memcpy(result.unknownF0.unknown10, surfaces.unknownD8.unknown10, sizeof(result.unknownF0.unknown10));
			result.unknownF0.unknown20 = copy_bytes<unsigned int>(surfaces.unknownD8.unknown20, surfaces.unknownD8.unknown8 * sizeof(unsigned int), allocator);
			result.unknownF0.unknown28 = copy_bytes<unsigned int>(surfaces.unknownD8.unknown28, surfaces.unknownD8.unknownC * sizeof(unsigned int), allocator);

			result.unknown124Count = surfaces.unknown10C;
			result.unknown128 = copy_bytes<unsigned char>(surfaces.unknown110, surfaces.unknown10C * 0x20, allocator);
			result.unknown120Count = surfaces.unknown108;
			result.unknown130 = copy_bytes<unsigned char>(surfaces.unknown118, surfaces.unknown108 * 0x30, allocator);
			result.unknown138 = copy_bytes<unsigned int>(surfaces.unknown120, ((surfaces.unknown108 + 0x1F) >> 5) * sizeof(unsigned int), allocator);
			result.unknown140Count = surfaces.unknown128;
			result.unknown148 = copy_bytes<unsigned char>(surfaces.unknown130, surfaces.unknown128 * 0x28, allocator);
			result.unknown160 = copy_bytes<unsigned int>(surfaces.unknown148, surfaces.unknown128 * sizeof(unsigned int), allocator);
			result.unknown154Count = surfaces.unknown13C;
			result.unknown158 = copy_bytes<unsigned char>(surfaces.unknown140, surfaces.unknown13C * 0x10, allocator);
			result.materialFlags = copy_bytes<unsigned int>(surfaces.materialFlags, surfaces.materialCount * sizeof(unsigned int), allocator);
			result.unknown16CCount = surfaces.unknown150;
			result.unknown178 = copy_bytes<unsigned char>(surfaces.unknown160, surfaces.unknown150 * 0x10, allocator);
		}

		void convert_primary_light_counts(const GfxWorldCells& cells, target::GfxWorldPrimaryLightCounts& result)
		{
			result.lastSunPrimaryLightIndex = cells.lastSunPrimaryLightIndex;
			result.primaryLightCount = cells.primaryLightCount;
			result.firstMutablePrimaryLight = cells.firstMutablePrimaryLight;
			result.mutablePrimaryLightCount = cells.mutablePrimaryLightCount;
			result.firstStaticScriptablesPrimaryLight = cells.firstStaticScriptablesPrimaryLight;
			result.staticScriptablesPrimaryLightCount = cells.staticScriptablesPrimaryLightCount;
			result.firstStaticScriptablePrimaryLight = cells.firstStaticScriptablePrimaryLight;
			result.staticScriptablePrimaryLightCount = cells.staticScriptablePrimaryLightCount;
			result.firstMovingScriptablePrimaryLight = cells.firstMovingScriptablePrimaryLight;
			result.movingScriptablePrimaryLightCount = cells.movingScriptablePrimaryLightCount;
			result.staticSpotOmniPrimaryLightCountAligned = cells.staticSpotOmniPrimaryLightCountAligned;
			result.shadowBitsArrayPitch = cells.shadowBitsArrayPitch;
		}

		unsigned int word_count(const unsigned int bit_count)
		{
			return (bit_count + 31) / 32;
		}

		void convert_dpvs_counts(const GfxWorldDpvsStatic& dpvs, target::GfxWorldData& result)
		{
			result.smodelCollectionWordCount = word_count(result.smodels.collectionCount);
			result.surfaceWordCount = word_count(result.surfaces.count);
			result.unknown6240WordCount = word_count(result.surfaces.unknown140Count);
			result.unknown6244WordCount = word_count(result.surfaces.unknown154Count);
			result.unknown6248 = dpvs.smodelCollectionCount;
			result.unknown624C = dpvs.unknown14;
			result.unknown6250 = dpvs.unknown18;
			result.primaryLightWordCount = dpvs.primaryLightWordCount;
			result.probeInstanceWordCount = word_count(result.reflectionProbes.probeCount);
			result.spotOmniLightBitCount = dpvs.spotOmniLightBitCount;
			result.clientWordCount = 7040; // TODO: stock T10 value (3 of 3 maps), JUP has 5504
			result.lightClientWordCount = result.clientWordCount * result.primaryLightWordCount;
			result.umbraType3WordCount = dpvs.umbraType3WordCount;
			result.decalVolumeWordCount = word_count(result.decalVolumes.unknown8Count);
			result.dynEntWordCount = dpvs.dynEntWordCount;
			result.dynEntCount = dpvs.dynEntCount;
			result.dynEntBitCount = dpvs.dynEntBitCount;
			result.dynEntLightBitCount = dpvs.dynEntLightBitCount;
		}

		void convert_dpvs_planes(const GfxWorldDpvsPlanes& planes, target::GfxWorldDpvsPlanes& result, utils::memory::allocator& allocator)
		{
			const auto nodes = reinterpret_cast<const GfxWorldAabbNode*>(planes.nodes);
			if (!nodes || !planes.nodeCount)
			{
				return;
			}

			const auto converted_nodes = allocator.allocate_array<target::GfxWorldAabbNode>(planes.nodeCount);
			for (auto i = 0u; i < planes.nodeCount; i++)
			{
				const auto& node = nodes[i];
				auto& converted = converted_nodes[i];
				std::memcpy(&converted.bounds, &node.bounds, sizeof(converted.bounds));
				converted.startSurfIndex = node.startSurfIndex;
				converted.endSurfIndex = node.endSurfIndex;
				converted.surfaceCount = node.endSurfIndex - node.startSurfIndex;
				converted.childCount = node.childCount;
				converted.startSmodelIndex = node.startSmodelIndex;
				converted.endSmodelIndex = node.endSmodelIndex;
				converted.smodelCount = static_cast<unsigned short>(node.endSmodelIndex - node.startSmodelIndex);
				converted.childrenOffset = node.childrenOffset / static_cast<int>(sizeof(GfxWorldAabbNode))
					* static_cast<int>(sizeof(target::GfxWorldAabbNode));
			}

			result.nodeCount = planes.nodeCount;
			result.nodes = reinterpret_cast<unsigned char*>(converted_nodes);
			result.surfaceIndexCount = planes.surfaceIndexCount;
			result.surfaceIndices = copy_array(planes.surfaceIndices, planes.surfaceIndexCount, allocator);
			result.smodelIndexCount = planes.smodelIndexCount;
			result.smodelIndices = copy_array(planes.smodelIndices, planes.smodelIndexCount, allocator);
		}

		target::GfxWorldHeightfield* convert_heightfields(const GfxWorldUnknown1A70* source, const unsigned int count, utils::memory::allocator& allocator)
		{
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldHeightfield>(count);
			for (auto i = 0u; i < count; i++)
			{
				static_assert(sizeof(result[i].unknown0) == offsetof(GfxWorldUnknown1A70, unknown58));
				std::memcpy(result[i].unknown0, &source[i], sizeof(result[i].unknown0));
				result[i].image = source[i].unknown58 ? name_reference<target::GfxImage>(source[i].unknown58->name.value, allocator) : nullptr;
			}
			return result;
		}

		target::GfxImage** image_references(GfxImage* const* images, const unsigned int count, utils::memory::allocator& allocator)
		{
			if (!images || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxImage*>(count);
			for (auto i = 0u; i < count; i++)
			{
				result[i] = images[i] ? name_reference<target::GfxImage>(images[i]->name.value, allocator) : nullptr;
			}
			return result;
		}

		unsigned int convert_probe_image_indirection(const unsigned int value)
		{
			if ((value >> 20) != 0xFFF)
			{
				ZONETOOL_WARNING("gfxworld: reflection probe image indirection 0x%X has an unknown form", value);
				return value;
			}

			return (0xFFFu << 16) | (value & 0xFFFFF);
		}

		void convert_probe_volumes(const GfxWorldReflectionProbes& source, target::GfxWorldReflectionProbes& result, utils::memory::allocator& allocator)
		{
			if (!source.unknown60 || !source.unknown58)
			{
				return;
			}

			result.volumeCount = source.unknown58;
			result.volumes = allocator.allocate_array<target::GfxWorldProbeVolume>(source.unknown58);
			for (auto i = 0u; i < source.unknown58; i++)
			{
				result.volumes[i].count = 1;
				result.volumes[i].probes = allocator.allocate<target::GfxWorldProbeVolumeProbe>();
				result.volumes[i].probes->probeIndex = static_cast<unsigned short>(i);
			}
		}

		target::GfxTransientReflectionProbes* convert_transient_reflection_probes(const GfxWorldReflectionProbes& source, utils::memory::allocator& allocator)
		{
			if (!source.unknown60 || !source.unknown58)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::GfxTransientReflectionProbes>();
			result->probeCount = static_cast<unsigned short>(source.unknown58);
			result->instances = allocator.allocate_array<unsigned short>(source.unknown58);
			result->probes = allocator.allocate_array<target::GfxTransientReflectionProbe>(source.unknown58);
			for (auto i = 0u; i < source.unknown58; i++)
			{
				result->instances[i] = static_cast<unsigned short>(i);
				std::memcpy(result->probes[i].unknown0, source.unknown60 + i * sizeof(result->probes[i].unknown0), sizeof(result->probes[i].unknown0));
				result->probes[i].unknownF8 = 300.0f; // TODO: stock T10 value (144 of 144 probes)
			}
			return result;
		}

		void convert_reflection_probes(const GfxWorldReflectionProbes& source, target::GfxWorldReflectionProbes& result, utils::memory::allocator& allocator)
		{
			result.imageCount = source.unknown8;
			result.images = image_references(source.unknown10, source.unknown8, allocator);

			result.probeCount = source.unknown4;
			if (source.unknown18 && source.unknown4)
			{
				const auto probes = allocator.allocate_array<target::GfxWorldReflectionProbe>(source.unknown4);
				for (auto i = 0u; i < source.unknown4; i++)
				{
					const auto& probe = source.unknown18[i];
					auto& converted = probes[i];
					std::memcpy(converted.unknown0, probe.unknown0, sizeof(converted.unknown0));
					std::memcpy(converted.origin, probe.origin, sizeof(converted.origin));
					std::memcpy(converted.angles, probe.angles, sizeof(converted.angles));
					converted.startInstance = probe.startInstance;
					converted.endInstance = probe.endInstance;
					converted.probeRelightingIndex = probe.probeRelightingIndex;
					converted.unknown2E = probe.unknown2E;
					converted.probeImageIndirection = convert_probe_image_indirection(probe.probeImageIndirection);
				}
				result.probes = reinterpret_cast<unsigned char*>(probes);
			}

			result.unknown48Count = source.unknown20;
			result.unknown10 = copy_bytes<unsigned char>(source.unknown28, 0x1C * source.unknown20, allocator);
			result.unknown18 = copy_bytes<unsigned char>(source.unknown30, 0x28 * source.unknown20, allocator);
			result.unknown4CCount = source.unknown38;
			result.unknown28 = copy_bytes<unsigned short>(source.unknown40, 2 * source.unknown38, allocator);
			result.unknown50Count = source.unknown48;
			result.unknown20 = image_references(source.unknown50, source.unknown48, allocator);
			result.unknown38 = copy_bytes<unsigned char>(source.unknown78, 0x90 * source.unknown4, allocator);
			convert_probe_volumes(source, result, allocator);

			result.unknown5C = 4000.0f; // TODO: stock T10 value (4 of 4 maps)
			result.unknown60 = 6000.0f;
			result.unknown64 = 31500.0f;
			result.unknown68 = 1;

			if (source.unknown68)
			{
				ZONETOOL_WARNING("gfxworld: %u probe volumes are not converted", source.unknown68);
			}
		}

		void convert_umbra(const GfxWorldUmbra& umbra, target::GfxWorldUmbra& result, utils::memory::allocator& allocator)
		{
			if (!umbra.tomes || !umbra.tomeCount)
			{
				return;
			}

			result.tomeCount = umbra.tomeCount;
			result.tomes = allocator.allocate_array<target::GfxUmbraTome*>(umbra.tomeCount);
			for (auto i = 0u; i < umbra.tomeCount; i++)
			{
				result.tomes[i] = umbra.tomes[i] ? name_reference<target::GfxUmbraTome>(umbra.tomes[i]->name.value, allocator) : nullptr;
			}
		}

		unsigned int leading_opaque_material_count(const GfxSModelSurfMatIndirection* surfaces, const unsigned int surface_count, const unsigned int material_count)
		{
			std::vector<bool> opaque(material_count, true);
			for (auto i = 0u; i < surface_count; i++)
			{
				if (surfaces[i].smodelMaterialIndex < material_count && (surfaces[i].cullType | 0x80) != target::SMODEL_SURF_CULL_OPAQUE)
				{
					opaque[surfaces[i].smodelMaterialIndex] = false;
				}
			}

			auto count = 0u;
			while (count < material_count && opaque[count])
			{
				count++;
			}

			return count;
		}

		target::GfxWorldStaticModelCollection* convert_static_model_collections(const GfxWorld* world, utils::memory::allocator& allocator)
		{
			const auto& smodels = world->smodels;
			const auto source = reinterpret_cast<const GfxStaticModelCollection*>(smodels.collections);
			if (!source || !smodels.collectionCount)
			{
				return nullptr;
			}

			auto stripped = 0u;
			const auto result = allocator.allocate_array<target::GfxWorldStaticModelCollection>(smodels.collectionCount);
			for (auto i = 0u; i < smodels.collectionCount; i++)
			{
				result[i].firstInstance = source[i].firstInstance;
				result[i].instanceCount = source[i].instanceCount;
				result[i].smodelIndex = source[i].smodelIndex;
				result[i].transientGfxWorldPlaced = source[i].transientGfxWorldPlaced;
				result[i].clutterIndex = source[i].clutterIndex;
				result[i].flags = source[i].flags & ~target::STATIC_MODEL_COLLECTION_FLAG_UNKNOWN_40;
				stripped += (source[i].flags & STATIC_MODEL_COLLECTION_FLAG_UNKNOWN_40) != 0;
			}

			if (stripped)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": %u static model collections lose flag 0x40, the runtime queues are not converted", xhash_name(world->name).data(), stripped); // TODO: runtime queues
			}

			return result;
		}

		target::GfxWorldStaticModelIndirection* convert_static_model_indirection(const GfxWorldStaticModels& smodels, utils::memory::allocator& allocator)
		{
			const auto source = reinterpret_cast<const GfxModelStaticIndirection*>(smodels.modelStaticIndirection);
			if (!source || !smodels.instanceCount)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldStaticModelIndirection>(smodels.instanceCount);
			for (auto i = 0u; i < smodels.instanceCount; i++)
			{
				std::memcpy(&result[i].indirection, &source[i], sizeof(result[i].indirection));
				result[i].unknown8 = 0xFFFF0000; // TODO: stock T10 value (99.9% of instances)
			}

			return result;
		}

		target::GfxWorldStaticModelExpansion* convert_static_model_expansion(const GfxWorldStaticModels& smodels, utils::memory::allocator& allocator)
		{
			const auto source = reinterpret_cast<const GfxWorldStaticModelExpansion*>(smodels.smodelExpansionData);
			if (!source || !smodels.modelCount)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldStaticModelExpansion>(smodels.modelCount);
			for (auto i = 0u; i < smodels.modelCount; i++)
			{
				const auto& model = source[i];
				auto& expansion = result[i];
				const auto lod_count = std::min(static_cast<unsigned int>(model.numLods >> 4), static_cast<unsigned int>(std::size(expansion.lodInfo)));

				expansion.firstStaticModelSurfaceIndex = model.firstStaticModelSurfaceIndex;
				expansion.numLods = model.numLods;
				expansion.numSurfs = model.numSurfs;
				std::memcpy(&expansion.modelBounds, &model.modelBounds, sizeof(expansion.modelBounds));

				auto surface = 0u;
				for (auto lod = 0u; lod < lod_count; lod++)
				{
					const auto stored = lod < std::size(model.lodInfo);
					expansion.lodInfo[lod].surfOffset = static_cast<unsigned short>(stored ? model.lodInfo[lod].surfOffset : surface);
					expansion.lodInfo[lod].surfCount = static_cast<unsigned short>(stored ? model.lodInfo[lod].surfCount : model.numSurfs - surface);
					surface = expansion.lodInfo[lod].surfOffset + expansion.lodInfo[lod].surfCount;

					for (auto& distances : expansion.lodDist)
					{
						distances[lod] = model.lodDist[lod + 1]; // TODO: the 3 distance sets of T10 are equal in some stock models
					}
				}
			}

			return result;
		}

		target::GfxWorldStaticModelSurfMaterial* convert_static_model_surface_materials(const GfxWorldStaticModels& smodels, utils::memory::allocator& allocator)
		{
			const auto source = reinterpret_cast<const GfxSModelSurfMatIndirection*>(smodels.smodelSurfMatIndirection);
			if (!source || !smodels.surfaceCount)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::GfxWorldStaticModelSurfMaterial>(smodels.surfaceCount);
			for (auto i = 0u; i < smodels.surfaceCount; i++)
			{
				result[i].smodelMaterialIndex = source[i].smodelMaterialIndex;
				result[i].cullType = source[i].cullType | 0x80; // TODO: set in all stock T10 surfaces
				result[i].unknown3 = (source[i].cullType & target::SMODEL_SURF_CULL_SMALL_TRIANGLE) ? 1 : 0; // TODO: stock T10 rule
				result[i].emitType = source[i].emitType; // TODO: stock T10 has extra bits 0x200, 0x800, 0x2000, 0x4000
			}

			return result;
		}

		void convert_static_models(const GfxWorld* world, target::GfxWorldStaticModels& result, utils::memory::allocator& allocator)
		{
			const auto& smodels = world->smodels;

			result.surfaceCount = smodels.surfaceCount;
			result.modelCount = smodels.modelCount;
			result.collectionCount = smodels.collectionCount;
			result.instanceCount = smodels.instanceCount;
			result.clutterCollectionCount = smodels.clutterCollectionCount;
			result.unknown18Count = smodels.lmapTransformsCount;
			result.materialCount = smodels.materialCount;
			result.unknown20Size = (smodels.materialCount + 3) & ~3u;

			if (smodels.runtimeQueue0Count || smodels.runtimeQueue1Count || smodels.runtimeQueue2Count || smodels.paletteCount)
			{
				ZONETOOL_WARNING("gfxworld \"%s\": the static model runtime queues and palettes are not converted", xhash_name(world->name).data()); // TODO: queues and palettes
			}

			result.surfaces = copy_bytes<unsigned int>(smodels.surfaces, smodels.surfaceCount * sizeof(unsigned int), allocator);

			if (smodels.models && smodels.modelCount)
			{
				result.models = allocator.allocate_array<target::GfxWorldStaticModel>(smodels.modelCount);
				for (auto i = 0u; i < smodels.modelCount; i++)
				{
					if (const auto model = smodels.models[i].unknown0)
					{
						result.models[i].model = xmodel::reference(model, allocator);
					}

					result.models[i].flags = static_cast<unsigned char>(smodels.models[i].unknown8[0] & ~target::STATIC_MODEL_FLAG_UNKNOWN_10);
					std::memcpy(result.models[i].unknown9, smodels.models[i].unknown8 + 1, sizeof(result.models[i].unknown9));
				}
			}

			result.clutterCollections = copy_bytes<unsigned char>(smodels.clutterCollections, smodels.clutterCollectionCount * sizeof(GfxClutterCollection), allocator);
			result.collections = convert_static_model_collections(world, allocator);
			result.instanceFlags = copy_bytes<unsigned char>(smodels.instanceFlags, smodels.instanceCount, allocator); // TODO: JUP values 11, 13, 15 and 17 are not in stock T10
			result.collectionBounds = copy_bytes<unsigned char>(smodels.collectionBounds, smodels.collectionCount * sizeof(Bounds), allocator);

			if (smodels.materials && smodels.materialCount)
			{
				result.materials = allocator.allocate_array<target::Material*>(smodels.materialCount);
				for (auto i = 0u; i < smodels.materialCount; i++)
				{
					result.materials[i] = smodels.materials[i] ? name_reference<target::Material>(smodels.materials[i]->name.value, allocator) : nullptr;
				}
			}

			result.modelStaticIndirection = convert_static_model_indirection(smodels, allocator);
			result.smodelInstanceData = copy_bytes<unsigned char>(smodels.smodelInstanceData, smodels.instanceCount * sizeof(GfxSModelInstanceData), allocator);
			result.unknownE8 = copy_bytes<unsigned char>(smodels.lmapTransforms, smodels.lmapTransformsCount * 0xA, allocator);
			result.smodelSurfData = copy_bytes<unsigned char>(smodels.smodelSurfData, smodels.surfaceCount * sizeof(GfxBaseSModelSurfData), allocator);
			result.unknown108 = copy_bytes<unsigned char>(smodels.clutterCollectionGPUData, smodels.clutterCollectionCount * sizeof(GfxClutterCollectionGPUData), allocator);
			result.smodelExpansionData = convert_static_model_expansion(smodels, allocator);
			result.smodelSurfMatIndirection = convert_static_model_surface_materials(smodels, allocator);
			result.unknown148 = result.unknown20Size ? allocator.allocate_array<unsigned char>(result.unknown20Size) : nullptr;
			result.smodelSurfUGBIndirection = copy_bytes<unsigned int>(smodels.smodelSurfUGBIndirection, smodels.surfaceCount * sizeof(unsigned int), allocator);

			const auto surface_materials = reinterpret_cast<const GfxSModelSurfMatIndirection*>(smodels.smodelSurfMatIndirection);
			const auto opaque_count = surface_materials ? leading_opaque_material_count(surface_materials, smodels.surfaceCount, smodels.materialCount) : 0u;
			result.unknown48 = opaque_count; // TODO: material group counts, no reader found
			result.unknown4C = opaque_count;
			result.unknown54 = smodels.materialCount;
			result.unknown5C = smodels.materialCount;
			result.unknown64 = smodels.materialCount;
		}

		void convert_decal_volumes(const GfxWorldUnknown2580& source, target::GfxWorldDecalVolumes& result, utils::memory::allocator& allocator)
		{
			result.materialCount = source.unknown0;
			result.maskCount = source.unknown4;
			result.unknown8Count = source.unknown8;

			if (source.unknown10 && source.unknown0)
			{
				result.materials = allocator.allocate_array<target::Material*>(source.unknown0);
				for (auto i = 0u; i < source.unknown0; i++)
				{
					result.materials[i] = source.unknown10[i] ? name_reference<target::Material>(source.unknown10[i]->name.value, allocator) : nullptr;
				}
			}

			if (source.unknown18 && source.unknown4)
			{
				result.masks = allocator.allocate_array<target::GfxDecalVolumeMask*>(source.unknown4);
				for (auto i = 0u; i < source.unknown4; i++)
				{
					result.masks[i] = source.unknown18[i] ? name_reference<target::GfxDecalVolumeMask>(source.unknown18[i]->name.value, allocator) : nullptr;
				}
			}

			result.unknown20 = copy_bytes<std::uint64_t>(source.unknown20, source.unknown8 * sizeof(std::uint64_t), allocator);
			result.unknown28 = source.unknown0 ? allocator.allocate_array<unsigned int>(source.unknown0) : nullptr;
			result.unknown30 = source.unknown4 ? allocator.allocate_array<unsigned int>(source.unknown4) : nullptr;
		}

		void convert_umbra_type3_entries(const GfxWorldUnknown4620& source, target::GfxWorldData& result, utils::memory::allocator& allocator)
		{
			std::memcpy(result.unknownAB28, source.unknown0, sizeof(result.unknownAB28));
			result.unknownAB30Count = source.unknown4;
			if (!source.unknown8 || !source.unknown4)
			{
				return;
			}

			result.unknownAB30 = allocator.allocate_array<target::GfxWorldUnknownAB30>(source.unknown4);
			for (auto i = 0u; i < source.unknown4; i++)
			{
				const auto& entry = source.unknown8[i];
				result.unknownAB30[i].count = entry.unknown0;
				result.unknownAB30[i].data = copy_bytes<unsigned int>(entry.unknown8, entry.unknown0 * sizeof(unsigned int), allocator);
			}
		}

		target::GfxWorld* convert(const GfxWorld* asset, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::GfxWorld>();
			result->name.value = asset->name.value;

			const auto data = allocator.allocate<target::GfxWorldData>();
			result->data = data;
			data->name.value = asset->name.value;
			data->baseName = allocator.duplicate_string(asset->baseName ? asset->baseName : "");
			std::memcpy(&data->unknown18, asset->unknown10 + 8, sizeof(data->unknown18));
			data->unknown1C = 0x243;
			data->lastSunPrimaryLightIndex = asset->lastSunPrimaryLightIndex;
			convert_primary_light_counts(asset->cells, data->primaryLightCounts);
			std::memcpy(&data->bounds, &asset->bounds, sizeof(data->bounds));
			std::memcpy(&data->unknown50, &asset->unknown3C, sizeof(data->unknown50));

			convert_dpvs_planes(asset->dpvsPlanes, data->dpvsPlanes, allocator);
			convert_surfaces(asset, data->surfaces, allocator);
			convert_static_models(asset, data->smodels, allocator);
			convert_decal_volumes(asset->unknown15E0, data->decalVolumes, allocator);
			convert_umbra_type3_entries(asset->unknown4620, *data, allocator);

			data->heightfieldCount = static_cast<int>(asset->heightfieldCount);
			data->heightfields = convert_heightfields(asset->heightfields, asset->heightfieldCount, allocator);
			data->unknown5BACCount = static_cast<int>(asset->unknown8B8);
			data->unknown5BB8 = convert_heightfields(asset->unknown8C0, asset->unknown8B8, allocator);

			convert_reflection_probes(asset->reflectionProbes, data->reflectionProbes, allocator);
			convert_dpvs_counts(asset->dpvs, *data);
			convert_umbra(asset->umbra, data->umbra, allocator);

			ZONETOOL_WARNING("gfxworld \"%s\": JUP has no weather, the weather volume is empty", xhash_name(asset->name).data()); // TODO: weather from map data
			data->weather.volumeCount = 1; // sub_68220F0
			data->weather.volumes = allocator.allocate_array<target::GfxWorldWeatherVolume>(1);
			data->volumeLighting = allocator.allocate_array<target::GfxWorldWeatherVolumeLighting*>(1);
			data->volumeLighting[0] = allocator.allocate<target::GfxWorldWeatherVolumeLighting>();

			data->transientZoneCount = asset->transientZoneCount;
			for (auto i = 0u; i < asset->transientZoneCount && i < std::size(asset->transientZones); i++)
			{
				if (asset->transientZones[i])
				{
					data->transientZones[i] = name_reference<target::GfxWorldTransientZone>(asset->transientZones[i]->name.value, allocator);
				}
			}

			return result;
		}

		target::GfxTransientDecalVolumes* convert_transient_decal_volumes(const GfxTransientDecalVolumes* source, utils::memory::allocator& allocator)
		{
			if (!source)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::GfxTransientDecalVolumes>();
			result->decalVolumeCount = source->decalVolumeCount;
			result->firstCollection = source->firstCollection;
			result->collectionCount = source->collectionCount;
			std::memcpy(result->unknown8, source->unknown8, sizeof(result->unknown8));
			result->unknown28Count = source->unknown28Count;
			result->unknown30Count = source->unknown30Count;
			result->unknown28 = copy_array(source->unknown28, source->unknown28Count, allocator);
			result->unknown30 = copy_array(source->unknown30, source->unknown30Count, allocator);
			std::memcpy(result->unknown48, source->unknown48, sizeof(result->unknown48));

			if (source->decalVolumes && source->decalVolumeCount)
			{
				const auto volumes = reinterpret_cast<const GfxDecalVolume*>(source->decalVolumes);
				const auto converted = allocator.allocate_array<target::GfxDecalVolume>(source->decalVolumeCount);
				for (auto i = 0u; i < source->decalVolumeCount; i++)
				{
					std::memcpy(converted[i].origin, volumes[i].origin, sizeof(converted[i].origin));
					std::memcpy(converted[i].unknownC, volumes[i].unknownC, sizeof(converted[i].unknownC));
					converted[i].unknown18[0] = 0x3C00; // half 1.0
					converted[i].unknown18[3] = 0x3C00;
					std::memcpy(converted[i].unknown24, volumes[i].unknown18, sizeof(converted[i].unknown24));
				}
				result->decalVolumes = reinterpret_cast<char*>(converted);
			}

			result->unknown40 = copy_array(source->unknown40, source->decalVolumeCount, allocator);
			result->collectionBounds = copy_bytes<target::Bounds>(source->collectionBounds, source->collectionCount * sizeof(Bounds), allocator);
			result->unknown58 = copy_bytes<char>(source->unknown58, source->decalVolumeCount * 0x10, allocator);
			return result;
		}

		target::GfxTransientUnknownC8* convert_transient_unknown_c8(const GfxTransientUnknown98* source, utils::memory::allocator& allocator)
		{
			if (!source)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::GfxTransientUnknownC8>();
			result->count = source->count;
			if (!source->entries || !source->count)
			{
				return result;
			}

			result->entries = allocator.allocate_array<char>(source->count * 0xA0);
			for (auto i = 0u; i < source->count; i++)
			{
				std::memcpy(result->entries + i * 0xA0, source->entries + i * 0x98, 0x98);
			}

			return result;
		}

		target::GfxLightmapAtlasDataTemp* convert_lightmaps(const GfxLightmapAtlasDataTemp* source, const std::string& zone_name, utils::memory::allocator& allocator)
		{
			if (!source)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::GfxLightmapAtlasDataTemp>();
			result->transientZone = source->transientZone;
			result->numLightmaps = source->numLightmaps;
			result->firstLightmapIndex = source->firstLightmapIndex;
			result->lightmapType = static_cast<target::GfxLightmapType>(source->lightmapType);
			for (auto i = 0u; i < std::size(source->lightmaps); i++)
			{
				for (auto j = 0u; j < std::size(source->lightmaps[i].textures); j++)
				{
					const auto& texture = source->lightmaps[i].textures[j];
					auto& converted = result->lightmaps[i].textures[j];
					std::memcpy(&converted.desc, &texture.desc, sizeof(converted.desc));
					std::memcpy(&converted.textureId, &texture.textureId, sizeof(converted.textureId));

					const auto format = gfximage::convert_format(static_cast<unsigned char>(texture.desc.format));
					if (!format)
					{
						ZONETOOL_WARNING("gfxworldtransientzone \"%s\": lightmap %u texture %u pixel format %u has no T10 format", zone_name.data(), i, j, static_cast<unsigned int>(texture.desc.format));
						continue;
					}

					converted.desc.format = *format;
					converted.pixels = copy_array(texture.pixels, texture.desc.totalSize, allocator);
				}
			}

			return result;
		}

		target::GfxWorldTransientZone* convert(const GfxWorldTransientZone* asset, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::GfxWorldTransientZone>();
			result->name.value = asset->name.value;
			result->unknown8 = allocator.allocate_array<char>(0x10);

			const auto world = find_world();
			const auto zone_index = world ? find_zone_index(world, asset) : std::nullopt;
			const auto packed = zone_index ? pack_draw_verts(world, *zone_index, asset) : std::nullopt;
			if (!packed)
			{
				ZONETOOL_ERROR("gfxworldtransientzone \"%s\": cannot repack the draw vertices", xhash_name(asset->name).data());
				return nullptr;
			}

			std::memcpy(&result->worldKey, world->unknown10 + 8, sizeof(result->worldKey));

			const auto& source = asset->drawVerts;
			auto& verts = result->drawVerts;
			verts.posDataSize = source.posDataSize;
			verts.posData = copy_array(source.posData, (source.posDataSize + 3) & ~3u, allocator);
			verts.indexCount = source.indexCount;
			verts.indices = copy_array(source.indices, (source.indexCount + 1) & ~1u, allocator);
			verts.unknown28Count = static_cast<unsigned int>(packed->clusters.size());
			verts.unknown28 = copy_bytes<char>(packed->clusters.data(), packed->clusters.size() * sizeof(target::XSurfaceTriCluster), allocator);
			verts.unknown30Size = static_cast<unsigned int>(packed->stream.size());
			verts.unknown30 = copy_bytes<char>(packed->stream.data(), packed->stream.size(), allocator);

			result->tempLightmapData = convert_lightmaps(asset->tempLightmapData, xhash_name(asset->name), allocator);
			result->decalVolumes = convert_transient_decal_volumes(asset->decalVolumes, allocator);
			result->unknownC8 = convert_transient_unknown_c8(asset->unknown98, allocator);

			if (asset->umbraTomes && asset->umbraTomeCount)
			{
				result->umbraTomeCount = asset->umbraTomeCount;
				result->umbraTomes = allocator.allocate_array<target::GfxUmbraTome*>(asset->umbraTomeCount);
				for (auto i = 0u; i < asset->umbraTomeCount; i++)
				{
					result->umbraTomes[i] = asset->umbraTomes[i] ? name_reference<target::GfxUmbraTome>(asset->umbraTomes[i]->name.value, allocator) : nullptr;
				}
			}

			const GfxImage* images[] = {asset->image, asset->unknownF0};
			for (auto i = 0u; i < std::size(images); i++)
			{
				result->images[i] = images[i] ? name_reference<target::GfxImage>(images[i]->name.value, allocator) : nullptr;
			}

			if (*zone_index == 0)
			{
				result->reflectionProbes = convert_transient_reflection_probes(world->reflectionProbes, allocator);
			}

			return result;
		}
	}

	void dump(GfxWorld* asset)
	{
		utils::memory::allocator allocator;
		const auto converted = convert(asset, allocator);
		target::gfx_world::dump(converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_GFXWORLD), target::get_asset_name(target::ASSET_TYPE_GFXWORLD, converted));
	}

	void dump(GfxWorldTransientZone* asset)
	{
		utils::memory::allocator allocator;
		const auto converted = convert(asset, allocator);
		if (!converted)
		{
			return;
		}

		target::gfx_world_transient_zone::dump(converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE),
			target::get_asset_name(target::ASSET_TYPE_GFXWORLD_TRANSIENT_ZONE, converted));
	}
}
