#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "havok_builder.hpp"

namespace zonetool::iw7
{
	struct MapTriggers;

	namespace clip_collision
	{
		using havok_triangle = havok::builder::triangle;

		struct plane
		{
			float normal[3];
			float dist;
		};

		struct bounds
		{
			float mid_point[3];
			float half_size[3];
		};

		struct convex_face
		{
			float plane[4];
			std::vector<unsigned char> indices;
		};

		struct convex_hull
		{
			std::vector<std::array<float, 3>> verts;
			std::vector<convex_face> faces;
		};

		struct havok_convex
		{
			std::vector<std::array<float, 3>> verts;
			unsigned short surface_tag;
			int contents;
			unsigned int material_crc;
			std::uint64_t user_data;
			std::vector<convex_face> faces;
		};

		struct world_collision
		{
			std::vector<havok_triangle> triangles;
			std::vector<havok_convex> convexes;
			std::size_t trisoup_count = 0;
		};

		struct brush_model
		{
			unsigned int index = 0;
			int contents = 0;
			unsigned int material_crc = 0x1AB7BC33u;
			std::uint64_t surface_flags = 0;
			std::vector<convex_hull> hulls;
		};

		struct source_material
		{
			std::string name;
			int source_surface_flags;
			int contents;
			std::uint32_t surface_flags;
		};

		struct source_brush_side
		{
			plane plane;
			unsigned short material;
		};

		struct source_brush
		{
			std::vector<source_brush_side> sides;
			unsigned short axial_material[2][3];
			bounds bounds;
			int contents;
			unsigned short glass_piece_index = 0;
		};

		struct source_leafbrush_node
		{
			int leaf_brush_count;
			const unsigned short* brushes;
			int child_offset[2];
		};

		struct source_aabb_tree
		{
			unsigned short material;
			unsigned short child_count;
			int first_child_or_partition;
		};

		struct source_partition
		{
			int tri_count;
			int first_tri;
			int first_vert_segment;
		};

		struct source_cmodel
		{
			bounds leaf_bounds;
			clip_collision::bounds bounds;
			float radius;
			int leaf_brush_node;
			unsigned int first_coll_aabb;
			unsigned int coll_aabb_count;
			int brush_contents;
		};

		struct source
		{
			std::string name;
			std::vector<source_material> materials;
			std::vector<source_brush> brushes;
			std::vector<source_leafbrush_node> leafbrush_nodes;
			std::vector<source_aabb_tree> aabb_trees;
			std::vector<source_partition> partitions;
			std::vector<std::array<float, 3>> verts;
			std::vector<unsigned short> tri_indices;
			std::vector<source_cmodel> cmodels;
			unsigned int static_model_count;
			unsigned int trigger_model_count;
		};

		unsigned int material_crc(std::uint32_t iw7_surface_flags);

		bool add_plane(std::vector<plane>& planes, const plane& p);
		void add_box_planes(std::vector<plane>& planes, const float* mid_point, const float* half_size);
		bool build_convex_hull(const std::vector<plane>& planes, convex_hull& out);

		std::vector<havok_triangle> extract(const source& clip, float scale_override = 0.0f);
		world_collision extract_world(const source& clip);
		std::vector<brush_model> extract_brush_models(const source& clip);
		std::vector<convex_hull> extract_trigger_hulls(const MapTriggers& triggers, unsigned int model);

		bool obj_dump_enabled();
		std::string obj_dump_path(const char* asset_name, const char* suffix);

		void write_triangles_obj(const std::string& path,
			const std::vector<havok_triangle>& triangles, std::size_t trisoup_count,
			const std::vector<havok_convex>& convexes = {});

		struct hull_group
		{
			std::string name;
			std::vector<convex_hull> hulls;
		};

		void write_hulls_obj(const std::string& path, const std::vector<hull_group>& groups, float scale);
		void write_blob(const std::string& path, const std::uint8_t* data, std::size_t size);
	}
}
