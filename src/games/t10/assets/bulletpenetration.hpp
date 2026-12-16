#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class bullet_penetration : public walked_asset<bullet_penetration, BulletPenetration, ASSET_TYPE_BULLET_PENETRATION>
	{
	public:
		static constexpr auto folder = "bulletpenetration";
		static constexpr auto extension = ".bulletpenetrationb";

		template <typename Walk>
		static void walk(Walk walk, BulletPenetration& asset);
	};

	extern template class walked_asset<bullet_penetration, BulletPenetration, ASSET_TYPE_BULLET_PENETRATION>;
}
