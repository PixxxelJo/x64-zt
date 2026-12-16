#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class map_edge_list : public walked_asset<map_edge_list, MapEdgeList, ASSET_TYPE_EDGE_LIST>
	{
	public:
		static constexpr auto folder = "mapedgelist";
		static constexpr auto extension = ".mapedgelistb";

		template <typename Walk>
		static void walk(Walk walk, MapEdgeList& asset);
	};

	extern template class walked_asset<map_edge_list, MapEdgeList, ASSET_TYPE_EDGE_LIST>;
}
