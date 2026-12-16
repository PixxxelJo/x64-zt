#include <std_include.hpp>
#include "bulletpenetration.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void bullet_penetration::walk(Walk, BulletPenetration&)
	{
	}

	template class walked_asset<bullet_penetration, BulletPenetration, ASSET_TYPE_BULLET_PENETRATION>;
}
