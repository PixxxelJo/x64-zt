#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class weapon_anim_package : public walked_asset<weapon_anim_package, WeaponAnimPackage, ASSET_TYPE_ANIM_PACKAGE>
	{
	public:
		static constexpr auto folder = "animpkg";
		static constexpr auto extension = ".animpkgb";

		template <typename Walk>
		static void walk(Walk walk, WeaponAnimPackage& asset);
	};

	extern template class walked_asset<weapon_anim_package, WeaponAnimPackage, ASSET_TYPE_ANIM_PACKAGE>;
}
