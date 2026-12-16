#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class movie : public walked_asset<movie, Movie, ASSET_TYPE_MOVIE>
	{
	public:
		static constexpr auto folder = "movie";
		static constexpr auto extension = ".movieb";

		template <typename Walk>
		static void walk(Walk walk, Movie& asset);
	};

	extern template class walked_asset<movie, Movie, ASSET_TYPE_MOVIE>;
}
