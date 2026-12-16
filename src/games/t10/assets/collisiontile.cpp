#include <std_include.hpp>
#include "collisiontile.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_collision_tile(Walk walk, CollisionTile& asset) // sub_2866ED0
		{
			walk.keyed_string(asset.unknown20);

			if (const auto models = walk.array(asset.models, 1, 7)) // sub_28AB050
			{
				if (const auto lists = walk.array(models->lists, models->listCount, 7))
				{
					for (auto i = 0u; i < models->listCount; i++)
					{
						if (const auto entries = walk.array(lists[i].models, lists[i].numModels, 7))
						{
							for (auto j = 0u; j < lists[i].numModels; j++)
							{
								walk.asset(ASSET_TYPE_PHYSICSASSET, entries[j].physicsAsset);
								walk.asset(ASSET_TYPE_XMODEL_DETAIL_COLLISION, entries[j].detailCollision);
								walk.array(entries[j].instances, entries[j].numInstances, 3);
							}
						}
					}
				}
			}

			walk.array(asset.unknown28, asset.unknown28Size, 15);
			walk.array(asset.unknown30, 1, 0);
			walk.array(asset.unknown38, asset.unknown38Size, 15);
			walk.array(asset.unknown40, 1, 0);
			walk_bytes(walk, asset.unknown70, 0x18 * asset.unknown68, 7);
			walk.array(asset.unknown80, asset.unknown78, 3);
		}
	}

	void collision_tile::read(zone_reader& reader, CollisionTile* asset)
	{
		reader.push_stream(XFILE_BLOCK_VIRTUAL);
		walk_collision_tile(read_walk{reader}, *asset);
		reader.pop_stream();
	}

	void collision_tile::write(zone_base* zone, zone_buffer* buf)
	{
		auto* data = this->asset_;
		auto* dest = buf->write(data);

		buf->push_stream(XFILE_BLOCK_VIRTUAL);
		walk_collision_tile(write_walk{zone, buf}, *dest);
		buf->pop_stream();
	}

	void collision_tile::dump(CollisionTile* asset)
	{
		assetmanager::dumper dump;
		if (!dump.open("collisiontile\\"s + asset_file_name(xhash_name(asset->name)) + ".collisiontileb"))
		{
			return;
		}

		dump.dump_single(asset);
		walk_collision_tile(dump_walk{dump}, *asset);
		dump.close();
	}

	CollisionTile* collision_tile::parse(const std::string& name, zone_memory* mem)
	{
		assetmanager::reader read(mem);
		if (!read.open("collisiontile\\"s + asset_file_name(name) + ".collisiontileb"))
		{
			return nullptr;
		}

		ZONETOOL_INFO("Parsing collisiontile \"%s\"...", name.data());

		auto* asset = read.read_single<CollisionTile>();
		asset->name = parsed_asset_hash(asset->name, name);
		walk_collision_tile(parse_walk{read, mem}, *asset);
		read.close();
		return asset;
	}

	void collision_tile::init(const std::string& name, zone_memory* mem)
	{
		this->name_ = name;

		if (this->referenced())
		{
			this->asset_ = mem->allocate<CollisionTile>();
			this->asset_->name = xhash_reference(name.substr(1));
			return;
		}

		this->asset_ = this->parse(name, mem);
	}

	void collision_tile::load_depending(zone_base* zone)
	{
		if (!this->referenced())
		{
			walk_collision_tile(depend_walk{zone}, *this->asset_);
		}
	}

	std::string collision_tile::name()
	{
		return this->name_;
	}

	std::int32_t collision_tile::type()
	{
		return ASSET_TYPE_COLLISION_TILE;
	}
}
