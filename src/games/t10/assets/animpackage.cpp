#include <std_include.hpp>
#include "animpackage.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_time_pairs(Walk& walk, AnimTimePair*& field, const std::size_t count)
		{
			if (const auto pairs = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk.array(pairs[i].times1, pairs[i].numTimes1, 3);
					walk.array(pairs[i].times2, pairs[i].numTimes2, 3);
				}
			}
		}

		template <typename Walk>
		void walk_time_lists(Walk& walk, AnimTimeList*& field, const std::size_t count)
		{
			if (const auto lists = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk.array(lists[i].times, lists[i].numTimes, 3);
				}
			}
		}
	}

	template <typename Walk>
	void weapon_anim_package::walk(Walk walk, WeaponAnimPackage& asset) // sub_28B5EE0
	{
		if (const auto anims = walk.keyed(asset.anims, 1, 7)) // sub_28B5CE0
		{
			walk.keyed(anims->unknown170, anims->unknown170Count, 1);
			if (const auto parts = walk.keyed(anims->anims, anims->animCount, 7))
			{
				for (auto i = 0u; i < anims->animCount; i++)
				{
					walk.asset(ASSET_TYPE_XANIMPARTS, parts[i]);
				}
			}
		}

		walk.keyed(asset.timers, 0x366, 1);
		for (auto& gesture : asset.gestures)
		{
			walk.asset(ASSET_TYPE_GESTURE, gesture);
		}

		walk.asset(ASSET_TYPE_EXECUTION, asset.execution);
		if (const auto nodes = walk.keyed(asset.nodes, 14, 7))
		{
			for (auto i = 0; i < 14; i++)
			{
				walk.asset(ASSET_TYPE_XANIMNODE, nodes[i]);
			}
		}

		walk_time_pairs(walk, asset.unknown88, 14);
		walk_time_lists(walk, asset.unknown90, 11);
		walk_time_lists(walk, asset.unknown98, 11);
		walk_time_pairs(walk, asset.unknownA0, 11);
		for (auto& time_set : asset.timeSets)
		{
			if (const auto sets = walk.keyed(time_set.sets, 8, 7))
			{
				for (auto i = 0; i < 8; i++)
				{
					walk.array(sets[i].times, sets[i].numTimes, 3);
				}
			}
		}
	}

	template class walked_asset<weapon_anim_package, WeaponAnimPackage, ASSET_TYPE_ANIM_PACKAGE>;
}
