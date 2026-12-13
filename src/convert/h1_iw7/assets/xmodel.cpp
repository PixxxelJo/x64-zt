#include <std_include.hpp>

#include "../include.hpp"
#include "xmodel.hpp"
#include "particle_system.hpp"

#include <iw7/assets/xmodel.hpp>
#include <iw7/assets/physics_asset.hpp>
#include <iw7/common/clip_collision.hpp>
#include <iw7/common/model_physics.hpp>

namespace zonetool::h1
{
	namespace converter::iw7
	{
		namespace xmodel
		{
			namespace
			{
				namespace target = zonetool::iw7;

				constexpr target::SurfaceFlags surface_types[SURF_TYPE_COUNT] =
				{
					target::SURFACE_FLAG_DEFAULT,
					target::SURFACE_FLAG_BARK,
					target::SURFACE_FLAG_BRICK,
					target::SURFACE_FLAG_CARPET_SOLID,
					target::SURFACE_FLAG_CLOTH,
					target::SURFACE_FLAG_CONCRETE_DRY,
					target::SURFACE_FLAG_DIRT,
					target::SURFACE_FLAG_FLESH,
					target::SURFACE_FLAG_FOLIAGE_DRY,
					target::SURFACE_FLAG_GLASS_PANE,
					target::SURFACE_FLAG_GRASS_SHORT,
					target::SURFACE_FLAG_GRAVEL,
					target::SURFACE_FLAG_ICE_SOLID,
					target::SURFACE_FLAG_METAL_THICK,
					target::SURFACE_FLAG_METAL_GRATE,
					target::SURFACE_FLAG_MUD,
					target::SURFACE_FLAG_PAPER,
					target::SURFACE_FLAG_PLASTER,
					target::SURFACE_FLAG_ROCK,
					target::SURFACE_FLAG_SAND,
					target::SURFACE_FLAG_SNOW,
					target::SURFACE_FLAG_WATER_WAIST,
					target::SURFACE_FLAG_WOOD_SOLID,
					target::SURFACE_FLAG_ASPHALT_DRY,
					target::SURFACE_FLAG_CERAMIC,
					target::SURFACE_FLAG_PLASTIC,
					target::SURFACE_FLAG_RUBBER,
					target::SURFACE_FLAG_FRUIT,
					target::SURFACE_FLAG_METAL_PAINTED,
					target::SURFACE_FLAG_RIOTSHIELD,
					target::SURFACE_FLAG_SLUSH,
					target::SURFACE_FLAG_ASPHALT_WET,
					target::SURFACE_FLAG_ASPHALT_DRY,
					target::SURFACE_FLAG_CONCRETE_WET,
					target::SURFACE_FLAG_CONCRETE_DRY,
					target::SURFACE_FLAG_FOLIAGE_DRY,
					target::SURFACE_FLAG_FOLIAGE_DRY,
					target::SURFACE_FLAG_GRASS_TALL,
					target::SURFACE_FLAG_METAL_THIN,
					target::SURFACE_FLAG_METAL_THIN,
					target::SURFACE_FLAG_METAL_THIN,
					target::SURFACE_FLAG_METAL_THICK,
					target::SURFACE_FLAG_METAL_THIN,
					target::SURFACE_FLAG_PLASTIC,
					target::SURFACE_FLAG_PLASTIC,
					target::SURFACE_FLAG_ROCK,
					target::SURFACE_FLAG_ROCK,
					target::SURFACE_FLAG_WATER,
					target::SURFACE_FLAG_WATER_KNEE,
					target::SURFACE_FLAG_WOOD_SOLID,
					target::SURFACE_FLAG_WOOD_SOLID,
					target::SURFACE_FLAG_WOOD_SOLID,
					target::SURFACE_FLAG_CUSHION,
				};

				bool collision_triangle(const XSurface& surface, const Face& face, float (&corners)[3][3])
				{
					const unsigned short indices[3] = {face.v1, face.v3, face.v2};
					for (auto c = 0; c < 3; c++)
					{
						if (indices[c] >= surface.vertCount)
						{
							return false;
						}

						std::memcpy(corners[c], surface.verts0.packedVerts0[indices[c]].xyz, sizeof(corners[c]));
					}

					return true;
				}

				std::unordered_map<std::string, float> dynamic_physics_requests;

				target::havok::builder::polytope box_polytope(const Bounds& bounds)
				{
					target::havok::builder::polytope box{};
					float mins[3], maxs[3];
					for (auto axis = 0; axis < 3; axis++)
					{
						mins[axis] = bounds.midPoint[axis] - bounds.halfSize[axis];
						maxs[axis] = bounds.midPoint[axis] + bounds.halfSize[axis];
					}

					for (auto i = 0; i < 8; i++)
					{
						box.verts.push_back({(i & 1) ? maxs[0] : mins[0], (i & 2) ? maxs[1] : mins[1], (i & 4) ? maxs[2] : mins[2]});
					}

					const struct { int axis; float sign; std::uint8_t corners[4]; } faces[6] =
					{
						{0, -1.0f, {0, 4, 6, 2}}, {0, 1.0f, {1, 3, 7, 5}},
						{1, -1.0f, {0, 1, 5, 4}}, {1, 1.0f, {2, 6, 7, 3}},
						{2, -1.0f, {0, 2, 3, 1}}, {2, 1.0f, {4, 5, 7, 6}},
					};

					for (const auto& face : faces)
					{
						target::havok::builder::polytope_face new_face{};
						new_face.plane[face.axis] = face.sign;
						new_face.plane[3] = face.sign > 0.0f ? maxs[face.axis] : -mins[face.axis];
						new_face.indices.assign(face.corners, face.corners + 4);
						box.faces.emplace_back(std::move(new_face));
					}

					return box;
				}

				std::vector<target::havok::builder::polytope> extract_h1_phys_collmap(const PhysCollmap* collmap)
				{
					std::vector<target::havok::builder::polytope> out;
					if (!collmap || !collmap->geoms || !collmap->count)
					{
						return out;
					}

					for (unsigned int g = 0; g < collmap->count; g++)
					{
						const auto* poly = collmap->geoms[g].data;
						if (!poly || !poly->m_aVertices || !poly->m_aPlanes || !poly->m_aSubEdges || !poly->m_aFaceSubEdges
							|| poly->m_vertexCount < 4 || poly->m_vertexCount > 255 || poly->m_faceCount < 4)
						{
							continue;
						}

						target::havok::builder::polytope convex{};
						convex.verts.reserve(static_cast<std::size_t>(poly->m_vertexCount));
						float centroid[3]{};
						for (int v = 0; v < poly->m_vertexCount; v++)
						{
							const auto& pt = poly->m_aVertices[v];
							convex.verts.push_back({pt.x, pt.y, pt.z});
							centroid[0] += pt.x;
							centroid[1] += pt.y;
							centroid[2] += pt.z;
						}
						for (auto& c : centroid)
						{
							c /= static_cast<float>(poly->m_vertexCount);
						}

						bool valid_hull = true;
						for (int f = 0; f < poly->m_faceCount; f++)
						{
							target::havok::builder::polytope_face face{};
							const unsigned int start = poly->m_aFaceSubEdges[f];
							unsigned int edge = start;
							for (int step = 0; step < poly->m_subEdgeCount; step++)
							{
								if (edge >= static_cast<unsigned int>(poly->m_subEdgeCount))
								{
									valid_hull = false;
									break;
								}
								const auto v_idx = poly->m_aSubEdges[edge].tail;
								if (v_idx >= static_cast<unsigned int>(poly->m_vertexCount))
								{
									valid_hull = false;
									break;
								}
								face.indices.push_back(v_idx);
								edge = poly->m_aSubEdges[edge].next;
								if (edge == start)
								{
									break;
								}
							}
							if (!valid_hull || face.indices.size() < 3)
							{
								valid_hull = false;
								break;
							}

							const auto& v0 = convex.verts[face.indices[0]];
							const auto& v1 = convex.verts[face.indices[1]];
							const auto& v2 = convex.verts[face.indices[2]];
							float n[3] = {poly->m_aPlanes[f].normal.x, poly->m_aPlanes[f].normal.y, poly->m_aPlanes[f].normal.z};
							const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
							if (len <= 1e-6f)
							{
								valid_hull = false;
								break;
							}
							n[0] /= len; n[1] /= len; n[2] /= len;

							const float to_face[3] = {v0[0] - centroid[0], v0[1] - centroid[1], v0[2] - centroid[2]};
							if (to_face[0] * n[0] + to_face[1] * n[1] + to_face[2] * n[2] < 0.0f)
							{
								n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2];
							}

							const float e1[3] = {v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2]};
							const float e2[3] = {v2[0] - v0[0], v2[1] - v0[1], v2[2] - v0[2]};
							const float cr[3] = {
								e1[1] * e2[2] - e1[2] * e2[1],
								e1[2] * e2[0] - e1[0] * e2[2],
								e1[0] * e2[1] - e1[1] * e2[0],
							};
							if (cr[0] * n[0] + cr[1] * n[1] + cr[2] * n[2] < 0.0f)
							{
								std::reverse(face.indices.begin(), face.indices.end());
							}

							face.plane[0] = n[0];
							face.plane[1] = n[1];
							face.plane[2] = n[2];
							face.plane[3] = n[0] * v0[0] + n[1] * v0[1] + n[2] * v0[2];
							convex.faces.emplace_back(std::move(face));
						}

						if (valid_hull && convex.faces.size() >= 4)
						{
							out.emplace_back(std::move(convex));
						}
					}

					return out;
				}

				target::PhysicsAsset* generate_dynamic_physics_asset(XModel* asset, const float requested_mass, utils::memory::allocator& allocator)
				{
					target::havok::builder::dynamic_physics_asset_input dynamic{};
					dynamic.convexes = extract_h1_phys_collmap(asset->physCollmap);
					const bool used_box_fallback = dynamic.convexes.empty();
					if (used_box_fallback)
					{
						dynamic.convexes.emplace_back(box_polytope(asset->bounds));
					}

					const float base_mass = requested_mass > 0.0f ? requested_mass
						: (asset->physPreset && asset->physPreset->mass > 0.0f ? asset->physPreset->mass : 5.0f);
					dynamic.mass = std::max(base_mass * 0.3f, 1.0f);
					if (asset->collSurfs && asset->numCollSurfs > 0)
					{
						const auto iw7_flags = convert_surface_flags(asset->collSurfs[0].surfFlags);
						dynamic.material_crc = target::clip_collision::material_crc(static_cast<std::uint32_t>(iw7_flags));
					}

					const auto blob = target::havok::builder::build_dynamic_physics_asset(dynamic);
					if (blob.empty())
					{
						return nullptr;
					}

					ZONETOOL_INFO("XModel \"%s\": dynamic physics asset (%s, %zu hulls, mass %.2f)",
						asset->name, used_box_fallback ? "bounds box" : "physCollmap", dynamic.convexes.size(), dynamic.mass);
					return target::model_physics::make_physics_asset(asset->name, blob, allocator);
				}

				target::havok::builder::mesh_input collision_mesh(XModel* asset, const float model_scale)
				{
					target::havok::builder::mesh_input mesh{};
					if (!asset->collSurfs || asset->numCollSurfs == 0 || asset->collLod < 0 || asset->collLod >= asset->numLods)
					{
						return mesh;
					}

					const auto surfaces = asset->lodInfo[asset->collLod].modelSurfs;
					if (!surfaces || !surfaces->surfs)
					{
						return mesh;
					}

					auto coll_surf_index = 0u;
					for (auto s = 0; s < surfaces->numsurfs; s++)
					{
						const auto& surface = surfaces->surfs[s];
						for (auto r = 0; r < surface.rigidVertListCount; r++, coll_surf_index++)
						{
							if (coll_surf_index >= asset->numCollSurfs || !surface.rigidVertLists || !surface.triIndices || !surface.verts0.verts0)
							{
								continue;
							}

							const auto& coll_surf = asset->collSurfs[coll_surf_index];
							if ((coll_surf.contents & ~0x2) == 0)
							{
								continue;
							}

							const auto iw7_flags = convert_surface_flags(coll_surf.surfFlags);
							const auto material_crc = target::clip_collision::material_crc(static_cast<std::uint32_t>(iw7_flags));
							const auto user_data = static_cast<std::uint64_t>(static_cast<std::uint32_t>(iw7_flags));

							const auto& list = surface.rigidVertLists[r];
							for (auto t = 0; t < list.triCount; t++)
							{
								const auto face_index = list.triOffset + t;
								if (face_index >= surface.triCount)
								{
									break;
								}

								float corners[3][3];
								if (collision_triangle(surface, surface.triIndices[face_index], corners))
								{
									target::model_physics::add_triangle(mesh, corners, nullptr, coll_surf.contents, material_crc,
										static_cast<unsigned short>(coll_surf_index), user_data, model_scale);
								}
							}
						}
					}

					return mesh;
				}
			}

			int convert_surface_flags(const int flags)
			{
				const auto type = (static_cast<unsigned int>(flags) >> 20) & 0x3Fu;
				int result = surface_types[type < std::size(surface_types) ? type : 0];

				const auto convert = [&](const unsigned int from, const unsigned int to)
				{
					if (from != 0 && (static_cast<unsigned int>(flags) & from) == from)
					{
						result |= static_cast<int>(to);
					}
				};

#define CONVERT_FLAG(__name__) convert(SURF_FLAG_##__name__, target::SURFACE_FLAG_##__name__)
				CONVERT_FLAG(NONSOLID);
				CONVERT_FLAG(PORTAL);
				CONVERT_FLAG(SKY);
				CONVERT_FLAG(NOCASTSHADOW);
				CONVERT_FLAG(SLICK);
				CONVERT_FLAG(NOIMPACT);
				CONVERT_FLAG(NOMARKS);
				CONVERT_FLAG(NOPENETRATE);
				CONVERT_FLAG(LADDER);
				CONVERT_FLAG(NODAMAGE);
				CONVERT_FLAG(MANTLEON);
				CONVERT_FLAG(MANTLEOVER);
				CONVERT_FLAG(STAIRS);
				CONVERT_FLAG(SOFT);
				CONVERT_FLAG(NOSTEPS);
				CONVERT_FLAG(NODRAW);
				CONVERT_FLAG(NOLIGHTMAP);
				CONVERT_FLAG(NODLIGHT);
#undef CONVERT_FLAG

				return result;
			}

			void request_dynamic_physics(const std::string& model, const float mass)
			{
				dynamic_physics_requests[model] = mass;
			}

			void clear_dynamic_physics()
			{
				dynamic_physics_requests.clear();
			}

			std::vector<target::havok::builder::triangle> collision_triangles(XModel* asset)
			{
				return collision_mesh(asset, 1.0f).triangles;
			}

			zonetool::iw7::XModel* convert(zonetool::h1::XModel* asset, utils::memory::allocator& allocator)
			{
				const auto new_asset = allocator.allocate<zonetool::iw7::XModel>();

				COPY_VALUE(name);

				new_asset->hasLods = asset->numLods ? 1 : 0;
				new_asset->maxLoadedLod = 0;
				COPY_VALUE(numLods);
				COPY_VALUE(collLod);
				new_asset->shadowCutoffLod = 6; // iw5->iw7 sentinel; 0xFF caused models to fade out
				new_asset->characterCollBoundsType = 1; // CharCollBoundsType_Human

				new_asset->flags = 0;
				if (asset->flags & XMODEL_FLAG_ANIMATED_VERTS) new_asset->flags |= zonetool::iw7::XMODEL_FLAG_ANIMATED_VERTS;
				if (asset->flags & XMODEL_FLAG_REACTIVEMOTION) new_asset->flags |= zonetool::iw7::XMODEL_FLAG_REACTIVE_MOTION;
				if (asset->flags & XMODEL_FLAG_COMPOSITE) new_asset->flags |= zonetool::iw7::XMODEL_FLAG_COMPOSITE;

				COPY_VALUE(numBones);
				COPY_VALUE(numRootBones);
				new_asset->numReactiveMotionParts = asset->numReactiveMotionParts;
				new_asset->numsurfs = asset->numsurfs;

				COPY_VALUE(scale);

				COPY_VALUE(numCollSurfs);
				new_asset->collSurfs = allocator.allocate_array<zonetool::iw7::XModelCollSurf_s>(asset->numCollSurfs);
				for (auto i = 0; i < asset->numCollSurfs; i++)
				{
					memcpy(&new_asset->collSurfs[i].bounds, &asset->collSurfs[i].bounds, sizeof(float[2][3]));

					new_asset->collSurfs[i].boneIdx = asset->collSurfs[i].boneIdx;
					new_asset->collSurfs[i].contents = asset->collSurfs[i].contents;
					new_asset->collSurfs[i].surfFlags = convert_surface_flags(asset->collSurfs[i].surfFlags);
				}

				COPY_VALUE(contents);
				COPY_VALUE(radius);
				COPY_VALUE_CAST(bounds);
				COPY_VALUE(memUsage);

				COPY_ARR(noScalePartBits);

				REINTERPRET_CAST_SAFE(boneNames);
				REINTERPRET_CAST_SAFE(parentList);
				REINTERPRET_CAST_SAFE(tagAngles);
				REINTERPRET_CAST_SAFE(tagPositions);
				REINTERPRET_CAST_SAFE(partClassification);
				REINTERPRET_CAST_SAFE(baseMat);
				REINTERPRET_CAST_SAFE(reactiveMotionParts);
				REINTERPRET_CAST_SAFE(reactiveMotionTweaks);

				new_asset->materialHandles = allocator.allocate_array<zonetool::iw7::Material*>(asset->numsurfs);
				for (auto i = 0; i < asset->numsurfs; i++)
				{
					if (asset->materialHandles[i])
					{
						particle_system::require_material(asset->materialHandles[i]->name);
						const auto material = allocator.allocate<zonetool::iw7::Material>();
						material->name = asset->materialHandles[i]->name;
						new_asset->materialHandles[i] = material;
					}
				}

				for (auto i = 0; i < 6; i++)
				{
					std::memset(&new_asset->lodInfo[i], 0, sizeof(new_asset->lodInfo[i]));
					new_asset->lodInfo[i].dist = 1000000.0f;
				}

				for (auto i = 0; i < asset->numLods; i++)
				{
					if (asset->lodInfo[i].modelSurfs && asset->lodInfo[i].modelSurfs->name)
					{
						particle_system::require_surfs(asset->lodInfo[i].modelSurfs->name);
					}
					new_asset->lodInfo[i].dist = asset->lodInfo[i].dist;
					new_asset->lodInfo[i].numsurfs = asset->lodInfo[i].numsurfs;
					new_asset->lodInfo[i].surfIndex = asset->lodInfo[i].surfIndex;
					new_asset->lodInfo[i].modelSurfs = allocator.allocate<zonetool::iw7::XModelSurfs>();
					new_asset->lodInfo[i].modelSurfs->name = allocator.duplicate_string(asset->lodInfo[i].modelSurfs->name);
					std::memcpy(new_asset->lodInfo[i].partBits, asset->lodInfo[i].partBits, sizeof(new_asset->lodInfo[i].partBits));

					new_asset->lodInfo[i].subdivLodValidMask = asset->lodInfo[i].subdivLodValidMask;
					new_asset->lodInfo[i].flags = 0;
				}

				if (asset->numLods > 0 && asset->radius >= 60.0f)
				{
					auto& last_lod = new_asset->lodInfo[asset->numLods - 1];
					if (last_lod.dist > 0.0f && last_lod.dist < 16000.0f)
					{
						last_lod.dist = 16000.0f;
					}
				}

				REINTERPRET_CAST_SAFE(boneInfo);

				//new_asset->invHighMipRadius = allocator.allocate_array<unsigned short>(asset->numsurfs);
				//for (unsigned char i = 0; i < asset->numsurfs; i++)
				//{
				//	new_asset->invHighMipRadius[i] = 0xFFFF;
				//}
				REINTERPRET_CAST_SAFE(invHighMipRadius);

				const auto mesh = collision_mesh(asset, 0.03125f);
				const auto root_bone = asset->numBones > 0 && asset->boneNames ? SL_ConvertToString(asset->boneNames[0]) : nullptr;
				const auto dyn_req = dynamic_physics_requests.find(asset->name);
				if (dyn_req != dynamic_physics_requests.end())
				{
					new_asset->physicsAsset = generate_dynamic_physics_asset(asset, dyn_req->second, allocator);
				}
				if (!new_asset->physicsAsset)
				{
					target::model_physics::build_static_physics(new_asset, asset->name, root_bone, mesh, allocator);
				}
				else
				{
					target::model_physics::add_physics_lod(new_asset, root_bone, mesh, allocator);
				}
				new_asset->physicsFXShape = nullptr;

				new_asset->unknownIndex = 0xFF;
				new_asset->unknownIndex2 = 0xFF;

				return new_asset;
			}

			void dump(zonetool::h1::XModel* asset)
			{
				utils::memory::allocator allocator;
				const auto converted_asset = convert(asset, allocator);
				zonetool::iw7::xmodel::dump(converted_asset);

				if (converted_asset->physicsAsset)
				{
					zonetool::iw7::physics_asset::dump(converted_asset->physicsAsset);
				}
			}
		}
	}
}
