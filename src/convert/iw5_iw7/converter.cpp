#include <std_include.hpp>
#include "converter.hpp"

#include <game.hpp>
#include <utils/compression.hpp>
#include <utils/string.hpp>
#include <formats/iwd.hpp>

#include <xsk/gsc/engine/iw5_pc.hpp>

#include "assets/xanim_parts.hpp"
#include "assets/xmodel.hpp"
#include "assets/gfx_image.hpp"
#include "assets/comworld.hpp"
#include "assets/particle_system.hpp"
#include "assets/material.hpp"
#include "assets/clipmap.hpp"
#include "assets/gfxworld.hpp"
#include "assets/glass_world.hpp"
#include "assets/fx_world.hpp"
#include "assets/level.hpp"
#include "assets/sound.hpp"

namespace zonetool::convert::iw5_iw7
{
	namespace
	{
		template <typename S>
		S* header_as(void* header)
		{
			return static_cast<S*>(header);
		}

		std::unordered_map<std::string, std::string> level_script_sources;
		std::unordered_map<std::string, std::string> zone_visions;
		std::set<std::string> wanted_map_sounds;
		std::string level_script_world;
		std::set<std::string> converted_fx_worlds;

		xsk::gsc::iw5_pc::context& iw5_gsc_context()
		{
			static auto context = []
			{
				auto result = std::make_unique<xsk::gsc::iw5_pc::context>(xsk::gsc::instance::server);
				result->init(xsk::gsc::build::prod, {});
				return result;
			}();
			return *context;
		}

		std::string resolve_scriptfile_name(const char* raw_name)
		{
			if (!raw_name || !*raw_name)
			{
				return {};
			}

			std::string name = raw_name;
			if (std::ranges::all_of(name, [](const unsigned char c) { return std::isdigit(c) != 0; }))
			{
				const auto id = static_cast<std::uint32_t>(std::strtoul(name.c_str(), nullptr, 10));
				auto token = iw5_gsc_context().token_name(id);
				if (!token.empty() && !token.starts_with("_id_"))
				{
					name = std::move(token);
				}
				else
				{
					name = "scriptfile/" + name;
				}
			}

			name = utils::string::to_lower(name);
			std::ranges::replace(name, '\\', '/');
			if (!name.ends_with(".gsc"))
			{
				name += ".gsc";
			}

			return name;
		}

		std::string decompile_scriptfile(const zonetool::iw5::ScriptFile* asset)
		{
			if (!asset || !asset->buffer.get() || !asset->bytecode.get() || asset->compressedLen <= 0 || asset->bytecodeLen <= 0)
			{
				return {};
			}

			try
			{
				auto& context = iw5_gsc_context();
				const auto stack = utils::compression::zlib::decompress(
					{reinterpret_cast<const char*>(asset->buffer.get()), static_cast<std::size_t>(asset->compressedLen)});
				const auto* bytecode = asset->bytecode.get();
				const auto assembly = context.disassembler().disassemble(
					std::vector<std::uint8_t>{bytecode, bytecode + asset->bytecodeLen},
					std::vector<std::uint8_t>{stack.begin(), stack.end()});
				const auto tree = context.decompiler().decompile(*assembly);
				const auto source = context.printer().print(*tree);
				return {source.begin(), source.end()};
			}
			catch (const std::exception&)
			{
				return {};
			}
		}

		std::string level_script_source(const std::string& map,
			const zonetool::iw5::converter::iw7::level::animated_models_port& animated,
			const zonetool::iw5::converter::iw7::level::map_sounds_port& map_sounds)
		{
			namespace stage = zonetool::iw5::converter::iw7;

			const auto fx = stage::level::port_fx(level_script_sources[std::format("maps/mp/{}_fx.gsc", map)],
				level_script_sources[std::format("maps/createfx/{}_fx.gsc", map)]);
			const auto animated_call = animated.function.empty() ? std::string{} : "\n    level thread zt_play_animated_models();";
			const auto sounds_call = map_sounds.function.empty() ? std::string{} : "\n    level thread zt_play_map_sounds();";

			return std::format(R"(main()
{{{}{}{}
    scripts\mp\load::main();{}{}
    scripts\mp\compass::setupminimap( "compass_map_{}" );
    game["attackers"] = "allies";
    game["defenders"] = "axis";
    game["allies_outfit"] = "urban";
    game["axis_outfit"] = "woodland";
}}
{}{})", fx, animated.precache, map_sounds.precache, animated_call, sounds_call, map, animated.function, map_sounds.function);
		}

		void dump_level_vision(const char* world_name)
		{
			namespace stage = zonetool::iw5::converter::iw7;

			const auto map = utils::string::to_lower(std::filesystem::path(world_name).stem().string());
			const auto name = std::format("vision/{}.vision", map);
			const auto zone_vision = zone_visions.find(name);
			const auto db_vision = zone_vision == zone_visions.end()
				? static_cast<zonetool::iw5::RawFile*>(zonetool::db_find_asset(zonetool::iw5::ASSET_TYPE_RAWFILE, name))
				: nullptr;
			const auto vision_text = zone_vision != zone_visions.end() ? zone_vision->second
				: (db_vision && db_vision->buffer ? zonetool::iw5::rawfile::text(db_vision) : iwd::read_file(name));
			const auto art_it = level_script_sources.find(std::format("maps/createart/{}_art.gsc", map));
			const auto gsc_it = level_script_sources.find(std::format("maps/mp/{}.gsc", map));
			const auto fog_it = level_script_sources.find(std::format("maps/createart/{}_fog.gsc", map));
			auto art_script = art_it != level_script_sources.end() ? art_it->second
				: (gsc_it != level_script_sources.end() ? gsc_it->second : std::string{});
			if (fog_it != level_script_sources.end())
			{
				art_script += "\n" + fog_it->second;
			}
			stage::level::dump_vision(name, vision_text, art_script);
		}

		void dump_level(const char* world_name)
		{
			namespace stage = zonetool::iw5::converter::iw7;

			const auto map = utils::string::to_lower(std::filesystem::path(world_name).stem().string());
			level_script_world = world_name;
			const auto& createfx = level_script_sources[std::format("maps/createfx/{}_fx.gsc", map)];
			wanted_map_sounds = stage::level::port_map_sounds(createfx).aliases;
			wanted_map_sounds.insert("airconditioner_running_loop");
			const auto available_sounds = stage::sound::dump_bank(map, wanted_map_sounds);
			const auto animated = stage::level::port_animated_models(level_script_sources, available_sounds);
			const auto map_sounds = stage::level::port_map_sounds(createfx, available_sounds);
			stage::level::dump_net_const_strings(animated.anims);
			if (!converted_fx_worlds.contains(world_name))
			{
				stage::level::dump_empty_fx_world(world_name);
			}
			stage::level::dump_script(std::format("scripts/mp/maps/{}/{}", map, map), level_script_source(map, animated, map_sounds)); // TODO: port the IW5 level threads
			dump_level_vision(world_name);
		}

		void dump_asset(const std::int32_t type, void* header)
		{
			namespace source = zonetool::iw5;
			namespace stage = zonetool::iw5::converter::iw7;

			stage::gfx_image::read_file = iwd::read_file;

			switch (type)
			{
			case source::ASSET_TYPE_XANIMPARTS:
				stage::xanim_parts::dump(header_as<source::XAnimParts>(header));
				break;
			case source::ASSET_TYPE_XMODEL:
				stage::xmodel::dump(header_as<source::XModel>(header));
				break;
			case source::ASSET_TYPE_IMAGE:
				stage::gfx_image::dump(header_as<source::GfxImage>(header));
				break;
			case source::ASSET_TYPE_COMWORLD:
				stage::comworld::dump(header_as<source::ComWorld>(header));
				break;
			case source::ASSET_TYPE_CLIPMAP:
				stage::clipmap::dump(header_as<source::clipMap_t>(header));
				break;
			case source::ASSET_TYPE_GFXWORLD:
			{
				const auto world = header_as<source::GfxWorld>(header);
				stage::gfxworld::dump(world, static_cast<source::clipMap_t*>(zonetool::db_find_asset(source::ASSET_TYPE_CLIPMAP, world->name.get())));
				dump_level(world->name.get());
				break;
			}
			case source::ASSET_TYPE_GLASSWORLD:
				stage::glass_world::dump(header_as<source::GlassWorld>(header));
				break;
			case source::ASSET_TYPE_FXWORLD:
			{
				const auto world = header_as<source::FxWorld>(header);
				stage::fx_world::dump(world);
				converted_fx_worlds.insert(world->name.get());
				break;
			}
			case source::ASSET_TYPE_FX:
				stage::particle_system::dump(header_as<source::FxEffectDef>(header));
				break;
			case source::ASSET_TYPE_MATERIAL:
				stage::material::dump(header_as<source::Material>(header));
				break;
			case source::ASSET_TYPE_RAWFILE:
			{
				const auto rawfile = header_as<source::RawFile>(header);
				const auto name = utils::string::to_lower(rawfile->name.get());
				if (name.ends_with(".vision") && rawfile->buffer)
				{
					zone_visions[name] = source::rawfile::text(rawfile);
					stage::level::dump_vision(name, zone_visions[name]);
					break;
				}

				source::rawfile::dump(rawfile);
				if (name.ends_with(".gsc") && rawfile->buffer)
				{
					level_script_sources[name] = source::rawfile::text(rawfile);
					if (!level_script_world.empty())
					{
						const auto map = utils::string::to_lower(std::filesystem::path(level_script_world).stem().string());
						if (name.ends_with("_fx.gsc") || name.starts_with("maps/animated_models/") || name.starts_with("common_scripts/_destructible_types_anim_"))
						{
							const auto world = level_script_world;
							dump_level(world.data());
						}
						else if (name == std::format("maps/createart/{}_art.gsc", map) || name == std::format("maps/createart/{}_fog.gsc", map)
							|| name == std::format("maps/mp/{}.gsc", map))
						{
							dump_level_vision(level_script_world.data());
						}
					}
				}
				break;
			}
			case source::ASSET_TYPE_SCRIPTFILE:
			{
				const auto scriptfile = header_as<source::ScriptFile>(header);
				const auto name = resolve_scriptfile_name(scriptfile ? scriptfile->name.get() : nullptr);
				if (name.empty())
				{
					break;
				}

				const auto text = decompile_scriptfile(scriptfile);
				if (text.empty())
				{
					break;
				}

				level_script_sources[name] = text;
				if (!level_script_world.empty())
				{
					const auto map = utils::string::to_lower(std::filesystem::path(level_script_world).stem().string());
					const auto is_anim = name.starts_with("maps/animated_models/")
						|| name.starts_with("common_scripts/_destructible_types_anim_")
						|| text.find("level.anim_prop_models") != std::string::npos
						|| text.find("ex_airconditioner_fan") != std::string::npos
						|| text.find("me_fanceil1_spin") != std::string::npos;
					if (is_anim || name.ends_with("_fx.gsc"))
					{
						const auto world = level_script_world;
						dump_level(world.data());
					}
					else if (name == std::format("maps/createart/{}_art.gsc", map) || name == std::format("maps/createart/{}_fog.gsc", map)
						|| name == std::format("maps/mp/{}.gsc", map))
					{
						dump_level_vision(level_script_world.data());
					}
				}
				break;
			}
			case source::ASSET_TYPE_SOUND:
			{
				const auto snd = header_as<source::snd_alias_list_t>(header);
				stage::sound::collect_iw5(snd);
				if (!level_script_world.empty() && snd && snd->aliasName.get()
					&& wanted_map_sounds.contains(utils::string::to_lower(snd->aliasName.get())))
				{
					const auto world = level_script_world;
					dump_level(world.data());
				}
				break;
			}
			case source::ASSET_TYPE_STRINGTABLE:
				source::string_table::dump(header_as<source::StringTable>(header));
				break;
			default:
				break;
			}
		}

		std::vector<std::string> required_zones(const std::string&)
		{
			return {"common_mp"};
		}
	}

	const converter& definition()
	{
		static const converter iw5_iw7
		{
			.source = "iw5",
			.target = "iw7",
			.dump_asset = dump_asset,
			.required_zones = required_zones,
		};

		return iw5_iw7;
	}
}
