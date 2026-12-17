#include <std_include.hpp>

#include "../include.hpp"
#include "fxworld.hpp"
#include "particle_system.hpp"

#include <iw7/assets/fxworld.hpp>

namespace zonetool::h1
{
	namespace converter::iw7
	{
		namespace fx_world
		{
#define COPY_SOUND(__name__) \
			if(asset->__name__) \
			{ \
				new_asset->__name__ = asset->__name__->name; \
			}

			namespace
			{
				zonetool::iw7::FxCombinedDef stock_glass_effect(const char* name, utils::memory::allocator& allocator)
				{
					zonetool::iw7::FxCombinedDef effect{};
					effect.type = zonetool::iw7::FX_COMBINED_VFX;
					effect.u.vfx = allocator.allocate<zonetool::iw7::ParticleSystemDef>();
					effect.u.vfx->name = name;
					return effect;
				}
			}

			zonetool::iw7::FxWorld* convert(FxWorld* asset, utils::memory::allocator& allocator)
			{
				auto* new_asset = allocator.allocate<zonetool::iw7::FxWorld>();

				REINTERPRET_CAST_SAFE(name);

				COPY_VALUE(glassSys.time);
				COPY_VALUE(glassSys.prevTime);
				COPY_VALUE(glassSys.defCount);
				COPY_VALUE(glassSys.pieceLimit);
				COPY_VALUE(glassSys.pieceWordCount);
				new_asset->glassSys.cellCount = asset->glassSys.cellCount > 0 ? 2u : 0u;
				COPY_VALUE(glassSys.activePieceCount);
				COPY_VALUE(glassSys.firstFreePiece);
				COPY_VALUE(glassSys.geoDataLimit);
				COPY_VALUE(glassSys.geoDataCount);
				COPY_VALUE(glassSys.initGeoDataCount);
				COPY_VALUE(glassSys.needToCompactData);
				COPY_VALUE(glassSys.initCount);
				COPY_VALUE(glassSys.effectChanceAccum);
				COPY_VALUE(glassSys.lastPieceDeletionTime);
				COPY_VALUE(glassSys.initPieceCount);

				new_asset->glassSys.defs = allocator.allocate_array<zonetool::iw7::FxGlassDef>(new_asset->glassSys.defCount);
				for (unsigned int i = 0; i < new_asset->glassSys.defCount; i++)
				{
					COPY_VALUE(glassSys.defs[i].halfThickness);
					COPY_ARR(glassSys.defs[i].texVecs);
					COPY_VALUE_CAST(glassSys.defs[i].color);
					COPY_ASSET(glassSys.defs[i].material);
					COPY_ASSET(glassSys.defs[i].materialShattered);
					if (asset->glassSys.defs[i].material && asset->glassSys.defs[i].material->name)
					{
						particle_system::require_material(asset->glassSys.defs[i].material->name);
					}
					if (asset->glassSys.defs[i].materialShattered && asset->glassSys.defs[i].materialShattered->name)
					{
						particle_system::require_material(asset->glassSys.defs[i].materialShattered->name);
					}

					new_asset->glassSys.defs[i].physicsAsset = allocator.allocate<zonetool::iw7::PhysicsAsset>();
					new_asset->glassSys.defs[i].physicsAsset->name = "glasschunkdummydefault"; // TODO: ... speaks for itself

					new_asset->glassSys.defs[i].pieceBreakEffect = stock_glass_effect("vfx/code/glass/glass_shatter_piece", allocator); // TODO: stock IW7 vfx by name
					new_asset->glassSys.defs[i].shatterEffect = stock_glass_effect("vfx/code/glass/glass_shatter_64x64", allocator);
					new_asset->glassSys.defs[i].shatterSmallEffect = stock_glass_effect("vfx/code/glass/glass_shatter_32x32", allocator);

					COPY_SOUND(glassSys.defs[i].damagedSound);
					COPY_SOUND(glassSys.defs[i].destroyedSound);
					COPY_SOUND(glassSys.defs[i].destroyedQuietSound);

					new_asset->glassSys.defs[i].highMipRadiusInvSq = asset->glassSys.defs[i].invHighMipRadius;
					new_asset->glassSys.defs[i].shatteredHighMipRadiusInvSq = asset->glassSys.defs[i].shatteredInvHighMipRadius;
					COPY_VALUE(glassSys.defs[i].numCrackRings);
					COPY_VALUE(glassSys.defs[i].isOpaque);
				}

				REINTERPRET_CAST_SAFE(glassSys.piecePlaces);
				REINTERPRET_CAST_SAFE(glassSys.pieceStates);
				//REINTERPRET_CAST_SAFE(glassSys.pieceDynamics); // this is fine, runtime data allocated in parse func
				REINTERPRET_CAST_SAFE(glassSys.geoData);
				REINTERPRET_CAST_SAFE(glassSys.isInUse);
				REINTERPRET_CAST_SAFE(glassSys.cellBits);
				REINTERPRET_CAST_SAFE(glassSys.visData);
				REINTERPRET_CAST_SAFE(glassSys.linkOrg);
				REINTERPRET_CAST_SAFE(glassSys.halfThickness);
				REINTERPRET_CAST_SAFE(glassSys.lightingHandles);
				REINTERPRET_CAST_SAFE(glassSys.initPieceStates);
				REINTERPRET_CAST_SAFE(glassSys.initGeoData);

				return new_asset;
			}

#undef COPY_SOUND

			void dump(FxWorld* asset)
			{
				utils::memory::allocator allocator;
				const auto converted_asset = convert(asset, allocator);
				zonetool::iw7::fx_world::dump(converted_asset);
			}
		}
	}
}
