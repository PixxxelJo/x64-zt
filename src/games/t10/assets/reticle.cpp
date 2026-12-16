#include <std_include.hpp>
#include "reticle.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void reticle_def::walk(Walk walk, ReticleDef& asset) // sub_2899B30
	{
		walk.asset(ASSET_TYPE_SCRIPT_BUNDLE, asset.bundle);
		walk.keyed_string(asset.widgetName);
		walk.keyed_string(asset.secondaryWidgetName);
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown50);
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown58);
		if (const auto list = walk.array(asset.images, 1, 7)) // sub_2873EA0
		{
			if (const auto images = walk.keyed(list->images, list->numImages, 7))
			{
				for (auto i = 0u; i < list->numImages; i++)
				{
					walk.asset(ASSET_TYPE_IMAGE, images[i]);
				}
			}
		}

		walk.keyed_string(asset.unknown20);
	}

	template class walked_asset<reticle_def, ReticleDef, ASSET_TYPE_RETICLE>;
}
