#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class particle_sim_animation : public walked_asset<particle_sim_animation, FxParticleSimAnimation, ASSET_TYPE_PARTICLE_SIM_ANIMATION>
	{
	public:
		static constexpr auto folder = "particlesimanimation";
		static constexpr auto extension = ".particlesimanimationb";

		template <typename Walk>
		static void walk(Walk walk, FxParticleSimAnimation& asset);
	};

	extern template class walked_asset<particle_sim_animation, FxParticleSimAnimation, ASSET_TYPE_PARTICLE_SIM_ANIMATION>;
}
