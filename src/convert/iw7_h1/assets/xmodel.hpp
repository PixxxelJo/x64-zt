#pragma once

namespace zonetool::iw7::converter::h1::xmodel
{
	void dump(XModel* asset);
	void dump_used(const std::string& name);
	bool is_dumped(const std::string& name);
	void dump_reticle(const std::string& name, scr_string_t bone_name, const std::string& material, float half_size, float lod_dist);
}
