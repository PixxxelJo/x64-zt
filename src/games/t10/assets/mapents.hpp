#pragma once
#include "../t10.hpp"

namespace zonetool::t10
{
	template <typename Walk>
	void walk_map_triggers(Walk walk, MapTriggers& triggers)
	{
		if (const auto models = walk.array(triggers.models, triggers.count, 7))
		{
			for (auto i = 0u; i < triggers.count; i++)
			{
				walk.asset(ASSET_TYPE_PHYSICSASSET, models[i].physicsAsset);
			}
		}

		walk.array(triggers.hulls, triggers.hullCount, 3);
		walk.array(triggers.slabs, triggers.slabCount, 3);
		walk.array(triggers.windings, triggers.windingCount, 3);
		walk.array(triggers.windingPoints, triggers.windingPointCount, 3);
	}

	class map_fx_objects : public walked_asset<map_fx_objects, MapFxObjects, ASSET_TYPE_MAP_FX_OBJECTS>
	{
	public:
		static constexpr auto folder = "mapfxobjects";
		static constexpr auto extension = ".mapfxobjectsb";

		template <typename Walk>
		static void walk(Walk walk, MapFxObjects& asset);
	};

	class map_game_objects : public walked_asset<map_game_objects, MapGameObjects, ASSET_TYPE_MAP_GAME_OBJECTS>
	{
	public:
		static constexpr auto folder = "mapgameobjects";
		static constexpr auto extension = ".mapgameobjectsb";

		template <typename Walk>
		static void walk(Walk walk, MapGameObjects& asset);
	};

	extern template class walked_asset<map_fx_objects, MapFxObjects, ASSET_TYPE_MAP_FX_OBJECTS>;
	extern template class walked_asset<map_game_objects, MapGameObjects, ASSET_TYPE_MAP_GAME_OBJECTS>;

	class map_ents : public asset_interface
	{
	private:
		std::string name_;
		MapEnts* asset_ = nullptr;
		script_string_map script_strings_;

	public:
		MapEnts* parse(const std::string& name, zone_memory* mem);

		void init(const std::string& name, zone_memory* mem) override;
		void prepare(zone_buffer* buf, zone_memory* mem) override;
		void load_depending(zone_base* zone) override;

		void* pointer() override { return asset_; }
		bool referenced() override { return name_.starts_with(","); }
		std::string name() override;
		std::int32_t type() override;
		static void read(zone_reader& reader, MapEnts* asset);
		void write(zone_base* zone, zone_buffer* buffer) override;

		static void dump(MapEnts* asset);
	};

	class map_ents_tr_zone : public asset_interface
	{
	private:
		std::string name_;
		MapEntsTrZone* asset_ = nullptr;

	public:
		MapEntsTrZone* parse(const std::string& name, zone_memory* mem);

		void init(const std::string& name, zone_memory* mem) override;
		void load_depending(zone_base* zone) override;

		void* pointer() override { return asset_; }
		bool referenced() override { return name_.starts_with(","); }
		std::string name() override;
		std::int32_t type() override;
		static void read(zone_reader& reader, MapEntsTrZone* asset);
		void write(zone_base* zone, zone_buffer* buffer) override;

		static void dump(MapEntsTrZone* asset);
	};
}
