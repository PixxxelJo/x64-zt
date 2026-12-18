#include <std_include.hpp>

#include "../include.hpp"
#include "gfximage.hpp"

#include <formats/xpak.hpp>
#include <jup/xpak.hpp>
#include <utils/io.hpp>

namespace zonetool::jup::converter::t10::gfximage
{
	namespace target = zonetool::t10;

	std::optional<target::GfxPixelFormat> convert_format(const unsigned char format)
	{
		switch (format)
		{
		case GFX_PF_INVALID: return target::GFX_PF_INVALID;
		case GFX_PF_R8: return target::GFX_PF_R8;
		case GFX_PF_A8: return target::GFX_PF_A8;
		case GFX_PF_L8: return target::GFX_PF_L8;
		case GFX_PF_R8G8: return target::GFX_PF_R8G8;
		case GFX_PF_L8A8: return target::GFX_PF_L8A8;
		case GFX_PF_R8G8B8A8: return target::GFX_PF_R8G8B8A8;
		case GFX_PF_R8G8B8A8_SRGB: return target::GFX_PF_R8G8B8A8_SRGB;
		case GFX_PF_R8_SNORM: return target::GFX_PF_R8_SNORM;
		case GFX_PF_R8G8_SNORM: return target::GFX_PF_R8G8_SNORM;
		case GFX_PF_R16: return target::GFX_PF_R16;
		case GFX_PF_R16G16: return target::GFX_PF_R16G16;
		case GFX_PF_R16G16B16A16: return target::GFX_PF_R16G16B16A16;
		case GFX_PF_R16_SNORM: return target::GFX_PF_R16_SNORM;
		case GFX_PF_R16G16_SNORM: return target::GFX_PF_R16G16_SNORM;
		case GFX_PF_R16G16B16A16_SNORM: return target::GFX_PF_R16G16B16A16_SNORM;
		case GFX_PF_R16F: return target::GFX_PF_R16F;
		case GFX_PF_R16G16F: return target::GFX_PF_R16G16F;
		case GFX_PF_R16G16B16A16F: return target::GFX_PF_R16G16B16A16F;
		case GFX_PF_R32F: return target::GFX_PF_R32F;
		case GFX_PF_R32G32F: return target::GFX_PF_R32G32F;
		case GFX_PF_R32G32B32A32F: return target::GFX_PF_R32G32B32A32F;
		case GFX_PF_R8_UINT: return target::GFX_PF_R8_UINT;
		case GFX_PF_R16_UINT: return target::GFX_PF_R16_UINT;
		case GFX_PF_R32_UINT: return target::GFX_PF_R32_UINT;
		case GFX_PF_R32G32_UINT: return target::GFX_PF_R32G32_UINT;
		case GFX_PF_R32G32B32A32_UINT: return target::GFX_PF_R32G32B32A32_UINT;
		case GFX_PF_R10G10B10A2_UINT: return target::GFX_PF_R10G10B10A2_UINT;
		case GFX_PF_R5G6B5: return target::GFX_PF_R5G6B5;
		case GFX_PF_R4G4B4A4: return target::GFX_PF_R4G4B4A4;
		case GFX_PF_R10G10B10A2: return target::GFX_PF_R10G10B10A2;
		case GFX_PF_R9G9B9E5_SHAREDEXP: return target::GFX_PF_R9G9B9E5_SHAREDEXP;
		case GFX_PF_R11G11B10F: return target::GFX_PF_R11G11B10F;
		case GFX_PF_BC1: return target::GFX_PF_BC1;
		case GFX_PF_BC1_SRGB: return target::GFX_PF_BC1_SRGB;
		case GFX_PF_BC2: return target::GFX_PF_BC2;
		case GFX_PF_BC2_SRGB: return target::GFX_PF_BC2_SRGB;
		case GFX_PF_BC3: return target::GFX_PF_BC3;
		case GFX_PF_BC3_SRGB: return target::GFX_PF_BC3_SRGB;
		case GFX_PF_BC4: return target::GFX_PF_BC4;
		case GFX_PF_BC5: return target::GFX_PF_BC5;
		case GFX_PF_BC5S: return target::GFX_PF_BC5S;
		case GFX_PF_BC6H: return target::GFX_PF_BC6H;
		case GFX_PF_BC6HS: return target::GFX_PF_BC6HS;
		case GFX_PF_BC7: return target::GFX_PF_BC7;
		case GFX_PF_BC7_SRGB: return target::GFX_PF_BC7_SRGB;
		case GFX_PF_R8G8B8A8_SNORM: return target::GFX_PF_R8G8B8A8_SNORM;
		default: return {};
		}
	}

	namespace
	{
		std::unordered_set<std::uint64_t> dumped_images;

		bool write_stream_part(const std::uint64_t key, const stream_reader& read)
		{
			const auto path = filesystem::get_dump_path() + zonetool::xpak::get_entry_name(key);
			if (std::filesystem::exists(path))
			{
				return true;
			}

			const auto data = read(key);
			if (!data)
			{
				return false;
			}

			if (!utils::io::write_file(path, *data))
			{
				ZONETOOL_WARNING("Cannot write \"%s\"", path.data());
			}

			return true;
		}
	}

	void trim_to_present_streams(target::GfxImage& image, const std::string& name, const stream_reader& read)
	{
		const auto part_count = static_cast<unsigned int>(image.streamedPartCount & 0xF);
		auto present = 0u;
		while (present < part_count && image.streams[present].key && write_stream_part(image.streams[present].key, read))
		{
			present++;
		}

		if (present == part_count)
		{
			return;
		}

		if (!present)
		{
			ZONETOOL_WARNING("image \"%s\": no stream part is on disk", name.data());
			return;
		}

		const auto& last = image.streams[present - 1];
		ZONETOOL_WARNING("image \"%s\": %u of %u stream parts are on disk, the image is reduced to %ux%u", name.data(), present, part_count,
			static_cast<unsigned int>(last.width), static_cast<unsigned int>(last.height));
		image.width = static_cast<unsigned short>(last.width);
		image.height = static_cast<unsigned short>(last.height);
		image.totalSize = static_cast<unsigned int>(last.pixelSize);
		image.levelCount = static_cast<unsigned char>(last.levelCount);
		image.streamedPartCount = static_cast<unsigned char>((image.streamedPartCount & 0xF0) | present);
	}

	void dump(GfxImage* asset)
	{
		const auto name = get_asset_name(ASSET_TYPE_IMAGE, asset);
		const auto format = convert_format(asset->format);
		if (!format)
		{
			ZONETOOL_WARNING("image \"%s\": pixel format %u has no T10 format", name.data(), asset->format);
			return;
		}

		static_assert(sizeof(target::GfxImage) == sizeof(GfxImage));
		target::GfxImage converted;
		std::memcpy(&converted, asset, sizeof(converted));
		converted.format = static_cast<unsigned char>(*format);

		if ((asset->flags & IMG_FLAG_STREAMED) && asset->streams)
		{
			trim_to_present_streams(converted, name, zonetool::jup::xpak::read);
		}

		target::gfx_image::dump(&converted);
		dumped_images.emplace(asset->name.value & 0x7FFFFFFFFFFFFFFFull);
		add_csv_row(target::type_to_string(target::ASSET_TYPE_IMAGE), target::get_asset_name(target::ASSET_TYPE_IMAGE, &converted));
	}

	bool is_dumped(const std::uint64_t name)
	{
		return dumped_images.contains(name & 0x7FFFFFFFFFFFFFFFull);
	}

	void reset()
	{
		dumped_images.clear();
	}
}
