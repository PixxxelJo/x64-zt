#include <std_include.hpp>
#include "suit.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_surface_tables(Walk& walk, SuitDefSurfaceTables& tables)
		{
			for (auto& curve : tables.curves)
			{
				walk.asset(ASSET_TYPE_CURVE, curve);
			}
			for (auto& table : tables.tables)
			{
				walk.asset(ASSET_TYPE_MATERIALSFXTABLE, table);
			}
		}
	}

	template <typename Walk>
	void suit_def::walk(Walk walk, SuitDef& asset) // sub_28AD880
	{
		walk.asset(ASSET_TYPE_CAMERA, asset.unknown4C0[0]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknownA88[0]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknownA88[1]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknownA88[2]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknownA88[3]);
		walk.asset(ASSET_TYPE_IMPULSEMOTION, asset.unknown1110[0]);
		walk.asset(ASSET_TYPE_IMPULSEMOTION, asset.unknown1110[1]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[0]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[1]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[2]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[3]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[4]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown1120[5]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[0]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[4]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[5]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[6]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[7]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[1]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[2]);
		walk.asset(ASSET_TYPE_SUITANIMPACKAGE, asset.unknown440[3]);
		walk.asset(ASSET_TYPE_AI_ASM, asset.unknown90);
		walk.asset(ASSET_TYPE_AI_ANIM_SET, asset.unknown88);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown430[1]);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown430[0]);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown7F8);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown808);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown818);
		walk.asset(ASSET_TYPE_SCRIPTABLE, asset.unknown828);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[1]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[2]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[5]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[6]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[4]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[3]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown3F8[0]);
		walk.asset(ASSET_TYPE_FOOTSTEPSFXTABLE, asset.unknown580[1]);
		walk.asset(ASSET_TYPE_FOOTSTEPSFXTABLE, asset.unknown580[3]);
		walk.asset(ASSET_TYPE_FOOTSTEPSFXTABLE, asset.unknown580[2]);
		walk.asset(ASSET_TYPE_FOOTSTEPSFXTABLE, asset.unknown580[0]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[0]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[1]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[2]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[3]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[4]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[5]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[6]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[7]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[8]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[9]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[10]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[12]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[11]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[13]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[14]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[15]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[16]);
		walk.asset(ASSET_TYPE_FOOTSTEP_VFX, asset.unknown5D0[17]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[0]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[1]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[2]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[3]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[4]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[5]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[6]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[7]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[8]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[9]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[10]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[11]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[12]);
		walk.asset(ASSET_TYPE_VFX, asset.unknown660[13]);
		for (auto& effect : asset.unknown6D0)
		{
			walk.asset(ASSET_TYPE_VFX, effect.effect);
		}
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[5]);
		walk.asset(ASSET_TYPE_IMPULSEMOTION, asset.unknown12C0);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[4]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[5]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[6]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[7]);
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[2]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[13]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[16]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[12]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[15]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[14]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[17]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[18]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[19]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[20]);
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[1]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[2]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[6]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[1]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[5]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[4]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[8]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[9]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[3]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[7]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[0]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[10]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown270[11]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[4]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[5]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[0]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[1]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[2]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[3]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[4]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[5]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[6]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown328[1]);
		walk_keyed_curve(walk, asset.unknown388);
		walk_keyed_curve(walk, asset.unknown398);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown328[0]);
		walk_keyed_curve(walk, asset.unknown368);
		walk_keyed_curve(walk, asset.unknown3B8);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[2]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[3]);
		walk_keyed_curve(walk, asset.unknown358);
		walk_keyed_curve(walk, asset.unknown3A8);
		walk_keyed_curve(walk, asset.unknown378);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[0]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown3C8[1]);
		walk_keyed_curve(walk, asset.unknown348);
		walk_keyed_curve(walk, asset.unknown318);
		walk_keyed_curve(walk, asset.unknown338);
		walk_keyed_curve(walk, asset.unknownFF0);
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[3]);
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[4]);
		walk.asset(ASSET_TYPE_CAMERA, asset.unknown4C0[1]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[7]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[8]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[9]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[10]);
		walk.asset(ASSET_TYPE_RUMBLE_GRAPH, asset.unknown198[11]);
		walk_keyed_curve(walk, asset.unknown1F8);
		walk_keyed_curve(walk, asset.unknown208);
		walk.asset(ASSET_TYPE_VFX, asset.unknown218[0].effect);
		walk.asset(ASSET_TYPE_VFX, asset.unknown218[1].effect);
		walk.asset(ASSET_TYPE_VFX, asset.unknown218[2].effect);
		walk.asset(ASSET_TYPE_VFX, asset.unknown218[3].effect);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown258[0]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown258[1]);
		walk.asset(ASSET_TYPE_RUMBLE, asset.unknown258[2]);
		walk.asset(ASSET_TYPE_CINEMATIC_MOTION, asset.unknown4D0[0]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[0]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[1]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[2]);
		walk.asset(ASSET_TYPE_XMODEL, asset.unknown480[3]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[5]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[2]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[0]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[4]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[6]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[1]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[7]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[8]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[9]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[10]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[11]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[12]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[13]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown500[3]);
		walk_surface_tables(walk, asset.unknown750); // sub_28AE830
		walk.asset(ASSET_TYPE_IMPACTSFXTABLE, asset.unknown11D0);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown838);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[12]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[14]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[4]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[6]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[8]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[2]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[0]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[26]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[22]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[24]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[28]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[30]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[18]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[20]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[16]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[10]);
		walk.asset(ASSET_TYPE_HANDPLANTSFXTABLE, asset.unknown5A0[0]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown5B0[0]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown5B0[1]);
		walk.asset(ASSET_TYPE_FOLIAGESFXTABLE, asset.unknown570[0]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[13]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[15]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[5]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[7]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[9]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[3]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[1]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[27]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[23]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[25]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[29]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[31]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[19]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[21]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[17]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown98[11]);
		walk.asset(ASSET_TYPE_HANDPLANTSFXTABLE, asset.unknown5A0[1]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown5B0[2]);
		walk.asset(ASSET_TYPE_MATERIALSFXTABLE, asset.unknown5B0[3]);
		walk.asset(ASSET_TYPE_FOLIAGESFXTABLE, asset.unknown570[1]);
		walk.asset(ASSET_TYPE_CURVE, asset.unknown18B8);
	}

	template class walked_asset<suit_def, SuitDef, ASSET_TYPE_SUIT>;
}
