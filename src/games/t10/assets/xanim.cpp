#include <std_include.hpp>
#include "xanim.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void xanim_parts::walk(Walk walk, XAnimParts& asset) // sub_28C50B0
	{
		walk.keyed_script_strings(asset.names, asset.nameCount);
		if (const auto notify = walk.keyed(asset.notify, asset.notifyCount, 7))
		{
			for (auto i = 0u; i < asset.notifyCount; i++)
			{
				walk_xanim_notify(walk, notify[i]);
			}
		}

		if (const auto streams = walk.array(asset.streams, asset.streamCount, 7))
		{
			for (auto i = 0u; i < asset.streamCount; i++)
			{
				walk.keyed(streams[i].data, (streams[i].flags & SHADER_LOAD_DEF_RESIDENT) ? streams[i].size : 0, 127); // sub_28ABCF0
			}
		}
	}

	template class walked_asset<xanim_parts, XAnimParts, ASSET_TYPE_XANIMPARTS>;
}
