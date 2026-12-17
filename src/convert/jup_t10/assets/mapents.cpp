#include <std_include.hpp>

#include "../include.hpp"
#include "havok.hpp"
#include "mapents.hpp"

#include <xsk/gsc/engine/iw9.hpp>

namespace zonetool::jup::converter::t10::mapents
{
	namespace
	{
		namespace target = zonetool::t10;

		enum entity_item_type : std::uint32_t
		{
			ENTITY_ITEM_STRING = 0,
			ENTITY_ITEM_GUID = 1,
			ENTITY_ITEM_VECTOR = 2,
		};

		constexpr std::uint64_t jup_guid_key = 0x1444C67E4377FD04;
		constexpr std::uint64_t t10_guid_key = 0x599A16313F87A971;

		const xsk::gsc::iw9::context& iw9_context()
		{
			static const auto context = []
			{
				auto result = std::make_unique<xsk::gsc::iw9::context>(xsk::gsc::instance::server);
				result->init(xsk::gsc::build::prod, {});
				return result;
			}();
			return *context;
		}

		std::uint64_t scr_hash(const std::string_view name) // XHashScr (0x5AF0460)
		{
			constexpr std::uint8_t salt[]{0x7A, 0x74, 0x40, 0x66, 0x33, 0x79, 0x70, 0x28, 0x64, 0x5B, 0x6B, 0x6B, 0x64, 0x3D, 0x5F, 0x40};
			const auto lower = [](const char c)
			{
				return static_cast<std::uint8_t>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
			};

			if (name.empty())
			{
				return 0;
			}

			auto hash = (lower(name[0]) ^ 0x1C2F2E3C8A257D07ull) * 0x10000000233ull;
			for (const auto c : salt)
			{
				hash = (hash ^ c) * 0x10000000233ull;
			}

			for (const auto c : name.substr(1))
			{
				hash = (hash ^ lower(c)) * 0x10000000233ull;
			}

			return hash;
		}

		std::optional<std::uint64_t> convert_key(const std::uint64_t key)
		{
			if (key == jup_guid_key)
			{
				return t10_guid_key;
			}

			const auto name = iw9_context().hash_name(key);
			if (name.starts_with("_id_"))
			{
				return {};
			}

			return scr_hash(name);
		}

		std::string convert_value(const std::uint64_t key, const std::string_view value)
		{
			if (key == scr_hash("model") && value.starts_with('?'))
			{
				return std::format("?0:{}", value.substr(1));
			}

			return std::string(value);
		}

		struct entity_item
		{
			std::uint64_t key;
			entity_item_type type;
			std::string string;
			std::uint32_t index;
		};

		using entity = std::vector<entity_item>;

		std::vector<entity> read_entities(const MapEntsEntityTable& table, unsigned int& dropped)
		{
			std::vector<entity> entities;
			for (auto i = 0u; i < table.itemCount; i++)
			{
				const auto item = table.items[i];
				if ((item & 0x80000000) || entities.empty())
				{
					entities.emplace_back();
				}

				const auto type = static_cast<entity_item_type>((item >> 28) & 7);
				const auto key_index = (item >> 20) & 0xFF;
				const auto data = item & 0xFFFFF;
				if (key_index >= table.keyCount)
				{
					dropped++;
					continue;
				}

				const auto key = convert_key(table.keys[key_index]);
				if (!key)
				{
					dropped++;
					continue;
				}

				entity_item converted{*key, type, {}, data};
				if (type == ENTITY_ITEM_STRING && data < table.stringPoolSize)
				{
					converted.string = convert_value(*key, &table.stringPool[data]);
				}

				entities.back().emplace_back(std::move(converted));
			}

			return entities;
		}

		void write_entities(const std::vector<entity>& entities, const MapEntsEntityTable& source, target::MapEntsEntityTable& table,
			utils::memory::allocator& allocator)
		{
			std::vector<std::uint32_t> items;
			std::vector<std::uint64_t> keys;
			std::vector<char> pool;
			std::unordered_map<std::uint64_t, std::uint32_t> key_indices;
			std::unordered_map<std::string, std::uint32_t> string_offsets;

			for (const auto& entity : entities)
			{
				auto first = true;
				for (const auto& item : entity)
				{
					auto key_index = key_indices.find(item.key);
					if (key_index == key_indices.end())
					{
						key_index = key_indices.emplace(item.key, static_cast<std::uint32_t>(keys.size())).first;
						keys.emplace_back(item.key);
					}

					auto data = item.index;
					if (item.type == ENTITY_ITEM_STRING)
					{
						auto offset = string_offsets.find(item.string);
						if (offset == string_offsets.end())
						{
							offset = string_offsets.emplace(item.string, static_cast<std::uint32_t>(pool.size())).first;
							pool.insert(pool.end(), item.string.begin(), item.string.end());
							pool.emplace_back(0);
						}

						data = offset->second;
					}

					items.emplace_back((first ? 0x80000000u : 0u) | (item.type << 28) | (key_index->second << 20) | data);
					first = false;
				}
			}

			table.itemCount = static_cast<unsigned int>(items.size());
			table.keyCount = static_cast<unsigned int>(keys.size());
			table.stringPoolSize = static_cast<unsigned int>(pool.size());
			table.items = allocator.allocate_array<unsigned int>(items.size());
			std::memcpy(table.items, items.data(), items.size() * sizeof(std::uint32_t));
			table.keys = allocator.allocate_array<std::uint64_t>(keys.size());
			std::memcpy(table.keys, keys.data(), keys.size() * sizeof(std::uint64_t));
			table.stringPool = allocator.allocate_array<char>(pool.size());
			std::memcpy(table.stringPool, pool.data(), pool.size());

			table.guidCount = source.guidCount;
			table.guids = reinterpret_cast<target::MapEntsGuid*>(allocator.allocate_array<target::MapEntsGuid>(source.guidCount));
			std::memcpy(table.guids, source.guids, sizeof(target::MapEntsGuid) * source.guidCount);
			table.vectorCount = source.vectorCount;
			table.vectors = allocator.allocate_array<vec3_t>(source.vectorCount);
			std::memcpy(table.vectors, source.vectors, sizeof(vec3_t) * source.vectorCount);
		}

		template <typename T>
		T* copy_array(const T* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<T>(count);
			std::memcpy(result, source, sizeof(T) * count);
			return result;
		}

		char* copy_bytes(const void* source, const std::size_t size, utils::memory::allocator& allocator)
		{
			return copy_array(static_cast<const char*>(source), size, allocator);
		}

		target::MapEntsUnknown18* convert_cell_tree(const MapEntsUnknown18* tree, utils::memory::allocator& allocator) // sub_8403F30
		{
			if (!tree)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::MapEntsUnknown18>();
			result->unknown0 = copy_bytes(tree->unknown0, 8 * tree->unknown10, allocator);
			result->unknown8 = copy_bytes(tree->unknown8, 0x18 * tree->unknown10, allocator);
			result->unknown10 = tree->unknown10;
			return result;
		}

		target::MapEntsUnknown38* convert_dyn_ent_tree(const MapEntsUnknown38* tree, utils::memory::allocator& allocator) // sub_2ACCB2A
		{
			if (!tree)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::MapEntsUnknown38>();
			result->unknown0 = convert_cell_tree(tree->unknown0, allocator);
			result->unknown8 = reinterpret_cast<unsigned int*>(copy_bytes(tree->unknown8, sizeof(unsigned int) * tree->unknown28, allocator));
			std::memcpy(result->unknown10, tree->unknown10, sizeof(result->unknown10));
			result->unknown28 = tree->unknown28;
			std::memcpy(result->unknown2C, tree->unknown2C, sizeof(result->unknown2C));
			return result;
		}

		void convert_dyn_ents(const MapEnts* asset, target::MapEntsDynEnts& result, const std::string& map_name, utils::memory::allocator& allocator)
		{
			result.dynEntCount = asset->dynEntCount[0];
			result.dynEntityListsCount = asset->dynEntityListsCount;
			result.dynEntListIds = reinterpret_cast<target::DynEntityListId*>(copy_bytes(asset->dynEntListIds, sizeof(DynEntityListId) * asset->dynEntityListsCount, allocator));
			result.dynEntNoSpatialCount = asset->dynEntNoSpatialCount[0];
			result.dynEntMaxClientHistoryCount = asset->dynEntMaxClientHistoryCount;
			std::memcpy(result.dynEntPosePartCounts, asset->dynEntPosePartCounts, sizeof(result.dynEntPosePartCounts));

			for (auto i = 0; i < 2; i++)
			{
				result.unknown220[i] = convert_dyn_ent_tree(asset->unknown368[i], allocator);
			}

			std::memcpy(result.unknown240, asset->unknown388, sizeof(result.unknown240));

			if (asset->dynEntCount[1] || asset->unknown378[0] || asset->unknown378[1] || asset->unknown390.count || asset->unknown3A0.count)
			{
				ZONETOOL_WARNING("mapents \"%s\": dynent data without a proven T10 slot is not converted", map_name.data());
			}
		}

		target::PhysicsAsset* physics_reference(const PhysicsAsset* asset, utils::memory::allocator& allocator)
		{
			return asset ? name_reference<target::PhysicsAsset>(asset->name.value, allocator) : nullptr;
		}

		std::optional<std::uint32_t> brush_model_index(const entity& entity)
		{
			const auto model_key = scr_hash("model");
			for (const auto& item : entity)
			{
				if (item.key == model_key && item.string.starts_with("?0:"))
				{
					return static_cast<std::uint32_t>(std::stoul(item.string.substr(3)));
				}
			}

			return {};
		}

		target::ScriptBrushModelDef** convert_brush_models(const MapEnts* asset, const std::string& map_name, const std::vector<entity>& entities,
			unsigned int& count, utils::memory::allocator& allocator)
		{
			std::map<std::uint32_t, const entity*> brush_entities;
			for (const auto& entity : entities)
			{
				if (const auto index = brush_model_index(entity))
				{
					brush_entities.try_emplace(*index, &entity);
				}
			}

			if (brush_entities.empty())
			{
				return nullptr;
			}

			count = brush_entities.rbegin()->first + 1;
			const auto result = allocator.allocate_array<target::ScriptBrushModelDef*>(count);
			const auto guid_key = t10_guid_key;
			const auto model_key = scr_hash("model");

			for (auto i = 0u; i < count; i++)
			{
				const auto def = allocator.allocate<target::ScriptBrushModelDef>();
				def->name = target::xhash(std::format("{}_brushmodel_{}", map_name, i));
				result[i] = def;

				const auto submodel = i + 1;
				if (submodel < asset->numSubModels)
				{
					const auto& cmodel = asset->cmodels[submodel];
					def->physicsAsset = physics_reference(cmodel.physicsAsset, allocator);
					std::memcpy(def->midPoint, cmodel.bounds.midPoint, sizeof(def->midPoint));
					std::memcpy(def->halfSize, cmodel.bounds.halfSize, sizeof(def->halfSize));
					def->unknown78 = cmodel.physicsShapeOverrideIdx;
					def->unknown7A = cmodel.navObstacleIdx;
				}

				def->unknown7C = submodel + 1;

				const auto entity = brush_entities.find(i);
				if (entity == brush_entities.end())
				{
					continue;
				}

				auto brush_entity = *entity->second;
				for (auto& item : brush_entity)
				{
					if (item.key == model_key)
					{
						item.string = std::format("*{}", submodel);
					}

					if (item.key == guid_key && item.type == ENTITY_ITEM_GUID && item.index < asset->entityTable.guidCount)
					{
						std::memcpy(&def->guid, &asset->entityTable.guids[item.index], sizeof(def->guid));
					}
				}

				write_entities({brush_entity}, asset->entityTable, def->entityTable, allocator);
				target::script_brush_model::dump(def);
				add_csv_row(target::type_to_string(target::ASSET_TYPE_SCRIPTBRUSHMODEL), target::get_asset_name(target::ASSET_TYPE_SCRIPTBRUSHMODEL, def));
			}

			return result;
		}

		void convert_physics(const MapEntsUnknown48& source, target::MapGamePhysics& physics, utils::memory::allocator& allocator)
		{
			physics.recordCount = source.unknown0;
			if (source.unknown8 && source.unknown0)
			{
				physics.records = allocator.allocate_array<target::MapGamePhysicsRecord>(source.unknown0);
				for (auto i = 0u; i < source.unknown0; i++)
				{
					std::memcpy(physics.records[i].unknown0, source.unknown8[i].unknown0, sizeof(physics.records[i].unknown0));
					physics.records[i].physicsAsset = physics_reference(source.unknown8[i].physicsAsset, allocator);
				}
			}

			physics.unknown34 = source.unknown10;
			physics.unknown8 = copy_bytes(source.unknown18, 0x20 * source.unknown10, allocator);
			physics.unknown38 = source.unknown20;
			physics.unknown10 = copy_bytes(source.unknown28, 0x14 * source.unknown20, allocator);
			physics.unknown3C = source.unknown30;
			physics.unknown18 = copy_bytes(source.unknown38, 0x14 * source.unknown30, allocator);
			physics.unknown40 = source.unknown40;
			physics.unknown20 = copy_bytes(source.unknown48, 0xC * source.unknown40, allocator);
			physics.unknown28 = copy_bytes(source.unknown50, 2 * source.unknown0, allocator);
		}

		void convert_spawn_list(const MapEntsSpawnList& source, target::MapEntsSpawnList& list, utils::memory::allocator& allocator)
		{
			list.count = source.count;
			if (!source.records || !source.count)
			{
				return;
			}

			list.records = allocator.allocate_array<target::MapEntsSpawnRecord>(source.count);
			for (auto i = 0u; i < source.count; i++)
			{
				const auto& record = source.records[i];
				auto& converted = list.records[i];
				std::memcpy(converted.unknown0, record.unknown0, sizeof(converted.unknown0));
				converted.unknown4 = record.unknown4;
				converted.unknown8 = record.unknown8;
				converted.unknownC = record.unknownC;
				std::memcpy(converted.unknown10, record.unknown10, sizeof(record.unknown10));
				std::memcpy(converted.unknown10 + sizeof(record.unknown10), record.unknown10, sizeof(vec3_t)); // TODO: ground point, origin for now

				if (!record.unknown30 || !record.unknown28)
				{
					continue;
				}

				converted.entries = allocator.allocate_array<target::MapEntsSpawnRecordEntry>(record.unknown28);
				for (auto j = 0u; j < record.unknown28; j++)
				{
					std::uint64_t key{};
					std::memcpy(&key, record.unknown30[j].unknown0, sizeof(key));
					const auto converted_key = convert_key(key);
					if (!converted_key)
					{
						continue;
					}

					auto& entry = converted.entries[converted.entryCount++];
					entry.key = *converted_key;
					entry.unknown8 = record.unknown30[j].unknown8;
				}
			}
		}

		void convert_tree_node_headers(unsigned int* words, const std::size_t word_count) // jup sub_7FF7466A0D00, t10 sub_8400600
		{
			std::vector<std::size_t> nodes{0};
			while (!nodes.empty())
			{
				const auto node = nodes.back();
				nodes.pop_back();
				if (node >= word_count)
				{
					ZONETOOL_FATAL("spatial tree node %zu is outside the tree", node);
				}

				const auto header = words[node];
				const auto count = (header >> 27) & 0xF;
				const auto is_leaf = (header & 0x80000000) != 0;
				words[node] = (is_leaf ? 0x80000000 : 0) | count;

				if (!is_leaf)
				{
					for (auto i = 0u; i < count; i++)
					{
						nodes.push_back(node + words[node + 1 + i]);
					}
				}
			}
		}

		target::SpatialPartition_Tree* convert_spatial_tree(const SpatialPartition_Tree* tree, utils::memory::allocator& allocator)
		{
			if (!tree)
			{
				return nullptr;
			}

			const auto result = allocator.allocate<target::SpatialPartition_Tree>();
			result->treeSize = tree->treeSize;
			result->tree = copy_bytes(tree->tree, tree->treeSize, allocator);
			if (tree->treeSize)
			{
				convert_tree_node_headers(reinterpret_cast<unsigned int*>(result->tree), tree->treeSize / 4);
			}
			result->alwaysListLength = static_cast<unsigned short>(tree->alwaysListLength);
			result->alwaysList = copy_array(tree->alwaysList, tree->alwaysListLength, allocator);
			return result;
		}

		void convert_decal_lists(const MapEnts* asset, target::MapEnts* result, utils::memory::allocator& allocator)
		{
			if (!asset->decalLists || !asset->decalListCount)
			{
				return;
			}

			result->decalListCount = asset->decalListCount;
			result->decalLists = allocator.allocate_array<target::MapEntsDecalList>(asset->decalListCount);
			for (auto i = 0u; i < asset->decalListCount; i++)
			{
				const auto& list = asset->decalLists[i];
				auto& converted = result->decalLists[i];
				converted.count = list.count;
				if (!list.records || !list.count)
				{
					continue;
				}

				converted.records = allocator.allocate_array<target::MapEntsDecalRecord>(list.count);
				for (auto j = 0u; j < list.count; j++)
				{
					const auto& record = list.records[j];
					auto& decal = converted.records[j];
					std::memcpy(decal.unknown0, record.unknown0, sizeof(decal.unknown0));
					std::memcpy(decal.unknown50, record.unknown50, sizeof(decal.unknown50));
					decal.material = record.material ? name_reference<target::Material>(record.material->name.value, allocator) : nullptr;
					decal.mask = record.mask ? name_reference<target::GfxDecalVolumeMask>(record.mask->name.value, allocator) : nullptr;
				}
			}
		}

		void dump_edge_list(const MapEdgeList* asset)
		{
			utils::memory::allocator allocator;
			const auto result = allocator.allocate<target::MapEdgeList>();
			result->name.value = asset->name.value;
			std::memcpy(result->mins, asset->mins, sizeof(result->mins));
			std::memcpy(result->maxs, asset->maxs, sizeof(result->maxs));
			result->transientIndex = asset->transientIndex;
			result->dynamicQueryTypes = asset->dynamicQueryTypes;
			result->staticQueryTypes = asset->staticQueryTypes;
			result->numDynamicEdges = asset->numDynamicEdges;
			result->numStaticEdges = asset->numStaticEdges;

			result->numEdges = asset->numEdges;
			result->edges = reinterpret_cast<decltype(result->edges)>(copy_bytes(asset->edges, sizeof(*asset->edges) * asset->numEdges, allocator));
			if (asset->edgeMetadata && asset->numEdges)
			{
				result->edgeMetadata = allocator.allocate_array<target::FlaggedEdgeMetadata>(asset->numEdges);
				for (auto i = 0u; i < asset->numEdges; i++)
				{
					const auto& metadata = asset->edgeMetadata[i];
					result->edgeMetadata[i].packedAdjacentNormal = metadata.packedAdjacentNormal;
					result->edgeMetadata[i].packedOpenAngle = metadata.packedOpenAngle;
					result->edgeMetadata[i].flags = metadata.flags | (metadata.unknown7 << 8);
				}
			}

			result->numEdgeOctrees = asset->numEdgeOctrees;
			result->edgeOctrees = reinterpret_cast<target::PMROctreeMetadata*>(copy_array(asset->edgeOctrees, asset->numEdgeOctrees, allocator));
			result->numEdgeOctreeNodeSet = asset->numEdgeOctreeNodeSet;
			result->edgeOctreeNodeSets = reinterpret_cast<target::PMROctreeNodeSet*>(copy_array(asset->edgeOctreeNodeSets, asset->numEdgeOctreeNodeSet, allocator));
			result->numEdgeIndices = asset->numEdgeIndices;
			result->edgeIndices = copy_array(asset->edgeIndices, asset->numEdgeIndices, allocator);
			result->numEdgeAdjacencyMetadata = asset->numEdgeAdjacencyMetadata;
			result->edgeAdjacencyMetadata = reinterpret_cast<target::EdgeAdjacencyMetadata*>(copy_array(asset->edgeAdjacencyMetadata, asset->numEdgeAdjacencyMetadata, allocator));
			result->numEdgeAdjacency = asset->numEdgeAdjacency;
			result->edgeAdjacency = reinterpret_cast<target::EdgeAdjacency*>(copy_array(asset->edgeAdjacency, asset->numEdgeAdjacency, allocator));

			target::map_edge_list::dump(result);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_EDGE_LIST), target::get_asset_name(target::ASSET_TYPE_EDGE_LIST, result));
		}

		target::MapEdgeList** convert_edge_lists(const MapEnts* asset, utils::memory::allocator& allocator)
		{
			if (!asset->edgeLists || !asset->numEdgeLists)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::MapEdgeList*>(asset->numEdgeLists);
			for (auto i = 0u; i < asset->numEdgeLists; i++)
			{
				if (const auto list = asset->edgeLists[i])
				{
					result[i] = name_reference<target::MapEdgeList>(list->name.value, allocator);
				}
			}

			return result;
		}

		void dump_game_objects(const MapEnts* asset, const std::string& map_name, utils::memory::allocator& allocator)
		{
			unsigned int dropped{};
			const auto entities = read_entities(asset->entityTable, dropped);
			if (dropped)
			{
				ZONETOOL_WARNING("mapents \"%s\": %u entity keys have no T10 name and are dropped", map_name.data(), dropped);
			}

			const auto result = allocator.allocate<target::MapGameObjects>();
			result->name.value = asset->name.value;
			result->entities = allocator.allocate<target::MapGameEntities>();
			write_entities(entities, asset->entityTable, result->entities->entityTable, allocator);
			result->entities->scriptBrushModels = convert_brush_models(asset, map_name, entities, result->entities->scriptBrushModelCount, allocator);
			convert_physics(asset->unknown48, result->physics, allocator);

			target::map_game_objects::dump(result);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_MAP_GAME_OBJECTS), target::get_asset_name(target::ASSET_TYPE_MAP_GAME_OBJECTS, result));
		}

		void dump_fx_objects(const MapEnts* asset, const std::string& map_name, utils::memory::allocator& allocator)
		{
			if (asset->effects.oneshotEffectCount || asset->effectCount)
			{
				ZONETOOL_WARNING("mapents \"%s\": %u oneshot effects and the sound emitters are not converted", map_name.data(),
					asset->effects.oneshotEffectCount);
			}

			const auto result = allocator.allocate<target::MapFxObjects>();
			result->name.value = asset->name.value;
			target::map_fx_objects::dump(result);
			add_csv_row(target::type_to_string(target::ASSET_TYPE_MAP_FX_OBJECTS), target::get_asset_name(target::ASSET_TYPE_MAP_FX_OBJECTS, result));
		}

		target::MapEnts* convert(const MapEnts* asset, const std::string& map_name, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::MapEnts>();
			result->name.value = asset->name.value;

			result->unknown8 = asset->unknownA0;
			result->unknown78 = copy_bytes(asset->unknown108, 8 * asset->unknownA0, allocator);
			std::memcpy(result->unknown80, asset->unknown110, sizeof(result->unknown80));
			result->unknown10 = asset->unknownA8.unknown0;
			result->unknown18 = copy_bytes(asset->unknownA8.unknown8, 0x20 * asset->unknownA8.unknown0, allocator);

			convert_spawn_list(asset->spawnList, result->spawnList, allocator);
			if (asset->splineList.count)
			{
				ZONETOOL_WARNING("mapents \"%s\": %u splines are not converted", map_name.data(), asset->splineList.count);
			}

			if (asset->havokEntsShapeData && asset->havokEntsShapeDataSize)
			{
				const auto converted = havok::convert_tagfile({asset->havokEntsShapeData, asset->havokEntsShapeDataSize}, map_name);
				result->havokEntsShapeDataSize = static_cast<unsigned int>(converted.size());
				result->havokEntsShapeData = copy_bytes(converted.data(), converted.size(), allocator);
			}

			result->transientZoneCount = asset->transientZoneCount;
			if (asset->transientZones && asset->transientZoneCount)
			{
				result->transientZones = allocator.allocate_array<target::MapEntsTrZone*>(asset->transientZoneCount);
				for (auto i = 0u; i < asset->transientZoneCount; i++)
				{
					if (asset->transientZones[i])
					{
						result->transientZones[i] = name_reference<target::MapEntsTrZone>(asset->transientZones[i]->name.value, allocator);
					}
				}
			}

			result->numEdgeLists = asset->numEdgeLists;
			result->edgeLists = convert_edge_lists(asset, allocator);
			result->edgeListSpatialTree = convert_spatial_tree(asset->edgeListSpatialTree, allocator);
			result->unknown98 = convert_cell_tree(asset->unknown3C0.unknown100, allocator);
			convert_dyn_ents(asset, result->dynEnts, map_name, allocator);
			convert_decal_lists(asset, result, allocator);

			if (asset->numClientModels || asset->unknown3C0.instanceCount)
			{
				ZONETOOL_WARNING("mapents \"%s\": %u client models and %u scriptable instances are not converted", map_name.data(),
					asset->numClientModels, asset->unknown3C0.instanceCount);
			}

			return result;
		}

		template <typename T>
		T* zero_array(const std::size_t count, utils::memory::allocator& allocator)
		{
			return count ? allocator.allocate_array<T>(count) : nullptr;
		}
	}

	std::optional<std::array<float, 3>> worldspawn_vector(const MapEnts* asset, const std::string_view key)
	{
		unsigned int dropped = 0;
		const auto& table = asset->entityTable;
		const auto classname = scr_hash("classname");
		const auto wanted = scr_hash(key);
		for (const auto& entity : read_entities(table, dropped))
		{
			if (!std::ranges::any_of(entity, [&](const entity_item& item) { return item.key == classname && item.string == "worldspawn"; }))
			{
				continue;
			}

			for (const auto& item : entity)
			{
				std::array<float, 3> value{};
				if (item.key != wanted)
				{
					continue;
				}

				if (item.type == ENTITY_ITEM_VECTOR && item.index < table.vectorCount)
				{
					std::memcpy(value.data(), table.vectors[item.index], sizeof(vec3_t));
					return value;
				}

				if (item.type == ENTITY_ITEM_STRING && std::sscanf(item.string.data(), "%f %f %f", &value[0], &value[1], &value[2]) == 3)
				{
					return value;
				}
			}
		}

		return {};
	}

	void dump(MapEnts* asset)
	{
		utils::memory::allocator allocator;
		const auto map_name = xhash_name(asset->name);
		dump_game_objects(asset, map_name, allocator);
		dump_fx_objects(asset, map_name, allocator);

		const auto converted = convert(asset, map_name, allocator);
		target::map_ents::dump(converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_MAP_ENTS), target::get_asset_name(target::ASSET_TYPE_MAP_ENTS, converted));
	}

	void dump(MapEdgeList* asset)
	{
		dump_edge_list(asset);
	}

	void dump(MapEntsTrZone* asset)
	{
		utils::memory::allocator allocator;
		const auto result = allocator.allocate<target::MapEntsTrZone>();
		result->name.value = asset->name.value;

		const auto& source = asset->clientTrigger;
		auto& triggers = result->clientTrigger;
		const auto count = source.trigger.count;
		triggers.trigger.count = count;
		triggers.trigger.models = reinterpret_cast<target::ClientTriggerModel*>(copy_array(source.trigger.models, count, allocator));
		triggers.trigger.hullCount = source.trigger.hullCount;
		triggers.trigger.hulls = reinterpret_cast<target::ClientTriggerHull*>(copy_array(source.trigger.hulls, source.trigger.hullCount, allocator));
		triggers.trigger.slabCount = source.trigger.slabCount;
		triggers.trigger.slabs = reinterpret_cast<target::TriggerSlab*>(copy_array(source.trigger.slabs, source.trigger.slabCount, allocator));

		triggers.triggerStringLength = source.triggerStringLength;
		triggers.triggerString = copy_array(source.triggerString, source.triggerStringLength, allocator);
		triggers.visionSetTriggers = copy_array(source.visionSetTriggers, count, allocator);
		triggers.triggerType = copy_array(source.triggerType, count, allocator);
		triggers.origins = copy_array(source.origins, count, allocator);
		triggers.scriptDelay = copy_array(source.scriptDelay, count, allocator);
		triggers.priority = copy_array(source.priority, count, allocator);
		triggers.unknown60 = copy_array(source.unknown68, (count + 7) >> 3, allocator);
		triggers.audioTriggers = copy_array(source.audioTriggers, count, allocator);
		triggers.unknown70 = copy_array(source.unknown78, count, allocator);
		triggers.blendLookup = copy_array(source.blendLookup, count, allocator);
		triggers.npcTriggers = copy_array(source.npcTriggers, count, allocator);
		triggers.audioRvbPanInfo = reinterpret_cast<target::CTAudRvbPanInfo*>(copy_array(source.audioRvbPanInfo, count, allocator));
		triggers.unknownA0Count = source.unknownA8Count;
		triggers.unknownA0 = copy_array(source.unknownA8, source.unknownA8Count, allocator);
		triggers.unknownB0 = zero_array<unsigned char>(count, allocator);
		triggers.unknownC8 = copy_array(source.unknownB0, count, allocator);
		triggers.unknownD8Count = source.unknownE8Count;
		triggers.unknownD8 = reinterpret_cast<target::TrZoneClientTriggersUnknownD8*>(copy_array(source.unknownE8, source.unknownE8Count, allocator));
		triggers.parent = copy_array(source.parent, count, allocator);
		triggers.spatialTree = convert_spatial_tree(source.spatialTree, allocator);
		triggers.unknownF8 = copy_array(source.unknownF0, count, allocator);
		triggers.unknown100 = zero_array<unsigned int>(count, allocator);

		if (source.linkTo && count)
		{
			triggers.linkTo = allocator.allocate_array<target::ClientEntityLinkToDef*>(count);
			for (auto i = 0u; i < count; i++)
			{
				triggers.linkTo[i] = reinterpret_cast<target::ClientEntityLinkToDef*>(copy_array(source.linkTo[i], 1, allocator));
			}
		}

		if (source.detailSoundBank || source.unknownC0Count || source.unknownD0Count)
		{
			ZONETOOL_WARNING("mapentstrzone \"%s\": trigger sound banks and two JUP trigger arrays are not converted", xhash_name(asset->name).data());
		}

		target::map_ents_tr_zone::dump(result);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_MAP_ENTS_TRZONE), target::get_asset_name(target::ASSET_TYPE_MAP_ENTS_TRZONE, result));
	}
}
