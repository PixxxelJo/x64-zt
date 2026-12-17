#pragma once

namespace zonetool::h1
{
	namespace converter::iw7
	{
		namespace clip_map
		{
			struct scriptable_flicker
			{
				std::string targetname;
				std::string model_on;
				std::string model_off;
				float delay_on_min = 0.5f;
				float delay_on_max = 3.0f;
				float delay_off_min = 0.05f;
				float delay_off_max = 0.25f;
			};

			zonetool::iw7::clipMap_t* convert(clipMap_t* asset, utils::memory::allocator& allocator);
			void dump(clipMap_t* asset);
			const std::vector<std::string>& scriptable_anims();
			const std::vector<scriptable_flicker>& scriptable_flickers();
			void clear_scriptable_anims();
		}
	}
}
