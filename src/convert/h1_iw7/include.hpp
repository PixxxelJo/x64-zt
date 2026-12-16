#pragma once

#include "source_include.hpp"

#include <iw7/iw7.hpp>

namespace zonetool::h1::converter::iw7
{
	inline std::string_view source_techset_name(const Material* material)
	{
		if (!material || !material->techniqueSet || !material->techniqueSet->name)
		{
			return {};
		}

		const std::string_view name = material->techniqueSet->name;
		return name.ends_with("_s1") ? name.substr(0, name.size() - 3) : name; // s1_h1 postfix
	}
}
