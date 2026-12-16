#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class tactical_graph : public walked_asset<tactical_graph, TacticalGraphData, ASSET_TYPE_TACGRAPH>
	{
	public:
		static constexpr auto folder = "tacticalgraph";
		static constexpr auto extension = ".tacticalgraphb";

		template <typename Walk>
		static void walk(Walk walk, TacticalGraphData& asset);
	};

	extern template class walked_asset<tactical_graph, TacticalGraphData, ASSET_TYPE_TACGRAPH>;
}
