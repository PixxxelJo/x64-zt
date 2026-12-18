#include <std_include.hpp>

#include "../include.hpp"
#include "comworld.hpp"

#include <formats/xpak.hpp>
#include <io/filesystem.hpp>
#include <jup/xpak.hpp>
#include <utils/io.hpp>

namespace zonetool::jup::converter::t10::comworld
{
	namespace
	{
		namespace target = zonetool::t10;

		template <typename T, typename S>
		T* copy_as(const S* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			static_assert(sizeof(T) == sizeof(S));
			if (!source || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<unsigned char>(count * sizeof(T));
			std::memcpy(result, source, count * sizeof(T));
			return reinterpret_cast<T*>(result);
		}

		template <typename S>
		S* copy_array(const S* source, const std::size_t count, utils::memory::allocator& allocator)
		{
			return copy_as<S>(source, count, allocator);
		}

		std::uint64_t stream_key(const SndAssetData& data)
		{
			return data.size | (static_cast<std::uint64_t>(data.flags) << 32);
		}

		void convert_light(const ComPrimaryLight& light, target::ComPrimaryLight& result)
		{
			std::memcpy(result.unknown20, light.unknown8, sizeof(result.unknown20));
			result.intensity = (light.type == 2 || light.type == 3) ? light.intensity * 0.001f : light.intensity;
			std::memcpy(result.colorLinearSrgb, light.colorLinearSrgb, sizeof(result.colorLinearSrgb));
			std::memcpy(result.dir, light.dir, sizeof(result.dir));
			std::memcpy(result.up, light.up, sizeof(result.up));
			std::memcpy(result.origin, light.origin, sizeof(result.origin));
			result.radius = light.radius;
			result.bulbRadius = light.bulbRadius;
			std::memcpy(result.bulbLength, light.bulbLength, sizeof(result.bulbLength));
			result.unknown78[0] = -1.0f;
			result.unknown78[1] = -1.0f;
			result.cosHalfFovOuter = light.cosHalfFovOuter;
			result.cosHalfFovInner = light.cosHalfFovInner;
			std::memcpy(result.unknown88, light.unknown70, sizeof(result.unknown88));
			result.shadowNearPlaneBias = light.shadowNearPlaneBias;
			result.unknownA4[0] = light.unknown8C;
			result.unknownA4[1] = light.unknown90;
			result.unknownA4[2] = light.unknown94;
			result.unknownB0 = 0xFFFFFFFF;
			result.distanceFalloff = light.distanceFalloff;
			result.cosHalfFovCollimation = light.cosHalfFovCollimation;
			result.fadeStartDistance = light.fadeStartDistance;
			result.fadeLength = light.fadeLength;
			result.unknownC4 = light.unknownA8;
			result.rotationLimit = light.rotationLimit;
			result.translationLimit = light.translationLimit;
			result.unknownD0 = light.type == 2 || light.type == 3 ? 1.0f : 0.0f;
			result.lightStateIndex = light.lightStateIndex;
			result.type = light.type;
			result.canUseShadowMap = light.canUseShadowMap;
			result.needsDynamicShadows = light.needsDynamicShadows;
			result.shadowPriority = light.shadowPriority;
			result.isVolumetric = light.isVolumetric;
			std::memcpy(result.unknownE0, light.unknown5, sizeof(result.unknownE0));
			result.unknownE2 = light.unknown7;
			result.unknownE6 = 0xFFFF;
		}

		target::ComPrimaryLight* convert_lights(const ComPrimaryLight* lights, const unsigned int count, utils::memory::allocator& allocator)
		{
			if (!lights || !count)
			{
				return nullptr;
			}

			const auto result = allocator.allocate_array<target::ComPrimaryLight>(count);
			for (auto i = 0u; i < count; i++)
			{
				convert_light(lights[i], result[i]);
				if (lights[i].def)
				{
					result[i].def = name_reference<target::GfxLightDef>(lights[i].def->name.value, allocator);
				}
			}
			return result;
		}

		std::optional<std::string> convert_light_set(const std::string& data, const std::string& name)
		{
			PrimaryLightSet set{};
			if (data.size() < sizeof(set))
			{
				return {};
			}

			std::memcpy(&set, data.data(), sizeof(set));
			if (data.size() < sizeof(set) + set.lightCount * sizeof(ComPrimaryLight))
			{
				ZONETOOL_ERROR("comworld \"%s\": primary light set is too small for %llu lights", name.data(), set.lightCount);
				return {};
			}

			target::PrimaryLightSet result_set{};
			result_set.lightCount = set.lightCount;
			result_set.lights = set.lights;

			std::string result(reinterpret_cast<const char*>(&result_set), sizeof(result_set));
			for (auto i = 0u; i < set.lightCount; i++)
			{
				ComPrimaryLight light{};
				std::memcpy(&light, data.data() + sizeof(set) + i * sizeof(ComPrimaryLight), sizeof(light));

				target::ComPrimaryLight converted{};
				convert_light(light, converted);
				std::memcpy(&converted.def, &light.def, sizeof(converted.def)); // asset hash in the stream data
				result.append(reinterpret_cast<const char*>(&converted), sizeof(converted));
			}

			return result;
		}

		std::optional<std::uint64_t> write_light_set(const std::uint64_t source_key, const std::string& name)
		{
			const auto data = zonetool::jup::xpak::read(source_key);
			if (!data)
			{
				ZONETOOL_ERROR("comworld \"%s\": primary light set %016llX is not on disk", name.data(), source_key);
				return {};
			}

			const auto converted = convert_light_set(*data, name);
			if (!converted)
			{
				return {};
			}

			const auto key = zonetool::xpak::make_key(*converted);
			const auto path = filesystem::get_dump_path() + zonetool::xpak::get_entry_name(key);
			if (!utils::io::write_file(path, *converted))
			{
				ZONETOOL_ERROR("comworld \"%s\": cannot write \"%s\"", name.data(), path.data());
				return {};
			}

			return key;
		}

		target::ComWorld* convert(const ComWorld* asset, utils::memory::allocator& allocator)
		{
			const auto name = xhash_name(asset->name);
			const auto result = allocator.allocate<target::ComWorld>();
			result->name.value = asset->name.value;

			const auto data = allocator.allocate<target::ComWorldData>();
			result->data = data;

			const unsigned int header[] = {1, 0x00030003, 3, 0, 4, 0}; // all stock T10 maps
			std::memcpy(data->unknown0, &asset->name.value, sizeof(asset->name.value));
			std::memcpy(data->unknown0 + sizeof(asset->name.value), header, sizeof(header));

			const auto source_key = stream_key(asset->unknown30);
			if (!(asset->unknown30.flags & 0x80000000) && source_key)
			{
				if (const auto key = write_light_set(source_key, name))
				{
					data->unknown20.programSize = static_cast<unsigned int>(*key);
					data->unknown20.flags = static_cast<target::GfxShaderLoadDefFlags>(*key >> 32);
				}
			}

			if (asset->unknown40.assetCount)
			{
				ZONETOOL_WARNING("comworld \"%s\": %u streamed primary light sets are not converted", name.data(), asset->unknown40.assetCount);
			}

			const auto count = asset->primaryLightCount;
			data->totalPrimaryLightCount = asset->totalPrimaryLightCount;
			data->primaryLightCount = count;
			data->primaryLights = convert_lights(asset->primaryLights, count, allocator);
			data->unknownE0 = convert_lights(asset->unknownF0, count, allocator);

			if (asset->lightViewFrustums && count)
			{
				data->lightViewFrustums = allocator.allocate_array<target::ComLightViewFrustum>(count);
				for (auto i = 0u; i < count; i++)
				{
					const auto& frustum = asset->lightViewFrustums[i];
					auto& converted = data->lightViewFrustums[i];
					converted.planeCount = frustum.planeCount;
					converted.indexCount = frustum.indexCount;
					converted.vertexCount = frustum.vertexCount;
					std::memcpy(converted.unknown3, frustum.unknown3, sizeof(converted.unknown3));
					converted.planes = copy_as<target::vec4_t>(frustum.planes, frustum.planeCount, allocator);
					converted.indices = copy_array(frustum.indices, frustum.indexCount, allocator);
					converted.vertices = copy_as<target::vec3_t>(frustum.vertices, frustum.vertexCount, allocator);
				}
			}

			const auto& meshes = asset->lightMeshes;
			auto& converted_meshes = data->lightMeshes;
			converted_meshes.lightCount = meshes.lightCount;
			converted_meshes.indexCount = meshes.indexCount;
			converted_meshes.vertexCount = meshes.vertexCount;
			converted_meshes.unknownC = meshes.unknownC;
			converted_meshes.frustumIndexOffsets = copy_array(meshes.frustumIndexOffsets, meshes.lightCount, allocator);
			converted_meshes.frustumVertexOffsets = copy_array(meshes.frustumVertexOffsets, meshes.lightCount, allocator);
			converted_meshes.frustumIndexCounts = copy_array(meshes.frustumIndexCounts, meshes.lightCount, allocator);
			converted_meshes.frustumVertexCounts = copy_array(meshes.frustumVertexCounts, meshes.lightCount, allocator);
			converted_meshes.frustumBounds = copy_as<target::Bounds>(meshes.frustumBounds, meshes.lightCount, allocator);
			converted_meshes.volumeIndexOffsets = copy_array(meshes.volumeIndexOffsets, meshes.lightCount, allocator);
			converted_meshes.volumeVertexOffsets = copy_array(meshes.volumeVertexOffsets, meshes.lightCount, allocator);
			converted_meshes.volumeIndexCounts = copy_array(meshes.volumeIndexCounts, meshes.lightCount, allocator);
			converted_meshes.volumeVertexCounts = copy_array(meshes.volumeVertexCounts, meshes.lightCount, allocator);
			converted_meshes.volumeBounds = copy_as<target::Bounds>(meshes.volumeBounds, meshes.lightCount, allocator);
			converted_meshes.indices = copy_array(meshes.indices, meshes.indexCount, allocator);
			converted_meshes.vertices = copy_as<target::ComLightMeshVertex>(meshes.vertices, meshes.vertexCount, allocator);

			data->primaryLightIndices = copy_array(asset->primaryLightIndices, count, allocator);
			data->scriptablePrimaryLightCount = 0;
			data->firstScriptablePrimaryLight = asset->totalPrimaryLightCount;
			data->firstScriptableResidentLight = 0xFFFFFFFF;
			if (asset->scriptablePrimaryLightCount)
			{
				ZONETOOL_WARNING("comworld \"%s\": %u scriptable primary lights become static lights", name.data(), asset->scriptablePrimaryLightCount);
			}

			data->lightTreeBits = copy_array(asset->lightTreeBits, (asset->totalPrimaryLightCount + 31) >> 5, allocator);
			data->transientTableSize = asset->transientTableSize;
			data->transientTable = copy_array(asset->transientTable, asset->transientTableSize, allocator);
			std::memcpy(data->unknown128, &asset->changeListInfo, sizeof(data->unknown128));

			const auto convert_entries = [&](const ComWorldUnknown18& source, target::ComWorldUnknown18& converted)
			{
				converted.count = source.count;
				converted.unknown4 = source.unknown4;
				converted.unknown8 = copy_as<target::ComEntry10>(source.unknown8, source.count, allocator);
				converted.unknown10 = copy_array(source.unknown10, source.count, allocator);
			};
			convert_entries(asset->unknown150, data->unknown158);
			convert_entries(asset->unknown168, data->unknown170);

			data->numUmbraGates = asset->numUmbraGates;
			if (asset->umbraGateNames && asset->numUmbraGates)
			{
				data->umbraGateNames = allocator.allocate_array<const char*>(asset->numUmbraGates);
				for (auto i = 0u; i < asset->numUmbraGates; i++)
				{
					data->umbraGateNames[i] = allocator.duplicate_string(asset->umbraGateNames[i] ? asset->umbraGateNames[i] : "");
				}
			}
			std::memcpy(data->umbraGateInitialStates, asset->umbraGateInitialStates, sizeof(data->umbraGateInitialStates));

			return result;
		}
	}

	void dump(ComWorld* asset)
	{
		utils::memory::allocator allocator;
		const auto converted = convert(asset, allocator);
		target::com_world::dump(converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_COMWORLD), target::get_asset_name(target::ASSET_TYPE_COMWORLD, converted));
	}

	void dump_ies_profile(GfxLightIesProfile* asset)
	{
		target::GfxLightIesProfile converted{};
		std::memcpy(&converted, asset, offsetof(target::GfxLightIesProfile, unknown20));
		const unsigned int tail[2] = {1u, 0u};
		std::memcpy(converted.unknown20, tail, sizeof(converted.unknown20));
		target::ies_profile::dump(&converted);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_IESPROFILE),
			target::get_asset_name(target::ASSET_TYPE_IESPROFILE, &converted));
	}
}
