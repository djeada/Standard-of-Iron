#pragma once

#include <QVector3D>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "app/core/battlefield_look.h"
#include "app/core/motion_track.h"
#include "app/orders/order_markers.h"
#include "game/core/entity_id.h"
#include "game/systems/attack_range.h"
#include "game/systems/attack_targeting.h"
#include "game/systems/interaction_targeting.h"
#include "game/systems/target_focus.h"
#include "render/overlay/formation_arrow.h"
#include "scene/camera.h"

namespace Engine::Core {
class World;
}

namespace App::Core {

// Everything the simulation hands the render thread besides the world itself, frozen.
//
// This is the only way across. The simulation never calls the renderer, because a call
// lands in the middle of a frame that is being drawn; BattlefieldPresenter applies a
// whole PresentationFrame before each picture instead. A value the picture needs goes
// in here, and scripts/check-frame-lock.py holds both sides to it.
struct PresentationFrame {
  // The lens and its limits. Where it stands comes from `motion`.
  Render::GL::Camera camera;
  PacedMotion motion;
  BattlefieldLook look;
  std::shared_ptr<Engine::Core::World> construction_previews;
  std::vector<Engine::Core::EntityID> selected_ids;
  Game::Systems::AttackTargetingHighlights attack_targeting;
  Game::Systems::InteractionTargetingHighlights interaction_targeting;
  std::vector<Game::Systems::AttackRangeRing> attack_range_rings;
  std::vector<OrderMarker> order_markers;
  std::vector<Game::Systems::TargetFocusMarker> target_focus;
  std::optional<QVector3D> objective_marker;
  std::optional<QVector3D> commander_rally_preview_pos;
  std::optional<Render::GL::FormationPlacementInfo> formation_placement;
  std::optional<QVector3D> patrol_preview_waypoint;
  Engine::Core::EntityID hovered_entity_id{0};
  int local_owner_id{0};
  bool spectator_mode{false};
  bool has_camera{false};
};

} // namespace App::Core
