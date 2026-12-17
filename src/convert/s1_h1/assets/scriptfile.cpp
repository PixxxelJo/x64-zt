#include <std_include.hpp>
#include "../include.hpp"
#include "scriptfile.hpp"

#include <xsk/gsc/engine/s1_pc.hpp>

#include <utils/string.hpp>
#include <utils/compression.hpp>

namespace zonetool::s1
{
	namespace converter::h1
	{
		xsk::gsc::s1_pc::context& gsc_context()
		{
			static xsk::gsc::s1_pc::context context{xsk::gsc::instance::server};
			return context;
		}

		namespace scriptfile
		{
			zonetool::h1::ScriptFile* convert(ScriptFile* asset, utils::memory::allocator& allocator)
			{
				return nullptr;
			}

			std::string convert_name(std::string gsc_name)
			{
				if (utils::string::is_numeric(gsc_name))
				{
					const auto name = gsc_context().token_name(std::atoi(gsc_name.data()));
					if (!name.starts_with("_id_"))
					{
						gsc_name = name;
					}
				}
				gsc_name.append(".gsc");

				return gsc_name;
			}

			std::string remove_s1_dev_blocks(std::string source)
			{
				for (auto start = source.find("/$"); start != std::string::npos; start = source.find("/$", start))
				{
					const auto end = source.find("$/", start + 2);
					source.erase(start, end == std::string::npos ? std::string::npos : end + 2 - start);
				}

				return source;
			}

			void dump_source(RawFile* asset)
			{
				std::string source{asset->buffer, static_cast<std::uint32_t>(asset->compressedLen > 0 ? asset->compressedLen : asset->len)};
				if (asset->compressedLen > 0)
				{
					source = utils::compression::zlib::decompress(source);
				}

				source = remove_s1_dev_blocks(source);

				filesystem::file file(asset->name);
				file.open("wb");
				file.write(source.data(), source.size());
				file.close();
			}

			std::string decompile_script(ScriptFile* asset)
			{
				auto& decompiler = gsc_context().decompiler();
				auto& disassembler = gsc_context().disassembler();

				const std::string stack_compressed{asset->buffer, static_cast<std::uint32_t>(asset->compressedLen)};
				const auto decompressed_stack = utils::compression::zlib::decompress(stack_compressed);

				const std::vector<std::uint8_t> stack{decompressed_stack.begin(), decompressed_stack.end()};
				const std::vector<std::uint8_t> bytecode{asset->bytecode, asset->bytecode + asset->bytecodeLen};

				const auto disasm = disassembler.disassemble(bytecode, stack);
				const auto decomp = decompiler.decompile(*disasm);

				const auto decomp_data = gsc_context().printer().print(*decomp);
				return {decomp_data.begin(), decomp_data.end()};
			}

			std::string extract_script_model_anims(const std::string& source)
			{
				if (source.find("scriptmodelplayanim") == std::string::npos)
				{
					return {};
				}

				static const std::regex ent_array_re(R"re(getentarray\(\s*"([^"]+)"\s*,\s*"targetname"\s*\))re");
				static const std::regex default_anim_re(R"re(=\s*"([^"]+)"\s*;\s*(?:\r?\n\s*)+if\s*\(\s*isdefined\(\s*[\w\.]+\.script_parameters\s*\)\s*\))re");
				static const std::regex thread_call_re(R"re(thread\s+([A-Za-z_]\w*)\s*\()re");
				static const std::regex playfxontag_re(R"re(playfxontag\s*\(\s*(?:[\w\\]+::)?getfx\s*\(\s*"([^"]+)"\s*\)\s*,\s*[\w\.]+\s*,\s*"([^"]+)"\s*\))re", std::regex_constants::icase);

				std::string body;
				std::unordered_set<std::string> seen;

				const auto find_func_body = [&](const std::string& fn_name) -> std::string
				{
					const std::regex fn_re(std::string(R"re((?:^|\n))re") + fn_name + R"re(\s*\([^)]*\)\s*\r?\n\{)re");
					std::smatch m;
					if (!std::regex_search(source, m, fn_re))
					{
						return {};
					}
					const auto start = static_cast<std::size_t>(m.position() + m.length());
					const auto end = source.find("\n}", start);
					return end == std::string::npos ? std::string{} : source.substr(start, end - start);
				};

				std::size_t pos = 0;
				while ((pos = source.find("\n{", pos)) != std::string::npos)
				{
					const auto end_pos = source.find("\n}", pos + 2);
					if (end_pos == std::string::npos)
					{
						break;
					}
					const auto fn_body = source.substr(pos + 2, end_pos - (pos + 2));
					pos = end_pos + 2;

					if (fn_body.find("script_parameters") == std::string::npos)
					{
						continue;
					}

					std::string default_anim;
					if (std::smatch m; std::regex_search(fn_body, m, default_anim_re))
					{
						default_anim = m[1].str();
					}

					std::vector<std::pair<std::string, std::string>> tag_fxs;
					auto collect_fxs = [&](const std::string& text)
					{
						for (std::sregex_iterator it(text.begin(), text.end(), playfxontag_re), end; it != end; ++it)
						{
							const std::pair<std::string, std::string> entry{(*it)[1].str(), (*it)[2].str()};
							if (std::ranges::find(tag_fxs, entry) == tag_fxs.end())
							{
								tag_fxs.push_back(entry);
							}
						}
					};
					collect_fxs(fn_body);
					if (tag_fxs.empty())
					{
						for (std::sregex_iterator it(fn_body.begin(), fn_body.end(), thread_call_re), end; it != end; ++it)
						{
							const auto helper = find_func_body((*it)[1].str());
							if (!helper.empty() && helper.find("scriptmodelplayanim") != std::string::npos)
							{
								collect_fxs(helper);
							}
						}
					}

					for (std::sregex_iterator it(fn_body.begin(), fn_body.end(), ent_array_re), end; it != end; ++it)
					{
						const auto targetname = (*it)[1].str();
						if (!seen.insert(targetname).second)
						{
							continue;
						}
						body += std::format(
							"    foreach ( ent in getentarray( \"{}\", \"targetname\" ) )\n"
							"    {{\n"
							"        anim_name = \"{}\";\n"
							"        if ( isdefined( ent.script_parameters ) )\n"
							"            anim_name = ent.script_parameters;\n"
							"        if ( anim_name != \"\" )\n"
							"            ent scriptmodelplayanim( anim_name );\n",
							targetname, default_anim);
						for (const auto& [fx_name, tag_name] : tag_fxs)
						{
							body += std::format(
								"        if ( isdefined( level._effect ) && isdefined( level._effect[\"{}\"] ) )\n"
								"            playfxontag( level._effect[\"{}\"], ent, \"{}\" );\n",
								fx_name, fx_name, tag_name);
						}
						body += "    }\n";
					}
				}

				if (body.empty())
				{
					return {};
				}

				return std::format("\nzt_play_script_model_anims()\n{{\n    wait 0.05;\n{}}}\n", body);
			}

			void dump_as_gsc(ScriptFile* asset)
			{
				const auto name = convert_name(asset->name);
				const auto map = filesystem::get_fastfile();
				auto decompiled_data = decompile_script(asset);
				if (name == std::format("maps/mp/{}.gsc", map))
				{
					const auto anim_func = extract_script_model_anims(decompiled_data);
					decompiled_data = make_map_setup_script(map, decompiled_data, {.ambient_play = "ambientplay", .keep_dvars = true});
					if (!anim_func.empty())
					{
						const auto close_main = decompiled_data.find("\n}");
						if (close_main != std::string::npos)
						{
							decompiled_data.insert(close_main, "\n    level thread zt_play_script_model_anims();");
						}
						decompiled_data += anim_func;
					}
				}

				filesystem::file file(name);
				file.open("wb");
				file.write(decompiled_data.data(), decompiled_data.size());
				file.close();

				remove_csv_row("scriptfile", asset->name);
				add_csv_row("rawfile", name);
			}

			void dump(ScriptFile* asset)
			{
				if (db_find_x_asset_header_safe(ASSET_TYPE_RAWFILE, convert_name(asset->name)).data)
				{
					remove_csv_row("scriptfile", asset->name);
					return;
				}

				dump_as_gsc(asset);
			}
		}
	}
}
