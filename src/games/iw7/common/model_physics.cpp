#include <std_include.hpp>
#include "iw7.hpp"
#include "model_physics.hpp"

namespace zonetool::iw7
{
	namespace model_physics
	{
		void add_triangle(havok::builder::mesh_input& mesh, const float (&corners)[3][3], const float* normal, const int contents,
			const unsigned int material_crc, const unsigned short tag, const std::uint64_t user_data, const float scale)
		{
			havok::builder::triangle triangle{};
			for (auto c = 0; c < 3; c++)
			{
				for (auto k = 0; k < 3; k++)
				{
					triangle.verts[c][k] = corners[c][k] * scale;
				}
			}

			float edge_a[3], edge_b[3];
			for (auto k = 0; k < 3; k++)
			{
				edge_a[k] = triangle.verts[1][k] - triangle.verts[0][k];
				edge_b[k] = triangle.verts[2][k] - triangle.verts[0][k];
			}

			const float cross[3] = {
				edge_a[1] * edge_b[2] - edge_a[2] * edge_b[1],
				edge_a[2] * edge_b[0] - edge_a[0] * edge_b[2],
				edge_a[0] * edge_b[1] - edge_a[1] * edge_b[0],
			};

			if (cross[0] * cross[0] + cross[1] * cross[1] + cross[2] * cross[2] == 0.0f)
			{
				return;
			}

			if (normal && cross[0] * normal[0] + cross[1] * normal[1] + cross[2] * normal[2] < 0.0f)
			{
				for (auto k = 0; k < 3; k++)
				{
					std::swap(triangle.verts[1][k], triangle.verts[2][k]);
				}
			}

			triangle.contents = contents;
			triangle.material_crc = material_crc;
			triangle.surface_tag = tag;
			triangle.user_data = user_data;
			mesh.triangles.emplace_back(triangle);
		}

		unsigned int static_body_contents()
		{
			static const unsigned int contents = []()
			{
				const auto value = std::getenv("ZT_MODELS_SOLID");
				return value && value[0] == '1' ? 0x32180u : 0x3180u;
			}();
			return contents;
		}

		bool model_physics_lod_enabled()
		{
			static const bool enabled = []()
			{
				const auto disabled = std::getenv("ZT_MODEL_PHYSICS_LOD");
				return !(disabled && disabled[0] == '0');
			}();
			return enabled;
		}

		PhysicsAsset* make_physics_asset(const char* name, const std::vector<std::uint8_t>& blob, utils::memory::allocator& allocator)
		{
			const auto physics_asset = allocator.allocate<PhysicsAsset>();
			physics_asset->name = allocator.duplicate_string(name);
			physics_asset->havokDataSize = static_cast<unsigned int>(blob.size());
			physics_asset->havokData = allocator.allocate_array<char>(blob.size());
			std::memcpy(physics_asset->havokData, blob.data(), blob.size());
			physics_asset->numRigidBodies = 1;
			physics_asset->numSFXEventAssets = 1;
			physics_asset->sfxEventAssets = allocator.allocate_array<PhysicsSFXEventAsset*>(1);
			physics_asset->numVFXEventAssets = 1;
			physics_asset->vfxEventAssets = allocator.allocate_array<PhysicsVFXEventAsset*>(1);
			return physics_asset;
		}

		PhysicsAsset* static_physics_asset(const char* name, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator)
		{
			if (mesh.triangles.empty())
			{
				return nullptr;
			}

			havok::builder::physics_asset_input input{};
			input.body_name = name;
			input.body_contents = static_body_contents();

			const auto blob = havok::builder::build_model_physics_asset(mesh, input);
			return blob.empty() ? nullptr : make_physics_asset(name, blob, allocator);
		}

		void add_physics_lod(XModel* model, const char* root_bone, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator)
		{
			if (!model_physics_lod_enabled() || mesh.triangles.empty() || !model->physicsAsset || !root_bone || !*root_bone)
			{
				return;
			}

			std::string bone_name = root_bone;
			std::transform(bone_name.begin(), bone_name.end(), bone_name.begin(),
				[](const unsigned char c) { return static_cast<char>(std::tolower(c)); });

			auto lod_mesh = mesh;
			for (auto& triangle : lod_mesh.triangles)
			{
				triangle.contents |= static_cast<int>(static_body_contents());
			}

			const auto blob = havok::builder::build_model_physics_lod(lod_mesh, bone_name);
			if (blob.empty())
			{
				return;
			}

			model->physicsLODDataSize = static_cast<unsigned int>(blob.size());
			model->physicsLODData = allocator.allocate_array<char>(blob.size());
			std::memcpy(model->physicsLODData, blob.data(), blob.size());
			model->physicsLODDataNameCount = 1;
			model->physicsLODDataNames = allocator.allocate_array<scr_string_t>(1);
			model->physicsLODDataNames[0] = static_cast<scr_string_t>(SL_GetString((std::string(model->name) + "_lod0").data()));
		}

		void build_static_physics(XModel* model, const char* name, const char* root_bone, const havok::builder::mesh_input& mesh, utils::memory::allocator& allocator)
		{
			if (mesh.triangles.empty())
			{
				model->physicsAsset = nullptr;
				return;
			}

			havok::builder::physics_asset_input input{};
			input.body_name = name;
			input.body_contents = static_body_contents();

			std::string bone_name;
			if (model_physics_lod_enabled() && root_bone && *root_bone)
			{
				bone_name = root_bone;
				std::transform(bone_name.begin(), bone_name.end(), bone_name.begin(),
					[](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
			}

			std::vector<std::uint8_t> asset_blob;
			std::vector<std::uint8_t> lod_blob;
			havok::builder::build_model_physics_pair(mesh, input, bone_name, static_body_contents(), asset_blob, lod_blob);

			model->physicsAsset = asset_blob.empty() ? nullptr : make_physics_asset(name, asset_blob, allocator);
			if (!model->physicsAsset || lod_blob.empty())
			{
				return;
			}

			model->physicsLODDataSize = static_cast<unsigned int>(lod_blob.size());
			model->physicsLODData = allocator.allocate_array<char>(lod_blob.size());
			std::memcpy(model->physicsLODData, lod_blob.data(), lod_blob.size());
			model->physicsLODDataNameCount = 1;
			model->physicsLODDataNames = allocator.allocate_array<scr_string_t>(1);
			model->physicsLODDataNames[0] = static_cast<scr_string_t>(SL_GetString((std::string(model->name) + "_lod0").data()));
		}
	}
}
