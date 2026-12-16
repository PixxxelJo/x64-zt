#include <std_include.hpp>
#include "iw7.hpp"
#include "clip_collision.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cfloat>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>

#define CLIPMAP_COLLISION_INFO(__FMT__,...) \
	do { if (verbose_logging_enabled()) { ZONETOOL_INFO(__FMT__, __VA_ARGS__); } } while (false)

namespace zonetool::iw7
{
	namespace clip_collision
	{
		bool add_plane(std::vector<plane>& planes, const plane& p)
		{
			for (const auto& existing : planes)
			{
				if (std::fabs(existing.normal[0] - p.normal[0]) < 1e-4f
					&& std::fabs(existing.normal[1] - p.normal[1]) < 1e-4f
					&& std::fabs(existing.normal[2] - p.normal[2]) < 1e-4f
					&& std::fabs(existing.dist - p.dist) < 0.01f)
				{
					return false;
				}
			}

			planes.emplace_back(p);
			return true;
		}

		void add_box_planes(std::vector<plane>& planes, const float* mid_point, const float* half_size)
		{
			for (auto side = 0; side < 2; side++)
			{
				for (auto axis = 0; axis < 3; axis++)
				{
					plane p{};
					p.normal[axis] = (side == 0) ? -1.0f : 1.0f;
					p.dist = (side == 0) ? -(mid_point[axis] - half_size[axis]) : (mid_point[axis] + half_size[axis]);
					add_plane(planes, p);
				}
			}
		}

		namespace
		{
			bool verbose_logging_enabled()
			{
				const auto* env = std::getenv("ZT_HAVOK_VERBOSE");
				return env && *env && *env != '0';
			}

			constexpr auto CONTENTS_SOLID = 0x00000001;

			constexpr auto CONTENTS_NONCOLLIDING = 0x00000004;

			constexpr auto CONTENTS_SOLID_AS_CLIP_DEFAULT = 0x00031640;

			bool solid_as_clip_enabled()
			{
				const auto* env = std::getenv("ZT_HAVOK_SOLID_AS_CLIP");
				return env && env[0] == '1';
			}

			unsigned int solid_as_clip_contents()
			{
				const auto* env = std::getenv("ZT_HAVOK_SOLID_CONTENTS");
				if (!env || !env[0])
				{
					return CONTENTS_SOLID_AS_CLIP_DEFAULT;
				}

				char* end = nullptr;
				const auto value = std::strtoul(env, &end, 0);
				if (end == env || !value)
				{
					ZONETOOL_WARNING("clipmap collision: ZT_HAVOK_SOLID_CONTENTS=\"%s\" is not "
						"a usable mask, keeping 0x%08X", env,
						CONTENTS_SOLID_AS_CLIP_DEFAULT);
					return CONTENTS_SOLID_AS_CLIP_DEFAULT;
				}

				return static_cast<unsigned int>(value);
			}

			constexpr auto CONTENTS_COMPILE_ONLY = 0x08000000 /* DETAIL */
				| 0x10000000 /* STRUCTURAL */ | 0x20000000 /* TRANSPARENT */;

			constexpr auto USERDATA_GLASS_PIECE_SHIFT = 32;
			constexpr auto USERDATA_GLASS_PIECE_MAX = 0xFFFFu;

			constexpr auto SURF_TYPE_MASK = 0x01F80000u;

			bool is_glass_surface(const std::uint64_t iw7_surface_flags)
			{
				const auto type = static_cast<unsigned int>(iw7_surface_flags) & SURF_TYPE_MASK;
				return type == 0x00480000u  /* SURFACE_FLAG_GLASS_PANE */
					|| type == 0x01380000u; /* SURFACE_FLAG_GLASS_SOLID */
			}

			constexpr auto CONTENTS_TRIGGER = 0x40000000;

			constexpr auto PLANE_EPSILON = 0.01f;
			constexpr auto HULL_EXTENT = 131072.0f;

			struct winding
			{
				std::vector<std::array<float, 3>> points;
			};

			winding base_winding_for_plane(const plane& p)
			{
				auto axis = 0;
				auto best = std::fabs(p.normal[0]);
				for (auto i = 1; i < 3; i++)
				{
					if (std::fabs(p.normal[i]) < best)
					{
						best = std::fabs(p.normal[i]);
						axis = i;
					}
				}

				float up[3] = {0.0f, 0.0f, 0.0f};
				up[axis] = 1.0f;

				const auto dot = up[0] * p.normal[0] + up[1] * p.normal[1] + up[2] * p.normal[2];
				for (auto i = 0; i < 3; i++)
				{
					up[i] -= dot * p.normal[i];
				}

				auto len = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
				if (len < 1e-6f)
				{
					return {};
				}
				for (auto i = 0; i < 3; i++)
				{
					up[i] /= len;
				}

				float right[3] = {
					up[1] * p.normal[2] - up[2] * p.normal[1],
					up[2] * p.normal[0] - up[0] * p.normal[2],
					up[0] * p.normal[1] - up[1] * p.normal[0],
				};

				float org[3];
				for (auto i = 0; i < 3; i++)
				{
					org[i] = p.normal[i] * p.dist;
				}

				winding w;
				w.points.resize(4);
				for (auto c = 0; c < 4; c++)
				{
					const auto su = (c == 0 || c == 3) ? -HULL_EXTENT : HULL_EXTENT;
					const auto sr = (c < 2) ? -HULL_EXTENT : HULL_EXTENT;
					for (auto i = 0; i < 3; i++)
					{
						w.points[c][i] = org[i] + up[i] * su + right[i] * sr;
					}
				}

				return w;
			}

			void clip_winding(winding& w, const plane& p)
			{
				if (w.points.empty())
				{
					return;
				}

				const auto count = w.points.size();
				std::vector<float> dists(count);
				for (auto i = 0u; i < count; i++)
				{
					dists[i] = w.points[i][0] * p.normal[0] + w.points[i][1] * p.normal[1]
						+ w.points[i][2] * p.normal[2] - p.dist;
				}

				winding out;
				for (auto i = 0u; i < count; i++)
				{
					const auto j = (i + 1) % count;
					const auto di = dists[i];
					const auto dj = dists[j];

					if (di <= PLANE_EPSILON)
					{
						out.points.push_back(w.points[i]);
					}

					if ((di > PLANE_EPSILON && dj < -PLANE_EPSILON) ||
						(di < -PLANE_EPSILON && dj > PLANE_EPSILON))
					{
						const auto t = di / (di - dj);
						std::array<float, 3> mid{};
						for (auto c = 0; c < 3; c++)
						{
							mid[c] = w.points[i][c] + t * (w.points[j][c] - w.points[i][c]);
						}
						out.points.push_back(mid);
					}
				}

				w = std::move(out);
			}

			bool quads_enabled()
			{
				const auto* env = std::getenv("ZT_HAVOK_QUADS");
				return env && env[0] == '1';
			}

			void face_to_triangles(const winding& w, const plane& p,
				const unsigned short tag, const int contents, const unsigned int crc,
				const std::uint64_t user_data, std::vector<havok_triangle>& out)
			{
				if (w.points.size() < 3)
				{
					return;
				}

				for (auto i = 1u; i + 1 < w.points.size(); i++)
				{
					havok_triangle tri{};
					tri.surface_tag = tag;
					tri.contents = contents;
					tri.material_crc = crc;
					tri.user_data = user_data;

					std::memcpy(tri.verts[0], w.points[0].data(), sizeof(float[3]));
					std::memcpy(tri.verts[1], w.points[i].data(), sizeof(float[3]));
					std::memcpy(tri.verts[2], w.points[i + 1].data(), sizeof(float[3]));

					if (quads_enabled() && i + 2 < w.points.size())
					{
						tri.is_quad = true;
						std::memcpy(tri.vert3, w.points[i + 2].data(), sizeof(float[3]));
						i++;
					}

					float e1[3], e2[3], n[3];
					for (auto c = 0; c < 3; c++)
					{
						e1[c] = tri.verts[1][c] - tri.verts[0][c];
						e2[c] = tri.verts[2][c] - tri.verts[0][c];
					}
					n[0] = e1[1] * e2[2] - e1[2] * e2[1];
					n[1] = e1[2] * e2[0] - e1[0] * e2[2];
					n[2] = e1[0] * e2[1] - e1[1] * e2[0];

					if (n[0] * p.normal[0] + n[1] * p.normal[1] + n[2] * p.normal[2] < 0.0f)
					{
						if (tri.is_quad)
						{
							float spare[3];
							std::memcpy(spare, tri.verts[1], sizeof(spare));
							std::memcpy(tri.verts[1], tri.vert3, sizeof(spare));
							std::memcpy(tri.vert3, spare, sizeof(spare));
						}
						else
						{
							std::swap(tri.verts[1][0], tri.verts[2][0]);
							std::swap(tri.verts[1][1], tri.verts[2][1]);
							std::swap(tri.verts[1][2], tri.verts[2][2]);
						}
					}

					out.emplace_back(tri);
				}
			}

			void walk_leafbrush_nodes(const source& clip, const int root,
				std::vector<bool>& out)
			{
				const auto node_count = static_cast<unsigned int>(clip.leafbrush_nodes.size());
				if (node_count == 0)
				{
					return;
				}

				std::vector<bool> visited(node_count, false);
				std::vector<int> stack;
				stack.emplace_back(root);

				while (!stack.empty())
				{
					const auto index = stack.back();
					stack.pop_back();

					if (index < 0 || static_cast<unsigned int>(index) >= node_count
						|| visited[index])
					{
						continue;
					}
					visited[index] = true;

					const auto* node = &clip.leafbrush_nodes[index];

					if (node->leaf_brush_count > 0)
					{
						if (!node->brushes)
						{
							continue;
						}

						for (auto i = 0; i < node->leaf_brush_count; i++)
						{
							const auto brush = node->brushes[i];
							if (brush < clip.brushes.size())
							{
								out[brush] = true;
							}
						}
						continue;
					}

					for (auto c = 0; c < 2; c++)
					{
						stack.emplace_back(index + node->child_offset[c]);
					}
				}
			}

			std::vector<int> leafbrushes_of(const source& clip, const int root)
			{
				std::vector<bool> marked(clip.brushes.size(), false);
				walk_leafbrush_nodes(clip, root, marked);

				std::vector<int> out;
				for (auto b = 0; b < static_cast<int>(clip.brushes.size()); b++)
				{
					if (marked[b])
					{
						out.emplace_back(b);
					}
				}
				return out;
			}

			bool brush_model_attribution(const source& clip,
				std::vector<bool>& world_brushes, std::vector<bool>& model_brushes,
				bool log)
			{
				const auto brush_count = static_cast<int>(clip.brushes.size());
				const auto cmodel_count = static_cast<unsigned int>(clip.cmodels.size());
				world_brushes.assign(brush_count, false);
				model_brushes.assign(brush_count, false);

				if (cmodel_count == 0 || brush_count == 0)
				{
					return false;
				}

				walk_leafbrush_nodes(clip, clip.cmodels[0].leaf_brush_node, world_brushes);

				if (log)
				{
					for (auto i = 0u; i < cmodel_count; i++)
					{
						const auto& cmodel = clip.cmodels[i];
						const auto& cb = cmodel.bounds;
						const auto& lb = cmodel.leaf_bounds;
						std::vector<bool> hit(brush_count, false);
						walk_leafbrush_nodes(clip, cmodel.leaf_brush_node, hit);
						std::string list;
						for (auto b = 0; b < brush_count; b++)
						{
							if (hit[b])
							{
								list += " " + std::to_string(b);
							}
						}
						CLIPMAP_COLLISION_INFO("clipmap collision: cmodel %u node %d bounds "
							"%.0f x %.0f x %.0f at (%.0f %.0f %.0f) leafBounds "
							"%.0f x %.0f x %.0f at (%.0f %.0f %.0f) radius %.0f "
							"aabb[%u..+%u] brushContents 0x%08X reaches:%s",
							i, cmodel.leaf_brush_node,
							cb.half_size[0] * 2.0f, cb.half_size[1] * 2.0f,
							cb.half_size[2] * 2.0f, cb.mid_point[0], cb.mid_point[1],
							cb.mid_point[2],
							lb.half_size[0] * 2.0f, lb.half_size[1] * 2.0f,
							lb.half_size[2] * 2.0f, lb.mid_point[0], lb.mid_point[1],
							lb.mid_point[2], cmodel.radius,
							cmodel.first_coll_aabb, cmodel.coll_aabb_count,
							cmodel.brush_contents,
							list.empty() ? " (nothing)" : list.c_str());
					}
				}

				for (auto i = 1u; i < cmodel_count; i++)
				{
					walk_leafbrush_nodes(clip, clip.cmodels[i].leaf_brush_node, model_brushes);
				}

				auto world_count = 0, model_count = 0, overlap = 0;
				for (auto b = 0; b < brush_count; b++)
				{
					world_count += world_brushes[b] ? 1 : 0;
					model_count += model_brushes[b] ? 1 : 0;
					overlap += (world_brushes[b] && model_brushes[b]) ? 1 : 0;
				}

				const auto sane = model_count > 0 && overlap == 0
					&& model_count * 2 < brush_count;

				if (log)
				{
					CLIPMAP_COLLISION_INFO("clipmap collision: leafbrush walk -- world %d, brush models "
						"%d, overlap %d of %d brushes across %u cmodels%s",
						world_count, model_count, overlap, brush_count, cmodel_count,
						sane ? "" : " -- implausible, not filtering on it");
				}

				return sane;
			}

			void collect_tree_partitions(const source& clip, const int root,
				std::vector<bool>& out)
			{
				const auto tree_count = static_cast<int>(clip.aabb_trees.size());
				const auto partition_count = static_cast<int>(clip.partitions.size());
				if (tree_count <= 0 || partition_count <= 0)
				{
					return;
				}

				std::vector<bool> visited(tree_count, false);
				std::vector<int> stack;
				stack.emplace_back(root);

				while (!stack.empty())
				{
					const auto index = stack.back();
					stack.pop_back();

					if (index < 0 || index >= tree_count || visited[index])
					{
						continue;
					}
					visited[index] = true;

					const auto* tree = &clip.aabb_trees[index];

					if (tree->child_count == 0)
					{
						const auto partition = tree->first_child_or_partition;
						if (partition >= 0 && partition < partition_count)
						{
							out[partition] = true;
						}
						continue;
					}

					for (auto c = 0u; c < tree->child_count; c++)
					{
						stack.emplace_back(tree->first_child_or_partition + static_cast<int>(c));
					}
				}
			}

			void collect_brush_planes(const source_brush& brush, std::vector<plane>& planes,
				std::vector<unsigned short>& tags)
			{
				for (auto side = 0; side < 2; side++)
				{
					for (auto axis = 0; axis < 3; axis++)
					{
						plane p{};
						p.normal[axis] = (side == 0) ? -1.0f : 1.0f;

						const auto centre = brush.bounds.mid_point[axis];
						const auto half = brush.bounds.half_size[axis];
						p.dist = (side == 0) ? -(centre - half) : (centre + half);

						if (add_plane(planes, p))
						{
							tags.emplace_back(brush.axial_material[side][axis]);
						}
					}
				}

				for (const auto& side : brush.sides)
				{
					if (add_plane(planes, side.plane))
					{
						tags.emplace_back(side.material);
					}
				}
			}

			constexpr auto WELD_EPSILON = 0.05f;

			unsigned int weld_vertex(std::vector<std::array<float, 3>>& verts,
				const std::array<float, 3>& p)
			{
				for (auto i = 0u; i < verts.size(); i++)
				{
					if (std::fabs(verts[i][0] - p[0]) <= WELD_EPSILON
						&& std::fabs(verts[i][1] - p[1]) <= WELD_EPSILON
						&& std::fabs(verts[i][2] - p[2]) <= WELD_EPSILON)
					{
						return i;
					}
				}

				verts.emplace_back(p);
				return static_cast<unsigned int>(verts.size() - 1);
			}

			bool build_hull(const std::vector<plane>& planes, convex_hull& out)
			{
				constexpr auto MAX_VERTS = 252u;
				constexpr auto MAX_FACE_INDICES = 255u;

				for (auto i = 0u; i < planes.size(); i++)
				{
					auto w = base_winding_for_plane(planes[i]);

					for (auto j = 0u; j < planes.size() && !w.points.empty(); j++)
					{
						if (i != j)
						{
							clip_winding(w, planes[j]);
						}
					}

					if (w.points.size() < 3)
					{
						continue;
					}

					convex_face face{};
					std::memcpy(face.plane, planes[i].normal, sizeof(float[3]));
					face.plane[3] = planes[i].dist;

					const auto committed_verts = out.verts.size();

					for (const auto& point : w.points)
					{
						const auto index = weld_vertex(out.verts, point);
						if (index >= MAX_VERTS)
						{
							return false;
						}
						face.indices.emplace_back(static_cast<unsigned char>(index));
					}

					face.indices.erase(
						std::unique(face.indices.begin(), face.indices.end()),
						face.indices.end());
					while (face.indices.size() > 1
						&& face.indices.front() == face.indices.back())
					{
						face.indices.pop_back();
					}

					auto distinct = face.indices;
					std::sort(distinct.begin(), distinct.end());
					distinct.erase(std::unique(distinct.begin(), distinct.end()),
						distinct.end());
					if (distinct.size() < 3 || distinct.size() != face.indices.size()
						|| face.indices.size() > MAX_FACE_INDICES)
					{
						out.verts.resize(committed_verts);
						continue;
					}

					float area[3] = {0.0f, 0.0f, 0.0f};
					for (auto k = 0u; k < w.points.size(); k++)
					{
						const auto& a = w.points[k];
						const auto& b = w.points[(k + 1) % w.points.size()];
						area[0] += a[1] * b[2] - a[2] * b[1];
						area[1] += a[2] * b[0] - a[0] * b[2];
						area[2] += a[0] * b[1] - a[1] * b[0];
					}

					if (area[0] * face.plane[0] + area[1] * face.plane[1]
						+ area[2] * face.plane[2] < 0.0f)
					{
						std::reverse(face.indices.begin(), face.indices.end());
					}

					out.faces.emplace_back(std::move(face));
				}

				return out.faces.size() >= 4 && out.verts.size() >= 4;
			}

			unsigned short dominant_tag(const std::vector<unsigned short>& counts)
			{
				auto best = 0u;
				for (auto i = 1u; i < counts.size(); i++)
				{
					if (counts[i] > counts[best])
					{
						best = i;
					}
				}
				return static_cast<unsigned short>(best);
			}

			bool brush_convex_enabled()
			{
				const auto* env = std::getenv("ZT_HAVOK_BRUSH_CONVEX");
				return !(env && env[0] == '0');
			}
		}

		bool build_convex_hull(const std::vector<plane>& planes, convex_hull& out)
		{
			return build_hull(planes, out);
		}

		bool obj_dump_enabled()
		{
			const auto* env = std::getenv("ZT_HAVOK_OBJ_DIR");
			return env && env[0];
		}

		std::string obj_dump_path(const char* asset_name, const char* suffix)
		{
			const auto* dir = std::getenv("ZT_HAVOK_OBJ_DIR");
			if (!dir || !dir[0])
			{
				return {};
			}

			std::string stem = asset_name ? asset_name : "unknown";
			for (auto& c : stem)
			{
				if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?'
					|| c == '"' || c == '<' || c == '>' || c == '|')
				{
					c = '_';
				}
			}

			std::string path = dir;
			if (!path.empty() && path.back() != '/' && path.back() != '\\')
			{
				path += '\\';
			}
			return path + stem + suffix;
		}

		void write_triangles_obj(const std::string& path,
			const std::vector<havok_triangle>& triangles, const std::size_t trisoup_count,
			const std::vector<havok_convex>& convexes)
		{
			std::ofstream file(path, std::ios::out | std::ios::trunc);
			if (!file)
			{
				ZONETOOL_ERROR("clipmap collision: cannot write \"%s\"", path.data());
				return;
			}

			file << "# ZoneTool IW7 world collision\n";
			file << "# CoD units, exactly as handed to the Havok mesh builder.\n";
			file << "# Corners are per-triangle rather than welded: this is the triangle\n";
			file << "# soup the builder is given, and merging here would hide cracks and\n";
			file << "# T-junctions that are really in the input.\n";
			file << "# " << triangles.size() << " triangles -- " << trisoup_count
				<< " from trisoup, " << (triangles.size() - trisoup_count)
				<< " from brushes.\n";
			file << "# " << convexes.size() << " brush convexes (convex custom primitives), "
				"welded hull vertices with their hull faces.\n";

			float mn[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
			float mx[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};

			std::vector<std::size_t> first_vert(triangles.size(), 0);
			std::size_t written = 0;

			for (auto i = 0u; i < triangles.size(); i++)
			{
				const auto& tri = triangles[i];
				first_vert[i] = written + 1;

				const float* corners[4] = {
					tri.verts[0], tri.verts[1], tri.verts[2], tri.vert3
				};

				for (auto c = 0; c < (tri.is_quad ? 4 : 3); c++)
				{
					char line[128];
					std::snprintf(line, sizeof(line), "v %.4f %.4f %.4f\n",
						corners[c][0], corners[c][1], corners[c][2]);
					file << line;
					written++;

					for (auto k = 0; k < 3; k++)
					{
						mn[k] = std::min(mn[k], corners[c][k]);
						mx[k] = std::max(mx[k], corners[c][k]);
					}
				}
			}

			std::vector<std::size_t> convex_first_vert(convexes.size(), 0);
			for (auto i = 0u; i < convexes.size(); i++)
			{
				convex_first_vert[i] = written + 1;
				for (const auto& v : convexes[i].verts)
				{
					char line[128];
					std::snprintf(line, sizeof(line), "v %.4f %.4f %.4f\n", v[0], v[1], v[2]);
					file << line;
					written++;

					for (auto k = 0; k < 3; k++)
					{
						mn[k] = std::min(mn[k], v[k]);
						mx[k] = std::max(mx[k], v[k]);
					}
				}
			}

			if (!triangles.empty() || !convexes.empty())
			{
				CLIPMAP_COLLISION_INFO("clipmap collision: world obj extents (%.1f %.1f %.1f) .. "
					"(%.1f %.1f %.1f), size %.1f x %.1f x %.1f",
					mn[0], mn[1], mn[2], mx[0], mx[1], mx[2],
					mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]);
			}

			std::vector<std::pair<bool, int>> groups;
			for (auto i = 0u; i < triangles.size(); i++)
			{
				const std::pair<bool, int> key{i >= trisoup_count, triangles[i].contents};
				if (std::find(groups.begin(), groups.end(), key) == groups.end())
				{
					groups.emplace_back(key);
				}
			}

			for (const auto& group : groups)
			{
				char name[128];
				std::snprintf(name, sizeof(name), "o %s_contents_0x%08X\n",
					group.first ? "brushes" : "trisoup", group.second);
				file << name;

				for (auto i = 0u; i < triangles.size(); i++)
				{
					if ((i >= trisoup_count) != group.first
						|| triangles[i].contents != group.second)
					{
						continue;
					}

					const auto base = first_vert[i];
					char line[64];
					if (triangles[i].is_quad)
					{
						std::snprintf(line, sizeof(line), "f %zu %zu %zu %zu\n",
							base, base + 1, base + 2, base + 3);
					}
					else
					{
						std::snprintf(line, sizeof(line), "f %zu %zu %zu\n",
							base, base + 1, base + 2);
					}
					file << line;
				}
			}

			std::vector<int> convex_groups;
			for (const auto& cvx : convexes)
			{
				if (std::find(convex_groups.begin(), convex_groups.end(), cvx.contents)
					== convex_groups.end())
				{
					convex_groups.emplace_back(cvx.contents);
				}
			}

			for (const auto contents : convex_groups)
			{
				char name[128];
				std::snprintf(name, sizeof(name), "o brush_convex_contents_0x%08X\n",
					static_cast<unsigned int>(contents));
				file << name;

				for (auto i = 0u; i < convexes.size(); i++)
				{
					if (convexes[i].contents != contents)
					{
						continue;
					}

					for (const auto& face : convexes[i].faces)
					{
						std::string line = "f";
						for (const auto index : face.indices)
						{
							char corner[32];
							std::snprintf(corner, sizeof(corner), " %zu",
								convex_first_vert[i] + static_cast<std::size_t>(index));
							line += corner;
						}
						file << line << "\n";
					}
				}
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: wrote \"%s\" (%zu triangles, %zu convexes, "
				"%zu objects)", path.data(), triangles.size(), convexes.size(),
				groups.size() + convex_groups.size());
		}

		void write_hulls_obj(const std::string& path, const std::vector<hull_group>& groups,
			const float scale)
		{
			std::ofstream file(path, std::ios::out | std::ios::trunc);
			if (!file)
			{
				ZONETOOL_ERROR("clipmap collision: cannot write \"%s\"", path.data());
				return;
			}

			file << "# ZoneTool IW7 convex hulls, scaled by " << scale
				<< " to match what the builder stores.\n";
			file << "# Faces are written as n-gons, one per polytope face, so the face\n";
			file << "# structure the Havok builder serialises is what you see -- not a\n";
			file << "# triangulation of it. A face that looks wrong here is wrong there.\n";

			auto base = 1u;
			auto total_hulls = 0u;
			for (const auto& group : groups)
			{
				file << "o " << group.name << "\n";

				for (const auto& hull : group.hulls)
				{
					for (const auto& v : hull.verts)
					{
						char line[128];
						std::snprintf(line, sizeof(line), "v %.4f %.4f %.4f\n",
							v[0] * scale, v[1] * scale, v[2] * scale);
						file << line;
					}

					for (const auto& face : hull.faces)
					{
						std::string line = "f";
						for (const auto index : face.indices)
						{
							char corner[32];
							std::snprintf(corner, sizeof(corner), " %u",
								base + static_cast<unsigned int>(index));
							line += corner;
						}
						file << line << "\n";
					}

					base += static_cast<unsigned int>(hull.verts.size());
					total_hulls++;
				}
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: wrote \"%s\" (%u hulls, %zu objects)",
				path.data(), total_hulls, groups.size());
		}

		void write_blob(const std::string& path, const std::uint8_t* data,
			const std::size_t size)
		{
			if (!data || !size)
			{
				return;
			}

			std::ofstream file(path, std::ios::out | std::ios::binary | std::ios::trunc);
			if (!file)
			{
				ZONETOOL_ERROR("clipmap collision: cannot write \"%s\"", path.data());
				return;
			}

			file.write(reinterpret_cast<const char*>(data), size);
			CLIPMAP_COLLISION_INFO("clipmap collision: wrote \"%s\" (%zu bytes)", path.data(), size);
		}

		bool one_material_enabled()
		{
			const auto* env = std::getenv("ZT_HAVOK_ONE_MATERIAL");
			return env && env[0] == '1';
		}

		unsigned int material_crc(const std::uint32_t iw7_surface_flags)
		{
			constexpr auto METAL = 0xCBF7A6C4u;
			constexpr auto PAINTED_METAL = 0xE8F3FA9Au;
			constexpr auto CONCRETE = 0x1AB7BC33u;
			constexpr auto WOOD = 0x0AD71E4Eu;
			constexpr auto PAPER = 0xA1F93A3Bu;
			constexpr auto CLOTH = 0xCD123193u;
			constexpr auto GLASS = 0xF728E572u;
			constexpr auto ROCK = 0x0103BCE1u;
			constexpr auto FOLIAGE = 0x63A1FDADu;
			constexpr auto CERAMIC = 0xF49C81BFu;
			constexpr auto RUBBER = 0xFFD772CDu;
			constexpr auto CUSHION = 0x98C096F9u;
			constexpr auto FLESH = 0x4724ADF2u;
			constexpr auto FRUIT = 0x4FE888BAu;
			constexpr auto SAND = 0x96309552u;
			constexpr auto BRICK = 0xD8B39111u;
			constexpr auto MUD = 0xAE2DE6F5u;
			constexpr auto PLASTIC = 0x4B02BC9Du;
			constexpr auto PLASTER = 0x8D07D363u;
			constexpr auto CARPET = 0x04E51705u;
			constexpr auto ICE = 0x820231A4u;

			if (one_material_enabled())
			{
				return CONCRETE;
			}

			switch (iw7_surface_flags & SURF_TYPE_MASK)
			{
			case SURFACE_FLAG_BARK:
			case SURFACE_FLAG_WOOD_SOLID:
			case SURFACE_FLAG_WOOD_FLOOR:
				return WOOD;
			case SURFACE_FLAG_BRICK:
				return BRICK;
			case SURFACE_FLAG_CARPET_SOLID:
			case SURFACE_FLAG_CARPET_WOOD:
			case SURFACE_FLAG_CARPET_METAL:
				return CARPET;
			case SURFACE_FLAG_CLOTH:
				return CLOTH;
			case SURFACE_FLAG_DIRT:
			case SURFACE_FLAG_MUD:
			case SURFACE_FLAG_SLUSH:
				return MUD;
			case SURFACE_FLAG_FLESH:
				return FLESH;
			case SURFACE_FLAG_FOLIAGE_DRY:
			case SURFACE_FLAG_FOLIAGE_WET:
			case SURFACE_FLAG_GRASS_SHORT:
			case SURFACE_FLAG_GRASS_TALL:
				return FOLIAGE;
			case SURFACE_FLAG_GLASS_PANE:
			case SURFACE_FLAG_GLASS_BROKEN:
			case SURFACE_FLAG_GLASS_SOLID:
			case SURFACE_FLAG_GLASS_VEHICLE:
				return GLASS;
			case SURFACE_FLAG_GRAVEL:
			case SURFACE_FLAG_ROCK:
			case SURFACE_FLAG_ASPHALT_DRY:
			case SURFACE_FLAG_ASPHALT_WET:
				return ROCK;
			case SURFACE_FLAG_ICE_SOLID:
			case SURFACE_FLAG_ICE_THIN:
				return ICE;
			case SURFACE_FLAG_METAL_THICK:
			case SURFACE_FLAG_METAL_GRATE:
			case SURFACE_FLAG_METAL_THIN:
				return METAL;
			case SURFACE_FLAG_PAPER:
				return PAPER;
			case SURFACE_FLAG_PLASTER:
				return PLASTER;
			case SURFACE_FLAG_SAND:
				return SAND;
			case SURFACE_FLAG_CERAMIC:
				return CERAMIC;
			case SURFACE_FLAG_PLASTIC:
				return PLASTIC;
			case SURFACE_FLAG_RUBBER:
			case SURFACE_FLAG_RIOTSHIELD:
				return RUBBER;
			case SURFACE_FLAG_CUSHION:
				return CUSHION;
			case SURFACE_FLAG_FRUIT:
				return FRUIT;
			case SURFACE_FLAG_METAL_PAINTED:
				return PAINTED_METAL;
			default:
				return CONCRETE;
			}
		}

		bool trisoup_material_contents_enabled()
		{
			const auto* env = std::getenv("ZT_HAVOK_TRISOUP_MATERIAL");
			return env && env[0] == '1';
		}

		static world_collision extract_collision(const source& clip,
			const float scale_override, const bool brush_convexes)
		{
			world_collision result;
			auto& triangles = result.triangles;

			const auto partition_count = static_cast<int>(clip.partitions.size());
			const auto tri_count = static_cast<int>(clip.tri_indices.size() / 3);
			const auto vert_count = static_cast<unsigned int>(clip.verts.size());
			const auto brush_count = static_cast<int>(clip.brushes.size());
			const auto material_count = static_cast<unsigned int>(clip.materials.size());

			CLIPMAP_COLLISION_INFO("clipmap collision: source has %u verts, %d tris, %d partitions, "
				"%d brushes, %u static models, %zu submodels",
				vert_count, tri_count, partition_count,
				brush_count, clip.static_model_count, clip.cmodels.size());

			std::vector<unsigned short> partition_material(partition_count, 0);

			std::vector<bool> model_partitions(partition_count, false);

			for (const auto& tree : clip.aabb_trees)
			{
				if (tree.child_count != 0)
				{
					continue;
				}

				const auto partition_index = tree.first_child_or_partition;
				if (partition_index < 0 || partition_index >= partition_count)
				{
					continue;
				}

				partition_material[partition_index] = tree.material;
			}

			for (auto m = 1u; m < clip.cmodels.size(); m++)
			{
				const auto& cmodel = clip.cmodels[m];
				for (auto o = 0u; o < cmodel.coll_aabb_count; o++)
				{
					collect_tree_partitions(clip,
						static_cast<int>(cmodel.first_coll_aabb) + static_cast<int>(o),
						model_partitions);
				}
			}

			std::vector<unsigned int> material_crcs(material_count, material_crc(0));
			std::vector<int> material_contents(material_count, CONTENTS_SOLID);
			for (auto i = 0u; i < material_count; i++)
			{
				material_crcs[i] = material_crc(clip.materials[i].surface_flags);

				const auto contents = clip.materials[i].contents;
				material_contents[i] = contents ? contents : CONTENTS_SOLID;
			}
			for (auto i = 0u; i < material_count; i++)
			{
				const auto& material = clip.materials[i];
				CLIPMAP_COLLISION_INFO("  material %2u \"%s\" surfaceFlags 0x%08X contents 0x%08X "
					"iw7flags 0x%08X crc 0x%08X", i, material.name.data(),
					material.source_surface_flags, material.contents,
					material.surface_flags, material_crcs[i]);
			}

			const auto crc_for = [&](const unsigned short index)
			{
				return index < material_crcs.size() ? material_crcs[index] : 0x1AB7BC33u;
			};
			const auto contents_for = [&](const unsigned short index)
			{
				return index < material_contents.size()
					? material_contents[index] : CONTENTS_SOLID;
			};

			const auto brush_basis_enabled = []
			{
				const auto* env = std::getenv("ZT_HAVOK_BRUSH_BASIS");
				return !(env && env[0] == '0');
			}();

			const std::uint64_t USERDATA_BRUSH_BASIS =
				brush_basis_enabled ? (1ull << 48) : 0ull;

			CLIPMAP_COLLISION_INFO("clipmap collision: brush basis bit %s (ZT_HAVOK_BRUSH_BASIS)",
				brush_basis_enabled ? "set" : "CLEARED");
			const auto surface_flags_for = [&](const unsigned short index) -> std::uint64_t
			{
				return index < material_count ? clip.materials[index].surface_flags : 0;
			};

			auto trisoup_emitted = 0;
			auto trisoup_covered = 0;
			auto trisoup_skipped_model = 0;
			auto trisoup_skipped_oob = 0;
			auto trisoup_partitions = 0;

			if (partition_count > 0 && tri_count > 0 && vert_count > 0)
			{
				for (auto p = 0; p < partition_count; p++)
				{
					const auto* partition = &clip.partitions[p];
					trisoup_covered += partition->tri_count;

					if (model_partitions[p])
					{
						trisoup_skipped_model += partition->tri_count;
						continue;
					}

					trisoup_partitions++;

					const auto vert_base =
						1024u * static_cast<unsigned int>(partition->first_vert_segment);

					const auto material = partition_material[p];
					const auto crc = crc_for(material);
					const auto flags = surface_flags_for(material);

					auto contents = trisoup_material_contents_enabled()
						? contents_for(material)
						: CONTENTS_SOLID;
					if ((contents & CONTENTS_SOLID) && solid_as_clip_enabled())
					{
						contents = (contents & ~CONTENTS_SOLID)
							| static_cast<int>(solid_as_clip_contents());
					}

					for (auto o = 0; o < partition->tri_count; o++)
					{
						const auto tri_index = partition->first_tri + o;
						if (tri_index < 0 || tri_index >= tri_count)
						{
							trisoup_skipped_oob++;
							continue;
						}

						havok_triangle tri{};
						tri.surface_tag = material;
						tri.material_crc = crc;
						tri.user_data = flags;
						tri.contents = contents;

						auto degenerate = false;
						for (auto c = 0; c < 3; c++)
						{
							const auto index = vert_base
								+ clip.tri_indices[tri_index * 3 + c];
							if (index >= vert_count)
							{
								degenerate = true;
								break;
							}
							std::memcpy(tri.verts[c], clip.verts[index].data(),
								sizeof(float[3]));
						}

						if (degenerate)
						{
							trisoup_skipped_oob++;
							continue;
						}

						triangles.emplace_back(tri);
						trisoup_emitted++;
					}
				}
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: trisoup -- %d triangles from %d of %d "
				"partitions (%d skipped as brush-model geometry, %d out of range)",
				trisoup_emitted, trisoup_partitions, partition_count,
				trisoup_skipped_model, trisoup_skipped_oob);

			if (trisoup_covered != tri_count)
			{
				ZONETOOL_WARNING("clipmap collision: partitions cover %d of %d trisoup "
					"triangles; the remainder have no known vertex segment and are dropped",
					trisoup_covered, tri_count);
			}

			const auto trisoup_count = triangles.size();
			result.trisoup_count = trisoup_count;

			auto world_scale = 0.03125f;
			if (scale_override > 0.0f)
			{
				world_scale = scale_override;
			}
			else if (const auto* env = std::getenv("ZT_HAVOK_WORLD_SCALE"))
			{
				const auto parsed = static_cast<float>(std::atof(env));
				if (parsed > 0.0f)
				{
					world_scale = parsed;
				}
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: brushes emitted as %s",
				brush_convexes
					? "convex custom primitives, faces only as a fallback "
					  "(ZT_HAVOK_BRUSH_CONVEX default on)"
					: "triangle faces (ZT_HAVOK_BRUSH_CONVEX=0, or a triangle-only caller)");

			auto brushes_with_sides = 0;
			auto brushes_as_convex = 0;
			auto fallback_hull_failed = 0;
			std::map<std::string, int> fallback_rejected;
			auto total_nonaxial = 0;
			auto faces_emitted = 0;
			auto faces_clipped_away = 0;
			auto glass_pieces = 0u;
			bool has_explicit_glass_indices = false;
			for (const auto& b : clip.brushes)
			{
				if (b.glass_piece_index != 0)
				{
					has_explicit_glass_indices = true;
					break;
				}
			}
			auto skipped_nonsolid = 0;
			auto skipped_trigger = 0;
			auto skipped_model = 0;
			auto skipped_degenerate = 0;
			auto kept_clip = 0;

			std::vector<std::pair<int, int>> contents_hist;

			std::vector<bool> world_brushes;
			std::vector<bool> model_brushes;
			const auto filter_models =
				brush_model_attribution(clip, world_brushes, model_brushes,
					verbose_logging_enabled());

			for (auto b = 0; b < brush_count; b++)
			{
				const auto* brush = &clip.brushes[b];
				const auto side_count = static_cast<int>(brush->sides.size());

				if (side_count > 0)
				{
					brushes_with_sides++;
					total_nonaxial += side_count;
				}

				auto contents = brush->contents & ~CONTENTS_COMPILE_ONLY;

				if ((contents & CONTENTS_SOLID) && solid_as_clip_enabled())
				{
					contents = (contents & ~CONTENTS_SOLID)
						| static_cast<int>(solid_as_clip_contents());
				}
				if (verbose_logging_enabled())
				{
					auto found = false;
					for (auto& entry : contents_hist)
					{
						if (entry.first == contents)
						{
							entry.second++;
							found = true;
							break;
						}
					}
					if (!found)
					{
						contents_hist.emplace_back(contents, 1);
					}
				}

				const auto& bb = brush->bounds;

				const char* skip = nullptr;

				if (bb.half_size[0] <= 0.0f || bb.half_size[1] <= 0.0f || bb.half_size[2] <= 0.0f)
				{
					skip = "degenerate";
					skipped_degenerate++;
				}
				else if (contents & CONTENTS_TRIGGER)
				{
					skip = "trigger";
					skipped_trigger++;
				}
				else if (filter_models && model_brushes[b] && !world_brushes[b])
				{
					skip = "brush model";
					skipped_model++;
				}
				else if ((contents & CONTENTS_NONCOLLIDING) || !contents)
				{
					skip = "non-colliding";
					skipped_nonsolid++;
				}

				CLIPMAP_COLLISION_INFO("  brush %3d contents 0x%08X sides %2d  size %.0f x %.0f x %.0f "
					"at (%.0f %.0f %.0f)%s%s", b, contents, side_count,
					bb.half_size[0] * 2.0f, bb.half_size[1] * 2.0f, bb.half_size[2] * 2.0f,
					bb.mid_point[0], bb.mid_point[1], bb.mid_point[2],
					skip ? "  SKIPPED: " : "", skip ? skip : "");

				if (skip)
				{
					continue;
				}

				if (contents & 0x00030000)
				{
					kept_clip++;
				}

				std::vector<plane> planes;
				std::vector<unsigned short> tags;
				collect_brush_planes(*brush, planes, tags);

				std::uint64_t glass_piece = 0;

				if (brush_convexes)
				{
					convex_hull hull{};
					if (!build_convex_hull(planes, hull))
					{
						fallback_hull_failed++;
					}
					else
					{
						havok_convex cvx{};
						cvx.verts.reserve(hull.verts.size());
						for (const auto& v : hull.verts)
						{
							cvx.verts.push_back({v[0] * world_scale, v[1] * world_scale,
								v[2] * world_scale});
						}

						if (const auto* reason =
							zonetool::iw7::havok::builder::convex_rejection(cvx.verts))
						{
							fallback_rejected[reason]++;
						}
						else
						{
							std::vector<unsigned short> tag_votes(material_count, 0);
							for (const auto t : tags)
							{
								if (t < tag_votes.size() && tag_votes[t] < 0xFFFF)
								{
									tag_votes[t]++;
								}
							}

							auto tag = tags.empty() ? static_cast<unsigned short>(0) : tags[0];
							if (!tag_votes.empty())
							{
								const auto dominant = dominant_tag(tag_votes);
								if (tag_votes[dominant] > 0)
								{
									tag = dominant;
								}
							}

							const auto flags = surface_flags_for(tag);
							auto user_data = USERDATA_BRUSH_BASIS | flags;
							if (has_explicit_glass_indices)
							{
								if (brush->glass_piece_index != 0)
								{
									user_data |= static_cast<std::uint64_t>(brush->glass_piece_index)
										<< USERDATA_GLASS_PIECE_SHIFT;
									glass_pieces++;
								}
							}
							else if (is_glass_surface(flags))
							{
								if (!glass_piece && glass_pieces < USERDATA_GLASS_PIECE_MAX)
								{
									glass_piece = static_cast<std::uint64_t>(++glass_pieces)
										<< USERDATA_GLASS_PIECE_SHIFT;
								}
								user_data |= glass_piece;
							}

							cvx.surface_tag = tag;
							cvx.contents = contents;
							cvx.material_crc = crc_for(tag);
							cvx.user_data = user_data;

							cvx.faces = std::move(hull.faces);

							result.convexes.emplace_back(std::move(cvx));
							brushes_as_convex++;
							continue;
						}
					}
				}

				for (auto i = 0u; i < planes.size(); i++)
				{
					auto w = base_winding_for_plane(planes[i]);

					for (auto j = 0u; j < planes.size() && !w.points.empty(); j++)
					{
						if (i != j)
						{
							clip_winding(w, planes[j]);
						}
					}

					if (w.points.size() >= 3)
					{
						faces_emitted++;
					}
					else
					{
						faces_clipped_away++;
					}

					const auto face_flags = surface_flags_for(tags[i]);
					auto face_user_data = USERDATA_BRUSH_BASIS | face_flags;

					if (has_explicit_glass_indices)
					{
						if (brush->glass_piece_index != 0)
						{
							if (!glass_piece)
							{
								glass_piece = static_cast<std::uint64_t>(brush->glass_piece_index)
									<< USERDATA_GLASS_PIECE_SHIFT;
								glass_pieces++;
							}
							face_user_data |= glass_piece;
						}
					}
					else if (is_glass_surface(face_flags))
					{
						if (!glass_piece && glass_pieces < USERDATA_GLASS_PIECE_MAX)
						{
							glass_piece = static_cast<std::uint64_t>(++glass_pieces)
								<< USERDATA_GLASS_PIECE_SHIFT;
						}
						face_user_data |= glass_piece;
					}

					face_to_triangles(w, planes[i], tags[i], contents, crc_for(tags[i]),
						face_user_data, triangles);
				}
			}

			for (const auto& entry : contents_hist)
			{
				CLIPMAP_COLLISION_INFO("clipmap collision: contents 0x%08X -> %d brushes",
					entry.first, entry.second);
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: %d brushes, %d with non-axial sides "
				"(%d planes total); %d hull faces emitted, %d fully clipped away",
				brush_count, brushes_with_sides, total_nonaxial,
				faces_emitted, faces_clipped_away);

			if (glass_pieces)
			{
				CLIPMAP_COLLISION_INFO("clipmap collision: %u glass piece(s) indexed in userData "
					"bits 32..39%s", glass_pieces,
					glass_pieces >= USERDATA_GLASS_PIECE_MAX
						? " -- CAPPED at the byte's range; further panes are left "
						  "unindexed (0), as stock leaves non-glass" : "");
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: skipped %d brush-model, %d trigger, "
				"%d non-colliding, %d degenerate brushes", skipped_model, skipped_trigger,
				skipped_nonsolid, skipped_degenerate);

			if (kept_clip)
			{
				CLIPMAP_COLLISION_INFO("clipmap collision: %d of the kept brushes are clip "
					"volumes (player/monster clip)", kept_clip);
			}

			if (skipped_trigger > 0)
			{
				CLIPMAP_COLLISION_INFO("clipmap collision: the %d trigger brushes are carried by "
					"MapEnts::trigger (%u trigger models), not by the world shape",
					skipped_trigger, clip.trigger_model_count);
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: %zu triangles from trisoup, %zu from %d brushes",
				trisoup_count, triangles.size() - trisoup_count, brush_count);

			if (brush_convexes)
			{
				auto fallback_total = fallback_hull_failed;
				std::string reasons = std::to_string(fallback_hull_failed)
					+ " hull could not be built";
				for (const auto& [reason, count] : fallback_rejected)
				{
					fallback_total += count;
					reasons += ", " + std::to_string(count) + " " + reason;
				}

				CLIPMAP_COLLISION_INFO("clipmap collision: %d brushes emitted as convex custom "
					"primitives", brushes_as_convex);
				if (fallback_total)
				{
					ZONETOOL_WARNING("clipmap collision: %d brushes fell back to triangle "
						"faces (reasons: %s) -- the player movement cast does not collide "
						"with those", fallback_total, reasons.c_str());
				}
				else
				{
					CLIPMAP_COLLISION_INFO("clipmap collision: 0 brushes fell back to triangle faces");
				}
			}

			if (world_scale != 1.0f)
			{
				for (auto& tri : triangles)
				{
					for (auto c = 0; c < 3; c++)
					{
						for (auto k = 0; k < 3; k++)
						{
							tri.verts[c][k] *= world_scale;
						}
					}

					if (tri.is_quad)
					{
						for (auto k = 0; k < 3; k++)
						{
							tri.vert3[k] *= world_scale;
						}
					}
				}
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: world scale %g (ZT_HAVOK_WORLD_SCALE)",
				world_scale);

			if (obj_dump_enabled())
			{
				write_triangles_obj(obj_dump_path(clip.name.data(), ".world.obj"),
					triangles, trisoup_count, result.convexes);
			}

			return result;
		}

		std::vector<havok_triangle> extract(const source& clip, float scale_override)
		{
			return extract_collision(clip, scale_override, false).triangles;
		}

		world_collision extract_world(const source& clip)
		{
			return extract_collision(clip, 0.0f, brush_convex_enabled());
		}

		std::vector<brush_model> extract_brush_models(const source& clip)
		{
			std::vector<brush_model> models;

			if (clip.cmodels.size() < 2 || clip.brushes.empty())
			{
				return models;
			}

			auto skipped_brushes = 0;
			auto total_hulls = 0;

			{
				std::vector<bool> world_brushes;
				std::vector<bool> model_brushes;
				if (!brush_model_attribution(clip, world_brushes, model_brushes, false))
				{
					ZONETOOL_WARNING("clipmap collision: brush models cannot be attributed to "
						"their cmodels, so they stay in the world mesh -- emitting no entity "
						"shapes for them rather than duplicating the collision");
					return models;
				}
			}

			for (auto i = 1u; i < clip.cmodels.size(); i++)
			{
				const auto brushes = leafbrushes_of(clip, clip.cmodels[i].leaf_brush_node);
				if (brushes.empty())
				{
					continue;
				}

				brush_model model{};
				model.index = i;

				float union_min[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
				float union_max[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};

				std::vector<unsigned short> tag_votes(clip.materials.size(), 0);

				for (const auto b : brushes)
				{
					const auto& brush = clip.brushes[b];
					const auto& bb = brush.bounds;
					if (bb.half_size[0] <= 0.0f || bb.half_size[1] <= 0.0f
						|| bb.half_size[2] <= 0.0f)
					{
						skipped_brushes++;
						continue;
					}

					const auto brush_contents = brush.contents & ~CONTENTS_COMPILE_ONLY;

					if ((brush_contents & CONTENTS_TRIGGER)
						|| (brush_contents & CONTENTS_NONCOLLIDING)
						|| !brush_contents)
					{
						skipped_brushes++;
						continue;
					}

					std::vector<plane> planes;
					std::vector<unsigned short> tags;
					collect_brush_planes(brush, planes, tags);

					convex_hull hull{};
					if (!build_convex_hull(planes, hull))
					{
						skipped_brushes++;
						continue;
					}

					for (const auto& v : hull.verts)
					{
						for (auto c = 0; c < 3; c++)
						{
							union_min[c] = std::min(union_min[c], v[c]);
							union_max[c] = std::max(union_max[c], v[c]);
						}
					}

					for (const auto t : tags)
					{
						if (t < tag_votes.size() && tag_votes[t] < 0xFFFF)
						{
							tag_votes[t]++;
						}
					}

					model.contents |= brush_contents;
					model.hulls.emplace_back(std::move(hull));
				}

				if (model.hulls.empty())
				{
					continue;
				}

				if (!tag_votes.empty())
				{
					const auto tag = dominant_tag(tag_votes);
					if (tag_votes[tag] > 0)
					{
						model.surface_flags = clip.materials[tag].surface_flags;
						model.material_crc = material_crc(clip.materials[tag].surface_flags);
					}
				}

				float offset[3];
				auto shifted = false;
				for (auto c = 0; c < 3; c++)
				{
					const auto hull_mid = (union_min[c] + union_max[c]) * 0.5f;
					offset[c] = hull_mid - clip.cmodels[i].bounds.mid_point[c];
					if (std::fabs(offset[c]) > 0.5f)
					{
						shifted = true;
					}
				}

				if (shifted)
				{
					for (auto& hull : model.hulls)
					{
						for (auto& v : hull.verts)
						{
							for (auto c = 0; c < 3; c++)
							{
								v[c] -= offset[c];
							}
						}

						for (auto& face : hull.faces)
						{
							face.plane[3] -= face.plane[0] * offset[0]
								+ face.plane[1] * offset[1] + face.plane[2] * offset[2];
						}
					}
				}

				total_hulls += static_cast<int>(model.hulls.size());
				models.emplace_back(std::move(model));
			}

			CLIPMAP_COLLISION_INFO("clipmap collision: %zu brush models with geometry (%d hulls, "
				"%d brushes skipped) out of %zu submodels", models.size(), total_hulls,
				skipped_brushes, clip.cmodels.size());

			return models;
		}

		std::vector<convex_hull> extract_trigger_hulls(const MapTriggers& triggers,
			unsigned int model)
		{
			std::vector<convex_hull> out;

			if (model >= triggers.count || !triggers.models || !triggers.hulls)
			{
				return out;
			}

			const auto& trigger = triggers.models[model];

			for (auto h = 0u; h < trigger.hullCount; h++)
			{
				const auto index = trigger.firstHull + h;
				if (index >= triggers.hullCount)
				{
					break;
				}

				const auto& hull = triggers.hulls[index];
				if (hull.bounds.halfSize[0] <= 0.0f || hull.bounds.halfSize[1] <= 0.0f
					|| hull.bounds.halfSize[2] <= 0.0f)
				{
					continue;
				}

				std::vector<plane> planes;

				for (auto side = 0; side < 2; side++)
				{
					for (auto axis = 0; axis < 3; axis++)
					{
						plane p{};
						p.normal[axis] = (side == 0) ? -1.0f : 1.0f;

						const auto centre = hull.bounds.midPoint[axis];
						const auto half = hull.bounds.halfSize[axis];
						p.dist = (side == 0) ? -(centre - half) : (centre + half);

						add_plane(planes, p);
					}
				}

				for (auto sl = 0u; sl < hull.slabCount; sl++)
				{
					const auto slab_index = hull.firstSlab + sl;
					if (slab_index >= triggers.slabCount || !triggers.slabs)
					{
						break;
					}

					const auto& slab = triggers.slabs[slab_index];

					plane high{};
					std::memcpy(high.normal, slab.dir, sizeof(float[3]));
					high.dist = slab.midPoint + slab.halfSize;
					add_plane(planes, high);

					plane low{};
					for (auto c = 0; c < 3; c++)
					{
						low.normal[c] = -slab.dir[c];
					}
					low.dist = -(slab.midPoint - slab.halfSize);
					add_plane(planes, low);
				}

				convex_hull built{};
				if (build_convex_hull(planes, built))
				{
					out.emplace_back(std::move(built));
				}
			}

			return out;
		}
	}
}

#undef CLIPMAP_COLLISION_INFO
