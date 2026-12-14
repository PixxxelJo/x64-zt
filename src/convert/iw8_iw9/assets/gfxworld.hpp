#pragma once

namespace zonetool::iw8::converter::iw9::gfxworld
{
	struct zone_vertex_block
	{
		bool valid;
		unsigned int vertex_count;
		float origin[3];
		float scale;
		unsigned int xyz_offset;
		unsigned int tangent_frame_offset;
		unsigned int lmap_coord_offset;
		unsigned int color_offset;
		unsigned int tex_coord_offset;
		unsigned int normal_transform_offset[3];
	};

	struct zone_geometry
	{
		std::vector<char> data;
		std::vector<unsigned short> indices;
		std::vector<zone_vertex_block> blocks;
		std::vector<zonetool::iw9::GfxWorldTriCluster> clusters;
		std::vector<unsigned int> base_indices;
		std::vector<unsigned int> first_clusters;
	};

	struct terrain_surfaces
	{
		unsigned int first;
		unsigned int count;
	};

	struct surface_order
	{
		std::vector<unsigned int> source_index;
		std::vector<unsigned int> target_index;
		unsigned int trans_begin;
	};

	std::optional<float> find_sea_level(const GfxWorld* asset);
	zonetool::iw9::GfxWorld* convert(const GfxWorld* asset, utils::memory::allocator& allocator);
	void dump(GfxWorld* asset);
}

namespace zonetool::iw8::converter::iw9::gfxworldtransientzone
{
	zonetool::iw9::GfxWorldTransientZone* convert(const GfxWorldTransientZone* asset, utils::memory::allocator& allocator);
	void dump(GfxWorldTransientZone* asset);
}
