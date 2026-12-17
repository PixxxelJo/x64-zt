#pragma once

namespace zonetool::jup::converter::t10::xmodel
{
	std::uint32_t bone_hash_32(std::string_view name);
	std::uint64_t bone_hash_64(std::string_view name);

	zonetool::t10::XModel* reference(const XModel* asset, utils::memory::allocator& allocator);
	zonetool::t10::XModel* convert(XModel* asset, utils::memory::allocator& allocator);
	void dump(XModel* asset);
}
