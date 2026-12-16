#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class reticle_def : public walked_asset<reticle_def, ReticleDef, ASSET_TYPE_RETICLE>
	{
	public:
		static constexpr auto folder = "reticle";
		static constexpr auto extension = ".reticleb";

		template <typename Walk>
		static void walk(Walk walk, ReticleDef& asset);
	};

	extern template class walked_asset<reticle_def, ReticleDef, ASSET_TYPE_RETICLE>;
}
