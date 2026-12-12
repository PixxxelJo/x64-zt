#pragma once
#include "../include.hpp"

namespace zonetool::iw5::converter::iw7
{
	namespace gfxworld
	{
		struct proxy_mesh
		{
			std::vector<float> vertices;
			std::vector<unsigned short> indices;

			unsigned short add_vertex(const float* point)
			{
				this->vertices.insert(this->vertices.end(), {point[0], point[1], point[2]});
				return static_cast<unsigned short>(this->vertices.size() / 3 - 1);
			}

			void add_triangle(const unsigned short a, const unsigned short b, const unsigned short c)
			{
				this->indices.insert(this->indices.end(), {a, c, b}); // reversed winding, inward normals
			}
		};

		struct plane_triangle
		{
			float normal[3];
			float distance;
			float mins[3];
			float maxs[3];
		};

		struct sight_brush
		{
			std::vector<std::array<float, 4>> planes;
			float mins[3];
			float maxs[3];
		};

		struct sight_triangle
		{
			float verts[3][3];
			float mins[3];
			float maxs[3];
		};

		struct world_sight
		{
			float bounds_min[3];
			float bounds_max[3];
			std::vector<sight_brush> brushes;
			std::vector<sight_triangle> triangles;
			std::unordered_map<std::uint64_t, std::vector<unsigned int>> brush_buckets;
			std::unordered_map<std::uint64_t, std::vector<unsigned int>> triangle_buckets;
		};

		zonetool::iw7::GfxWorld* convert(zonetool::iw5::GfxWorld* asset, zonetool::iw5::clipMap_t* clipmap, utils::memory::allocator& allocator);
		void dump(zonetool::iw5::GfxWorld* asset, zonetool::iw5::clipMap_t* clipmap);
		std::vector<std::string> find_coplanar_alpha_test_materials(zonetool::iw5::GfxWorld* asset);
	}
}
