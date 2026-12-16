#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	class animset : public walked_asset<animset, Animset, ASSET_TYPE_AI_ANIM_SET>
	{
	public:
		static constexpr auto folder = "animset";
		static constexpr auto extension = ".animsetb";

		template <typename Walk>
		static void walk(Walk walk, Animset& asset);
	};

	class ai_asm : public walked_asset<ai_asm, ASM, ASSET_TYPE_AI_ASM>
	{
	public:
		static constexpr auto folder = "aiasm";
		static constexpr auto extension = ".aiasmb";

		template <typename Walk>
		static void walk(Walk walk, ASM& asset);
	};

	class ai_anim_settings : public walked_asset<ai_anim_settings, AIAnimSettings, ASSET_TYPE_AIANIMSETTINGS>
	{
	public:
		static constexpr auto folder = "aianimsettings";
		static constexpr auto extension = ".aianimsettingsb";

		template <typename Walk>
		static void walk(Walk walk, AIAnimSettings& asset);
	};

	extern template class walked_asset<animset, Animset, ASSET_TYPE_AI_ANIM_SET>;
	extern template class walked_asset<ai_anim_settings, AIAnimSettings, ASSET_TYPE_AIANIMSETTINGS>;
	extern template class walked_asset<ai_asm, ASM, ASSET_TYPE_AI_ASM>;
}
