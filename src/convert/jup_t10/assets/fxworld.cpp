#include <std_include.hpp>

#include "../include.hpp"
#include "fxworld.hpp"

namespace zonetool::jup::converter::t10::fxworld
{
	namespace
	{
		namespace target = zonetool::t10;

		void convert_glass_system(const FxGlassSystem& source, target::FxGlassSystem& system, const std::string& name)
		{
			system.firstFreePiece = source.firstFreePiece;
			if (source.pieceLimit || source.initPieceCount || source.geoDataLimit)
			{
				ZONETOOL_WARNING("fx_map \"%s\": %u glass pieces are not converted", name.data(), source.pieceLimit);
			}
		}

		target::FxWorldTransientZone* convert_zone(const FxWorldTransientZone* asset, utils::memory::allocator& allocator)
		{
			const auto result = allocator.allocate<target::FxWorldTransientZone>();
			result->name.value = asset->name.value;
			result->unknown8 = allocator.allocate<std::uint64_t>();
			std::memcpy(result->unknown10, &asset->unknown10, sizeof(result->unknown10)); // {hash, transientZoneIndex}
			convert_glass_system(asset->glassSys, result->glassSys, xhash_name(asset->name));
			return result;
		}
	}

	void dump(FxWorld* asset)
	{
		utils::memory::allocator allocator;
		const auto name = xhash_name(asset->name);
		const auto result = allocator.allocate<target::FxWorld>();
		result->name.value = asset->name.value;

		const auto count = std::min<std::size_t>(asset->transientZoneCount, std::size(result->transientZones));
		for (auto i = 0u; i < count; i++)
		{
			if (const auto zone = asset->transientZones[i])
			{
				result->transientZones[i] = name_reference<target::FxWorldTransientZone>(zone->name.value, allocator);
			}
		}

		if (asset->glassGlob.defCount)
		{
			ZONETOOL_WARNING("fx_map \"%s\": %u glass defs are not converted", name.data(), asset->glassGlob.defCount);
		}

		convert_glass_system(asset->glassSys, result->glassSys, name);
		target::fx_world::dump(result);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_FXWORLD), target::get_asset_name(target::ASSET_TYPE_FXWORLD, result));
	}

	void dump(FxWorldTransientZone* asset)
	{
		utils::memory::allocator allocator;
		const auto result = convert_zone(asset, allocator);
		target::fx_world_transient_zone::dump(result);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_FXWORLD_TRANSIENT_ZONE), target::get_asset_name(target::ASSET_TYPE_FXWORLD_TRANSIENT_ZONE, result));
	}

	void dump(GlassWorld* asset)
	{
		utils::memory::allocator allocator;
		const auto result = allocator.allocate<target::GlassWorld>();
		result->name.value = asset->name.value;
		result->g_glassData = allocator.allocate<target::G_GlassData>();
		if (asset->g_glassData && (asset->g_glassData->pieceCount || asset->g_glassData->glassNameCount))
		{
			ZONETOOL_WARNING("glass_map \"%s\": %u glass pieces are not converted", xhash_name(asset->name).data(), asset->g_glassData->pieceCount);
		}

		target::glass_world::dump(result);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_GLASSWORLD), target::get_asset_name(target::ASSET_TYPE_GLASSWORLD, result));
	}
}
