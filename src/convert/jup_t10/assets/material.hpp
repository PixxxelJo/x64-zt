#pragma once

namespace zonetool::jup::converter::t10::material
{
	unsigned int convert_contents(unsigned int contents);
	void dump(Material* asset);
	void dump_missing_jup_images();
	void dump_minimap_alias(const std::string& zone_name);
	void dump_donor_techsets(const std::string& zone_name);
	const zonetool::t10::GfxWorldWeatherVolumeLighting* stock_pbg_baseline();
	void register_donor_image(zonetool::t10::GfxImage* image);
	std::optional<std::vector<unsigned char>> load_jup_grading_clut_pixels(const std::string& clut_name);
}
