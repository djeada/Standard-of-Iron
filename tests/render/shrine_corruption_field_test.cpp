#include <QString>
#include <QVector3D>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <string>
#include <vector>

#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/remembered_world_props.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/ground/building_ground.h"
#include "render/ground/shrine_corruption_field.h"

namespace {

auto read_shader(const char* rel_path) -> std::string {
  std::ifstream in{std::filesystem::path(rel_path)};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

TEST(ShrineCorruptionFieldTest,
     UnseenShrineCorruptionAndPropsNeverLeakThroughFogOfWar) {
  constexpr int k_w = 48;
  constexpr int k_h = 48;
  constexpr float k_tile = 1.0F;

  Game::Map::VisibilityService vis;
  vis.initialize(k_w, k_h, k_tile);

  Engine::Core::World world;
  auto* scout = world.create_entity();
  auto* unit = scout->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->health = 100;
  unit->max_health = 100;
  unit->vision_range = 8.0F;
  auto* scout_tr =
      scout->add_component<Engine::Core::TransformComponent>(-16.0F, 0.0F, -16.0F);
  vis.compute_immediate(world, 1);

  ASSERT_TRUE(vis.is_visible_world(-16.0F, -16.0F));
  ASSERT_FALSE(vis.is_visible_world(12.0F, 12.0F));

  std::vector<Render::Ground::ShrineCorruptionCircle> circles{
      {.x = 12.0F, .z = 12.0F, .radius = 10.0F, .seed = 77U}};
  std::vector<Render::Ground::ShrinePulseWave> pulses;
  std::vector<float> perceived;

  (void)Render::Ground::update_perceived_corruption_grid(
      k_w, k_h, k_tile, circles, pulses, &vis, true, perceived);

  const auto cell_at = [&](float wx, float wz) -> float {
    const int gx = static_cast<int>(std::lround(wx + (k_w * 0.5F - 0.5F)));
    const int gz = static_cast<int>(std::lround(wz + (k_h * 0.5F - 0.5F)));
    return perceived[static_cast<std::size_t>(gz) * k_w + static_cast<std::size_t>(gx)];
  };

  EXPECT_FLOAT_EQ(cell_at(12.0F, 12.0F), 0.0F)
      << "shrine corruption in unseen fog must NOT leak into perceived ground";

  Game::Map::RememberedWorldProps remembered;
  const auto pos_of = [](const Game::Map::WorldProp& p) {
    return QVector3D(p.x, 0.0F, p.z);
  };
  std::vector<Game::Map::WorldProp> live_props;
  auto snap0 = vis.snapshot_ptr();
  (void)remembered.sync(live_props, 1U, 1U, snap0.get(), pos_of);

  Game::Map::WorldProp new_shrine;
  new_shrine.id = 500U;
  new_shrine.type = Game::Map::WorldProp::Type::MagicShrine;
  new_shrine.x = 12.0F;
  new_shrine.z = 12.0F;
  live_props.push_back(new_shrine);
  (void)remembered.sync(live_props, 2U, 1U, snap0.get(), pos_of);
  EXPECT_TRUE(remembered.props().empty())
      << "a barracks converted into a MagicShrine behind fog must stay hidden";

  scout_tr->position.x = 12.0F;
  scout_tr->position.z = 12.0F;
  vis.compute_immediate(world, 1);
  ASSERT_TRUE(vis.is_visible_world(12.0F, 12.0F));
  auto snap1 = vis.snapshot_ptr();

  (void)Render::Ground::update_perceived_corruption_grid(
      k_w, k_h, k_tile, circles, pulses, &vis, true, perceived);
  EXPECT_GT(cell_at(12.0F, 12.0F), 0.85F)
      << "once scouted into direct vision, desecrated ground is revealed";

  (void)remembered.sync(live_props, 2U, 1U, snap1.get(), pos_of);
  EXPECT_EQ(remembered.props().size(), 1U);

  scout_tr->position.x = -16.0F;
  scout_tr->position.z = -16.0F;
  vis.compute_immediate(world, 1);
  ASSERT_FALSE(vis.is_visible_world(12.0F, 12.0F));
  ASSERT_TRUE(vis.is_explored_world(12.0F, 12.0F));
  auto snap2 = vis.snapshot_ptr();

  live_props.clear();
  circles.clear();
  (void)remembered.sync(live_props, 3U, 1U, snap2.get(), pos_of);
  EXPECT_EQ(remembered.props().size(), 1U)
      << "a MagicShrine removed out of sight in explored fog stays remembered until "
         "scouted again";
  (void)Render::Ground::update_perceived_corruption_grid(
      k_w, k_h, k_tile, circles, pulses, &vis, true, perceived);
  EXPECT_GT(cell_at(12.0F, 12.0F), 0.85F)
      << "explored-but-fogged cells keep last-seen corruption rather than leaking "
         "unseen purification";
}

TEST(ShrineCorruptionFieldTest, ScoutedBridgeShowsBlightBeforeTheFirstRising) {
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  Game::Map::MapDefinition map;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QStringLiteral("assets/maps/map_sepulcher_bridge.json"), map, &error))
      << error.toStdString();
  ASSERT_TRUE(map.undead_zones.empty()) << "Only the mission raises waves here";
  session.terrain().initialize(map);
  const auto graveyards = Render::Ground::graveyard_blight(session.terrain());
  const auto [width, height, tile] = map.grid;
  auto& vis = session.visibility();
  vis.initialize(width, height, tile);
  vis.reveal_scouted_areas(map.scouted_areas);
  std::vector<float> perceived;
  const auto at = [&](int x, int z) {
    return perceived.at(static_cast<std::size_t>(z * width + x));
  };
  using Render::Ground::update_perceived_corruption_grid;
  (void)update_perceived_corruption_grid(
      width, height, tile, {}, {}, &vis, true, perceived, graveyards);
  EXPECT_EQ(vis.state_at(48, 32), Game::Map::VisibilityState::Explored);
  EXPECT_GT(at(48, 32), 0.9F);
  EXPECT_FLOAT_EQ(at(48, 47), 0.0F);
  EXPECT_EQ(vis.state_at(48, 4), Game::Map::VisibilityState::Explored);
  EXPECT_GT(at(48, 4), 0.9F) << "The portal approach is already scouted";
  EXPECT_EQ(vis.state_at(4, 4), Game::Map::VisibilityState::Unseen);
  EXPECT_FLOAT_EQ(at(4, 4), 0.0F) << "The unscouted corner must stay hidden";

  ASSERT_EQ(map.bridges.size(), 1U);
  const auto& south = map.bridges.front().end;
  const std::vector<Render::Ground::ShrineCorruptionCircle> hidden_shrine{
      {.x = south.x(), .z = south.z(), .radius = 7.0F}};
  EXPECT_EQ(vis.state_at(48, 47), Game::Map::VisibilityState::Explored);
  EXPECT_FALSE(update_perceived_corruption_grid(
      width, height, tile, hidden_shrine, {}, &vis, true, perceived, graveyards));
  EXPECT_FLOAT_EQ(at(48, 47), 0.0F) << "Scouting reveals no live shrine";

  vis.reveal_all();
  (void)update_perceived_corruption_grid(
      width, height, tile, {}, {}, &vis, true, perceived, graveyards);
  EXPECT_GT(at(48, 4), 0.9F);
  EXPECT_GT(at(4, 4), 0.9F) << "The western ossuary blights the corner too";
  for (int x = 0; x < width; ++x) {
    EXPECT_GT(at(x, 30), 0.8F) << "north bank x=" << x;
    EXPECT_FLOAT_EQ(at(x, 48), 0.0F) << "south bank x=" << x;
  }
}

TEST(ShrineCorruptionFieldTest, TombsOnTheWatchCanStillBePurified) {
  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope(session);
  Game::Map::MapDefinition map;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QStringLiteral("assets/maps/map_iron_sepulcher_watch.json"), map, &error))
      << error.toStdString();
  session.terrain().initialize(map);
  EXPECT_TRUE(Render::Ground::graveyard_blight(session.terrain()).empty());
}

TEST(ShrineCorruptionFieldTest, CapturedAltarGoesDarkOnTheVictoryFrame) {
  const std::vector<Render::Ground::ShrinePulseWave> pulses{
      {.x = 0.0F, .z = 0.0F, .radius = 12.0F, .progress = 0.0F, .purifying = true}};
  using Render::Ground::evaluate_live_shrine_corruption;
  EXPECT_FLOAT_EQ(evaluate_live_shrine_corruption(0.0F, 0.0F, {}, pulses), 0.0F);
  EXPECT_FLOAT_EQ(evaluate_live_shrine_corruption(2.0F, 0.0F, {}, pulses), 0.0F);
  EXPECT_GT(evaluate_live_shrine_corruption(6.0F, 0.0F, {}, pulses), 0.9F);
}

TEST(ShrineCorruptionFieldTest,
     PurificationWaveHealsFromCenterOutwardWhileRespectingOverlappingShrine) {
  std::vector<Render::Ground::ShrineCorruptionCircle> active{
      {.x = 12.0F, .z = 0.0F, .radius = 10.0F, .seed = 11U}};
  std::vector<Render::Ground::ShrinePulseWave> pulses{{.x = 0.0F,
                                                       .y = 0.0F,
                                                       .z = 0.0F,
                                                       .radius = 12.0F,
                                                       .progress = 0.5F,
                                                       .purifying = true,
                                                       .seed = 22U}};

  const float healed_center =
      Render::Ground::evaluate_live_shrine_corruption(-2.0F, 0.0F, active, pulses);
  const float outer_ahead_of_wave =
      Render::Ground::evaluate_live_shrine_corruption(-9.0F, 0.0F, active, pulses);
  const float overlapped_neighbor =
      Render::Ground::evaluate_live_shrine_corruption(7.0F, 0.0F, active, pulses);

  EXPECT_LT(healed_center, 0.05F)
      << "ground inside the expanding purification wave heals back to 0";
  EXPECT_GT(outer_ahead_of_wave, 0.45F)
      << "ground outside the expanding wave has not yet been reached by the pulse";
  EXPECT_GT(overlapped_neighbor, 0.80F)
      << "ground still covered by an overlapping active shrine remains corrupted";
}

TEST(ShrineCorruptionFieldTest, TerrainAndFloraShadersSampleShrineCorruption) {
  for (const char* shader_path : {"assets/shaders/terrain_chunk.frag",
                                  "assets/shaders/grass_instanced.vert",
                                  "assets/shaders/plant_instanced.frag",
                                  "assets/shaders/pine_instanced.vert",
                                  "assets/shaders/olive_instanced.vert",
                                  "assets/shaders/palm_instanced.vert"}) {
    const std::string src = read_shader(shader_path);
    EXPECT_NE(src.find("sample_shrine_corruption"), std::string::npos) << shader_path;
  }
}

} // namespace
