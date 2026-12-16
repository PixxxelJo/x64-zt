#include <std_include.hpp>
#include "character.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void character::walk(Walk walk, Character& asset) // sub_28647A0
	{
		walk.asset(ASSET_TYPE_DISMEMBERMENT, asset.dismemberment);
		for (auto& tag : asset.unknown40)
		{
			walk.script_string(tag);
		}

		walk.asset(ASSET_TYPE_AIANIMSETTINGS, asset.animSettings);
		walk.script_string(asset.unknown5C);

		if (const auto strings = walk.array(asset.unknown68, asset.unknown68Count, 7))
		{
			for (auto i = 0u; i < asset.unknown68Count; i++)
			{
				walk.keyed_string(strings[i]);
			}
		}
	}

	template class walked_asset<character, Character, ASSET_TYPE_CHARACTER>;
}
