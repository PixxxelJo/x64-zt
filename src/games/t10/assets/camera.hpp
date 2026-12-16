#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class camera_def : public walked_asset<camera_def, CameraDef, ASSET_TYPE_CAMERA>
	{
	public:
		static constexpr auto folder = "camera";
		static constexpr auto extension = ".camerab";

		template <typename Walk>
		static void walk(Walk walk, CameraDef& asset);
	};

	extern template class walked_asset<camera_def, CameraDef, ASSET_TYPE_CAMERA>;
}
