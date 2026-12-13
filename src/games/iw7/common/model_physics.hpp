#pragma once

#include <cstdint>
#include <vector>

#include "havok_builder.hpp"

namespace zonetool::iw7
{
	namespace model_physics
	{
		void add_triangle(havok::builder::mesh_input& mesh, const float (&corners)[3][3], const float* normal, int contents,
			unsigned int material_crc, unsigned short tag, std::uint64_t user_data, float scale);

		unsigned int static_body_contents();

		PhysicsAsset* make_physics_asset(const char* name, const std::vector<std::uint8_t>& blob, utils::memory::allocator& allocator);
		PhysicsAsset* static_physics_asset(const char* name, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator);
		void add_physics_lod(XModel* model, const char* root_bone, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator);
		void build_static_physics(XModel* model, const char* name, const char* root_bone, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator);
	}
}
