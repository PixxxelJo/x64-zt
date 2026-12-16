#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class rawfile : public asset_interface
	{
	private:
		std::string name_;
		RawFile* asset_ = nullptr;

	public:
		RawFile* parse(const std::string& name, zone_memory* mem);

		void init(const std::string& name, zone_memory* mem) override;
		void prepare(zone_buffer* buf, zone_memory* mem) override;
		void load_depending(zone_base* zone) override;

		void* pointer() override { return asset_; }
		bool referenced() override { return name_.starts_with(","); }
		std::string name() override;
		std::int32_t type() override;
		static void read(zone_reader& reader, RawFile* asset);
		void write(zone_base* zone, zone_buffer* buffer) override;

		static void dump(RawFile* asset);
	};

	template <typename Walk>
	void walk_bundle_data(Walk walk, ScriptBundleData& data);

	template <typename Walk>
	void walk_bundle_string(Walk walk, ScriptBundleString*& field)
	{
		if (const auto string = walk.keyed(field, 1, 7))
		{
			walk.keyed_string(string->value);
		}
	}

	template <typename Walk>
	void walk_bundle_value(Walk walk, ScriptBundleValue& value);

	template <typename Walk>
	void walk_bundle_values(Walk walk, ScriptBundleValue*& field, const unsigned int count)
	{
		if (const auto values = walk.keyed(field, count, 7))
		{
			for (auto i = 0u; i < count; i++)
			{
				walk_bundle_value(walk, values[i]);
			}
		}
	}

	template <typename Walk>
	void walk_bundle_value(Walk walk, ScriptBundleValue& value)
	{
		switch (value.type) // sub_289B990
		{
		case SCRIPT_BUNDLE_VALUE_STRING:
			walk_bundle_string(walk, value.data.string);
			break;
		case SCRIPT_BUNDLE_VALUE_OBJECT:
		case SCRIPT_BUNDLE_VALUE_ARRAY:
			if (const auto object = walk.keyed(value.data.object, 1, 7))
			{
				walk_bundle_data(walk, *object);
			}
			break;
		case SCRIPT_BUNDLE_VALUE_UNKNOWN8:
			if (const auto data = walk.keyed(value.data.unknown8, 1, 7)) // sub_289BCC0
			{
				walk_bundle_values(walk, data->values, data->valueCount);

				if (const auto groups = walk.keyed(data->groups, data->groupCount, 7))
				{
					for (auto i = 0u; i < data->groupCount; i++)
					{
						if (const auto entries = walk.keyed(groups[i].entries, groups[i].entryCount, 7)) // sub_289B120
						{
							for (auto j = 0u; j < groups[i].entryCount; j++)
							{
								auto& entry = entries[j];
								walk_bundle_values(walk, entry.values, entry.valueCount);
								walk.keyed(entry.keys, entry.keyCount, 7);
								walk.keyed(entry.unknown0, entry.unknown0Count, 3);
								walk_bundle_value(walk, entry.value);
							}
						}
					}
				}
			}
			break;
		case SCRIPT_BUNDLE_VALUE_UNKNOWN9:
		case SCRIPT_BUNDLE_VALUE_UNKNOWN18:
			if (const auto data = walk.array(value.data.unknown9, 1, 7))
			{
				walk_bundle_string(walk, data->string);
			}
			break;
		case SCRIPT_BUNDLE_VALUE_UNKNOWN10:
			if (const auto data = walk.keyed(value.data.unknown10, 1, 7))
			{
				walk_bundle_string(walk, data->string);
			}
			break;
		default:
			break;
		}
	}

	template <typename Walk>
	void walk_bundle_data(Walk walk, ScriptBundleData& data)
	{
		walk.keyed(data.keys, data.count, 7); // sub_289B350
		walk.keyed(data.unknown8, data.count, 7);
		walk_bundle_values(walk, data.values, data.count);
	}

	class script_bundle : public walked_asset<script_bundle, ScriptBundle, ASSET_TYPE_SCRIPT_BUNDLE>
	{
	public:
		static constexpr auto folder = "scriptbundle";
		static constexpr auto extension = ".scriptbundleb";

		template <typename Walk>
		static void walk(Walk walk, ScriptBundle& asset);
	};

	extern template class walked_asset<script_bundle, ScriptBundle, ASSET_TYPE_SCRIPT_BUNDLE>;

	class ai_type : public walked_asset<ai_type, AIType, ASSET_TYPE_AITYPE>
	{
	public:
		static constexpr auto folder = "aitype";
		static constexpr auto extension = ".aitypeb";

		template <typename Walk>
		static void walk(Walk walk, AIType& asset);
	};

	extern template class walked_asset<ai_type, AIType, ASSET_TYPE_AITYPE>;
}
