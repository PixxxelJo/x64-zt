#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class mayhem : public walked_asset<mayhem, MayhemData, ASSET_TYPE_MAYHEM>
	{
	public:
		static constexpr auto folder = "mayhem";
		static constexpr auto extension = ".mayhemb";

		template <typename Walk>
		static void walk(Walk walk, MayhemData& asset);
	};

	extern template class walked_asset<mayhem, MayhemData, ASSET_TYPE_MAYHEM>;
}
