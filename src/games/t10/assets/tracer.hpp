#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class tracer_def : public walked_asset<tracer_def, TracerDef, ASSET_TYPE_TRACER>
	{
	public:
		static constexpr auto folder = "tracer";
		static constexpr auto extension = ".tracerb";

		template <typename Walk>
		static void walk(Walk walk, TracerDef& asset);
	};

	extern template class walked_asset<tracer_def, TracerDef, ASSET_TYPE_TRACER>;
}
