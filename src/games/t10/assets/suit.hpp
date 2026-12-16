#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class suit_def : public walked_asset<suit_def, SuitDef, ASSET_TYPE_SUIT>
	{
	public:
		static constexpr auto folder = "suitdef";
		static constexpr auto extension = ".suitdefb";

		template <typename Walk>
		static void walk(Walk walk, SuitDef& asset);
	};

	extern template class walked_asset<suit_def, SuitDef, ASSET_TYPE_SUIT>;
}
