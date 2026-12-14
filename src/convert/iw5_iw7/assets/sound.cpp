#include <std_include.hpp>

#include "../include.hpp"
#include "sound.hpp"

#include <formats/audio.hpp>
#include <formats/iwd.hpp>
#include <iw7/assets/sound_bank.hpp>
#include <iw7/assets/sound_globals.hpp>
#include <iw7/common/sound.hpp>
#include <utils/io.hpp>
#include <utils/string.hpp>

#include <FLAC/metadata.h>
#include <FLAC/stream_encoder.h>

#include <algorithm>
#include <map>
#include <ranges>

namespace zonetool::iw5::converter::iw7
{
	namespace sound
	{
		namespace
		{
			namespace target = zonetool::iw7;

			std::map<std::string, std::vector<source_alias>> collected_aliases;
			std::unordered_set<std::string> encoded_files;

			template <typename T, std::size_t Size>
			unsigned int find_index(const std::string_view name, const T (&table)[Size], const unsigned int fallback = 0)
			{
				const auto it = std::ranges::find(table, name);
				return it == std::end(table) ? fallback : static_cast<unsigned int>(it - std::begin(table));
			}

			bool is_iw5_channel_3d(const unsigned int channel)
			{
				// 2D channels in IW4/IW5: AUTO2D (6), MENU (20), BODY2D (22), RELOAD2D (24),
				// EFFECTS2D1 (34), EFFECTS2D2 (35), NORESTRICT2D (37), VEHICLE2D (39),
				// WEAPON2D (43), GRONDO2D (47), LOCAL (49..51), AMBIENT (52), HURT (53),
				// PLAYER1 (54), PLAYER2 (55), MUSIC (56), MUSICNOPAUSE (57), ANNOUNCER (60), SHELLSHOCK (61)
				switch (channel)
				{
				case 6: case 20: case 22: case 24: case 34: case 35: case 37: case 39:
				case 43: case 47: case 49: case 50: case 51: case 52: case 53: case 54:
				case 55: case 56: case 57: case 60: case 61:
					return false;
				default:
					return true;
				}
			}

			std::string clean_asset_file_name(std::string path)
			{
				path = utils::string::to_lower(std::move(path));
				std::ranges::replace(path, '/', '\\');
				if (path.starts_with("sound\\"))
				{
					path.erase(0, 6);
				}

				const auto dot = path.find_last_of('.');
				if (dot != std::string::npos)
				{
					path.erase(dot);
				}

				return path;
			}

			struct flac_memory_stream
			{
				std::string* data;
				std::size_t pos = 0;
			};

			FLAC__StreamEncoderWriteStatus write_flac_cb(const FLAC__StreamEncoder*, const FLAC__byte buffer[],
				const std::size_t bytes, const std::uint32_t, const std::uint32_t, void* user)
			{
				auto& stream = *static_cast<flac_memory_stream*>(user);
				if (stream.pos + bytes > stream.data->size())
				{
					stream.data->resize(stream.pos + bytes);
				}
				std::memcpy(stream.data->data() + stream.pos, buffer, bytes);
				stream.pos += bytes;
				return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
			}

			FLAC__StreamEncoderSeekStatus seek_flac_cb(const FLAC__StreamEncoder*, const FLAC__uint64 absolute_byte_offset, void* user)
			{
				auto& stream = *static_cast<flac_memory_stream*>(user);
				if (absolute_byte_offset > stream.data->size())
				{
					return FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
				}
				stream.pos = static_cast<std::size_t>(absolute_byte_offset);
				return FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
			}

			FLAC__StreamEncoderTellStatus tell_flac_cb(const FLAC__StreamEncoder*, FLAC__uint64* absolute_byte_offset, void* user)
			{
				const auto& stream = *static_cast<const flac_memory_stream*>(user);
				*absolute_byte_offset = stream.pos;
				return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
			}

			bool encode_pcm_to_flac(const std::vector<FLAC__int32>& samples, const unsigned int channels,
				const unsigned int sample_rate, const std::size_t frame_count, std::string& out_flac)
			{
				const std::unique_ptr<FLAC__StreamEncoder, decltype(&FLAC__stream_encoder_delete)> encoder(
					FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
				if (!encoder)
				{
					return false;
				}

				FLAC__stream_encoder_set_channels(encoder.get(), channels);
				FLAC__stream_encoder_set_bits_per_sample(encoder.get(), 16);
				FLAC__stream_encoder_set_sample_rate(encoder.get(), sample_rate);
				FLAC__stream_encoder_set_compression_level(encoder.get(), 5);
				FLAC__stream_encoder_set_blocksize(encoder.get(), 1024);
				FLAC__stream_encoder_set_total_samples_estimate(encoder.get(), frame_count);

				std::unique_ptr<FLAC__StreamMetadata, decltype(&FLAC__metadata_object_delete)> seektable(
					FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE), FLAC__metadata_object_delete);
				if (seektable)
				{
					FLAC__metadata_object_seektable_template_append_spaced_points_by_samples(
						seektable.get(), 16 * 1024, frame_count);
					FLAC__metadata_object_seektable_template_sort(seektable.get(), true);
					FLAC__StreamMetadata* metadata[] = { seektable.get() };
					FLAC__stream_encoder_set_metadata(encoder.get(), metadata, 1);
				}

				out_flac.clear();
				flac_memory_stream stream{ &out_flac, 0 };
				if (FLAC__stream_encoder_init_stream(encoder.get(), write_flac_cb, seek_flac_cb, tell_flac_cb, nullptr, &stream)
						!= FLAC__STREAM_ENCODER_INIT_STATUS_OK
					|| !FLAC__stream_encoder_process_interleaved(encoder.get(), samples.data(), static_cast<uint32_t>(frame_count))
					|| !FLAC__stream_encoder_finish(encoder.get()))
				{
					ZONETOOL_WARNING("FLAC encode failed: %s", FLAC__stream_encoder_get_resolved_state_string(encoder.get()));
					return false;
				}

				return true;
			}

			bool export_entry_audio(const source_alias& entry, const std::string& asset_file_name, std::size_t& out_pcm_bytes)
			{
				std::uint16_t channels = entry.pcm_channels;
				std::uint32_t sample_rate = entry.pcm_rate;
				std::uint16_t bits = entry.pcm_bits;
				std::string owned_samples;
				std::string_view raw_pcm;

				if (!entry.pcm_data.empty() && channels > 0 && sample_rate > 0 && (bits == 16 || bits == 8))
				{
					raw_pcm = std::string_view(reinterpret_cast<const char*>(entry.pcm_data.data()), entry.pcm_data.size());
				}
				else
				{
					if (entry.asset_file.empty())
					{
						return false;
					}

					auto rel = entry.asset_file;
					std::ranges::replace(rel, '\\', '/');
					const auto iwd_path = rel.starts_with("sound/") ? rel : ("sound/" + rel);
					const auto data = iwd::read_file(iwd_path);
					if (data.empty())
					{
						ZONETOOL_WARNING("Sound file \"%s\" for alias \"%s\" not found in IWD", iwd_path.data(), entry.alias_name.data());
						return false;
					}

					const auto wav = audio::read_wav(data);
					if (!wav || wav->format.channel_count == 0 || wav->format.sample_rate == 0
						|| (wav->format.bits_per_sample != 16 && wav->format.bits_per_sample != 8))
					{
						ZONETOOL_WARNING("Sound file \"%s\" for alias \"%s\" is not 8/16-bit PCM WAV", iwd_path.data(), entry.alias_name.data());
						return false;
					}

					channels = wav->format.channel_count;
					sample_rate = wav->format.sample_rate;
					bits = wav->format.bits_per_sample;
					owned_samples = std::move(wav->samples);
					raw_pcm = owned_samples;
				}

				const auto bytes_per_sample = bits / 8u;
				const auto frame_count = raw_pcm.size() / (static_cast<std::size_t>(channels) * bytes_per_sample);
				if (frame_count == 0)
				{
					return false;
				}

				out_pcm_bytes = frame_count * channels * 2u;

				if (encoded_files.contains(asset_file_name))
				{
					return true;
				}

				std::vector<FLAC__int32> samples(frame_count * channels);
				if (bits == 16)
				{
					const auto* src = reinterpret_cast<const std::int16_t*>(raw_pcm.data());
					for (std::size_t i = 0; i < samples.size(); i++)
					{
						samples[i] = src[i];
					}
				}
				else
				{
					const auto* src = reinterpret_cast<const std::uint8_t*>(raw_pcm.data());
					for (std::size_t i = 0; i < samples.size(); i++)
					{
						samples[i] = (static_cast<std::int32_t>(src[i]) - 128) << 8;
					}
				}

				std::string flac_bytes;
				if (!encode_pcm_to_flac(samples, channels, sample_rate, frame_count, flac_bytes))
				{
					return false;
				}

				const auto out_path = target::sound_path_assets + asset_file_name + ".flac";
				auto file = filesystem::file(out_path);
				file.open("wb");
				file.write(flac_bytes.data(), flac_bytes.size(), 1);
				file.close();

				encoded_files.insert(asset_file_name);
				return true;
			}

			void write_bank_json(const target::SndBank& bank)
			{
				auto file = filesystem::file("soundbank\\"s + bank.name + ".json"s);
				file.open("wb");

				ordered_json data;
				data["name"] = bank.name;
				data["zone"] = bank.zone;
				data["gameLanguage"] = bank.gameLanguage;
				data["soundLanguage"] = bank.soundLanguage;
				data["aliases"][0] = target::aliases::get_path(const_cast<target::SndBank*>(&bank));

				file.write(data.dump(4));
				file.close();
			}
		}

		void reset()
		{
			collected_aliases.clear();
			encoded_files.clear();
		}

		void collect(const std::string& alias_name, std::vector<source_alias> entries)
		{
			if (alias_name.empty() || entries.empty())
			{
				return;
			}

			collected_aliases[utils::string::to_lower(alias_name)] = std::move(entries);
		}

		void collect_iw5(const zonetool::iw5::snd_alias_list_t* asset)
		{
			if (!asset || !asset->aliasName.get() || asset->count <= 0 || !asset->head.get())
			{
				return;
			}

			std::vector<source_alias> entries;
			entries.reserve(asset->count);

			const auto* head = asset->head.get();
			for (int i = 0; i < asset->count; i++)
			{
				const auto& src = head[i];
				const auto* sf = src.soundFile.get();
				if (!sf)
				{
					continue;
				}

				source_alias entry{};
				entry.alias_name = src.aliasName.get() ? src.aliasName.get() : asset->aliasName.get();
				entry.secondary_alias_name = src.secondaryAliasName.get() ? src.secondaryAliasName.get() : "";
				entry.subtitle = src.subtitle.get() ? src.subtitle.get() : "";
				entry.vol_min = src.volMin;
				entry.vol_max = src.volMax;
				entry.pitch_min = src.pitchMin;
				entry.pitch_max = src.pitchMax;
				entry.dist_min = src.distMin;
				entry.dist_max = src.distMax;
				entry.probability = src.probability;
				entry.looping = src.flags.looping != 0;
				entry.random_looping = src.flags.randomLooping != 0;
				entry.streamed = sf->type != zonetool::iw5::SAT_LOADED;
				entry.channel = src.flags.channel;
				entry.is_3d = is_iw5_channel_3d(src.flags.channel);

				if (sf->type == zonetool::iw5::SAT_LOADED)
				{
					const auto* loaded = sf->u.loadSnd.get();
					if (!loaded || !loaded->sound.data.get() || loaded->sound.info.format != 1)
					{
						continue;
					}

					entry.asset_file = loaded->name.get() ? loaded->name.get() : "";
					entry.pcm_channels = static_cast<std::uint16_t>(loaded->sound.info.channels);
					entry.pcm_rate = loaded->sound.info.rate;
					entry.pcm_bits = static_cast<std::uint16_t>(loaded->sound.info.bits);
					const auto* raw = reinterpret_cast<const std::uint8_t*>(loaded->sound.data.get());
					entry.pcm_data.assign(raw, raw + loaded->sound.info.data_len);
				}
				else
				{
					const auto* dir = sf->u.streamSnd.dir.get();
					const auto* name = sf->u.streamSnd.name.get();
					if (!name || !*name)
					{
						continue;
					}

					entry.asset_file = dir && *dir ? (std::string(dir) + "/" + name) : std::string(name);
				}

				entries.push_back(std::move(entry));
			}

			collect(asset->aliasName.get(), std::move(entries));
		}

		bool has_alias(const std::string& alias_name)
		{
			return collected_aliases.contains(utils::string::to_lower(alias_name));
		}

		std::unordered_set<std::string> dump_bank(const std::string& map, const std::set<std::string>& wanted_aliases)
		{
			std::unordered_set<std::string> converted_names;
			if (map.empty() || wanted_aliases.empty())
			{
				return converted_names;
			}

			std::vector<std::string> queue;
			std::unordered_set<std::string> queued;
			for (const auto& name : wanted_aliases)
			{
				const auto lower = utils::string::to_lower(name);
				if (queued.insert(lower).second)
				{
					queue.push_back(lower);
				}
			}

			const auto volmod_emitter = static_cast<int>(find_index("emitter", target::VOLMODS));
			const auto volmod_ambience = static_cast<int>(find_index("ambience", target::VOLMODS));
			const auto chan_3d = find_index("amb_elm_unres_3d", target::ENTCHANNELS);
			const auto chan_2d = find_index("amb_bed_2d", target::ENTCHANNELS);
			const auto vf_default = static_cast<unsigned char>(find_index("default", target::vf_curves_s));
			const auto vf_exp40 = static_cast<unsigned char>(find_index("exponential_40db", target::vf_curves_s, vf_default));
			const auto lpf_default = static_cast<unsigned char>(find_index("default", target::lpf_curves_s));
			const auto hpf_default = static_cast<unsigned char>(find_index("default", target::hpf_curves_s));
			const auto rvb_default = static_cast<unsigned char>(find_index("default", target::rvb_curves_s));
			const auto spk_default = static_cast<unsigned char>(find_index("default", target::speaker_maps_s));
			const auto occ_default = static_cast<unsigned char>(find_index("default", target::occlusion_shapes_s));

			utils::memory::allocator allocator;
			std::vector<target::SndAliasList> lists;
			std::size_t total_aliases = 0;

			for (std::size_t q = 0; q < queue.size(); q++)
			{
				const auto& key = queue[q];
				const auto found = collected_aliases.find(key);
				if (found == collected_aliases.end() || found->second.empty())
				{
					continue;
				}

				std::vector<target::SndAlias> converted_entries;
				converted_entries.reserve(found->second.size());
				const char* canonical_alias_name = nullptr;

				for (const auto& src : found->second)
				{
					const auto asset_file_name = clean_asset_file_name(src.asset_file);
					if (asset_file_name.empty())
					{
						continue;
					}

					std::size_t pcm_bytes = 0;
					if (!export_entry_audio(src, asset_file_name, pcm_bytes))
					{
						continue;
					}

					target::SndAlias alias{};
					alias.aliasName = allocator.duplicate_string(src.alias_name);
					canonical_alias_name = alias.aliasName;
					if (!src.secondary_alias_name.empty())
					{
						alias.secondaryAliasName = allocator.duplicate_string(src.secondary_alias_name);
						const auto sec_lower = utils::string::to_lower(src.secondary_alias_name);
						if (queued.insert(sec_lower).second)
						{
							queue.push_back(sec_lower);
						}
					}
					if (!src.subtitle.empty())
					{
						alias.subtitle = allocator.duplicate_string(src.subtitle);
					}
					alias.assetFileName = allocator.duplicate_string(asset_file_name);

					alias.volMin = std::clamp(src.vol_min, 0.0f, 1.0f);
					alias.volMax = std::clamp(src.vol_max, 0.0f, 1.0f);
					alias.volModIndex = src.is_3d ? volmod_emitter : volmod_ambience;
					alias.pitchMin = src.pitch_min > 0.0f ? src.pitch_min : 1.0f;
					alias.pitchMax = src.pitch_max > 0.0f ? src.pitch_max : 1.0f;
					alias.distMin = src.dist_min > 0.0f ? src.dist_min : 40.0f;
					alias.distMax = src.dist_max > alias.distMin ? src.dist_max : 800.0f;
					alias.donutFadeEnd = alias.distMin;

					alias.flags.channel = src.is_3d ? chan_3d : chan_2d;
					const auto keep_loaded = src.is_3d && src.looping;
					alias.flags.type = (!keep_loaded && (src.streamed || pcm_bytes > 512 * 1024)) ? target::SAT_STREAMED : target::SAT_LOADED;
					alias.flags.looping = src.looping ? (src.is_3d ? 3u : 1u) : 0u;
					alias.flags.ignoreDistanceCheck = src.looping ? 1u : 0u;

					alias.probability = src.probability > 0.0f ? src.probability : 1.0f;
					alias.volumeFalloffCurveIndex = src.is_3d ? vf_exp40 : vf_default;
					alias.lpfCurveIndex = lpf_default;
					alias.hpfCurveIndex = hpf_default;
					alias.reverbSendCurveIndex = rvb_default;
					alias.speakerMapIndex = spk_default;
					alias.occlusionShapeIndex = occ_default;
					alias.dopplerPresetIndex = 0xFF;
					alias.reverbMultiplier = src.is_3d ? 0.031622f : 0.0f;
					alias.farReverbMultiplier = 1.0f;
					alias.smartPanAttenuation2d = 1.0f;
					alias.masterPriority = 50;
					alias.slavePercentage = 1.0f;

					converted_entries.push_back(alias);
					total_aliases++;
				}

				if (converted_entries.empty())
				{
					continue;
				}

				target::SndAliasList list{};
				list.aliasName = canonical_alias_name;
				list.count = static_cast<int>(converted_entries.size());
				list.head = allocator.allocate_array<target::SndAlias>(converted_entries.size());
				std::ranges::copy(converted_entries, list.head);
				lists.push_back(list);
				converted_names.insert(key);
			}

			if (lists.empty())
			{
				return converted_names;
			}

			const auto bank = allocator.allocate<target::SndBankResident>();
			bank->bank.name = allocator.duplicate_string(std::format("{}.all", map));
			bank->bank.zone = allocator.duplicate_string(map);
			bank->bank.gameLanguage = "all";
			bank->bank.soundLanguage = "all";
			bank->bank.aliasCount = static_cast<unsigned int>(lists.size());
			bank->bank.alias = allocator.allocate_array<target::SndAliasList>(lists.size());
			std::ranges::copy(lists, bank->bank.alias);

			target::aliases::dump(&bank->bank);
			write_bank_json(bank->bank);

			ZONETOOL_INFO("Converted map soundbank \"%s\": %zu alias lists, %zu aliases, %zu FLAC files",
				bank->bank.name, lists.size(), total_aliases, encoded_files.size());

			return converted_names;
		}
	}
}
