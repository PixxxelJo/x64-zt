#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class stream_tree_override : public walked_asset<stream_tree_override, StreamTreeOverride, ASSET_TYPE_STREAM_TREE_OVERRIDE>
	{
	public:
		static constexpr auto folder = "streamtreeoverride";
		static constexpr auto extension = ".streamtreeoverrideb";

		template <typename Walk>
		static void walk(Walk walk, StreamTreeOverride& asset);
	};

	extern template class walked_asset<stream_tree_override, StreamTreeOverride, ASSET_TYPE_STREAM_TREE_OVERRIDE>;
}
