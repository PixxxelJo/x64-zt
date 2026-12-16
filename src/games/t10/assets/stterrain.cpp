#include <std_include.hpp>
#include "stterrain.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_blob_array(Walk& walk, DataBlob*& field, const unsigned int count)
		{
			if (const auto blobs = walk.array(field, count, 7)) // sub_28AB8A0
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_data_blob(walk, blobs[i]);
				}
			}
		}

		template <typename Walk>
		void walk_keyed_blob(Walk& walk, DataBlob*& field)
		{
			if (const auto blob = walk.keyed(field, 1, 7))
			{
				walk_data_blob(walk, *blob);
			}
		}

		template <typename Walk>
		void walk_surface(Walk& walk, StTerrainSurface& surface) // sub_28AA1C0
		{
			walk_blob_array(walk, surface.blobs0, surface.blob0Count);
			walk_blob_array(walk, surface.blobs1, surface.blob1Count);
			walk.array(surface.unknown18, surface.unknown18Count, 3);
			walk.array(surface.unknown20, surface.unknown20Count, 7);
			walk.array(surface.unknown30, surface.unknown30Count, 3);
			walk.array(surface.unknown38, surface.unknown38Count, 3);

			walk.push_stream(XFILE_BLOCK_UNKNOWN_3);
			walk.array(surface.highLODIndices, surface.highLODIndexCount, 3);
			walk.pop_stream();

			if (const auto layers = walk.array(surface.layerMaterials, surface.layerMaterialCount, 7))
			{
				for (auto i = 0u; i < surface.layerMaterialCount; i++)
				{
					walk.asset(ASSET_TYPE_MATERIAL, layers[i].material);
					walk.keyed(layers[i].unknown8, 0x10, 1);
				}
			}

			if (const auto materials = walk.array(surface.clutterMaterials, surface.clutterMaterialCount, 7))
			{
				for (auto i = 0u; i < surface.clutterMaterialCount; i++)
				{
					walk.asset(ASSET_TYPE_MATERIAL, materials[i].material);
				}
			}

			walk.array(surface.unknown150, surface.unknown150Count, 1);
			walk.array(surface.unknown160, surface.unknown160Count, 1);
			walk.array(surface.unknown168, surface.unknown160Count, 1);
			walk.array(surface.unknown178, (surface.unknown178BitCount * 2 + 31) >> 5, 3);

			if (const auto entries = walk.array(surface.unknown180.entries, surface.unknown180.entryCount, 7)) // sub_28AA9A0
			{
				for (auto i = 0u; i < surface.unknown180.entryCount; i++)
				{
					walk.array(entries[i].data, entries[i].count, 1);
				}
			}

			walk.array(surface.unknown190, surface.unknown190Count, 3);

			if (const auto layers = walk.keyed(surface.clutterLayers, surface.clutterLayerCount, 7))
			{
				for (auto i = 0u; i < surface.clutterLayerCount; i++)
				{
					walk.push_stream(XFILE_BLOCK_UNKNOWN_13);
					walk.keyed(layers[i].entries, layers[i].entryCount, 3);
					walk.pop_stream();
					walk_data_blob(walk, layers[i].blob); // sub_28A9F60
					walk.keyed(layers[i].unknown60, layers[i].unknown60Count, 1);
				}
			}
		}

		template <typename Walk>
		void walk_materials(Walk& walk, StTerrainMaterials& materials) // sub_28AA0A0
		{
			if (const auto entries = walk.array(materials.entries, materials.entryCount, 7))
			{
				for (auto i = 0u; i < materials.entryCount; i++)
				{
					auto& entry = entries[i];
					walk.keyed(entry.data, (entry.flags & SHADER_LOAD_DEF_RESIDENT) ? entry.dataSize : 0, 127); // sub_28ABCF0
				}
			}

			walk_asset_array(walk, ASSET_TYPE_MATERIAL, materials.materials, materials.materialCount);
			walk.array(materials.unknown10, materials.materialCount, 3);
		}
	}

	template <typename Walk>
	void st_terrain::walk(Walk walk, StTerrain& asset)
	{
		walk_surface(walk, asset.surface);
		walk_materials(walk, asset.materials);

		if (const auto groups = walk.array(asset.imageGroups, asset.imageGroupCount, 7))
		{
			for (auto i = 0u; i < asset.imageGroupCount; i++)
			{
				auto& group = groups[i];
				if (const auto sets = walk.array(group.sets, group.setCount, 7)) // sub_28AA7A0
				{
					for (auto j = 0u; j < group.setCount; j++)
					{
						for (auto& blob : sets[j].blobs)
						{
							walk_keyed_blob(walk, blob);
						}
					}
				}

				for (auto& image : group.images)
				{
					walk.asset(ASSET_TYPE_IMAGE, image);
				}

				walk.asset(ASSET_TYPE_IMAGE, group.image);
			}
		}

		walk.array(asset.unknown1F8, asset.unknown1F8Count, 1);
		walk.array(asset.unknown208, asset.unknown208Count, 7);

		if (const auto images = walk.keyed(asset.flattenedImages, asset.flattenedImagesCount, 7))
		{
			for (auto i = 0u; i < asset.flattenedImagesCount; i++)
			{
				walk.asset(ASSET_TYPE_IMAGE, images[i]);
			}
		}

		walk.push_stream(XFILE_BLOCK_UNKNOWN_3);
		walk.keyed(asset.clutterSamplePoints.samplePoints, asset.clutterSamplePoints.sampleCount, 3); // sub_28A9E30
		walk.pop_stream();

		walk.array(asset.unknown270, asset.unknown270Count, 3);
		walk.array(asset.unknown2E0, asset.unknown2E0Count, 3);
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown2F0);
	}

	template class walked_asset<st_terrain, StTerrain, ASSET_TYPE_ST_TERRAIN>;
}
