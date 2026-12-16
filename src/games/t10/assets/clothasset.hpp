#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class cloth_asset : public walked_asset<cloth_asset, ClothAsset, ASSET_TYPE_CLOTH_ASSET>
	{
	public:
		static constexpr auto folder = "clothasset";
		static constexpr auto extension = ".clothassetb";

		template <typename Walk>
		static void walk(Walk walk, ClothAsset& asset);
	};

	extern template class walked_asset<cloth_asset, ClothAsset, ASSET_TYPE_CLOTH_ASSET>;
}
