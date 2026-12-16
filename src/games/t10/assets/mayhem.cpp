#include <std_include.hpp>
#include "mayhem.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_frames(Walk& walk, MayhemAnim* anim)
		{
			const auto trans_bounds_count = anim->quantizeTrans * anim->numBones;
			if (anim->isSplineCompressed)
			{
				if (const auto frames = walk.keyed(anim->frames.splineCompressedFrames, 1, 7)) // sub_2887CA0
				{
					walk.keyed(frames->diskQuat, frames->totalCompressedQuatFrames * frames->quatStride, 63);
					walk.keyed(frames->diskPos, frames->totalCompressedPosFrames * frames->posStride, 63);
					walk.keyed(frames->diskQuatFrames, frames->totalCompressedQuatFrames / 3, 1);
					walk.keyed(frames->diskPosFrames, frames->totalCompressedPosFrames / 3, 1);
					walk.keyed(frames->numDiskQuatFrames, anim->numBones, 1);
					walk.keyed(frames->numDiskPosFrames, anim->numBones, 1);
					walk.keyed(frames->transBounds, trans_bounds_count, 3);
				}
			}
			else if (const auto frames = walk.keyed(anim->frames.uncompressedFrames, 1, 7)) // sub_2888130
			{
				walk.keyed(frames->diskQuat, frames->quatStride * anim->numFrames, 63);
				walk.keyed(frames->diskPos, frames->posStride * anim->numFrames, 63);
				walk.keyed(frames->transBounds, trans_bounds_count, 3);
			}
		}

		template <typename Walk>
		void walk_data_channels(Walk& walk, MayhemAnim* anim)
		{
			if (anim->isSplineCompressed)
			{
				if (const auto keys = walk.keyed(anim->dataChannels.splineCompressedKeys, 1, 7)) // sub_28887D0
				{
					walk.keyed(keys->keys, keys->keyStride * keys->totalCompressedKeyFrames, 63);
					walk.keyed(keys->numKeys, keys->numStreams, 1);
					walk.keyed(keys->keyFrames, keys->totalCompressedKeyFrames / 3, 1);
				}
			}
			else if (const auto keys = walk.keyed(anim->dataChannels.uncompressedKeys, 1, 7)) // sub_2888A00
			{
				walk.keyed(keys->keys, anim->numFrames * keys->keyStride * keys->numStreams, 63);
			}
		}

		template <typename Walk>
		void walk_anim(Walk& walk, MayhemAnim* anim)
		{
			walk_frames(walk, anim);
			walk_typed_notifies(walk, anim->notify, anim->notifyCount);

			walk_data_channels(walk, anim);
		}
	}

	template <typename Walk>
	void mayhem::walk(Walk walk, MayhemData& asset) // sub_2888380
	{
		walk.asset(ASSET_TYPE_XMODEL, asset.preModel);
		walk.asset(ASSET_TYPE_XMODEL, asset.postModel);
		if (const auto models = walk.keyed(asset.models, asset.numModels, 7))
		{
			for (auto i = 0u; i < asset.numModels; i++)
			{
				walk.asset(ASSET_TYPE_XMODEL, models[i].model);
			}
		}

		if (const auto anims = walk.keyed(asset.anims, asset.numAnims, 7))
		{
			for (auto i = 0u; i < asset.numAnims; i++)
			{
				walk_anim(walk, &anims[i]);
			}
		}

		walk.keyed(asset.objects, asset.numObjects, 3);
	}

	template class walked_asset<mayhem, MayhemData, ASSET_TYPE_MAYHEM>;
}
