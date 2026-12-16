#include <std_include.hpp>
#include "clothasset.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void cloth_asset::walk(Walk walk, ClothAsset& asset) // sub_2866420
	{
		walk.array(asset.havokData, asset.havokDataSize, 15);

		if (const auto sets = walk.keyed(asset.boneMappingSets, asset.boneMappingSetCount, 7)) // sub_2866740
		{
			for (auto i = 0u; i < asset.boneMappingSetCount; i++)
			{
				if (const auto mappings = walk.keyed(sets[i].boneMappings, sets[i].boneMappingCount, 7))
				{
					for (auto j = 0u; j < sets[i].boneMappingCount; j++)
					{
						walk.keyed(mappings[j].tagNames, mappings[j].tagCount, 7);
					}
				}
			}
		}

		walk.keyed_string(asset.animationStateName);

		if (const auto lods = walk.keyed(asset.simulationLods, asset.simulationLodCount, 7))
		{
			for (auto i = 0u; i < asset.simulationLodCount; i++)
			{
				walk.keyed_string(lods[i].stateName);
			}
		}

		walk.keyed(asset.sounds, asset.soundCount, 7);
	}

	template class walked_asset<cloth_asset, ClothAsset, ASSET_TYPE_CLOTH_ASSET>;
}
