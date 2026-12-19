#pragma once

namespace zonetool::h1
{
	namespace converter::iw7
	{
		namespace clip_map
		{
			struct scriptable_state_change
			{
				unsigned int target;
				unsigned int delay_min;
				unsigned int delay_max;
				bool operator==(const scriptable_state_change&) const = default;
			};

			struct scriptable_state
			{
				std::string model;
				bool has_light;
				float light_scale_min;
				float light_scale_max;
				unsigned int transition_min;
				unsigned int transition_max;
				bool transition_until_change;
				std::vector<scriptable_state_change> changes;
				bool operator==(const scriptable_state&) const = default;
			};

			struct scriptable_flicker
			{
				std::string targetname;
				std::vector<scriptable_state> states;
			};

			zonetool::iw7::clipMap_t* convert(clipMap_t* asset, utils::memory::allocator& allocator);
			void dump(clipMap_t* asset);
			const std::vector<std::string>& scriptable_anims();
			const std::vector<scriptable_flicker>& scriptable_flickers();
			std::optional<unsigned int> first_scriptable_light(const clipMap_t* asset, unsigned int light_count);
			void clear_scriptable_anims();
		}
	}
}
