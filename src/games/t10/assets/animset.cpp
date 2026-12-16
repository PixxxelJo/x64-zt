#include <std_include.hpp>
#include "animset.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_param_strings(Walk& walk, ASM_Function_Param* params, const int count)
		{
			for (auto i = 0; i < count; i++)
			{
				if (params[i].m_Type == ParamType_String)
				{
					walk.script_string(params[i].u.m_String);
				}
			}
		}

		template <typename Walk>
		void walk_params(Walk& walk, ASM_Function_Param*& field, const int count)
		{
			if (const auto params = walk.array(field, count, 3))
			{
				walk_param_strings(walk, params, count);
			}
		}

		template <typename Walk>
		void walk_function(Walk& walk, ASM_Function& func) // sub_28586D0
		{
			if (const auto params = walk.keyed(func.m_Params, func.m_NumParams, 3))
			{
				walk_param_strings(walk, params, func.m_NumParams);
			}
		}

		template <typename Walk>
		void walk_functions(Walk& walk, ASM_Function*& field, const unsigned int count)
		{
			if (const auto funcs = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_function(walk, funcs[i]);
				}
			}
		}

		template <typename Walk>
		void walk_asm_state(Walk& walk, ASM_State& state, const ASM_Mode mode) // sub_2858810
		{
			if (const auto transitions = walk.array(state.m_Transitions, state.m_NumTransitions, 7))
			{
				for (auto i = 0; i < state.m_NumTransitions; i++)
				{
					walk_function(walk, transitions[i].m_FuncName);
				}
			}

			walk.script_string(state.m_Name);
			walk.script_strings(state.m_Subtrees, state.m_NumSubtrees);
			walk_function(walk, state.m_PlayAnim);
			walk_function(walk, state.m_PlayAnimNoteHandler);
			walk_function(walk, state.m_ChooseAnimFunc);
			walk_function(walk, state.m_TerminateFunc);
			walk_function(walk, state.unknownD0);
			walk.script_string(state.unknown4C);
			walk.script_string(state.unknownE8);
			for (auto i = 0; i < 6; i++)
			{
				walk_params(walk, state.m_StateParams[i], state.m_StateParamCounts[i].m_NumParams);
			}

			if (mode == ASM_MODE_AI)
			{
				if (const auto ai_state = walk.array(state.u.m_AIState, 1, 7)) // sub_28582F0
				{
					walk.script_string(ai_state->m_AnimMode);
					walk.script_string(ai_state->m_OrientMode);
					walk.script_string(ai_state->m_OrientModeMP);
					walk.array(ai_state->unknown8, ai_state->unknown8Count, 7);
				}
			}
			else if (mode == ASM_MODE_PLAYER)
			{
				if (const auto player_state = walk.array(state.u.m_PlayerState, 1, 7)) // sub_2896F80
				{
					walk_params(walk, player_state->m_ScriptedAnimParams, player_state->m_ScriptedAnimNumParams);
				}
			}
		}

		template <typename Walk>
		void walk_function_list(Walk& walk, AnimsetFunctionList& list) // sub_28C5D40
		{
			if (const auto funcs = walk.keyed(list.funcs, list.numFuncs, 7))
			{
				for (auto i = 0u; i < list.numFuncs; i++)
				{
					walk_function(walk, funcs[i]);
				}
			}

			if (const auto table = walk.keyed(list.table, 1, 7)) // sub_28C5F00
			{
				if (const auto entries = walk.keyed(table->entries, table->entryCount, 7))
				{
					for (auto i = 0u; i < table->entryCount; i++)
					{
						walk.array(entries[i].values, entries[i].valueCount, 7);
					}
				}
			}
		}

		template <typename Walk>
		void walk_value(Walk& walk, AnimsetValue& value) // sub_28C64B0
		{
			switch (value.type)
			{
			case ANIMSET_VALUE_TYPE_0:
				walk.keyed(value.data.raw, 0x18, 3);
				break;
			case ANIMSET_VALUE_TYPE_1:
				walk.keyed(value.data.raw, 0x1C, 3);
				break;
			case ANIMSET_VALUE_TYPE_2:
				walk.keyed(value.data.raw, 9, 0);
				break;
			case ANIMSET_VALUE_STRINGS:
				if (const auto strings = walk.array(value.data.strings, 1, 7)) // sub_28C6780
				{
					walk.script_string(strings->name);
					walk.script_strings(strings->strings, strings->stringCount);
				}
				break;
			case ANIMSET_VALUE_HYPERPOSES:
				if (const auto poses = walk.array(value.data.hyperPoses, 1, 7)) // sub_28C6850
				{
					walk.script_string(poses->unknown24);
					walk.script_string(poses->unknown28);
					walk.script_string(poses->unknown30);
					walk.script_string(poses->unknown34);
					if (const auto entries = walk.array(poses->entries, poses->entryCount, 7))
					{
						for (auto i = 0u; i < poses->entryCount; i++)
						{
							walk.script_string(entries[i].unknown0);
							walk.script_string(entries[i].unknown4);
							walk.script_string(entries[i].unknown8);
							walk.asset(ASSET_TYPE_HYPERPOSEASMASSET, entries[i].hyperPose);
						}
					}
				}
				break;
			case ANIMSET_VALUE_TYPE_5:
				walk.keyed(value.data.raw, 8, 1);
				break;
			}
		}

		template <typename Walk>
		void walk_values(Walk& walk, AnimsetValue*& field, const unsigned int count)
		{
			if (const auto values = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_value(walk, values[i]);
				}
			}
		}

		template <typename Walk>
		void walk_alias(Walk& walk, AnimsetAlias& alias) // sub_28C6970
		{
			walk_function_list(walk, alias.functions);

			if (const auto anims = walk.keyed(alias.anims, alias.numAnims, 7))
			{
				for (auto i = 0u; i < alias.numAnims; i++)
				{
					auto& anim = anims[i];
					walk_function_list(walk, anim.functions);
					walk.asset(ASSET_TYPE_XANIMSETPARAMETERS, anim.parameters);

					auto& blend = anim.blend; // sub_285C6E0
					walk.array(blend.unknown0, blend.unknown0Count, 7);
					if (const auto strings = walk.keyed(blend.strings, blend.stringCount, 3))
					{
						walk.inline_script_strings(strings, blend.stringCount);
					}
					walk.script_string(blend.name);
					walk_values(walk, blend.values, blend.valueCount);
				}
			}

			walk.script_string(alias.name);
		}

		template <typename Walk>
		void walk_state_groups(Walk& walk, AnimsetStateGroup*& field, const unsigned int count, const bool keyed_values)
		{
			if (const auto groups = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					if (const auto entries = walk.array(groups[i].entries, groups[i].entryCount, 7))
					{
						for (auto j = 0u; j < groups[i].entryCount; j++)
						{
							if (keyed_values)
							{
								walk.keyed(entries[j].values, entries[j].valueCount, 3);
							}
							else
							{
								walk.array(entries[j].values, entries[j].valueCount, 3);
							}
						}
					}
				}
			}
		}

		template <typename Walk>
		void walk_state_refs(Walk& walk, AnimsetStateRefs*& field) // sub_285C350
		{
			const auto data = walk.array(field, 1, 7);
			if (!data)
			{
				return;
			}

			walk.array(data->unknown0, data->unknown0Count, 7);
			if (const auto lists = walk.array(data->refLists, data->refListCount, 7))
			{
				for (auto i = 0u; i < data->refListCount; i++)
				{
					if (const auto refs = walk.array(lists[i].refs, lists[i].refCount, 3))
					{
						for (auto j = 0; j < lists[i].refCount; j++)
						{
							walk.script_string(refs[j].name);
						}
					}
				}
			}
		}

		template <typename Walk>
		void walk_state(Walk& walk, AnimsetState& state, const ASM_Mode mode) // sub_285CA50
		{
			walk.script_string(state.name);

			if (const auto aliases = walk.keyed(state.aliases, state.numAliases, 7))
			{
				for (auto i = 0u; i < state.numAliases; i++)
				{
					walk_alias(walk, aliases[i]);
				}
			}

			if (const auto entries = walk.array(state.entries, state.numEntries, 7))
			{
				for (auto i = 0u; i < state.numEntries; i++)
				{
					walk.script_string(entries[i].unknown8);
					walk.script_string(entries[i].unknownC);
					walk.script_string(entries[i].unknown10);
					walk.script_string(entries[i].unknown14);
				}
			}

			walk.script_string(state.notify);
			walk.keyed(state.animEntryMap, state.numAnims, 1);
			walk_state_refs(walk, state.refs);
			walk.script_string(state.unknown40);

			if (mode == ASM_MODE_AI)
			{
				if (const auto ai_state = walk.array(state.u.m_AIAnimsetState, 1, 7)) // sub_2856C20
				{
					walk_state_groups(walk, ai_state->groups, ai_state->groupCount, false);
					if (const auto strings = walk.keyed(ai_state->strings, ai_state->stringCount, 3))
					{
						walk.inline_script_strings(strings, ai_state->stringCount);
					}
				}
			}
			else if (mode == ASM_MODE_PLAYER)
			{
				if (const auto player_state = walk.array(state.u.m_PlayerAnimsetState, 1, 7)) // sub_2896610
				{
					walk_state_groups(walk, player_state->groups, player_state->groupCount, true);
				}
			}

			if (const auto parameters = walk.array(state.parameters, 1, 7))
			{
				xanim_set_parameters::walk(walk, *parameters);
			}

			if (const auto values = walk.keyed(state.values, state.valueCount, 7))
			{
				for (auto i = 0u; i < state.valueCount; i++)
				{
					walk_value(walk, values[i]);
				}
			}
		}
	}

	template <typename Walk>
	void animset::walk(Walk walk, Animset& asset) // sub_285C4A0
	{
		walk.inline_script_strings(asset.unknown28, 3);

		if (const auto states = walk.keyed(asset.states, asset.numStates, 7))
		{
			for (auto i = 0u; i < asset.numStates; i++)
			{
				walk_state(walk, states[i], asset.mode);
			}
		}

		if (const auto names = walk.array(asset.stateNames, asset.numStates, 3))
		{
			for (auto i = 0u; i < asset.numStates; i++)
			{
				walk.script_string(names[i].name);
			}
		}

		walk.inline_script_strings(asset.unknown34, 10);

		if (asset.mode == ASM_MODE_AI) // sub_285CDF0
		{
			if (const auto ai = walk.array(asset.u.m_AIAnimset, 1, 7)) // sub_2856E20
			{
				walk.keyed(ai->unknown8, ai->count, 7);
			}
		}
		else if (asset.mode == ASM_MODE_PLAYER)
		{
			if (const auto player = walk.array(asset.u.m_PlayerAnimset, 1, 7)) // sub_28963B0
			{
				for (auto& table : player->animTables) // sub_28967F0
				{
					if (const auto groups = walk.keyed(table.groups, table.groupCount, 7))
					{
						for (auto i = 0; i < table.groupCount; i++)
						{
							walk.keyed(groups[i].unknown8, groups[i].count, 7);
						}
					}
				}

				walk.keyed(player->packMap, player->numPackMapEntries, 3);
				walk.keyed(player->unpackMap, player->numUnpackMapEntries, 3);
				walk.keyed(player->unknown40, player->unknown40Count, 3);
				walk.script_string(player->patchName);
				walk.asset(ASSET_TYPE_POSEMATCHINGASMCONFIG, player->poseMatchingConfig);
			}
		}
	}

	template <typename Walk>
	void ai_asm::walk(Walk walk, ASM& asset) // sub_28583A0
	{
		walk.script_string(asset.m_Name);

		if (const auto states = walk.array(asset.m_States, asset.m_NumStates, 7))
		{
			for (auto i = 0; i < asset.m_NumStates; i++)
			{
				walk_asm_state(walk, states[i], asset.m_Mode);
			}
		}

		if (const auto groups = walk.array(asset.m_LogicGroups, asset.m_NumLogicGroups, 7))
		{
			for (auto i = 0; i < asset.m_NumLogicGroups; i++)
			{
				walk_function(walk, groups[i].m_InitFunc);
				walk_function(walk, groups[i].m_TerminateFunc);
			}
		}

		walk.array(asset.unknown18, asset.m_NumFuncIDs, 7);
		walk.array(asset.m_FuncIDs, asset.m_NumFuncIDs, 3);

		if (asset.m_Mode == ASM_MODE_AI)
		{
			if (const auto ai = walk.array(asset.u.m_AIASM, 1, 7))
			{
				walk.array(ai->m_Services, ai->m_NumServices, 3);
			}
		}
		else if (asset.m_Mode == ASM_MODE_PLAYER)
		{
			walk.array(asset.u.m_PlayerASM, 1, 0);
		}
	}

	template class walked_asset<animset, Animset, ASSET_TYPE_AI_ANIM_SET>;
	template class walked_asset<ai_asm, ASM, ASSET_TYPE_AI_ASM>;

	template <typename Walk>
	void ai_anim_settings::walk(Walk walk, AIAnimSettings& asset) // sub_2859670
	{
		walk.asset(ASSET_TYPE_AI_ANIM_SET, asset.animset);
		for (auto& entry : asset.entries)
		{
			walk.script_string(entry.name);
		}

		if (const auto aliases = walk.array(asset.aliases, asset.aliasCount, 3))
		{
			for (auto i = 0; i < asset.aliasCount; i++)
			{
				walk.script_string(aliases[i].name);
			}
		}

		walk.script_string(asset.unknown174);
		for (auto& pair : asset.pairs)
		{
			walk.script_string(pair.first);
			walk.script_string(pair.second);
		}
	}

	template class walked_asset<ai_anim_settings, AIAnimSettings, ASSET_TYPE_AIANIMSETTINGS>;
}
