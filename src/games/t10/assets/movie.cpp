#include <std_include.hpp>
#include "movie.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void movie::walk(Walk walk, Movie& asset)
	{
		walk.array(asset.unknown10, asset.unknown10Count, 7);
		walk.array(asset.unknown30, asset.unknown30Count, 7);
		walk.asset(ASSET_TYPE_IMAGE, asset.image);
	}

	template class walked_asset<movie, Movie, ASSET_TYPE_MOVIE>;
}
