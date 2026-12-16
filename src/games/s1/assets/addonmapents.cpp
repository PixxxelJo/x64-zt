#include <std_include.hpp>
#include "addonmapents.hpp"

namespace zonetool::s1
{
	namespace
	{
		void parse_entity_string(zone_memory* mem, const std::string& name, AddonMapEnts* asset)
		{
			auto file = filesystem::file(name);
			file.open("rb");
			if (!file.get_fp())
			{
				return;
			}

			std::string entity_string(file.size(), '\0');
			fread(entity_string.data(), entity_string.size(), 1, file.get_fp());
			file.close();

			if (entity_string.empty() || entity_string.back() != '\0')
			{
				entity_string.push_back('\0');
			}

			asset->numEntityChars = static_cast<int>(entity_string.size());
			asset->entityString = mem->allocate<char>(entity_string.size());
			std::memcpy(asset->entityString, entity_string.data(), entity_string.size());
		}

		void dump_entity_string(AddonMapEnts* asset)
		{
			auto file = filesystem::file(asset->name);
			file.open("wb");
			if (file.get_fp())
			{
				file.write(asset->entityString, asset->numEntityChars, 1);
				file.close();
			}
		}

		ClipInfo* parse_clip_info(assetmanager::reader& read, zone_memory* mem)
		{
			auto* info = read.read_single<ClipInfo>();
			if (info)
			{
				clip_map::parse_info(info, read, mem);
			}
			return info;
		}

		void dump_clip_info(assetmanager::dumper& write, ClipInfo* info)
		{
			write.dump_single(info);
			if (info)
			{
				clip_map::dump_info(info, write);
			}
		}

		ClipInfo* write_clip_info(zone_base* zone, zone_buffer* buf, ClipInfo* data)
		{
			ClipInfo* dest = nullptr;
			const auto pointer = buf->write_s(3, data, 1, sizeof(ClipInfo), &dest);
			if (pointer == reinterpret_cast<ClipInfo*>(buf->data_following))
			{
				clip_map::write_info(zone, buf, data, dest);
			}
			return pointer;
		}

		void add_clip_info_dependencies(zone_base* zone, ClipInfo* info)
		{
			for (auto i = 0u; info->sCollisionData.staticModelList && i < info->sCollisionData.numStaticModels; i++)
			{
				if (info->sCollisionData.staticModelList[i].xmodel)
				{
					zone->add_asset_of_type(ASSET_TYPE_XMODEL, info->sCollisionData.staticModelList[i].xmodel->name);
				}
			}
		}
	}

	AddonMapEnts* addon_map_ents::parse(const std::string& name, zone_memory* mem)
	{
		if (!filesystem::file(name).exists())
		{
			return nullptr;
		}

		ZONETOOL_INFO("Parsing addon_map_ents \"%s\"...", name.data());

		auto* asset = mem->allocate<AddonMapEnts>();
		asset->name = mem->duplicate_string(name);
		parse_entity_string(mem, name, asset);

		assetmanager::reader read(mem);
		if (!read.open(name + ".addon"s))
		{
			return asset;
		}

		asset->trigger.count = read.read_int();
		asset->trigger.models = read.read_array<TriggerModel>();
		asset->trigger.hullCount = read.read_int();
		asset->trigger.hulls = read.read_array<TriggerHull>();
		asset->trigger.slabCount = read.read_int();
		asset->trigger.slabs = read.read_array<TriggerSlab>();

		asset->info = parse_clip_info(read, mem);

		asset->numSubModels = read.read_int();
		asset->cmodels = read.read_array<cmodel_t>();
		for (auto i = 0u; asset->cmodels && i < asset->numSubModels; i++)
		{
			asset->cmodels[i].info = parse_clip_info(read, mem);
		}
		asset->models = read.read_array<GfxBrushModel>();
		asset->physModels = read.read_array<PhysBrushModel>();

		asset->polytopeCount = read.read_int();
		asset->polytope = read.read_array<dmPolytopeData>();
		for (auto i = 0u; asset->polytope && i < asset->polytopeCount; i++)
		{
			auto* polytope = &asset->polytope[i];
			polytope->m_aVertices = read.read_array<dmFloat4>();
			polytope->m_aPlanes = read.read_array<dmPlane>();
			polytope->m_surfaceTypes = read.read_array<dm_uint16>();
			polytope->m_vertexMaterials = read.read_array<dm_uint16>();
			polytope->m_aSubEdges = read.read_array<dmSubEdge>();
			polytope->m_aFaceSubEdges = read.read_array<dm_uint8>();
		}

		asset->meshDataCount = read.read_int();
		asset->meshData = read.read_array<dmMeshData>();
		for (auto i = 0u; asset->meshData && i < asset->meshDataCount; i++)
		{
			auto* mesh = &asset->meshData[i];
			mesh->m_pRoot = read.read_array<dmMeshNode>();
			mesh->m_aVertices = read.read_array<dmFloat4>();
			mesh->m_aTriangles = read.read_array<dmMeshTriangle>();
		}

		read.close();

		return asset;
	}

	void addon_map_ents::init(const std::string& name, zone_memory* mem)
	{
		this->name_ = name;

		if (this->referenced())
		{
			this->asset_ = mem->allocate<AddonMapEnts>();
			this->asset_->name = mem->duplicate_string(name);
			return;
		}

		this->asset_ = this->parse(name, mem);
		if (!this->asset_)
		{
			ZONETOOL_FATAL("Could not find addon_map_ents: \"%s\"", name.data());
		}
	}

	void addon_map_ents::prepare(zone_buffer* buf, zone_memory* mem)
	{
	}

	void addon_map_ents::load_depending(zone_base* zone)
	{
		auto* data = this->asset_;
		if (data->info)
		{
			add_clip_info_dependencies(zone, data->info);
		}

		for (auto i = 0u; data->cmodels && i < data->numSubModels; i++)
		{
			if (data->cmodels[i].info)
			{
				add_clip_info_dependencies(zone, data->cmodels[i].info);
			}
		}
	}

	std::string addon_map_ents::name()
	{
		return this->name_;
	}

	std::int32_t addon_map_ents::type()
	{
		return ASSET_TYPE_ADDON_MAP_ENTS;
	}

	void addon_map_ents::read(zone_reader& reader, AddonMapEnts* asset)
	{
		reader.push_stream(XFILE_BLOCK_VIRTUAL);
		reader.read_string(asset->name);
		reader.read_array(asset->entityString, 0, asset->numEntityChars);
		clip_map::read_triggers(reader, &asset->trigger);

		if (const auto info = reader.read_single(asset->info, 3))
		{
			clip_map::read_info(reader, info);
		}

		if (const auto models = reader.read_array(asset->cmodels, 3, asset->numSubModels))
		{
			for (auto i = 0u; i < asset->numSubModels; i++)
			{
				if (const auto info = reader.read_single(models[i].info, 3))
				{
					clip_map::read_info(reader, info);
				}
			}
		}

		reader.read_array(asset->models, 3, asset->numSubModels);
		reader.read_array(asset->physModels, 3, asset->numSubModels);

		if (const auto polytopes = reader.read_array(asset->polytope, 3, asset->polytopeCount))
		{
			for (auto i = 0u; i < asset->polytopeCount; i++)
			{
				phys_collmap::read_polytope(reader, &polytopes[i]);
			}
		}

		if (const auto meshes = reader.read_array(asset->meshData, 3, asset->meshDataCount))
		{
			for (auto i = 0u; i < asset->meshDataCount; i++)
			{
				phys_world::read_mesh(reader, &meshes[i]);
			}
		}

		reader.pop_stream();
	}

	void addon_map_ents::write(zone_base* zone, zone_buffer* buf)
	{
		auto* data = this->asset_;
		auto* dest = buf->write(data);

		buf->push_stream(XFILE_BLOCK_VIRTUAL);

		dest->name = buf->write_str(this->name());

		if (data->entityString)
		{
			buf->align(0);
			buf->write(data->entityString, data->numEntityChars);
			buf->clear_pointer(&dest->entityString);
		}

		map_ents::write_triggers(buf, &dest->trigger);

		if (data->info)
		{
			dest->info = write_clip_info(zone, buf, data->info);
		}

		if (data->cmodels)
		{
			buf->align(3);
			auto* dest_cmodels = buf->write(data->cmodels, data->numSubModels);
			for (auto i = 0u; i < data->numSubModels; i++)
			{
				if (data->cmodels[i].info)
				{
					dest_cmodels[i].info = write_clip_info(zone, buf, data->cmodels[i].info);
				}
			}
			buf->clear_pointer(&dest->cmodels);
		}

		if (data->models)
		{
			buf->align(3);
			buf->write(data->models, data->numSubModels);
			buf->clear_pointer(&dest->models);
		}

		if (data->physModels)
		{
			buf->align(3);
			buf->write(data->physModels, data->numSubModels);
			buf->clear_pointer(&dest->physModels);
		}

		if (data->polytope)
		{
			buf->align(3);
			auto* dest_polytopes = buf->write(data->polytope, data->polytopeCount);
			for (auto i = 0u; i < data->polytopeCount; i++)
			{
				phys_collmap::write_polytope(buf, &data->polytope[i], &dest_polytopes[i]);
			}
			buf->clear_pointer(&dest->polytope);
		}

		if (data->meshData)
		{
			buf->align(3);
			auto* dest_meshes = buf->write(data->meshData, data->meshDataCount);
			for (auto i = 0u; i < data->meshDataCount; i++)
			{
				phys_world::write_mesh_data(buf, &data->meshData[i], &dest_meshes[i]);
			}
			buf->clear_pointer(&dest->meshData);
		}

		buf->pop_stream();
	}

	void addon_map_ents::dump(AddonMapEnts* asset)
	{
		dump_entity_string(asset);

		assetmanager::dumper write;
		if (!write.open(asset->name + ".addon"s))
		{
			return;
		}

		write.dump_int(asset->trigger.count);
		write.dump_array(asset->trigger.models, asset->trigger.count);
		write.dump_int(asset->trigger.hullCount);
		write.dump_array(asset->trigger.hulls, asset->trigger.hullCount);
		write.dump_int(asset->trigger.slabCount);
		write.dump_array(asset->trigger.slabs, asset->trigger.slabCount);

		dump_clip_info(write, asset->info);

		write.dump_int(asset->numSubModels);
		write.dump_array(asset->cmodels, asset->numSubModels);
		for (auto i = 0u; asset->cmodels && i < asset->numSubModels; i++)
		{
			dump_clip_info(write, asset->cmodels[i].info);
		}
		write.dump_array(asset->models, asset->numSubModels);
		write.dump_array(asset->physModels, asset->numSubModels);

		write.dump_int(asset->polytopeCount);
		write.dump_array(asset->polytope, asset->polytopeCount);
		for (auto i = 0u; asset->polytope && i < asset->polytopeCount; i++)
		{
			auto* polytope = &asset->polytope[i];
			write.dump_array(polytope->m_aVertices, polytope->m_vertexCount);
			write.dump_array(polytope->m_aPlanes, polytope->m_faceCount);
			write.dump_array(polytope->m_surfaceTypes, polytope->m_faceCount);
			write.dump_array(polytope->m_vertexMaterials, polytope->m_vertexCount);
			write.dump_array(polytope->m_aSubEdges, polytope->m_subEdgeCount);
			write.dump_array(polytope->m_aFaceSubEdges, polytope->m_faceCount);
		}

		write.dump_int(asset->meshDataCount);
		write.dump_array(asset->meshData, asset->meshDataCount);
		for (auto i = 0u; asset->meshData && i < asset->meshDataCount; i++)
		{
			auto* mesh = &asset->meshData[i];
			write.dump_array(mesh->m_pRoot, mesh->m_nodeCount);
			write.dump_array(mesh->m_aVertices, mesh->m_vertexCount);
			write.dump_array(mesh->m_aTriangles, mesh->m_triangleCount);
		}

		write.close();
	}
}
