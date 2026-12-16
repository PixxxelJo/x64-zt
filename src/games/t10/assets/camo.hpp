#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class camo : public walked_asset<camo, Camo, ASSET_TYPE_CAMO>
	{
	public:
		static constexpr auto folder = "camo";
		static constexpr auto extension = ".camob";

		template <typename Walk>
		static void walk(Walk walk, Camo& asset);
	};

	extern template class walked_asset<camo, Camo, ASSET_TYPE_CAMO>;
}
