#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class grading_clut : public walked_asset<grading_clut, GfxGradingClut, ASSET_TYPE_GRADING_CLUT>
	{
	public:
		static constexpr auto folder = "gradingclut";
		static constexpr auto extension = ".gradingclutb";

		template <typename Walk>
		static void walk(Walk walk, GfxGradingClut& asset);
	};

	extern template class walked_asset<grading_clut, GfxGradingClut, ASSET_TYPE_GRADING_CLUT>;
}
