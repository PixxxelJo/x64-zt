#include <std_include.hpp>
#include "weapon.hpp"
#include <utils/flags.hpp> // TEMPDEBUG

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_vfx(Walk& walk, FxCombinedDef& effect)
		{
			walk.asset(ASSET_TYPE_VFX, effect.particleSystemDef);
		}

		template <typename Walk>
		void walk_sound(Walk& walk, SndAliasLookup& sound)
		{
			walk.string(sound.name);
		}

		template <typename Walk>
		void walk_override_bindings(Walk& walk, OverrideBinding*& field, const unsigned int count)
		{
			if (const auto bindings = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk.array(bindings[i].bindingLists, bindings[i].numBindingLists, 3);
				}
			}
		}

		template <typename Walk>
		void walk_overlay(Walk& walk, ADSOverlay& overlay)
		{
			walk.asset(ASSET_TYPE_MATERIAL, overlay.shaderMat);
			walk.asset(ASSET_TYPE_MATERIAL, overlay.shaderLowResMat);
			walk.asset(ASSET_TYPE_MATERIAL, overlay.shaderEMPMat);
			walk.asset(ASSET_TYPE_MATERIAL, overlay.shaderEMPLowResMat);
			walk.asset(ASSET_TYPE_IMAGE, overlay.shaderImg);
			walk.asset(ASSET_TYPE_IMAGE, overlay.shaderLowResImg);
			walk.asset(ASSET_TYPE_IMAGE, overlay.shaderEMPImg);
			walk.asset(ASSET_TYPE_IMAGE, overlay.shaderEMPLowResImg);
			walk.string(overlay.visionSetName);
		}

		template <typename Walk>
		void walk_offset_pattern(Walk& walk, WeaponOffsetPatternDescription& pattern)
		{
			walk.script_string(pattern.patternKey);
		}

		template <typename Walk>
		void walk_pattern_scales(Walk& walk, WeaponOffsetPatternScaleInfo& info)
		{
			if (const auto scales = walk.array(info.patternScales, info.numPatternScales, 3))
			{
				for (auto i = 0; i < info.numPatternScales; i++)
				{
					walk.script_string(scales[i].patternKey);
				}
			}
		}

		template <typename Walk>
		void walk_ballistic_info(Walk& walk, BallisticInfo& info)
		{
			if (const auto calculated = walk.array(info.calculated, 1, 7))
			{
				walk.array(calculated->distances, calculated->numDistanceEntries, 3);
			}
		}

		template <typename Walk, typename T>
		void walk_overrides(Walk& walk, T*& field, const unsigned int count, const XAssetType type)
		{
			if (const auto overrides = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_override_bindings(walk, overrides[i].bindings, overrides[i].numBindings);
					walk.asset(type, overrides[i].overrides);
					walk.asset(type, overrides[i].overridesAlt);
				}
			}
		}

		void dump_override_bindings(assetmanager::dumper& dump, OverrideBinding* bindings, const unsigned int count)
		{
			dump.dump_array(bindings, count);
			if (bindings)
			{
				for (auto i = 0u; i < count; i++)
				{
					dump.dump_array(bindings[i].bindingLists, bindings[i].numBindingLists);
				}
			}
		}

		void dump_overlay(assetmanager::dumper& dump, const ADSOverlay& overlay)
		{
			dump.dump_asset(overlay.shaderMat);
			dump.dump_asset(overlay.shaderLowResMat);
			dump.dump_asset(overlay.shaderEMPMat);
			dump.dump_asset(overlay.shaderEMPLowResMat);
			dump.dump_asset(overlay.shaderImg);
			dump.dump_asset(overlay.shaderLowResImg);
			dump.dump_asset(overlay.shaderEMPImg);
			dump.dump_asset(overlay.shaderEMPLowResImg);
			dump.dump_string(overlay.visionSetName);
		}

		void dump_pattern_scales(assetmanager::dumper& dump, const WeaponOffsetPatternScaleInfo& info)
		{
			dump.dump_array(info.patternScales, info.numPatternScales);
			if (info.patternScales)
			{
				for (auto i = 0; i < info.numPatternScales; i++)
				{
					dump_script_string(dump, info.patternScales[i].patternKey);
				}
			}
		}

		void dump_ballistic_info(assetmanager::dumper& dump, const BallisticInfo& info)
		{
			dump.dump_single(info.calculated);
			if (info.calculated)
			{
				dump.dump_array(info.calculated->distances, info.calculated->numDistanceEntries);
			}
		}

		template <typename T>
		void dump_overrides(assetmanager::dumper& dump, T* overrides, const unsigned int count)
		{
			dump.dump_array(overrides, count);
			if (overrides)
			{
				for (auto i = 0u; i < count; i++)
				{
					dump_override_bindings(dump, overrides[i].bindings, overrides[i].numBindings);
					dump.dump_asset(overrides[i].overrides);
					dump.dump_asset(overrides[i].overridesAlt);
				}
			}
		}

		void parse_override_bindings(assetmanager::reader& read, OverrideBinding*& bindings, const unsigned int count)
		{
			if ((bindings = read.read_array<OverrideBinding>()))
			{
				for (auto i = 0u; i < count; i++)
				{
					bindings[i].bindingLists = read.read_array<OverrideBindingList>();
				}
			}
		}

		void parse_overlay(assetmanager::reader& read, ADSOverlay& overlay)
		{
			overlay.shaderMat = read.read_asset<Material>();
			overlay.shaderLowResMat = read.read_asset<Material>();
			overlay.shaderEMPMat = read.read_asset<Material>();
			overlay.shaderEMPLowResMat = read.read_asset<Material>();
			overlay.shaderImg = read.read_asset<GfxImage>();
			overlay.shaderLowResImg = read.read_asset<GfxImage>();
			overlay.shaderEMPImg = read.read_asset<GfxImage>();
			overlay.shaderEMPLowResImg = read.read_asset<GfxImage>();
			overlay.visionSetName = read.read_string();
		}

		void parse_vfx(assetmanager::reader& read, FxCombinedDef& effect)
		{
			effect.particleSystemDef = read.read_asset<ParticleSystemDef>();
		}

		void parse_sound(assetmanager::reader& read, SndAliasLookup& sound)
		{
			sound.name = read.read_string();
		}

		void parse_ballistic_info(assetmanager::reader& read, BallisticInfo& info)
		{
			if ((info.calculated = read.read_single<BallisticInfoCalculated>()))
			{
				info.calculated->distances = read.read_array<float>();
			}
		}

		template <typename T, typename Package>
		void parse_overrides(assetmanager::reader& read, T*& overrides, const unsigned int count)
		{
			if ((overrides = read.read_array<T>()))
			{
				for (auto i = 0u; i < count; i++)
				{
					parse_override_bindings(read, overrides[i].bindings, overrides[i].numBindings);
					overrides[i].overrides = read.read_asset<Package>();
					overrides[i].overridesAlt = read.read_asset<Package>();
				}
			}
		}

		template <typename T>
		void add_overrides(zone_base* zone, const T* overrides, const unsigned int count, const XAssetType type)
		{
			if (overrides)
			{
				for (auto i = 0u; i < count; i++)
				{
					add_asset(zone, type, overrides[i].overrides);
					add_asset(zone, type, overrides[i].overridesAlt);
				}
			}
		}

		void add_overlay(zone_base* zone, const ADSOverlay& overlay)
		{
			add_asset(zone, ASSET_TYPE_MATERIAL, overlay.shaderMat);
			add_asset(zone, ASSET_TYPE_MATERIAL, overlay.shaderLowResMat);
			add_asset(zone, ASSET_TYPE_MATERIAL, overlay.shaderEMPMat);
			add_asset(zone, ASSET_TYPE_MATERIAL, overlay.shaderEMPLowResMat);
			add_asset(zone, ASSET_TYPE_IMAGE, overlay.shaderImg);
			add_asset(zone, ASSET_TYPE_IMAGE, overlay.shaderLowResImg);
			add_asset(zone, ASSET_TYPE_IMAGE, overlay.shaderEMPImg);
			add_asset(zone, ASSET_TYPE_IMAGE, overlay.shaderEMPLowResImg);
		}

		void parse_pattern_scales(assetmanager::reader& read, script_string_map& strings, WeaponOffsetPatternScaleInfo& info)
		{
			if ((info.patternScales = read.read_array<WeaponOffsetPatternScale>()))
			{
				for (auto i = 0; i < info.numPatternScales; i++)
				{
					strings.parse(read, info.patternScales[i].patternKey);
				}
			}
		}

		void prepare_pattern_scales(zone_buffer* buf, script_string_map& strings, WeaponOffsetPatternScaleInfo& info)
		{
			if (info.patternScales)
			{
				for (auto i = 0; i < info.numPatternScales; i++)
				{
					strings.prepare(buf, info.patternScales[i].patternKey);
				}
			}
		}


		template <typename Walk>
		void walk_curve_set(Walk& walk, WeaponAttachmentCurves& curves) // sub_28BD4B0
		{
			for (auto& curve : curves.curves)
			{
				walk.asset(ASSET_TYPE_CURVE, curve);
			}
		}

		template <typename Walk>
		void walk_overlay_visual(Walk& walk, WeaponAttachmentOverlayVisual& visual) // sub_2856B30
		{
			for (auto& material : visual.materials)
			{
				walk.asset(ASSET_TYPE_MATERIAL, material);
			}
			for (auto& image : visual.images)
			{
				walk.asset(ASSET_TYPE_IMAGE, image);
			}
			walk.asset(ASSET_TYPE_PBGPOSTFXBUNDLENVT, visual.postFx);
			walk.keyed_string(visual.unknown60);
		}

		template <typename Walk>
		void walk_rumble_graphs2(Walk& walk, WeaponAttachmentRumbleGraphs2& graphs) // sub_28BD410
		{
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs.graphs0[0]);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs.graphs0[1]);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs.graphs1[0]);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs.graphs1[1]);
		}

		template <typename Walk>
		void walk_rumble_entry(Walk& walk, WeaponAttachmentRumbleEntry& entry) // sub_28BD570
		{
			walk.script_string(entry.unknown10);
			walk.script_string(entry.unknown14);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, entry.graph);
			walk.asset(ASSET_TYPE_CURVE, entry.curve);
		}

		template <typename Walk>
		void walk_rumble_entries(Walk& walk, WeaponAttachmentRumbleEntry*& field, const std::size_t count)
		{
			if (const auto entries = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_rumble_entry(walk, entries[i]);
				}
			}
		}

		template <typename Walk>
		void walk_notifies(Walk& walk, WeaponAttachmentNotify* notifies)
		{
			for (auto i = 0; i < 30; i++)
			{
				walk.script_string(notifies[i].name);
			}
		}

		template <typename Walk>
		void walk_curves(Walk& walk, WeaponAttachmentCurves*& field)
		{
			if (const auto curves = walk.array(field, 1, 7))
			{
				walk_curve_set(walk, *curves);
			}
		}

		template <typename Walk>
		void walk_modifiers(Walk& walk, WeaponAttachmentModifiers*& field) // sub_28BA120
		{
			const auto modifiers = walk.array(field, 1, 7);
			if (!modifiers)
			{
				return;
			}

			const std::size_t sizes[42] =
			{
				0x20, 0x3C, 0x10, 0x10, 0x10, 0x10, 0x24, 0x24, 0x10, 0x3C, 0x3C, 0x3C, 0x3C, 0x8,
				0xC, 0xC, 0x10, 0xC, 0x14, 0x14, 0x20, 0x40, 0x40, 0x7C, 0x18, 0xC, 0x8, 0x8,
				0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0x8,
			};
			for (auto i = 0; i < 42; i++)
			{
				walk_bytes(walk, modifiers->blocks[i], sizes[i], 3);
			}
		}

		template <typename Walk>
		void walk_script_string_list(Walk& walk, scr_string_t*& field, const std::size_t count) // sub_28CCBD0
		{
			if (const auto strings = walk.keyed(field, count, 3))
			{
				walk.inline_script_strings(strings, count);
			}
		}

		template <typename Walk, typename T>
		void walk_keyed_assets(Walk& walk, const XAssetType type, T**& field, const std::size_t count)
		{
			if (const auto assets = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk.asset(type, assets[i]);
				}
			}
		}

		template <typename Walk>
		void walk_attachment_lists(Walk& walk, WeaponAttachmentAttachmentLists*& field) // sub_285E7E0
		{
			const auto lists = walk.array(field, 1, 7);
			if (!lists)
			{
				return;
			}

			walk_keyed_assets(walk, ASSET_TYPE_ATTACHMENT, lists->attachments, lists->count);
			if (const auto entries = walk.keyed(lists->entries, lists->count, 7))
			{
				for (auto i = 0u; i < lists->count; i++)
				{
					walk.array(entries[i].values, entries[i].count, 7);
				}
			}
		}

		template <typename Walk>
		void walk_general(Walk& walk, WeaponAttachmentGeneral*& field) // sub_285D900
		{
			const auto general = walk.array(field, 1, 7);
			if (!general)
			{
				return;
			}

			for (auto& material : general->materials)
			{
				walk.asset(ASSET_TYPE_MATERIAL, material);
			}
			walk.keyed_string(general->szLUICrosshairWidget);
			if (const auto list = walk.array(general->images, 1, 7)) // sub_2873EA0
			{
				walk_keyed_assets(walk, ASSET_TYPE_IMAGE, list->images, list->numImages);
			}
		}

		template <typename Walk>
		void walk_attachment_overlay(Walk& walk, WeaponAttachmentOverlay*& field) // sub_285D4E0
		{
			const auto overlay = walk.array(field, 1, 7);
			if (!overlay)
			{
				return;
			}

			walk_overlay_visual(walk, overlay->visual);
			walk.asset(ASSET_TYPE_ATTACHMENT, overlay->attachment);
		}

		template <typename Walk>
		void walk_visuals(Walk& walk, WeaponAttachmentVisuals*& field) // sub_285DE10
		{
			const auto visuals = walk.array(field, 1, 7);
			if (!visuals)
			{
				return;
			}

			for (auto& image : visuals->images0)
			{
				walk.asset(ASSET_TYPE_IMAGE, image);
			}
			for (auto& material : visuals->materials0)
			{
				walk.asset(ASSET_TYPE_MATERIAL, material);
			}
			for (auto& image : visuals->images1)
			{
				walk.asset(ASSET_TYPE_IMAGE, image);
			}
			for (auto& material : visuals->materials1)
			{
				walk.asset(ASSET_TYPE_MATERIAL, material);
			}
		}

		template <typename Walk>
		void walk_effects(Walk& walk, WeaponAttachmentEffects*& field) // sub_285DBC0
		{
			const auto effects = walk.array(field, 1, 7);
			if (!effects)
			{
				return;
			}

			walk.asset(ASSET_TYPE_XMODEL, effects->model);
			walk.asset(ASSET_TYPE_ATTACHMENT, effects->attachment);
			walk_vfx(walk, effects->unknown48);
			walk.asset(ASSET_TYPE_MATERIALSFXTABLE, effects->unknown50);
			for (auto i = 0; i < 4; i++)
			{
				walk_vfx(walk, effects->unknown58[i]);
			}
			walk.asset(ASSET_TYPE_MATERIALSFXTABLE, effects->unknown30);
			for (auto i = 5; i < 9; i++)
			{
				walk_vfx(walk, effects->unknown58[i]);
			}
			walk_vfx(walk, effects->unknown58[4]);
		}

		template <typename Walk>
		void walk_time_lists(Walk& walk, WeaponAttachmentTimeLists& lists) // sub_28BD7F0
		{
			walk.keyed(lists.unknown0, lists.unknown0Count, 3);
			walk.keyed(lists.unknown8, lists.unknown8Count, 3);
		}

		template <typename Walk>
		void walk_keyed_vfx(Walk& walk, FxCombinedDef*& field, const std::size_t count) // sub_286F820
		{
			if (const auto effects = walk.keyed(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					walk_vfx(walk, effects[i]);
				}
			}
		}

		template <typename Walk>
		void walk_keyed_rumble_entries(Walk& walk, WeaponAttachmentRumbleEntry**& field, const int count)
		{
			if (const auto entries = walk.keyed(field, count, 7))
			{
				for (auto i = 0; i < count; i++)
				{
					if (const auto entry = walk.keyed(entries[i], 1, 7))
					{
						walk_rumble_entry(walk, *entry);
					}
				}
			}
		}

		template <typename Walk>
		void walk_time_list_pairs(Walk& walk, WeaponDefTimeListPair* pairs)
		{
			for (auto i = 0; i < 4; i++)
			{
				walk_time_lists(walk, pairs[i].lists[0]);
				walk_time_lists(walk, pairs[i].lists[1]);
			}
		}

		template <typename Walk>
		void walk_data_lists(Walk& walk, WeaponDefDataList* lists, const unsigned int count) // sub_288D790
		{
			for (auto i = 0u; i < count; i++)
			{
				walk.array(lists[i].data, lists[i].count * 0x14, 3);
			}
		}

		template <typename Walk>
		void walk_anim_package_sets(Walk& walk, WeaponDefAnimPackageSet*& field, const unsigned int count)
		{
			const auto sets = walk.array(field, count, 7);
			if (!sets)
			{
				return;
			}

			for (auto i = 0u; i < count; i++)
			{
				if (const auto lists = walk.array(sets[i].lists, sets[i].numLists, 7))
				{
					walk_data_lists(walk, lists, sets[i].numLists);
				}
				for (auto& package : sets[i].packages)
				{
					walk.asset(ASSET_TYPE_ANIM_PACKAGE, package);
				}
			}
		}

		template <typename Walk, typename T>
		void walk_package_sets(Walk& walk, const XAssetType type, T*& field, const unsigned int count)
		{
			const auto sets = walk.array(field, count, 7);
			if (!sets)
			{
				return;
			}

			for (auto i = 0u; i < count; i++)
			{
				if (const auto lists = walk.keyed(sets[i].lists, sets[i].numLists, 7))
				{
					walk_data_lists(walk, lists, sets[i].numLists);
				}
				for (auto& package : sets[i].packages)
				{
					walk.asset(type, package);
				}
			}
		}

		template <typename Walk>
		void walk_tunables_list(Walk& walk, WeaponDefTunablesList& list)
		{
			if (const auto tunables = walk.keyed(list.tunables, list.count, 7)) // sub_28BE970
			{
				for (auto i = 0u; i < list.count; i++)
				{
					walk.asset(ASSET_TYPE_WEAPONTUNABLES, tunables[i]);
				}
			}
			if (const auto entries = walk.keyed(list.entries, list.count, 7))
			{
				for (auto i = 0u; i < list.count; i++)
				{
					walk.array(entries[i].data, entries[i].count, 7);
				}
			}
		}

		template <typename Walk>
		void walk_weapon_def(Walk& walk, WeaponDef& def) // sub_28BBBF0
		{
			walk.keyed_string(def.unknown70);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown410);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown3E0[0]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown3E0[1]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown3E0[2]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[2]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[3]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[4]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[1]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[3]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[5]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[4]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[2]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown300[1]);
			walk.asset(ASSET_TYPE_XANIMPARTS, def.unknown360[1]);
			walk.asset(ASSET_TYPE_XANIMPARTS, def.unknown360[3]);
			walk.asset(ASSET_TYPE_XANIMPARTS, def.unknown360[2]);
			walk.asset(ASSET_TYPE_XANIMPARTS, def.unknown360[0]);
			walk.keyed_string(def.unknown78);
			walk.keyed_string(def.unknown68);
			walk_script_string_list(walk, def.unknownA0, 16);
			walk_script_string_list(walk, def.unknownA8, 16);
			walk.keyed(def.unknown120, 16, 7);
			walk_keyed_vfx(walk, def.unknown128, 16);
			walk.keyed(def.unknown130, 16, 7);
			walk.asset(ASSET_TYPE_IMAGE, def.unknownD0);
			walk.asset(ASSET_TYPE_VFX_PACKAGE, def.unknown140);
			walk.asset(ASSET_TYPE_SFX_PACKAGE, def.unknown340);
			walk.asset(ASSET_TYPE_SCRIPTABLEVARIANT, def.unknown2C8);
			walk.asset(ASSET_TYPE_MATERIAL, def.unknownD8[0]);
			walk.asset(ASSET_TYPE_MATERIAL, def.unknownD8[1]);
			walk.asset(ASSET_TYPE_MATERIAL, def.unknownD8[2]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[6]);
			walk.asset(ASSET_TYPE_IMAGE, def.unknownF0[0]);
			walk.asset(ASSET_TYPE_IMAGE, def.unknownF0[1]);
			walk.asset(ASSET_TYPE_IMAGE, def.unknownF0[2]);
			walk.asset(ASSET_TYPE_IMAGE, def.unknownF0[3]);
			walk.asset(ASSET_TYPE_MATERIAL, def.unknown110[0]);
			walk.asset(ASSET_TYPE_MATERIAL, def.unknown110[1]);
			walk.asset(ASSET_TYPE_CALLOUTMARKERPING, def.unknown5368);
			walk_overlay_visual(walk, def.unknown11E8); // sub_2856B30
			walk.asset(ASSET_TYPE_ATTACHMENT, def.unknown420);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, def.unknown558[0]);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, def.unknown558[1]);
			walk.asset(ASSET_TYPE_XANIMPARTS, def.unknown2810);
			walk_rumble_graphs2(walk, def.unknown2820); // sub_28BD410
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[5]);
			walk_vfx(walk, def.unknown148[0]);
			walk_vfx(walk, def.unknown148[1]);
			walk_vfx(walk, def.unknown148[2]);
			walk_vfx(walk, def.unknown148[3]);
			walk_vfx(walk, def.unknown148[4]);
			walk.keyed(def.unknown90, 0x40, 3);
			walk.keyed(def.unknown98, 0x40, 3);
			walk_vfx(walk, def.unknown148[5]);
			walk_vfx(walk, def.unknown148[6]);
			walk_vfx(walk, def.unknown148[7]);
			walk_vfx(walk, def.unknown148[8]);
			walk_vfx(walk, def.unknown148[9]);
			walk_vfx(walk, def.unknown148[10]);
			walk_vfx(walk, def.unknown148[11]);
			walk_curve_set(walk, def.unknownAE8);
			walk_curve_set(walk, def.unknownA40);
			walk_curve_set(walk, def.unknown998);
			walk_curve_set(walk, def.unknown650);
			walk_curve_set(walk, def.unknown6F8);
			walk_curve_set(walk, def.unknown7A0);
			walk_curve_set(walk, def.unknown848);
			walk_curve_set(walk, def.unknownC38);
			walk_curve_set(walk, def.unknownF80);
			walk_curve_set(walk, def.unknown8F0);
			walk_curve_set(walk, def.unknownD88);
			walk_curve_set(walk, def.unknown438);
			walk_curve_set(walk, def.unknown1638);
			walk_curve_set(walk, def.unknownED8);
			walk_curve_set(walk, def.unknownCE0);
			walk_curve_set(walk, def.unknownB90);
			walk_curve_set(walk, def.unknownE30);
			walk_time_list_pairs(walk, def.unknown1028); // sub_28BD990
			walk_rumble_entries(walk, def.unknownC0, 30); // sub_28BD600
			walk_keyed_rumble_entries(walk, def.unknownC8, def.numUnknownC8); // sub_28BD690
			walk.asset(ASSET_TYPE_WEAPONACCURACY, def.unknown2F0[0]);
			walk.asset(ASSET_TYPE_WEAPONACCURACY, def.unknown2F0[1]);
			walk.keyed_string(def.unknown80);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[1]);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[2]);
			walk.asset(ASSET_TYPE_TRIGGEREFFECT, def.unknown2E0[1]);
			walk.asset(ASSET_TYPE_TRIGGEREFFECT, def.unknown2E0[0]);
			walk.asset(ASSET_TYPE_TRACER, def.unknown428[0]);
			walk.asset(ASSET_TYPE_TRACER, def.unknown428[1]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[4]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[5]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[2]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[0]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[3]);
			walk.asset(ASSET_TYPE_LASER, def.unknown230[1]);
			walk_vfx(walk, def.unknown148[12]);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[5]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[9]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[11]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[10]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[12]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[8]);
			walk_vfx(walk, def.unknown148[13]);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[3]);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[4]);
			walk.asset(ASSET_TYPE_XMODEL, def.unknown380[0]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[0]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[1]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[4]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[5]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[6]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[7]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[2]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown1C8[3]);
			walk_vfx(walk, def.unknown148[14]);
			walk_vfx(walk, def.unknown148[15]);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown298[0]);
			walk.asset(ASSET_TYPE_DEPLOYABLEWEAPONCONFIG, def.unknown88);
			walk_anim_package_sets(walk, def.unknown60, def.numUnknown60); // sub_285C220
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown4E8[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown4E8[1]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown500[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown500[1]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown518[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown518[1]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown530[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown530[1]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown548[0]);
			walk.asset(ASSET_TYPE_ANIM_PACKAGE, def.unknown548[1]);
			walk_package_sets(walk, ASSET_TYPE_SFX_PACKAGE, def.unknownB0, def.numUnknownB0); // sub_289A4A0
			walk_package_sets(walk, ASSET_TYPE_VFX_PACKAGE, def.unknown138, def.numUnknown138); // sub_28B1140
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown1260);
			walk_notifies(walk, def.unknown1274);
			walk.asset(ASSET_TYPE_RUMBLE, def.unknown4D18);
			walk_notifies(walk, def.unknown4D2C);
			walk_notifies(walk, def.unknown18C4);
			walk_notifies(walk, def.unknown1C84);
			walk_notifies(walk, def.unknown2044);
			walk.keyed(def.unknown330, 0x14, 3);
			walk.keyed(def.unknown338, 0x14, 3);
			walk_vfx(walk, def.unknown260[0]);
			walk_vfx(walk, def.unknown260[1]);
			walk_vfx(walk, def.unknown260[2]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown278[0]);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown278[1]);
			walk.asset(ASSET_TYPE_GRAPPLEWEAPONTUNABLES, def.unknown288);
			walk.asset(ASSET_TYPE_REACTIVESTAGESET, def.unknown290);
			walk.asset(ASSET_TYPE_SCRIPT_BUNDLE, def.unknown2D0);
			walk.asset(ASSET_TYPE_SHOCKWAVE, def.unknown2D8);
			walk.array(def.unknownB8, def.numUnknownB8 * 0x30, 7);
			walk.asset(ASSET_TYPE_WORLDMODELATTACHMENT, def.unknown348[0]);
			walk.asset(ASSET_TYPE_WORLDMODELATTACHMENT, def.unknown348[1]);
			walk.asset(ASSET_TYPE_VOLUMETRICSMOKESETTINGS, def.unknown358);
			walk.asset(ASSET_TYPE_GESTURE, def.unknown5128);
			walk.asset(ASSET_TYPE_SCRIPT_BUNDLE, def.unknown43D8);
			walk_tunables_list(walk, def.unknown5520); // sub_28BE5D0
			walk.asset(ASSET_TYPE_WEAPONTUNABLES, def.unknown5538);
		}

		template <typename Walk>
		void walk_script_string_maps(Walk& walk, WeaponScriptStringMap*& field, const unsigned int count, const bool read_unknown4)
		{
			if (const auto maps = walk.array(field, count, 7))
			{
				for (auto i = 0u; i < count; i++)
				{
					if (read_unknown4)
					{
						walk.script_string(maps[i].unknown4);
					}
					walk_script_string_list(walk, maps[i].keys, maps[i].numEntries);
					walk_script_string_list(walk, maps[i].values, maps[i].numEntries);
				}
			}
		}

		template <typename Walk>
		void walk_weapon(Walk walk, WeaponCompleteDef& asset) // sub_28BB430
		{
			trace_walk = utils::flags::has_flag("trace_walk"); // TEMPDEBUG
			walk.keyed_string(asset.szInternalName);
			if (const auto def = walk.keyed(asset.weapDef, 1, 7))
			{
				walk_weapon_def(walk, *def);
			}
			walk.asset(ASSET_TYPE_WEAPON, asset.unknown28);
			walk.keyed_string(asset.szDisplayName);
			walk.keyed(asset.unknown50, 0x100, 7);
			for (auto& slot : asset.attachmentSlots)
			{
				walk_keyed_assets(walk, ASSET_TYPE_ATTACHMENT, slot.attachments, slot.numAttachments); // sub_28B9FE0
			}
			for (auto& list : asset.curveSets) // sub_28B0B20
			{
				if (const auto sets = walk.keyed(list.sets, list.numSets, 7))
				{
					for (auto i = 0u; i < list.numSets; i++)
					{
						for (auto& curve : sets[i].curves)
						{
							walk.asset(ASSET_TYPE_CURVE, curve);
						}
					}
				}
			}
			for (auto& list : asset.unknown260)
			{
				walk.array(list.data, list.count, 7);
			}
			for (auto& attachment : asset.unknown2E8)
			{
				walk.asset(ASSET_TYPE_ATTACHMENT, attachment);
			}
			walk_keyed_assets(walk, ASSET_TYPE_WEAPONBLUEPRINT, asset.blueprints.blueprints, asset.blueprints.numBlueprints); // sub_28BB1A0
			walk_script_string_list(walk, asset.notetrackSoundMapKeys, asset.numNotetrackSoundMappings);
			walk_script_string_list(walk, asset.notetrackSoundMapValues, asset.numNotetrackSoundMappings);
			walk_script_string_maps(walk, asset.notetrackOverrides, asset.numNotetrackOverrides, true); // sub_288B4B0
			walk_script_string_maps(walk, asset.unknown3A8, asset.numUnknown3A8, false); // sub_288B6B0
			walk.array(asset.unknown3B8, asset.numUnknown3B8, 7);
			walk.asset(ASSET_TYPE_MATERIAL, asset.killIconMat);
			walk.asset(ASSET_TYPE_MATERIAL, asset.dpadIconMat);
			walk.asset(ASSET_TYPE_MATERIAL, asset.dpadIconInactiveMat);
			for (auto& image : asset.unknown3E8)
			{
				walk.asset(ASSET_TYPE_IMAGE, image);
			}
			walk.keyed_string(asset.unknown430);
			walk.keyed_string(asset.unknown440);
			walk.keyed_string(asset.unknown448);
			walk.keyed_string(asset.unknown450);
			if (const auto list = walk.array(asset.unknown458, 1, 7)) // sub_2873EA0
			{
				walk_keyed_assets(walk, ASSET_TYPE_IMAGE, list->images, list->numImages);
			}
		}
	}

	template <typename Walk>
	void weapon_attachment::walk(Walk walk, WeaponAttachment& asset) // sub_28B66C0
	{
		walk_curves(walk, asset.curves);
		walk.keyed_string(asset.szDisplayName);
		walk.script_string(asset.internalName);
		walk.script_string(asset.overrideCategoryName);
		walk_modifiers(walk, asset.modifiers);
		if (const auto blueprints = walk.keyed(asset.blueprints, asset.numBlueprints, 7)) // sub_285E450
		{
			for (auto i = 0u; i < asset.numBlueprints; i++)
			{
				walk.asset(ASSET_TYPE_ATTACHMENTBLUEPRINT, blueprints[i]);
			}
		}
		walk.asset(ASSET_TYPE_IMAGE, asset.image);
		walk.asset(ASSET_TYPE_SOUNDBANKPACKAGE, asset.soundBankPackage);
		walk.asset(ASSET_TYPE_SOUND_BANK_TRANSIENT, asset.soundBankTransients[0]);
		walk.asset(ASSET_TYPE_SOUND_BANK_TRANSIENT, asset.soundBankTransients[1]);
		walk_script_string_list(walk, asset.hideTags, asset.numHideTags);
		walk_script_string_list(walk, asset.hideTagsNonViewModel, asset.numHideTagsNonViewModel);
		walk_script_string_list(walk, asset.showTags, asset.numShowTags);
		walk.inline_script_strings(asset.unknown278, 20);
		if (const auto pairs = walk.keyed(asset.stringPairs, 20, 7))
		{
			for (auto i = 0; i < 20; i++)
			{
				walk.keyed_string(pairs[i].unknown0);
				walk.keyed_string(pairs[i].unknown8);
			}
		}
		walk.keyed(asset.unknown2D0, asset.numUnknown2D0, 7);
		walk.keyed(asset.unknown2D8, asset.numUnknown2D8, 7);
		walk.keyed(asset.unknown2E0, asset.numUnknown2E0, 7);
		walk.script_string(asset.attachPoint);
		walk.script_string(asset.unknownA1C);
		walk.script_string(asset.unknownA20);
		walk.asset(ASSET_TYPE_XMODEL, asset.model);
		walk_keyed_assets(walk, ASSET_TYPE_RETICLE, asset.reticles, asset.numReticles);
		walk_keyed_assets(walk, ASSET_TYPE_RETICLE, asset.altReticles, asset.numAltReticles);
		walk_bytes(walk, asset.unknown2F8, 0xC, 3);
		walk_bytes(walk, asset.unknown300, 0x1, 0);
		walk_bytes(walk, asset.unknown308, 0x1, 0);
		walk_bytes(walk, asset.unknown310, 0x10, 7);
		if (const auto impact = walk.array(asset.impact, 1, 7)) // sub_285DA60
		{
			walk.asset(ASSET_TYPE_IMPACTFXTABLE, impact->impactFxTable);
		}
		walk_bytes(walk, asset.unknown320, 0x1, 0);
		walk_bytes(walk, asset.unknown328, 0x2, 0);
		walk_bytes(walk, asset.unknown330, 0x10, 3);
		walk_attachment_lists(walk, asset.attachmentLists);
		for (auto& attachment : asset.attachments)
		{
			walk.asset(ASSET_TYPE_ATTACHMENT, attachment);
		}
		if (const auto tracer = walk.array(asset.tracer, 1, 7)) // sub_285D640
		{
			walk.asset(ASSET_TYPE_TRACER, tracer->tracer);
		}
		walk_bytes(walk, asset.unknown340, 0xC, 3);
		walk_bytes(walk, asset.unknown348, 0x1, 0);
		walk_bytes(walk, asset.unknown350, 0xD8, 3);
		walk_bytes(walk, asset.unknown358, 0x1, 0);
		walk_bytes(walk, asset.unknown360, 0x1, 0);
		walk_bytes(walk, asset.unknown368, 0x44, 3);
		walk_bytes(walk, asset.unknown370, 0xC, 3);
		walk_bytes(walk, asset.unknown378, 0x10, 7);
		walk_bytes(walk, asset.unknown380, 0x6, 0);
		walk_general(walk, asset.general);
		if (const auto lasers = walk.array(asset.lasers, 1, 7)) // sub_285DAD0
		{
			for (auto& laser : lasers->lasers)
			{
				walk.asset(ASSET_TYPE_LASER, laser);
			}
		}
		walk_bytes(walk, asset.unknown390, 0x34, 3);
		walk_bytes(walk, asset.unknown398, 0x2, 0);
		walk_bytes(walk, asset.unknown3A8, 0x20, 3);
		walk_bytes(walk, asset.unknown3B0, 0x1C, 3);
		walk.keyed(asset.unknown3B8, 0x30, 3);
		walk_bytes(walk, asset.unknown3C0, 0x368, 3);
		walk.keyed(asset.unknown3C8, 0x16C, 3);
		walk_bytes(walk, asset.unknown3D0, 0x6, 0);
		walk.asset(ASSET_TYPE_WEAPONACCURACY, asset.accuracies[0]);
		walk.asset(ASSET_TYPE_WEAPONACCURACY, asset.accuracies[1]);
		walk_bytes(walk, asset.unknown3E8, 0x70, 3);
		walk_bytes(walk, asset.unknown3F0, 0x18, 3);
		walk_bytes(walk, asset.unknown3F8, 0xA8, 3);
		walk_bytes(walk, asset.unknown400, 0x38, 3);
		walk_bytes(walk, asset.unknown408, 0x84, 3);
		walk_bytes(walk, asset.unknown410, 0x14, 3);
		walk_bytes(walk, asset.unknown418, 0xC, 3);
		walk_bytes(walk, asset.unknown420, 0x38, 3);
		walk_bytes(walk, asset.unknown428, 0x84, 3);
		walk_bytes(walk, asset.unknown430, 0x14, 3);
		walk_bytes(walk, asset.unknown438, 0xC, 3);
		walk_bytes(walk, asset.unknown440, 0x40, 3);
		walk_bytes(walk, asset.unknown448, 0x40, 3);
		walk_bytes(walk, asset.unknown450, 0x108, 3);
		walk_bytes(walk, asset.unknown458, 0x20, 3);
		walk_bytes(walk, asset.unknown460, 0xC, 3);
		walk_bytes(walk, asset.unknown468, 0x8, 3);
		walk_bytes(walk, asset.unknown470, 0x4, 3);
		walk_bytes(walk, asset.unknown478, 0x4, 3);
		walk_bytes(walk, asset.unknown480, 0x54, 3);
		walk_bytes(walk, asset.unknown488, 0x54, 3);
		walk_bytes(walk, asset.unknown498, 0x1, 0);
		walk_bytes(walk, asset.unknown4A0, 0x18, 3);
		walk_bytes(walk, asset.unknown4A8, 0x18, 3);
		if (const auto names = walk.array(asset.names, 1, 3)) // sub_285D560
		{
			walk.script_string(names->unknown0);
			walk.script_string(names->unknown3C0);
			walk.script_string(names->unknown780);
		}
		walk_bytes(walk, asset.unknown4B8, 0x60, 3);
		walk_bytes(walk, asset.unknown4C0, 0x20, 3);
		walk_bytes(walk, asset.unknown4C8, 0x20, 3);
		walk_bytes(walk, asset.unknown4D0, 0x18, 3);
		walk_bytes(walk, asset.unknown4D8, 0x18, 3);
		walk_bytes(walk, asset.unknown4E0, 0x220, 3);
		walk_bytes(walk, asset.unknown4E8, 0x20, 3);
		walk_bytes(walk, asset.unknown4F0, 0x28, 3);
		walk_bytes(walk, asset.unknown4F8, 0x1DC, 3);
		walk_bytes(walk, asset.unknown500, 0xC, 3);
		walk_attachment_overlay(walk, asset.overlay);
		if (const auto ref = walk.array(asset.attachmentRef, 1, 7)) // sub_285DDA0
		{
			walk.asset(ASSET_TYPE_ATTACHMENT, ref->attachment);
		}
		walk_bytes(walk, asset.unknown518, 0xA8, 3);
		walk_visuals(walk, asset.visuals);
		if (const auto feedback = walk.array(asset.feedback, 1, 7)) // sub_285DD00
		{
			walk.asset(ASSET_TYPE_RUMBLE, feedback->rumbles[0]);
			walk.asset(ASSET_TYPE_RUMBLE, feedback->rumbles[1]);
			walk.asset(ASSET_TYPE_TRIGGEREFFECT, feedback->triggerEffects[0]);
			walk.asset(ASSET_TYPE_TRIGGEREFFECT, feedback->triggerEffects[1]);
		}
		walk_bytes(walk, asset.unknown530, 0x54, 3);
		walk_effects(walk, asset.effects);
		if (const auto feedback = walk.array(asset.fireFeedback, 1, 7)) // sub_285D7F0
		{
			walk.asset(ASSET_TYPE_VFX, feedback->fx.particleSystemDef);
			walk.asset(ASSET_TYPE_RUMBLE, feedback->rumble);
			walk.asset(ASSET_TYPE_CURVE, feedback->curves[0]);
			walk.asset(ASSET_TYPE_CURVE, feedback->curves[1]);
		}
		walk_bytes(walk, asset.unknown548, 0x20, 3);
		walk_bytes(walk, asset.unknown550, 0x14, 3);
		walk_bytes(walk, asset.unknown558, 0x1, 0);
		walk_bytes(walk, asset.unknown560, 0x14, 3);
		walk_bytes(walk, asset.unknown570, 0xC, 3);
		walk_bytes(walk, asset.unknown568, 0x8, 3);
		walk_bytes(walk, asset.unknown578, 0x34, 3);
		walk_bytes(walk, asset.unknown580, 0x34, 3);
		walk_bytes(walk, asset.unknown588, 0x34, 3);
		walk_bytes(walk, asset.unknown590, 0x34, 3);
		walk_bytes(walk, asset.unknown598, 0x8, 3);
		walk_bytes(walk, asset.unknown5A0, 0x14, 3);
		walk_bytes(walk, asset.unknown5A8, 0x4, 3);
		walk_bytes(walk, asset.unknown5B0, 0x1, 0);
		walk_bytes(walk, asset.unknown5B8, 0x1, 0);
		walk_bytes(walk, asset.unknown5C0, 0xC, 3);
		if (const auto tunables = walk.array(asset.tunables, 1, 7)) // sub_28600B0
		{
			if (const auto table = walk.array(tunables->table, 1, 7))
			{
				walk.array(table->unknown0, table->count, 3);
				walk.array(table->unknown8, table->count, 3);
			}
		}
		walk_bytes(walk, asset.unknown5D0, 0x44, 3);
		walk_bytes(walk, asset.unknown5D8, 0xC, 3);
		walk_bytes(walk, asset.unknown5E0, 0xA0, 3);
		walk_bytes(walk, asset.unknown5E8, 0x10, 3);
		walk_bytes(walk, asset.unknown5F0, 0xC, 3);
		if (const auto graphs = walk.array(asset.rumbleGraphs, 1, 7)) // sub_28AEBD0
		{
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs->graphs[0]);
			walk.asset(ASSET_TYPE_RUMBLE_GRAPH, graphs->graphs[1]);
		}
		if (const auto graphs = walk.array(asset.rumbleGraphs2, 1, 7))
		{
			walk_rumble_graphs2(walk, *graphs);
		}
		walk_bytes(walk, asset.unknown608, 0x454, 3);
		walk_bytes(walk, asset.unknown610, 0x24, 3);
		walk_bytes(walk, asset.unknown618, 0x70, 3);
		walk_bytes(walk, asset.unknown620, 0x46C, 3);
		walk_bytes(walk, asset.unknown628, 0x28, 3);
		walk_bytes(walk, asset.unknown630, 0x18, 3);
		walk_bytes(walk, asset.unknown638, 0x8, 3);
		walk_bytes(walk, asset.unknown640, 0xF0, 3);
		walk_bytes(walk, asset.unknown648, 0xF0, 3);
		walk_bytes(walk, asset.unknown650, 0x258, 3);
		walk_bytes(walk, asset.unknown658, 0xC8, 3);
		walk_bytes(walk, asset.unknown660, 0xA8, 3);
		walk_bytes(walk, asset.unknown668, 0x120, 3);
		if (const auto notifies = walk.keyed(asset.notifies, 30, 3)) // sub_28BD780
		{
			walk_notifies(walk, notifies);
		}
		walk_curves(walk, asset.curves678);
		walk_curves(walk, asset.curves680);
		walk_curves(walk, asset.curves688);
		walk_curves(walk, asset.curves690);
		walk_curves(walk, asset.curves698);
		walk_curves(walk, asset.curves6A0);
		walk_curves(walk, asset.curves6C8);
		walk_curves(walk, asset.curves6D0);
		walk_curves(walk, asset.curves6D8);
		walk_curves(walk, asset.curves6E0);
		walk_curves(walk, asset.curves6A8);
		walk_curves(walk, asset.curves6B0);
		walk_curves(walk, asset.curves6B8);
		walk_curves(walk, asset.curves6C0);
		walk_time_lists(walk, asset.timeLists6F0);
		walk_time_lists(walk, asset.timeLists720);
		walk_time_lists(walk, asset.timeLists758);
		walk_time_lists(walk, asset.timeLists788);
		walk_time_lists(walk, asset.timeLists7C0);
		walk_time_lists(walk, asset.timeLists7F0);
		walk_time_lists(walk, asset.timeLists828);
		walk_time_lists(walk, asset.timeLists858);
		walk_rumble_entries(walk, asset.rumbleEntries, 30); // sub_28BD600
		if (const auto list = walk.array(asset.attachmentList, 1, 7)) // sub_285D890
		{
			for (auto& attachment : list->attachments)
			{
				walk.asset(ASSET_TYPE_ATTACHMENT, attachment);
			}
		}
		walk_bytes(walk, asset.unknown898, 0x14, 3);
		walk_bytes(walk, asset.unknown8A0, 0x14, 3);
		walk_bytes(walk, asset.unknown8A8, 0x14, 3);
		walk_bytes(walk, asset.unknown8B0, 0x24, 3);
		walk_bytes(walk, asset.unknown8B8, 0x154, 3);
		walk_bytes(walk, asset.unknown8C0, 0xB4, 3);
		walk_bytes(walk, asset.unknown8C8, 0x1, 0);
		walk_bytes(walk, asset.unknown8D0, 0x1, 0);
		walk_bytes(walk, asset.unknown8D8, 0xC, 3);
		walk_bytes(walk, asset.unknown8E0, 0x18, 3);
		walk.keyed_string(asset.unknown8E8);
		walk.keyed_string(asset.unknown8F0);
		walk.keyed_string(asset.unknown8F8);
		walk.keyed_string(asset.unknown900);
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown908);
		walk.asset(ASSET_TYPE_IMAGE, asset.unknown910);
		walk_bytes(walk, asset.unknown918, 0x28, 3);
		walk_bytes(walk, asset.unknown920, 0x20, 3);
		walk.keyed(asset.unknown928, asset.numUnknown928 * 0x10, 3);
		walk.asset(ASSET_TYPE_SCRIPT_BUNDLE, asset.scriptBundle);
		walk.asset(ASSET_TYPE_WORLDMODELATTACHMENT, asset.worldModelAttachment);
		walk_bytes(walk, asset.unknownBE0, 0x188, 3);
		walk_bytes(walk, asset.unknownBE8, 0x254, 3);
		walk.keyed(asset.unknownC40, asset.numUnknownC40, 7);
	}

	template class walked_asset<weapon_attachment, WeaponAttachment, ASSET_TYPE_ATTACHMENT>;

	template <typename Walk>
	void vfx_package::walk(Walk walk, WeaponVFXPackage& asset) // sub_28BEAC0
	{
		if (const auto defs = walk.array(asset.vfx, 1, 7)) // sub_28BEB80
		{
			for (auto& effect : defs->effects)
			{
				walk_vfx(walk, effect);
			}
			if (const auto reactive = walk.array(defs->reactive, 1, 7))
			{
				for (auto& package : reactive->packages)
				{
					walk.asset(ASSET_TYPE_REACTIVEVFXPACKAGE, package);
				}
				for (auto& package : reactive->unknown80)
				{
					walk.asset(ASSET_TYPE_REACTIVEVFXPACKAGE, package);
				}
			}
			walk.asset(ASSET_TYPE_DEATHEFFECT, defs->deathEffect);
			for (auto& effect : defs->unknown130)
			{
				walk_vfx(walk, effect);
			}
			walk.asset(ASSET_TYPE_VFX_PACKAGE, defs->unknown1F0);
			for (auto& entry : defs->unknown1F8)
			{
				walk_vfx(walk, entry.effect);
			}
		}
	}

	template class walked_asset<vfx_package, WeaponVFXPackage, ASSET_TYPE_VFX_PACKAGE>;

	void weapon::read(zone_reader& reader, WeaponCompleteDef* asset)
	{
		reader.push_stream(XFILE_BLOCK_VIRTUAL);
		walk_weapon(read_walk{reader}, *asset);
		reader.pop_stream();
	}

	void weapon::write(zone_base* zone, zone_buffer* buf)
	{
		auto* data = this->asset_;
		auto* dest = buf->write(data);

		buf->push_stream(XFILE_BLOCK_VIRTUAL);
		walk_weapon(write_walk{zone, buf}, *dest);
		buf->pop_stream();
	}

	void weapon::dump(WeaponCompleteDef* asset)
	{
		assetmanager::dumper dump;
		if (!dump.open("weapon\\"s + asset_file_name(xhash_name(asset->name)) + ".weaponb"))
		{
			return;
		}

		dump.dump_single(asset);
		walk_weapon(dump_walk{dump}, *asset);
		dump.close();
	}

	WeaponCompleteDef* weapon::parse(const std::string& name, zone_memory* mem)
	{
		assetmanager::reader read(mem);
		if (!read.open("weapon\\"s + asset_file_name(name) + ".weaponb"))
		{
			return nullptr;
		}

		ZONETOOL_INFO("Parsing weapon \"%s\"...", name.data());

		auto* asset = read.read_single<WeaponCompleteDef>();
		asset->name = parsed_asset_hash(asset->name, name);
		walk_weapon(parse_script_walk{{read, mem}, this->script_strings_}, *asset);
		read.close();
		return asset;
	}

	void weapon::init(const std::string& name, zone_memory* mem)
	{
		this->name_ = name;

		if (this->referenced())
		{
			this->asset_ = mem->allocate<WeaponCompleteDef>();
			this->asset_->name = xhash_reference(name.substr(1));
			return;
		}

		this->asset_ = this->parse(name, mem);
	}

	void weapon::prepare(zone_buffer* buf, zone_memory*)
	{
		if (!this->referenced())
		{
			walk_weapon(prepare_walk{buf, this->script_strings_}, *this->asset_);
		}
	}

	void weapon::load_depending(zone_base* zone)
	{
		if (!this->referenced())
		{
			walk_weapon(depend_walk{zone}, *this->asset_);
		}
	}

	std::string weapon::name()
	{
		return this->name_;
	}

	std::int32_t weapon::type()
	{
		return ASSET_TYPE_WEAPON;
	}
}
