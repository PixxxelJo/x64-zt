#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class game_props : public walked_asset<game_props, GameProps, ASSET_TYPE_GAMEPROPS>
	{
	public:
		static constexpr auto folder = "gameprops";
		static constexpr auto extension = ".gamepropsb";

		template <typename Walk>
		static void walk(Walk walk, GameProps& asset);
	};

	extern template class walked_asset<game_props, GameProps, ASSET_TYPE_GAMEPROPS>;
}
