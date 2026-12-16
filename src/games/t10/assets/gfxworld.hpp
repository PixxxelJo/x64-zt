#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class gfx_world : public asset_interface
	{
	private:
		std::string name_;
		GfxWorld* asset_ = nullptr;

	public:
		GfxWorld* parse(const std::string& name, zone_memory* mem);

		void init(const std::string& name, zone_memory* mem) override;
		void load_depending(zone_base* zone) override;

		void* pointer() override { return asset_; }
		bool referenced() override { return name_.starts_with(","); }
		std::string name() override;
		std::int32_t type() override;
		static void read(zone_reader& reader, GfxWorld* asset);
		void write(zone_base* zone, zone_buffer* buffer) override;

		static void dump(GfxWorld* asset);
	};

	class ground_deformation_vis : public walked_asset<ground_deformation_vis, GroundDeformationVis, ASSET_TYPE_GROUNDDEFORMATIONVIS>
	{
	public:
		static constexpr auto folder = "grounddeformationvis";
		static constexpr auto extension = ".grounddeformationvisb";

		template <typename Walk>
		static void walk(Walk walk, GroundDeformationVis& asset);
	};

	extern template class walked_asset<ground_deformation_vis, GroundDeformationVis, ASSET_TYPE_GROUNDDEFORMATIONVIS>;
}
