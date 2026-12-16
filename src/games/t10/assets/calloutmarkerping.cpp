#include <std_include.hpp>
#include "calloutmarkerping.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void callout_marker_ping::walk(Walk walk, CalloutMarkerPing& asset)
	{
		walk.asset(ASSET_TYPE_IMAGE, asset.image); // sub_2863800
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown8);
		walk.keyed_string(asset.unknown38);
		walk.keyed_string(asset.unknown40);
		walk.keyed_string(asset.unknown48);
	}

	template class walked_asset<callout_marker_ping, CalloutMarkerPing, ASSET_TYPE_CALLOUTMARKERPING>;
}
