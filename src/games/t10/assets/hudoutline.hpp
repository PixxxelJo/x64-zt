#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class hud_outline : public walked_asset<hud_outline, HudOutlineDef, ASSET_TYPE_HUDOUTLINE>
	{
	public:
		static constexpr auto folder = "hudoutline";
		static constexpr auto extension = ".hudoutlineb";

		template <typename Walk>
		static void walk(Walk walk, HudOutlineDef& asset);
	};

	extern template class walked_asset<hud_outline, HudOutlineDef, ASSET_TYPE_HUDOUTLINE>;
}
