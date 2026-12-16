#include <std_include.hpp>
#include "dynentitylist.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_dyn_entity_defs(Walk& walk, DynEntityDef*& field, const unsigned int count)
		{
			if (const auto defs = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk.asset(ASSET_TYPE_XMODEL, defs[i].baseModel);
					walk.keyed(defs[i].linkTo, 1, 3);
				}
			}
		}

		template <typename Walk>
		void walk_transient_population(Walk& walk, SpatialPartition_TransientPopulation*& field) // sub_28A8900
		{
			if (const auto population = walk.keyed(field, 1, 7))
			{
				walk.keyed(population->buckets, population->partitionCount, 3);
				walk.keyed(population->bucketTails, population->partitionCount, 3);
				walk.keyed(population->partitionIds, population->partitionCount, 3);
			}
		}
	}

	template <typename Walk>
	void dyn_entity_list::walk(Walk walk, DynEntityList& asset) // sub_286BD60
	{
		walk_dyn_entity_defs(walk, asset.dynEntDefList, asset.dynEntCount);
		for (auto& population : asset.dynEntSpatialPopulation)
		{
			walk_transient_population(walk, population);
		}
	}

	template class walked_asset<dyn_entity_list, DynEntityList, ASSET_TYPE_DYN_ENTITY_LIST>;
}
