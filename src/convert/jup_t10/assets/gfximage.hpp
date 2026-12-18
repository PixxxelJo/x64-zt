#pragma once

namespace zonetool::jup::converter::t10::gfximage
{
	using stream_reader = std::function<std::optional<std::string>(std::uint64_t key)>;

	std::optional<zonetool::t10::GfxPixelFormat> convert_format(unsigned char format);
	void trim_to_present_streams(zonetool::t10::GfxImage& image, const std::string& name, const stream_reader& read);
	void dump(GfxImage* asset);
	bool is_dumped(std::uint64_t name);
	void reset();
}
