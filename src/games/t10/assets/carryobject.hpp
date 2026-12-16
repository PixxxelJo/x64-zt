#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class carry_object : public walked_asset<carry_object, CarryObjectDef, ASSET_TYPE_CARRY_OBJECT>
	{
	public:
		static constexpr auto folder = "carryobject";
		static constexpr auto extension = ".carryobjectb";

		template <typename Walk>
		static void walk(Walk walk, CarryObjectDef& asset);
	};

	extern template class walked_asset<carry_object, CarryObjectDef, ASSET_TYPE_CARRY_OBJECT>;
}
