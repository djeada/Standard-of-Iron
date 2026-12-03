#include "app/economy/wall_placement_session.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ranges>
#include <span>

#include "app/economy/construction_pointer.h"
#include "game/core/world.h"
#include "game/systems/navigation/wall_network_service.h"

namespace App::Economy {

namespace {
constexpr float k_rotation_step_degrees = 90.0F;
constexpr int k_spacing = Game::Systems::WallNetworkService::k_segment_spacing;
constexpr int k_wobble_reach = k_spacing;
constexpr int k_straight_run = 4 * k_spacing;
constexpr int k_first_leg_reach = 2 * k_spacing;
} // namespace

void WallPlacementSession::reset() {
  m_plan = {};
  m_drag_active = false;
  m_anchor_set = false;
  m_rotation_y = 0.0F;
  m_rotation_explicit = false;
  m_scroll_remainder = 0.0F;
  m_first_leg_along_x.reset();
  m_corner_flipped = false;
}

void WallPlacementSession::hover_without_target() {
  m_plan = {};
  if (!m_drag_active) {
    m_anchor_set = false;
  }
}

void WallPlacementSession::hover_at(const QVector3D& world_position) {
  if (!m_drag_active) {
    m_anchor_set = true;
    m_anchor_world = world_position;
  }
}

void WallPlacementSession::begin_drag(const QVector3D& world_position) {
  m_drag_active = true;
  m_anchor_set = true;
  m_anchor_world = world_position;
  m_first_leg_along_x.reset();
  m_corner_flipped = false;
}

void WallPlacementSession::rotate(float quarter_turns) {
  m_scroll_remainder += quarter_turns;
  const float steps = std::trunc(m_scroll_remainder);
  if (steps == 0.0F) {
    return;
  }
  m_scroll_remainder -= steps;
  if (m_drag_active) {
    if (std::abs(static_cast<int>(steps)) % 2 != 0) {
      m_corner_flipped = !m_corner_flipped;
    }
    return;
  }
  m_rotation_y =
      normalize_rotation_degrees(m_rotation_y + steps * k_rotation_step_degrees);
  m_rotation_explicit = true;
}

auto WallPlacementSession::shape_run(const Game::Systems::WallGridPosition& anchor,
                                     Game::Systems::WallGridPosition& target)
    -> Game::Systems::WallCorner {
  using Game::Systems::WallCorner;
  const int span_x = std::abs(target.x - anchor.x);
  const int span_z = std::abs(target.z - anchor.z);
  if (std::min(span_x, span_z) <= k_wobble_reach &&
      std::max(span_x, span_z) >= k_straight_run) {
    if (span_x >= span_z) {
      target.z = anchor.z;
    } else {
      target.x = anchor.x;
    }
    return WallCorner::Straight;
  }
  if (span_x == 0 && span_z == 0) {
    m_first_leg_along_x.reset();
    return WallCorner::Straight;
  }
  if (!m_first_leg_along_x.has_value() &&
      std::max(span_x, span_z) >= k_first_leg_reach) {
    m_first_leg_along_x = span_x >= span_z;
  }
  if (span_x == 0 || span_z == 0) {
    return WallCorner::Straight;
  }
  const bool along_x =
      m_first_leg_along_x.value_or(span_x >= span_z) != m_corner_flipped;
  return along_x ? WallCorner::XFirst : WallCorner::ZFirst;
}

auto WallPlacementSession::valid_segment_count() const -> int {
  return m_plan.valid_count;
}

auto WallPlacementSession::plan(Engine::Core::World& world,
                                const QVector3D& pointer_world,
                                int owner_id,
                                bool gate,
                                bool ladder,
                                bool tower,
                                std::span<const Engine::Core::EntityID> crew)
    -> WallPlanSummary {
  using Game::Systems::WallNetworkService;
  m_plan = {};

  QVector3D preview_world = pointer_world;
  if (!m_drag_active && m_rotation_explicit && !gate && !tower) {
    preview_world = maybe_snap_rotated_wall_preview(
        &world, pointer_world, wall_preview_is_vertical(m_rotation_y));
  }

  const QVector3D anchor_world = m_drag_active ? m_anchor_world : preview_world;
  const auto anchor =
      WallNetworkService::snap_world_position(anchor_world.x(), anchor_world.z());
  auto target =
      WallNetworkService::snap_world_position(preview_world.x(), preview_world.z());
  auto corner = Game::Systems::WallCorner::Straight;
  if (m_drag_active && !gate && !ladder) {
    corner = shape_run(anchor, target);
  }

  m_request = Game::Systems::WallPlanRequest{.owner_id = owner_id,
                                             .gate = gate,
                                             .anchor = anchor,
                                             .target = target,
                                             .rotation_y = m_rotation_y,
                                             .corner = corner,
                                             .tower = tower};
  if (ladder) {

    m_request.ladder = true;
    m_request.pointer = pointer_world;
  }
  m_plan = Game::Systems::WallPlanService::plan(world, m_request, crew);
  const int count = static_cast<int>(std::ranges::count_if(
      m_plan.segments, [](const auto& s) { return !s.existing_connection; }));
  return {.segment_count = count,
          .valid_segment_count = m_plan.valid_count,
          .total_cost = m_plan.net_cost.get(Game::Systems::ResourceType::Wood)};
}

} // namespace App::Economy
