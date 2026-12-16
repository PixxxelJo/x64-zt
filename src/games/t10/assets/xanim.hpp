#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class xanim_parts : public walked_asset<xanim_parts, XAnimParts, ASSET_TYPE_XANIMPARTS>
	{
	public:
		static constexpr auto folder = "xanim";
		static constexpr auto extension = ".xab";

		template <typename Walk>
		static void walk(Walk walk, XAnimParts& asset);
	};

	template <typename Walk, typename T>
	void walk_xanim_notify(Walk& walk, T& notify)
	{
		walk.script_string(notify.name);
		if (const auto params = walk.keyed(notify.params, notify.paramCount, 3))
		{
			for (auto i = 0u; i < notify.paramCount; i++)
			{
				walk.script_string(params[i].value);
			}
		}
	}

	template <typename Walk>
	void walk_typed_notifies(Walk& walk, XAnimTypedNotify*& field, const unsigned int count) // sub_28C4A90
	{
		if (const auto notifies = walk.array(field, count, 7))
		{
			for (auto i = 0u; i < count; i++)
			{
				walk.script_string(notifies[i].name);
				if (const auto params = walk.keyed(notifies[i].params, notifies[i].paramCount, 7))
				{
					for (auto j = 0u; j < notifies[i].paramCount; j++)
					{
						if (params[j].type == 1)
						{
							walk.script_string(params[j].value);
						}
					}
				}
			}
		}
	}

	extern template class walked_asset<xanim_parts, XAnimParts, ASSET_TYPE_XANIMPARTS>;
}
