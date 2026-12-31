#include <array>
#include <ios>
#include <numbers>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/formation/traversal_layout_policy.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/unit_traversal_layout_system.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/navigation/wall_network_service.h"
#include "tests/headless/tight_gap_navigation/fixture.h"

namespace TestSupport::Navigation {

TEST_F(TightGapNavigationTest, AnArmyGoesThroughAGapTogetherWithoutReplanning) {

  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  std::vector<EntityID> army;
  for (int i = 0; i < 20; ++i) {
    const EntityID id = spawn(Game::Units::SpawnType::Spearman,
                              world_of(10 + (i / 9), k_gap_z - 4 + (i % 9)));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }
  std::vector<QVector3D> const targets(army.size(), world_of(36, k_gap_z));
  CommandService::move_units(m_session->world(), army, targets);

  std::map<EntityID, std::uint32_t> most_repaths;
  std::map<EntityID, double> stopped_seconds;
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 40.0; elapsed += step) {
    run_for(step);
    for (auto const id : army) {
      auto* entity = m_session->world().get_entity(id);
      auto const* facts =
          entity != nullptr
              ? entity->get_component<Engine::Core::MovementFactsComponent>()
              : nullptr;
      if (facts == nullptr) {
        continue;
      }
      most_repaths[id] = std::max(most_repaths[id], facts->progress.repath_count);
      if (facts->progress.state == Engine::Core::MovementOrderState::LocallyBlocked) {
        stopped_seconds[id] += step;
      }
    }
  }

  for (auto const id : army) {
    EXPECT_LE(most_repaths[id], 1U)
        << "unit " << id << " replanned " << most_repaths[id] << " times";
    EXPECT_LT(stopped_seconds[id], 1.0) << "unit " << id << " was held up at the gap";
    EXPECT_GT(position_of(id).x(), world_of(28, k_gap_z).x())
        << "unit " << id << " never got through the gap";
  }
}

TEST_F(TightGapNavigationTest, AnArmyFunnelsThroughAOneCellGap) {
  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  std::vector<EntityID> army;
  for (int i = 0; i < 20; ++i) {
    const int row = k_gap_z - 4 + (i % 9);
    const int column = 10 + (i / 9);
    const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(column, row));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  const int arrived = march_east(army, world_of(36, k_gap_z), 90.0);
  EXPECT_GE(arrived, static_cast<int>(army.size()))
      << arrived << " of " << army.size() << " made it through the gap";
}

TEST_F(FormationMovementRegressionTest,
       CompressionPublishesOneLayoutAndRestoresItsGaps) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  wall_off_column(24, 24);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(14, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const authored = Game::Systems::FormationCombat::resolve_layout(*entity);
  auto* transform = entity->get_component<TransformComponent>();
  auto const original_scale = transform->scale;
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  bool compressed = false;
  constexpr float k_wall_reach = 10.5F;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 20.0; elapsed += step) {
    run_for(step);
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(state, nullptr);
    ASSERT_NE(presentation, nullptr);
    compressed = compressed || state->lateral_scale < 1.0F;
    EXPECT_EQ(state->current_files, state->normal_files);
    EXPECT_GE(state->lateral_scale, state->minimum_lateral_scale);
    EXPECT_FLOAT_EQ(transform->scale.x, original_scale.x);
    EXPECT_FLOAT_EQ(transform->scale.z, original_scale.z);
    for (auto const& soldier : presentation->soldiers) {
      auto const* slot = state->slot_for(soldier.slot_index);
      ASSERT_NE(slot, nullptr);
      if (std::abs(position_of(id).x() - world_of(24, 24).x()) > k_wall_reach) {
        EXPECT_NEAR(soldier.local_x, slot->current_local_x, 1e-5F);
        EXPECT_NEAR(soldier.local_z, slot->current_local_z, 1e-5F);
      } else {
        // A man held up at the wall walks his own way round its end and
        // through the gap, and may stand this much further from the centre
        // than his slot while he does (1.0 m measured).
        EXPECT_LE(std::hypot(soldier.local_x, soldier.local_z),
                  std::hypot(slot->current_local_x, slot->current_local_z) + 1.2F);
        if (soldier.world_motion_valid) {
          auto const cell =
              pathfinder().world_to_grid(soldier.world_x, soldier.world_z);
          EXPECT_FALSE(cell.x == 24 && cell.y != 24)
              << "a soldier stands inside the wall at z " << soldier.world_z;
        }
      }
      EXPECT_EQ(soldier.row, slot->row);
      EXPECT_EQ(soldier.col, slot->col);
    }
    auto const current = Game::Systems::FormationCombat::resolve_layout(*entity);
    ASSERT_EQ(current.all_slots.size(), authored.all_slots.size());
    for (std::size_t index = 0; index < authored.all_slots.size(); ++index) {
      EXPECT_FLOAT_EQ(current.all_slots[index].local_x,
                      authored.all_slots[index].local_x);
      EXPECT_FLOAT_EQ(current.all_slots[index].local_z,
                      authored.all_slots[index].local_z);
    }
  }
  EXPECT_TRUE(compressed);
  EXPECT_GT(position_of(id).x(), world_of(34, 24).x());
  auto const* state =
      entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
  EXPECT_FALSE(state->active);
}

TEST_F(FormationMovementRegressionTest,
       ATroopMarchingAlongAWallKeepsEveryManOnItsOwnSide) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  constexpr int k_wall_z = 26;
  for (int grid_x = 4; grid_x <= 44; ++grid_x) {
    block_cell(grid_x, k_wall_z);
  }
  refresh_grid();
  float const wall_face = world_of(0, k_wall_z).z() - 0.5F;
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  ASSERT_GT(Game::Systems::FormationCombat::formation_lateral_half_extent(layout),
            wall_face - world_of(10, 24).z())
      << "the formation is too narrow to reach the wall; the test proves nothing";
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  float nearest = -100.0F;
  float longest_step = 0.0F;
  std::vector<QVector3D> last;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(presentation, nullptr);
    std::vector<QVector3D> now;
    for (auto const& soldier : presentation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      nearest = std::max(nearest, soldier.world_z - wall_face);
      now.emplace_back(soldier.world_x, 0.0F, soldier.world_z);
    }
    if (now.size() == last.size()) {
      for (std::size_t index = 0; index < now.size(); ++index) {
        longest_step = std::max(longest_step, (now[index] - last[index]).length());
      }
    }
    last = std::move(now);
  }
  EXPECT_GT(position_of(id).x(), world_of(36, 24).x()) << "the troop never arrived";
  EXPECT_LT(nearest, -0.15F) << "a soldier stood " << nearest
                             << " m past the wall face";
  EXPECT_LT(longest_step, 0.25F) << "a soldier jumped instead of walking";
}

TEST_F(FormationMovementRegressionTest, ATroopMarchingPastABoulderFlowsRoundIt) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.2F;
  auto const rock = world_of(24, 26);
  ASSERT_NE(m_session->terrain().add_world_prop_at_world(boulder, rock.x(), rock.z()),
            0U);
  refresh_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();
  ASSERT_TRUE(props->overlaps(rock.x(), rock.z(), 0.1F));

  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  float deepest = 0.0F;
  float furthest_astray = 0.0F;
  float longest_step = 0.0F;
  bool crossed = false;
  std::vector<QVector3D> last;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(presentation, nullptr);
    ASSERT_NE(state, nullptr);
    std::vector<QVector3D> now;
    for (auto const& soldier : presentation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      auto const* slot = state->slot_for(soldier.slot_index);
      ASSERT_NE(slot, nullptr);
      deepest = std::max(deepest,
                         props->overlap_depth(soldier.world_x, soldier.world_z, 0.2F));
      furthest_astray = std::max(furthest_astray,
                                 std::hypot(soldier.local_x - slot->current_local_x,
                                            soldier.local_z - slot->current_local_z));
      crossed = crossed || std::hypot(soldier.world_x - rock.x(),
                                      soldier.world_z - rock.z()) < 2.0F;
      now.emplace_back(soldier.world_x, 0.0F, soldier.world_z);
    }
    if (now.size() == last.size()) {
      for (std::size_t index = 0; index < now.size(); ++index) {
        longest_step = std::max(longest_step, (now[index] - last[index]).length());
      }
    }
    last = std::move(now);
  }
  EXPECT_GT(position_of(id).x(), world_of(36, 24).x()) << "the troop never arrived";
  EXPECT_TRUE(crossed) << "no file passed the boulder; the test proves nothing";
  EXPECT_LT(deepest, 0.05F) << "a soldier walked into the boulder";
  EXPECT_LT(furthest_astray, 2.0F) << "a soldier fell behind at the boulder";
  EXPECT_LT(longest_step, 0.25F) << "a soldier jumped instead of walking";
  m_session->world().update(0.0F);
  auto const* state =
      entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  auto const* presentation =
      entity->get_component<Engine::Core::FormationPresentationComponent>();
  for (auto const& soldier : presentation->soldiers) {
    auto const* slot = state->slot_for(soldier.slot_index);
    ASSERT_NE(slot, nullptr);
    EXPECT_NEAR(soldier.local_x, slot->current_local_x, 0.05F);
    EXPECT_NEAR(soldier.local_z, slot->current_local_z, 0.05F);
  }
}

TEST_F(FormationMovementRegressionTest,
       OpenFootprintIgnoresDistantPinchesAndBlockedSteps) {
  open_field(80);
  wall_off_column(35, 40);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(30, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  CommandService::move_unit(m_session->world(), id, world_of(65, 40));
  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(entity);
  Game::Systems::UnitTraversalLayoutSystem spacing;
  for (int frame = 0; frame < 300; ++frame) {
    facts->progress.blocked_steps = frame < 150 ? 0U : 100U;
    facts->desired.valid = true;
    facts->desired.tangent_x = frame % 2 == 0 ? 1.0F : -1.0F;
    facts->desired.tangent_z = frame % 3 == 0 ? 1.0F : 0.0F;
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(state, nullptr);
    EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, 1.0F);
    EXPECT_FALSE(state->active);
  }
}

TEST_F(FormationMovementRegressionTest,
       StationaryBlockedFootprintHasStableNonOverlappingSlots) {
  open_field(80);
  wall_off_column(40, 40);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(40, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(entity);
  auto* state = Engine::Core::get_or_add_component<
      Engine::Core::UnitTraversalLayoutStateComponent>(entity);
  state->lateral_scale = 0.0F;
  Game::Systems::UnitTraversalLayoutSystem spacing;
  spacing.update(&m_session->world(), 1.0F / 60.0F);
  float const target = state->target_lateral_scale;
  EXPECT_GE(target, 0.82F);
  for (int frame = 0; frame < 300; ++frame) {
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, target);
    EXPECT_GE(state->lateral_scale, state->minimum_lateral_scale);
    for (auto const& a : state->slot_states) {
      for (auto const& b : state->slot_states) {
        if (a.slot_index != b.slot_index) {
          EXPECT_GE(std::hypot(a.current_local_x - b.current_local_x,
                               a.current_local_z - b.current_local_z),
                    layout.body_radius * 2.0F);
        }
      }
    }
  }
  auto* transform = entity->get_component<TransformComponent>();
  auto const open = world_of(25, 25);
  transform->position = {open.x(), 0.0F, open.z()};
  for (int frame = 0; frame < 120; ++frame) {
    float const previous = state->lateral_scale;
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, 1.0F);
    EXPECT_GE(state->lateral_scale, previous);
  }
  EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
  EXPECT_FALSE(state->active);
}

TEST_F(FormationMovementRegressionTest, ACorridorThatFitsTheBlockLeavesItAlone) {
  constexpr int k_size = 80;
  constexpr int k_lane_z = 40;
  open_field(k_size);
  m_session->world().set_presentation_enabled(true);
  wall_off_corridor(k_lane_z, 13, 30, 52);

  EntityID const id =
      spawn(Game::Units::SpawnType::Spearman, world_of(24, k_lane_z), 90.0F);
  auto* transform =
      m_session->world().get_entity(id)->get_component<TransformComponent>();
  transform->rotation.y = 0.0F;
  CommandService::move_unit(m_session->world(), id, world_of(58, k_lane_z));
  double const step = m_session->clock().tick_seconds();
  float previous_yaw = transform->rotation.y;
  for (double elapsed = 0.0; elapsed < 3.0; elapsed += step) {
    run_for(step);
    EXPECT_NEAR(transform->position.z, world_of(24, k_lane_z).z(), 0.05F);
    EXPECT_GE(transform->rotation.y, previous_yaw - 0.001F);
    EXPECT_LE(transform->rotation.y - previous_yaw, 75.0F * step + 0.01F);
    auto const* traversal =
        m_session->world()
            .get_entity(id)
            ->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(traversal, nullptr);
    EXPECT_FLOAT_EQ(traversal->lateral_scale, 1.0F);
    previous_yaw = transform->rotation.y;
  }

  auto const seen = watch_crossing(id, 30.0);
  EXPECT_FALSE(seen.entered)
      << "a lane wider than the block was mistaken for a narrow crossing; scale="
      << seen.narrowest_scale << " width=" << seen.narrowest_corridor;
  EXPECT_LE(seen.mode_changes, 1);
  EXPECT_GT(seen.final_x, world_of(54, k_lane_z).x());
}

TEST_F(FormationMovementRegressionTest, AModerateCorridorClosesRanksAndKeepsEveryFile) {
  constexpr int k_size = 80;
  constexpr int k_lane_z = 40;
  constexpr int k_lane_width = 5;
  open_field(k_size);
  m_session->world().set_presentation_enabled(true);
  wall_off_corridor(k_lane_z, k_lane_width, 30, 52);

  EntityID const id =
      spawn(Game::Units::SpawnType::Spearman, world_of(24, k_lane_z), 90.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(
      *m_session->world().get_entity(id));
  ASSERT_GT(2.0F *
                Game::Systems::FormationCombat::formation_lateral_half_extent(layout),
            static_cast<float>(k_lane_width));
  CommandService::move_unit(m_session->world(), id, world_of(58, k_lane_z));

  auto const seen = watch_crossing(id, 34.0);
  ASSERT_TRUE(seen.entered) << "the block ignored a lane narrower than itself";
  EXPECT_EQ(seen.narrowest_files, seen.normal_files)
      << "the block gave up files in a lane that could hold them; corridor="
      << seen.narrowest_corridor;
  EXPECT_LT(seen.narrowest_scale, 0.999F) << "the block never closed ranks";
  EXPECT_GE(seen.closest_pair,
            Game::Formation::TraversalPolicy::k_minimum_soldier_separation *
                Game::Formation::TraversalPolicy::k_transit_separation_scale *
                Game::Formation::TraversalPolicy::k_cover_priority_scale);
  EXPECT_LE(seen.mode_changes, 2) << "the layout mode flickered inside one lane";
  EXPECT_GT(seen.final_x, world_of(54, k_lane_z).x());
  EXPECT_LT(seen.final_error, 0.6F) << "the block never re-formed after the lane";
}

TEST_F(FormationMovementRegressionTest,
       WholeFormationCrossesOneCellGapWithoutCollapsing) {
  open_field(80);
  m_session->world().set_presentation_enabled(true);
  wall_off_column(40, 40);
  EntityID const id = spawn(Game::Units::SpawnType::Spearman, world_of(30, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  entity->get_component<UnitComponent>()->render_individuals_per_unit_override = 30;
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  CommandService::move_unit(m_session->world(), id, world_of(58, 40));
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* traversal =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(traversal, nullptr);
    EXPECT_EQ(traversal->target_files, traversal->normal_files);
    EXPECT_GE(traversal->lateral_scale, traversal->minimum_lateral_scale);
    float const sign = traversal->about_faced ? -1.0F : 1.0F;
    for (auto const& slot : layout.all_slots) {
      auto const* placed = traversal->slot_for(slot.index);
      ASSERT_NE(placed, nullptr);
      EXPECT_EQ(placed->row, slot.row);
      EXPECT_EQ(placed->col, slot.col);
      EXPECT_NEAR(placed->current_local_x,
                  sign * slot.local_x * traversal->lateral_scale,
                  1e-5F);
      EXPECT_NEAR(placed->current_local_z,
                  sign * slot.local_z * traversal->lateral_scale,
                  1e-5F);
    }
  }

  EXPECT_GT(position_of(id).x(), world_of(54, 40).x());
  for (auto const& anchor :
       Game::Systems::FormationCombat::soldier_spatial_anchors(*entity)) {
    EXPECT_GT(anchor.world_x, world_of(40, 40).x());
  }
}

TEST_F(FormationMovementRegressionTest,
       SingleBodyCrossesOneCellGapWithoutChangingSize) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  m_session->world().request_render_snapshots();
  wall_off_column(24, 24);
  auto const id = spawn(Game::Units::SpawnType::Elephant, world_of(14, 24));
  auto* entity = m_session->world().get_entity(id);
  auto const scale = entity->get_component<TransformComponent>()->scale;
  CommandService::move_unit(m_session->world(), id, world_of(34, 24));
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const snapshot = m_session->world().acquire_render_snapshot();
    auto const* rendered = snapshot != nullptr ? snapshot->get_entity(id) : nullptr;
    ASSERT_NE(rendered, nullptr);
    auto const* transform = rendered->get_component<TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_FLOAT_EQ(transform->scale.x, scale.x);
    EXPECT_FLOAT_EQ(transform->scale.z, scale.z);
  }
  EXPECT_GT(position_of(id).x(), world_of(30, 24).x());
}

} // namespace TestSupport::Navigation
