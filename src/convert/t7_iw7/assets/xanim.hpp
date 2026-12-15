#pragma once

namespace zonetool::t7
{
	namespace converter::iw7
	{
		namespace xanim
		{
			zonetool::iw7::XAnimParts* convert(XAnimParts* asset, utils::memory::allocator& allocator, bool force_loop = false);
			void dump(XAnimParts* asset, bool force_loop = false);
		}
	}
}
