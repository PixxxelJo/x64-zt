#pragma once

namespace zonetool::jup::converter::t10::material
{
	unsigned int convert_contents(unsigned int contents);
	void dump(Material* asset);
	void dump_donor_techsets(const std::string& zone_name);
}
