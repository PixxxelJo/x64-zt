#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class ttf_def : public walked_asset<ttf_def, TTFDef, ASSET_TYPE_TTF>
	{
	public:
		static constexpr auto folder = "ttf";
		static constexpr auto extension = ".ttfb";

		template <typename Walk>
		static void walk(Walk walk, TTFDef& asset)
		{
			walk.array(asset.file, asset.fileLen + 1, 0);
		}
	};
}
