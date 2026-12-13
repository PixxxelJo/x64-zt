#pragma once

namespace zonetool::reference_zone
{
	inline std::optional<std::string> name(const std::string& zone_name)
	{
		if (zone_name.starts_with("techsets_"))
		{
			return {};
		}

		return "techsets_" + zone_name;
	}

	template <typename Zone, typename Find, typename Load>
	void load(std::vector<std::unique_ptr<Zone>>& zones, const std::string& zone_name, Find&& find, Load&& load_zone)
	{
		const auto reference = name(zone_name);
		if (!reference || std::ranges::any_of(zones, [&](const auto& zone) { return zone->name == *reference; }))
		{
			return;
		}

		const auto path = find(*reference);
		if (!path)
		{
			return;
		}

		ZONETOOL_INFO("Loading reference zone \"%s\"...", reference->data());
		zones.emplace_back(load_zone(*path));
	}

	template <typename Zone, typename Dump>
	void dump(const Zone& zone, const std::vector<std::unique_ptr<Zone>>& zones, Dump&& dump_asset)
	{
		const auto reference = name(zone.name);
		if (!reference)
		{
			return;
		}

		const auto owner = std::ranges::find_if(zones, [&](const auto& loaded) { return loaded->name == *reference; });
		if (owner == zones.end())
		{
			return;
		}

		std::unordered_set<const void*> owned;
		for (const auto& asset : (*owner)->assets)
		{
			if (!asset.referenced)
			{
				owned.insert(asset.header);
			}
		}

		std::size_t count = 0;
		for (const auto& asset : zone.assets)
		{
			if (asset.referenced && owned.contains(asset.header))
			{
				dump_asset(asset);
				count++;
			}
		}

		if (count)
		{
			ZONETOOL_INFO("Dumped %zu assets of reference zone \"%s\"", count, reference->data());
		}
	}
}
