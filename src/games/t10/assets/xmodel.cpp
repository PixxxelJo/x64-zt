#include <std_include.hpp>
#include "xmodel.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_deformer(Walk& walk, XModelDeformer*& field) // sub_2889E20
		{
			const auto deformer = walk.keyed(field, 1, 7);
			if (!deformer)
			{
				return;
			}

			if (const auto groups = walk.array(deformer->groups, deformer->groupCount, 7))
			{
				for (auto i = 0u; i < deformer->groupCount; i++)
				{
					auto& group = groups[i];
					if (const auto layers = walk.array(group.layers, group.layerCount, 7))
					{
						for (auto j = 0u; j < group.layerCount; j++)
						{
							if (const auto weights = walk.array(layers[j].weights, 1, 7)) // sub_2889600
							{
								const auto count = weights->count;
								const auto rows = (weights->unknown0 + 3) & ~3;
								walk.keyed(weights->unknown8, count, 1);
								walk.keyed(weights->unknown10, count, 3);
								walk.keyed(weights->unknown18, (count + 3) & 0xFFFC, 15);
								walk.keyed(weights->unknown20, (count + 3) & 0xFFFC, 15);
								walk.keyed(weights->unknown28, rows * count, 0);
								walk.keyed(weights->unknown30, (weights->unknown0 + 4) & ~3, 15);
							}

							if (const auto matrix = walk.array(layers[j].matrix, 1, 7)) // sub_2889A00
							{
								const auto rows = (matrix->unknown0 + 3) & 0xFFFC;
								walk.keyed(matrix->unknown8, rows * matrix->count, 1);
								walk.keyed(matrix->unknown10, rows, 15);
							}

							if (const auto indices = walk.array(layers[j].indices, 1, 7)) // sub_2889BC0
							{
								walk.keyed(indices->unknown8, indices->count, 3);
								walk.keyed(indices->unknown10, indices->unknown2 * indices->count, 0);
								walk.keyed(indices->unknown18, indices->count, 1);
							}
						}
					}
				}
			}

			walk.array(deformer->unknown10, deformer->unknown10Count, 3);
			walk.array(deformer->unknown18, deformer->unknown10Count, 3);
			walk.array(deformer->unknown20, deformer->unknown20Count, 1);
		}

		template <typename Walk>
		void walk_skeleton(Walk& walk, XModelSkeleton*& field) // sub_28CA8A0
		{
			const auto skeleton = walk.keyed(field, 1, 7);
			if (!skeleton)
			{
				return;
			}

			const auto bone_count = skeleton->numBones + skeleton->numClientBones;
			const auto child_count = bone_count - skeleton->numRootBones;

			walk.keyed(skeleton->unknown10, skeleton->numUnknown10, 1);
			walk.keyed(skeleton->unknown18, skeleton->numUnknown10, 3);
			walk.keyed(skeleton->unknown20, skeleton->numUnknown10, 3);
			walk.keyed(skeleton->unknown28, skeleton->numUnknown10, 7);
			walk.asset(ASSET_TYPE_XANIM_PROCEDURALBONES, skeleton->proceduralBones);
			walk.asset(ASSET_TYPE_XANIM_DYNAMICBONES, skeleton->dynamicBones);
			walk.keyed(skeleton->aimAssistBones, skeleton->numAimAssistBones, 7);
			walk.keyed(skeleton->unknown48, skeleton->numUnknown48, 7);
			walk.keyed(skeleton->parentList, child_count, 1);
			walk.keyed(skeleton->quats, 4 * child_count, 1);
			walk.keyed(skeleton->trans, 3 * child_count, 3);
			walk.keyed(skeleton->partClassification, skeleton->numBones, 0);
			walk.keyed(skeleton->baseMat, bone_count, 3);
			walk.keyed(skeleton->boneNames, bone_count, 7);
			walk.keyed(skeleton->boneInfo, bone_count, 3);
			walk_deformer(walk, skeleton->deformer);
		}

		template <typename Walk>
		void walk_physics(Walk& walk, XModelPhysics*& field) // sub_28CA560
		{
			const auto physics = walk.keyed(field, 1, 7);
			if (!physics)
			{
				return;
			}

			if (physics->physicsUseCategory == 4)
			{
				walk.asset(ASSET_TYPE_RAGDOLLASSET, physics->ragdollAsset);
			}
			else
			{
				walk.asset(ASSET_TYPE_PHYSICSASSET, physics->physicsAsset);
			}

			walk.asset(ASSET_TYPE_PHYSICS_FX_SHAPE, physics->physicsFXShape);
			walk.asset(ASSET_TYPE_XMODEL_DETAIL_COLLISION, physics->detailCollision);
			walk.asset(ASSET_TYPE_PHYSICSBONEGRAPH, physics->physicsBoneGraph);
			if (const auto cloths = walk.keyed(physics->clothAssets, physics->numClothAssets, 7))
			{
				for (auto i = 0u; i < physics->numClothAssets; i++)
				{
					walk.asset(ASSET_TYPE_CLOTH_ASSET, cloths[i]);
				}
			}
			walk.keyed(physics->unknown30, 0xA8, 3);
		}

		template <typename Walk>
		void walk_reactive_motion(Walk& walk, ReactiveMotionModelInfo*& field) // sub_2899090
		{
			const auto info = walk.keyed(field, 1, 7);
			if (!info)
			{
				return;
			}

			walk.push_stream(XFILE_BLOCK_UNKNOWN_13);
			walk.keyed(info->modelPartTweaks, info->numParts, 15);
			walk.pop_stream();
			walk.push_stream(XFILE_BLOCK_UNKNOWN_13);
			walk.keyed(info->unknown8, info->numParts, 3);
			walk.pop_stream();
			walk.push_stream(XFILE_BLOCK_UNKNOWN_13);
			walk.keyed(info->unknown10, (info->unknown31 + 1) * info->numParts + 9, 3);
			walk.pop_stream();
		}

		template <typename Walk>
		void walk_materials(Walk& walk, XModel& asset) // sub_28862E0
		{
			if (const auto materials = walk.keyed(asset.materialHandles, asset.numsurfs, 7))
			{
				for (auto i = 0u; i < asset.numsurfs; i++)
				{
					walk.asset(ASSET_TYPE_MATERIAL, materials[i]);
				}
			}
		}

		template <typename Walk>
		void walk_lods(Walk& walk, XModel& asset)
		{
			if (const auto lods = walk.keyed(asset.lodInfo, asset.numLods, 7))
			{
				for (auto i = 0u; i < asset.numLods; i++)
				{
					walk.asset(ASSET_TYPE_XMODEL_SURFS, lods[i].modelSurfs); // sub_28CB5F0
				}
			}
		}

		template <typename Walk>
		void walk_blend_shapes(Walk& walk, XModelBlendShapeInfo*& field) // sub_28CA020
		{
			if (const auto info = walk.keyed(field, 1, 7))
			{
				walk.keyed(info->weightNames, info->numberOfWeights, 3);
				walk.keyed(info->weightMaps, info->numberOfWeightMaps, 3);
			}
		}

		template <typename Walk>
		void walk_mdao_volumes(Walk& walk, XModel& asset)
		{
			if (const auto volumes = walk.keyed(asset.mdaoVolumes, asset.mdaoVolumeCount, 7))
			{
				for (auto i = 0u; i < asset.mdaoVolumeCount; i++)
				{
					walk_data_blob(walk, volumes[i].data);
				}
			}
		}

		template <typename Walk>
		void walk_decal_volumes(Walk& walk, XModelDecalVolumesInfo*& field) // sub_28CA1D0
		{
			const auto info = walk.array(field, 1, 7);
			if (!info)
			{
				return;
			}

			if (const auto volumes = walk.array(info->decalVolumes, info->numDecalVolumes, 7))
			{
				for (auto i = 0u; i < info->numDecalVolumes; i++)
				{
					walk.asset(ASSET_TYPE_MATERIAL, volumes[i].material);
					walk.asset(ASSET_TYPE_DECAL_VOLUME_MASK, volumes[i].blendMapOverride);
				}
			}
		}

		template <typename Walk>
		void walk_blend_map(Walk& walk, XModelBlendMapInfo*& field) // sub_28C9E10
		{
			const auto info = walk.keyed(field, 1, 7);
			if (!info)
			{
				return;
			}

			walk.keyed(info->unknown8, info->numVerts, 3);

			walk.push_stream(XFILE_BLOCK_UNKNOWN_3);
			walk.keyed(info->blendMapData, info->numVerts, 3);
			walk.keep_temp(info->blendMapData, info->numVerts);
			walk.pop_stream();

			walk.push_stream(XFILE_BLOCK_UNKNOWN_3);
			walk.array(info->blendMapTriData, info->numTris * info->numVerts, 3);
			walk.keep_temp(info->blendMapTriData, info->numTris * info->numVerts);
			walk.pop_stream();
		}

		template <typename Walk>
		void walk_ml_deformers(Walk& walk, XModelMLDeformers*& field) // sub_2889540
		{
			const auto deformers = walk.array(field, 1, 7);
			if (!deformers)
			{
				return;
			}

			walk_asset_array(walk, ASSET_TYPE_MLDEFORMERBINDING, deformers->bindings, deformers->bindingCount);
		}

		template <typename Walk>
		void walk_xmodel(Walk walk, XModel& asset) // sub_28C9680
		{
			walk.keyed_string(asset.name);
			walk.keyed(asset.noScalePartBits, 0x20, 3);
			walk.asset(ASSET_TYPE_SCRIPTABLE, asset.scriptableMoverDef);
			walk_skeleton(walk, asset.skeleton);
			walk_physics(walk, asset.physics);
			walk.asset(ASSET_TYPE_CHARCOLLBOUNDS, asset.charCollBounds);
			walk_reactive_motion(walk, asset.reactiveMotionInfo);
			walk_materials(walk, asset);
			walk_lods(walk, asset);
			walk.keyed(asset.himipRadiusInvSq, asset.numsurfs, 3);
			walk_blend_shapes(walk, asset.blendShapeInfo);
			walk_mdao_volumes(walk, asset);
			walk_decal_volumes(walk, asset.decalVolumesInfo);
			walk.asset(ASSET_TYPE_MATERIALANIMATION, asset.materialAnimation);
			walk.array(asset.unknownD0, 0xB0, 7);
			walk_blend_map(walk, asset.blendMapInfo);
			walk_ml_deformers(walk, asset.mlDeformers);
		}
	}

	void xmodel::read(zone_reader& reader, XModel* asset)
	{
		reader.push_stream(XFILE_BLOCK_VIRTUAL);
		walk_xmodel(read_walk{reader}, *asset);
		reader.pop_stream();
	}

	void xmodel::write(zone_base* zone, zone_buffer* buf)
	{
		auto* data = this->asset_;
		auto* dest = buf->write(data);

		buf->push_stream(XFILE_BLOCK_VIRTUAL);
		walk_xmodel(write_walk{zone, buf}, *dest);
		buf->pop_stream();
	}

	void xmodel::dump(XModel* asset)
	{
		assetmanager::dumper dump;
		if (!dump.open("xmodel\\"s + asset_file_name(asset->name) + ".xmodelb"))
		{
			return;
		}

		dump.dump_single(asset);
		walk_xmodel(dump_walk{dump}, *asset);
		dump.close();
	}

	XModel* xmodel::parse(const std::string& name, zone_memory* mem)
	{
		assetmanager::reader read(mem);
		if (!read.open("xmodel\\"s + asset_file_name(name) + ".xmodelb"))
		{
			return nullptr;
		}

		ZONETOOL_INFO("Parsing xmodel \"%s\"...", name.data());

		auto* asset = read.read_single<XModel>();
		walk_xmodel(parse_walk{read, mem}, *asset);
		read.close();
		return asset;
	}

	void xmodel::init(const std::string& name, zone_memory* mem)
	{
		this->name_ = name;

		if (this->referenced())
		{
			this->asset_ = mem->allocate<XModel>();
			this->asset_->hash = xhash_reference(name.substr(1));
			this->asset_->name = mem->duplicate_string(name.substr(1));
			return;
		}

		this->asset_ = this->parse(name, mem);
	}

	void xmodel::load_depending(zone_base* zone)
	{
		if (!this->referenced())
		{
			walk_xmodel(depend_walk{zone}, *this->asset_);
		}
	}

	std::string xmodel::name()
	{
		return this->name_;
	}

	std::int32_t xmodel::type()
	{
		return ASSET_TYPE_XMODEL;
	}
}
