#include <std_include.hpp>
#include "gesture.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void gesture::walk(Walk walk, Gesture& asset)
	{
		if (const auto anims = walk.keyed(asset.anims, 41, 7)) // sub_2871B90
		{
			for (auto i = 0; i < 41; i++)
			{
				walk.asset(ASSET_TYPE_XANIMPARTS, anims[i]);
			}
		}

		walk.array(asset.unknownD0, asset.unknownD0Count, 3);
		walk.array(asset.unknownD8, asset.unknownD8Count, 3);

		if (const auto anims = walk.keyed(asset.unknown10, 3, 7))
		{
			for (auto i = 0; i < 3; i++)
			{
				walk.asset(ASSET_TYPE_XANIMPARTS, anims[i]);
			}
		}
	}

	template class walked_asset<gesture, Gesture, ASSET_TYPE_GESTURE>;
}
