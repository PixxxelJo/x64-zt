#include <std_include.hpp>
#include "dynamicbones.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_noise(Walk& walk, XAnimDynamicBoneNoiseProperties& properties)
		{
			for (auto& axis : properties.axis)
			{
				walk.asset(ASSET_TYPE_XANIMCURVE, axis.curve);
			}
		}
	}

	template <typename Walk>
	void dynamic_bones::walk(Walk walk, XAnimDynamicBones& asset)
	{
		if (const auto bones = walk.array(asset.dynamicBoneProperties, asset.numDynamicBones, 7))
		{
			for (auto i = 0u; i < asset.numDynamicBones; i++)
			{
				walk_noise(walk, bones[i].noise.translation);
				walk_noise(walk, bones[i].noise.rotation);
				walk.asset(ASSET_TYPE_BONETOGGLEPARAMS, bones[i].boneToggleParams); // sub_2861F90
			}
		}

		walk.array(asset.collidableBones, asset.numCollidableBones, 7);
		walk.array(asset.collisionShapes, asset.numCollisionShapes, 3);
		walk.array(asset.customPinConstraints, asset.numCustomPinConstraints, 3);
		walk.array(asset.pinConstraintBoneNames, asset.numPinConstraintBoneNames, 7);
	}

	template <typename Walk>
	void anim_curve::walk(Walk walk, XAnimCurve& asset)
	{
		walk.array(asset.controlPoints, asset.numControlPoints, 3);
	}

	template <typename Walk>
	void curve::walk(Walk walk, Curve& asset)
	{
		if (const auto channels = walk.keyed(asset.channels, asset.channelCount, 7)) // sub_2868AE0
		{
			for (auto i = 0u; i < asset.channelCount; i++)
			{
				auto& channel = channels[i];
				walk.keyed(channel.unknown0, channel.unknown0Count, 3);
				walk.keyed(channel.unknown10, channel.unknown10Size, 0);
				if (const auto key_data = walk.array(channel.keyData, 1, 7))
				{
					walk.keyed(key_data->values, key_data->count, 3);
				}
			}
		}
	}

	template class walked_asset<dynamic_bones, XAnimDynamicBones, ASSET_TYPE_XANIM_DYNAMICBONES>;
	template class walked_asset<anim_curve, XAnimCurve, ASSET_TYPE_XANIMCURVE>;
	template class walked_asset<curve, Curve, ASSET_TYPE_CURVE>;
}
