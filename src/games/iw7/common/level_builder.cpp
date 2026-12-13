#include <std_include.hpp>
#include "iw7.hpp"
#include "level_builder.hpp"

#include <utils/compression.hpp>
#include <utils/string.hpp>

#include <xsk/gsc/engine/iw7.hpp>

namespace zonetool::iw7
{
	namespace level_builder
	{
		std::string strip_script_comments(const std::string& text)
		{
			std::string result;
			for (std::size_t i = 0; i < text.size(); i++)
			{
				if (text[i] == '"')
				{
					const auto begin = i++;
					while (i < text.size() && text[i] != '"')
					{
						i += text[i] == '\\' ? 2 : 1;
					}
					result.append(text, begin, i - begin + 1);
				}
				else if (text.compare(i, 2, "//") == 0)
				{
					i = std::min(text.find('\n', i), text.size()) - 1;
				}
				else if (text.compare(i, 2, "/*") == 0)
				{
					const auto end = text.find("*/", i + 2);
					i = end == std::string::npos ? text.size() : end + 1;
				}
				else
				{
					result.push_back(text[i]);
				}
			}

			return result;
		}

		namespace
		{
			struct vision_key
			{
				const char* key;
				const char* value;
			};

			const vision_key vision_schema[] =
			{
				{"colorizationSetCurveLowMin", "0"},
				{"colorizationSetCurveLowMax", "1"},
				{"colorizationSetCurveHighMin", "1"},
				{"colorizationSetCurveHighMax", "0"},
				{"colorizationSetCurveMidMidpoint", "0.5"},
				{"colorizationSetCurveMidRange", "0"},
				{"colorizationSetCurveMidFalloff", "0.5"},
				{"lmhLowScale", "1 1 1"},
				{"lmhLowBalance", "0 0 0"},
				{"lmhLowSaturation", "0"},
				{"lmhMidScale", "1 1 1"},
				{"lmhMidBalance", "0 0 0"},
				{"lmhMidSaturation", "0"},
				{"lmhHighScale", "1 1 1"},
				{"lmhHighBalance", "0 0 0"},
				{"lmhHighSaturation", "0"},
				{"lmhBalancePreserveLum", "1"},
				{"levelsInMin", "0"},
				{"levelsInGamma", "1"},
				{"levelsInMax", "255"},
				{"levelsOutMin", "0"},
				{"levelsOutMax", "255"},
				{"r_primaryLightTweakDiffuseStrength", "1"},
				{"r_primaryLightTweakSpecularStrength", "1"},
				{"r_charLightAmbient", "1 1 1"},
				{"r_volumeLightScatter", "0"},
				{"r_volumeLightScatterLinearAtten", "1"},
				{"r_volumeLightScatterQuadraticAtten", "0"},
				{"r_volumeLightScatterAngularAtten", "0.25"},
				{"r_volumeLightScatterDepthAttenNear", "0"},
				{"r_volumeLightScatterDepthAttenFar", "0"},
				{"r_volumeLightScatterBackgroundDistance", "100000"},
				{"r_volumeLightScatterColor", "0.2 0.2 0.2"},
				{"r_ssaoStrength", "1"},
				{"r_mdaoCullDistance", "1000"},
				{"r_mdaoFadeoutDistance", "900"},
				{"r_mdaoBoneSizeThreshold", "150"},
				{"r_glare_normalStart", "0.125"},
				{"r_glare_normalEnd", "0.75"},
				{"r_glare_normalPower", "1"},
				{"r_glare_normalAmount", "0"},
				{"r_glare_mirrorStart", "0.125"},
				{"r_glare_mirrorEnd", "0.75"},
				{"r_glare_mirrorPower", "1"},
				{"r_glare_mirrorAmount", "0"},
				{"r_rimLightScale", "8"},
				{"r_rimLightStartDistance", "100"},
				{"r_rimLightDistance", "900"},
				{"r_rimLightFill", "2"},
				{"r_EVCompBounds", "0"},
				{"r_EVCompGrayReference", "0.18"},
				{"r_hdrSkyIntensity", "1"},
				{"r_hdrSkyColorTint", "1 1 1"},
				{"r_skyBlendAmount", "0"},
				{"r_skyBlendFeather", "0.001"},
				{"fogDensity", "50000"},
				{"fogStartDist", "0"},
				{"fogColorIntensity", "1"},
				{"fogColor", "1 1 1"},
				{"fogMaxOpacity", "0"},
				{"fogSunDensity", "50000"},
				{"fogSunColorIntensity", "0"},
				{"fogSunColor", "1 1 1"},
				{"fogSunBeginFadeAngle", "0"},
				{"fogSunEndFadeAngle", "55"},
				{"fogSunDir", "0 0 -1"},
				{"fogSkyIntensity", "0"},
				{"fogSkyMinAngle", "0"},
				{"fogSkyMaxAngle", "90"},
				{"tonemapMode", "2"},
				{"tonemapAuto", "1"},
				{"tonemapAutoExposureAdjustCurve", "0"},
				{"tonemapExposure", "10"},
				{"tonemapAutoExposureAdjust", "0"},
				{"tonemapMaxExposure", "9.75"},
				{"tonemapExposureAdjust", "0"},
				{"tonemapAdaptSpeed", "0.05"},
				{"tonemapBlackPoint", "0"},
				{"tonemapWhitePoint", "512.0"},
				{"tonemapCrossover", "2"},
				{"tonemapShoulder", "0.96"},
				{"tonemapToe", "0.05"},
				{"tonemapDarkEv", "2.84"},
				{"tonemapMidEv", "7.823"},
				{"tonemapLightEv", "12.81"},
				{"tonemapDarkExposureAdjust", "-0.1"},
				{"tonemapMidExposureAdjust", "0"},
				{"tonemapLightExposureAdjust", "0.1"},
				{"tonemapMinExposureAdjust", "-3.17"},
				{"tonemapMaxExposureAdjust", "2.3"},
				{"tonemapGrainStrength", "0.07"},
				{"chromaRadius", "0"},
				{"chromaStrength", "0"},
				{"chromaAberration", "0"},
				{"r_dustHeading", "0"},
				{"r_dustPitch", "-90"},
				{"r_dustTiling", "0.1"},
				{"r_dustIntensity", "0"},
				{"r_dustPowerCurv", "1"},
				{"r_dustSmoothMin", "0.5"},
				{"r_dustSmoothMax", "1"},
				{"analogRewindAmount", "0"},
				{"analogInterferenceAmount", "0"},
				{"analogCrtEffectAmount", "0"},
				{"analogRollEffectAmount", "0"},
				{"analogChromaSeparationEffectAmount", "0"},
				{"toneWhitePoint", "1 1 1"},
				{"veilStrength", "0.02"},
				{"volumetricAirDensity", "0.02"},
				{"volumetricAbsorption", "0"},
				{"volumetricAlbedo", "1 1 1"},
				{"volumetricSunBrightness", "0"},
				{"volumetricSpotBrightness", "0"},
				{"volumetricAmbientBrightness", "0"},
				{"volumetricSunAnisotropy", "0.8"},
				{"sunshadowTransmissiveTint", "0 0 0"},
				{"sunshadowSoftness", "0"},
				{"sunshadowSampleSizeNear", "0.99"},
				{"cloudShadowScale", "1"},
				{"cloudShadowScrollRate", "0"},
				{"cloudShadowScrollHeading", "0"},
				{"cloudShadowOpacity", "0"},
				{"cloudShadowLowThreshold", "0"},
				{"cloudShadowHighThreshold", "1"},
			};

			using vision_values = std::vector<std::pair<std::string, std::string>>;

			vision_values parse_vision(const std::string& text)
			{
				vision_values result;
				std::istringstream stream(text);
				std::string line;
				while (std::getline(stream, line))
				{
					if (!line.empty() && line.back() == '\r')
					{
						line.pop_back();
					}

					const auto key_start = line.find_first_not_of(" \t");
					if (key_start == std::string::npos || line.compare(key_start, 2, "//") == 0)
					{
						continue;
					}

					const auto key_end = line.find_first_of(" \t", key_start);
					if (key_end == std::string::npos)
					{
						continue;
					}

					const auto value_start = line.find_first_not_of(" \t", key_end);
					if (value_start == std::string::npos)
					{
						continue;
					}

					std::string value;
					if (line[value_start] == '"')
					{
						const auto close = line.find('"', value_start + 1);
						value = line.substr(value_start + 1, close == std::string::npos ? std::string::npos : close - value_start - 1);
					}
					else
					{
						const auto value_end = line.find_first_of(" \t", value_start);
						value = line.substr(value_start, value_end == std::string::npos ? std::string::npos : value_end - value_start);
					}

					result.emplace_back(line.substr(key_start, key_end - key_start), value);
				}
				return result;
			}

			std::string* find_vision_key(vision_values& values, const char* key)
			{
				for (auto& [name, value] : values)
				{
					if (_stricmp(name.data(), key) == 0)
					{
						return &value;
					}
				}
				return nullptr;
			}

			float vision_float(const std::string& text, const float fallback)
			{
				char* end = nullptr;
				const auto result = std::strtof(text.data(), &end);
				return end == text.data() ? fallback : result;
			}

			void map_film(vision_values& source, vision_values& result)
			{
				const auto* enable = find_vision_key(source, "r_filmEnable");
				if (!enable || vision_float(*enable, 0.0f) == 0.0f)
				{
					return;
				}

				const std::pair<const char*, const char*> tints[] =
				{
					{"r_filmDarkTint", "lmhLowScale"},
					{"r_filmMediumTint", "lmhMidScale"},
					{"r_filmLightTint", "lmhHighScale"},
				};

				for (const auto& [from, to] : tints)
				{
					if (const auto* tint = find_vision_key(source, from))
					{
						*find_vision_key(result, to) = *tint;
					}
				}

				const auto desat_key = find_vision_key(source, "r_filmDesaturation");
				const auto contrast_key = find_vision_key(source, "r_filmContrast");
				const auto brightness_key = find_vision_key(source, "r_filmBrightness");
				const auto desat = desat_key ? vision_float(*desat_key, 0.0f) : 0.0f;
				const auto contrast = contrast_key ? vision_float(*contrast_key, 1.0f) : 1.0f;
				const auto brightness = brightness_key ? vision_float(*brightness_key, 0.0f) : 0.0f;

				if (desat_key || contrast_key)
				{
					const auto net_sat = (1.0f - desat) * contrast;
					const auto saturation = std::format("{:.1f}", std::clamp((net_sat - 1.0f) * 100.0f, -100.0f, 35.0f));
					*find_vision_key(result, "lmhLowSaturation") = saturation;
					*find_vision_key(result, "lmhMidSaturation") = saturation;
					*find_vision_key(result, "lmhHighSaturation") = saturation;
				}

				if (brightness != 0.0f)
				{
					const auto ev_adjust = std::clamp(brightness * 2.5f, -0.5f, 0.6f);
					*find_vision_key(result, "tonemapExposureAdjust") = std::format("{:.2f}", ev_adjust);
				}
			}

			struct art_sun_fog
			{
				std::string color;
				std::string dir;
				float begin_fade_angle;
				float end_fade_angle;
			};

			struct art_fog
			{
				float start_dist;
				float half_dist;
				float r;
				float g;
				float b;
				float max_opacity;
				std::optional<art_sun_fog> sun;
			};

			std::optional<art_fog> parse_exp_fog(const std::string& arguments)
			{
				std::vector<float> args;
				std::istringstream stream(arguments);
				std::string token;
				while (std::getline(stream, token, ','))
				{
					std::erase_if(token, [](const char c) { return c == '(' || c == ')'; });
					char* end = nullptr;
					const auto value = std::strtof(token.data(), &end);
					if (end == token.data())
					{
						return std::nullopt;
					}
					args.push_back(value);
				}

				if (args.size() < 6)
				{
					return std::nullopt;
				}

				std::optional<art_sun_fog> sun;
				if (args.size() >= 15)
				{
					sun = art_sun_fog{std::format("{} {} {}", args[7], args[8], args[9]), std::format("{} {} {}", args[10], args[11], args[12]),
						args[13], args[14]};
				}

				return art_fog{args[0], args[1], args[2], args[3], args[4], args.size() >= 7 ? args[5] : 1.0f, sun};
			}

			std::optional<float> vision_set_fog_number(const std::string& clean, const char* field)
			{
				const std::regex number(std::format(R"(\bent\.{}\s*=\s*([-+]?\d*\.?\d+(?:[eE][-+]?\d+)?)\s*;)", field), std::regex_constants::icase);
				std::smatch match;
				if (!std::regex_search(clean, match, number))
				{
					return std::nullopt;
				}
				return std::strtof(match[1].str().data(), nullptr);
			}

			std::optional<std::string> vision_set_fog_vector(const std::string& clean, const char* field)
			{
				constexpr auto number = R"(\s*([-+]?\d*\.?\d+(?:[eE][-+]?\d+)?)\s*)";
				const std::regex vector(std::format(R"(\bent\.{}\s*=\s*\({},{},{}\)\s*;)", field, number, number, number), std::regex_constants::icase);
				std::smatch match;
				if (!std::regex_search(clean, match, vector))
				{
					return std::nullopt;
				}
				return std::format("{} {} {}", std::strtof(match[1].str().data(), nullptr), std::strtof(match[2].str().data(), nullptr),
					std::strtof(match[3].str().data(), nullptr));
			}

			std::optional<art_sun_fog> parse_vision_set_sun_fog(const std::string& clean)
			{
				if (vision_set_fog_number(clean, "sunFogEnabled").value_or(0.0f) == 0.0f)
				{
					return std::nullopt;
				}

				const auto r = vision_set_fog_number(clean, "sunRed");
				const auto g = vision_set_fog_number(clean, "sunGreen");
				const auto b = vision_set_fog_number(clean, "sunBlue");
				const auto dir = vision_set_fog_vector(clean, "sunDir");
				if (!r || !g || !b || !dir)
				{
					return std::nullopt;
				}

				return art_sun_fog{std::format("{} {} {}", *r, *g, *b), *dir,
					vision_set_fog_number(clean, "sunBeginFadeAngle").value_or(0.0f),
					vision_set_fog_number(clean, "sunEndFadeAngle").value_or(0.0f)};
			}

			std::optional<art_fog> parse_vision_set_fog(const std::string& clean)
			{
				const std::regex create_fog(R"(create_vision_set_fog\s*\()", std::regex_constants::icase);
				if (!std::regex_search(clean, create_fog))
				{
					return std::nullopt;
				}

				const auto half_dist = vision_set_fog_number(clean, "halfwayDist");
				const auto r = vision_set_fog_number(clean, "red");
				const auto g = vision_set_fog_number(clean, "green");
				const auto b = vision_set_fog_number(clean, "blue");
				if (!half_dist || !r || !g || !b)
				{
					return std::nullopt;
				}

				return art_fog{vision_set_fog_number(clean, "startDist").value_or(0.0f), *half_dist, *r, *g, *b,
					vision_set_fog_number(clean, "maxOpacity").value_or(1.0f), parse_vision_set_sun_fog(clean)};
			}

			void map_art_fog(const std::string& art_script, vision_values& result)
			{
				if (art_script.empty())
				{
					return;
				}

				const auto clean = strip_script_comments(art_script);
				const std::regex fog_disable(R"(set(?:dev)?dvar\s*\(\s*"scr_fog_disable"\s*,\s*"?1"?\s*\))", std::regex_constants::icase);
				if (std::regex_search(clean, fog_disable))
				{
					return;
				}

				std::smatch match;
				const std::regex exp_fog(R"(setExpFog\s*\(([^;]+)\)\s*;)", std::regex_constants::icase);
				const auto fog = std::regex_search(clean, match, exp_fog) ? parse_exp_fog(match[1].str()) : parse_vision_set_fog(clean);
				if (!fog || fog->half_dist <= 0.0f || fog->max_opacity <= 0.0f)
				{
					return;
				}

				*find_vision_key(result, "fogStartDist") = std::format("{}", fog->start_dist);
				*find_vision_key(result, "fogDensity") = std::format("{}", std::clamp(fog->half_dist, 1.0f, 70000.0f));
				*find_vision_key(result, "fogColor") = std::format("{} {} {}", fog->r, fog->g, fog->b);
				*find_vision_key(result, "fogColorIntensity") = "1";
				*find_vision_key(result, "fogMaxOpacity") = std::format("{}", std::clamp(fog->max_opacity, 0.0f, 1.0f));

				if (fog->sun)
				{
					*find_vision_key(result, "fogSunColor") = fog->sun->color;
					*find_vision_key(result, "fogSunColorIntensity") = "1";
					*find_vision_key(result, "fogSunDensity") = *find_vision_key(result, "fogDensity");
					*find_vision_key(result, "fogSunDir") = fog->sun->dir;
					*find_vision_key(result, "fogSunBeginFadeAngle") = std::format("{}", fog->sun->begin_fade_angle);
					*find_vision_key(result, "fogSunEndFadeAngle") = std::format("{}", fog->sun->end_fade_angle);
				}
			}
		}

		void dump_net_const_strings(const std::vector<std::string>& anims)
		{
			static const char* level_tags[]
			{
				"mdl", "mat", "rmb", "rmg", "veh", "efx", "vfx", "loc", "shk", "tag", "hic", "sic",
				"nps", "mic", "wep", "hnt", "anm", "acl", "lui", "sut", "ges", "tgt", "vsn",
			};

			std::vector<const char*> anim_ptrs;
			anim_ptrs.reserve(anims.size());
			for (const auto& anim : anims)
			{
				anim_ptrs.push_back(anim.c_str());
			}

			for (auto type = 0; type <= NETCONSTSTRINGTYPE_VISION; type++)
			{
				const auto name = std::format("ncs_{}_level", level_tags[type]);

				NetConstStrings asset{};
				asset.name = name.data();
				asset.stringType = static_cast<NetConstStringType>(type);
				asset.sourceType = NETCONSTSTRINGSOURCE_MAP;
				if (type == NETCONSTSTRINGTYPE_ANIM && !anim_ptrs.empty())
				{
					asset.entryCount = static_cast<unsigned int>(anim_ptrs.size());
					asset.stringList = anim_ptrs.data();
				}
				net_const_strings::dump(&asset);
			}
		}

		void dump_empty_glass_world(const char* name)
		{
			G_GlassData data{};
			GlassWorld asset{};
			asset.name = name;
			asset.g_glassData = &data;
			glass_world::dump(&asset);
		}

		void dump_empty_fx_world(const char* name)
		{
			FxWorld asset{};
			asset.name = name;
			fx_world::dump(&asset);
		}

		void dump_script(const std::string& name, const std::string& source)
		{
			static auto context = []
			{
				auto result = std::make_unique<xsk::gsc::iw7::context>(xsk::gsc::instance::server);
				result->init(xsk::gsc::build::prod, {});
				return result;
			}();

			std::vector<std::uint8_t> data(source.begin(), source.end());
			const auto assembly = context->compiler().compile(name + ".gsc", data);
			const auto [bytecode, stack, devmap] = context->assembler().assemble(*assembly);
			const auto buffer = utils::compression::zlib::compress(std::string(reinterpret_cast<const char*>(stack.data), stack.size));

			ScriptFile script{};
			script.name = name.data();
			script.compressedLen = static_cast<int>(buffer.size());
			script.len = static_cast<int>(stack.size);
			script.bytecodeLen = static_cast<int>(bytecode.size);
			script.buffer = buffer.data();
			script.bytecode = reinterpret_cast<char*>(const_cast<std::uint8_t*>(bytecode.data));
			scriptfile::dump(&script);
		}

		void dump_vision(const std::string& name, const std::string& source_text, const std::string& art_script)
		{
			auto source = parse_vision(source_text);

			vision_values result;
			for (const auto& entry : vision_schema)
			{
				result.emplace_back(entry.key, entry.value);
			}

			map_film(source, result);
			map_art_fog(art_script, result);
			for (const auto& [key, value] : source)
			{
				if (auto* target = find_vision_key(result, key.data()))
				{
					*target = value;
				}
			}

			std::string text;
			for (const auto& [key, value] : result)
			{
				text += key + " \"" + value + "\"\r\n";
			}

			filesystem::file file(name);
			file.open("wb");
			file.write(text);
			file.close();
		}

		namespace
		{
			int bc6h_half_to_interpolated(const std::uint16_t half)
			{
				return (static_cast<int>(half) << 6) / 31;
			}

			int bc6h_interpolated_to_half(const int value)
			{
				return (std::clamp(value, 0, 0xFFFF) * 31) >> 6;
			}

			int bc6h_unquantize10(const int code)
			{
				if (code <= 0)
				{
					return 0;
				}

				return code >= 1023 ? 0xFFFF : (code << 6) + 32;
			}

			int bc6h_quantize10(const int value)
			{
				if (value <= 0)
				{
					return 0;
				}

				return value >= 0xFFFF ? 1023 : std::clamp(value >> 6, 0, 1023);
			}

			void put_bits(std::uint8_t* out, int& position, const unsigned int value, const int count)
			{
				for (auto i = 0; i < count; i++, position++)
				{
					if ((value >> i) & 1)
					{
						out[position >> 3] |= static_cast<std::uint8_t>(1 << (position & 7));
					}
				}
			}
		}

		std::uint16_t bc6h_float_to_half(float value)
		{
			if (!(value > 0.0f))
			{
				return 0;
			}

			if (value < 6.103515625e-5f)
			{
				return static_cast<std::uint16_t>(std::clamp<int>(static_cast<int>(std::lround(value * 16777216.0f)), 0, 1023));
			}

			value = std::min(value, 65504.0f);

			std::uint32_t bits = 0;
			std::memcpy(&bits, &value, sizeof(bits));

			const auto exponent = ((bits >> 23) & 0xFF) - 127 + 15;
			const auto mantissa = (bits >> 13) & 0x3FF;
			return static_cast<std::uint16_t>((exponent << 10) | mantissa);
		}

		// BC6H mode 10: one region, 10-bit endpoints, 4-bit indices
		void bc6h_encode_block(const std::uint16_t texels[16][3], std::uint8_t* out)
		{
			static const int weights[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

			int endpoint_a[3]{};
			int endpoint_b[3]{};
			int low[3]{};
			int high[3]{};
			for (auto c = 0; c < 3; c++)
			{
				auto lowest = 0xFFFF;
				auto highest = 0;
				for (auto t = 0; t < 16; t++)
				{
					const auto value = bc6h_half_to_interpolated(texels[t][c]);
					lowest = std::min(lowest, value);
					highest = std::max(highest, value);
				}

				endpoint_a[c] = bc6h_quantize10(lowest);
				endpoint_b[c] = bc6h_quantize10(highest);
				low[c] = bc6h_unquantize10(endpoint_a[c]);
				high[c] = bc6h_unquantize10(endpoint_b[c]);
			}

			int indices[16]{};
			for (auto t = 0; t < 16; t++)
			{
				auto best_error = std::numeric_limits<long long>::max();
				for (auto i = 0; i < 16; i++)
				{
					long long error = 0;
					for (auto c = 0; c < 3; c++)
					{
						const auto interpolated = (low[c] * (64 - weights[i]) + high[c] * weights[i] + 32) >> 6;
						const long long delta = bc6h_interpolated_to_half(interpolated) - static_cast<int>(texels[t][c]);
						error += delta * delta;
					}

					if (error < best_error)
					{
						best_error = error;
						indices[t] = i;
					}
				}
			}

			if (indices[0] >= 8) // first index has 3 bits
			{
				for (auto c = 0; c < 3; c++)
				{
					std::swap(endpoint_a[c], endpoint_b[c]);
				}

				for (auto& index : indices)
				{
					index = 15 - index;
				}
			}

			std::memset(out, 0, 16);
			auto position = 0;
			put_bits(out, position, 3, 5);
			for (const auto value : endpoint_a)
			{
				put_bits(out, position, value, 10);
			}

			for (const auto value : endpoint_b)
			{
				put_bits(out, position, value, 10);
			}

			put_bits(out, position, indices[0], 3);
			for (auto t = 1; t < 16; t++)
			{
				put_bits(out, position, indices[t], 4);
			}
		}

		unsigned int bc6h_surface_bytes(const unsigned int width)
		{
			const auto blocks = (width + 3) / 4;
			return blocks * blocks * 16;
		}

		GfxImage* generate_lightmap_second_unorm(const char* name, const unsigned short width, const unsigned short height,
			utils::memory::allocator& allocator)
		{
			const auto image = allocator.allocate<GfxImage>();
			image->name = allocator.duplicate_string(name);
			image->imageFormat = DXGI_FORMAT_R8G8_UNORM;
			image->flags = 0x3B;
			image->mapType = MAPTYPE_2D;
			image->semantic = TS_FUNCTION;
			image->category = IMG_CATEGORY_LIGHTMAP;
			image->width = width;
			image->height = height;
			image->depth = 1;
			image->numElements = 1;
			image->levelCount = 1;
			image->streamed = false;
			image->dataLen1 = static_cast<unsigned int>(width) * height * 2;
			image->dataLen2 = image->dataLen1;

			const auto pixels = allocator.allocate_array<std::uint8_t>(image->dataLen1);
			std::memset(pixels, 0x80, image->dataLen1);
			image->pixelData = pixels;

			return image;
		}

		GfxImage* generate_ies_lookup(utils::memory::allocator& allocator)
		{
			const auto image = allocator.allocate<GfxImage>();
			image->name = allocator.duplicate_string("*ieslookup");
			image->imageFormat = DXGI_FORMAT_R8_UNORM;
			image->flags = 0x18003;
			image->mapType = MAPTYPE_1D;
			image->semantic = TS_FUNCTION;
			image->category = IMG_CATEGORY_AUTO_GENERATED;
			image->width = 1;
			image->height = 1;
			image->depth = 1;
			image->numElements = 1;
			image->levelCount = 1;
			image->streamed = false;
			image->dataLen1 = 4;
			image->dataLen2 = 4;

			const auto pixels = allocator.allocate_array<std::uint8_t>(4);
			pixels[0] = 255;
			image->pixelData = pixels;

			return image;
		}
	}
}
