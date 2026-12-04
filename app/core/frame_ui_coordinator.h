#pragma once

#include <QVariant>
#include <QVector3D>

#include <functional>
#include <optional>
#include <vector>

#include "app/input/cursor_mode.h"
#include "app/orders/order_markers.h"
#include "game/systems/attack_range.h"
#include "game/systems/attack_targeting.h"
#include "game/systems/interaction_targeting.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/target_focus.h"
#include "render/overlay/formation_arrow.h"

class CursorManager;
class ProductionManager;

namespace Engine::Core {
class World;
}

namespace Render::GL {
class Renderer;
}

namespace App::Controllers {
class CommandController;
}

namespace Game::Session {
class SessionContext;
}

namespace App::Core::FrameUiCoordinator {

struct RenderEffectsContext {
  Render::GL::Renderer* renderer = nullptr;
  int local_owner_id = 0;
  std::optional<QVector3D> commander_rally_preview_pos;
  std::optional<QVector3D> patrol_preview_waypoint;
  const Render::GL::FormationPlacementInfo* formation_placement = nullptr;
  const std::vector<Engine::Core::EntityID>* selected_ids = nullptr;

  const Game::Systems::AttackTargetingHighlights* attack_targeting = nullptr;
  const std::vector<Game::Systems::AttackRangeRing>* attack_range_rings = nullptr;
  const std::vector<App::Core::OrderMarker>* order_markers = nullptr;
  const std::vector<Game::Systems::TargetFocusMarker>* target_focus = nullptr;
  const Game::Systems::InteractionTargetingHighlights* interaction_targeting = nullptr;

  std::optional<QVector3D> objective_marker;

  const Game::Systems::RenderEffectsFrame* effects = nullptr;

  Engine::Core::World* snapshot = nullptr;
};

[[nodiscard]] auto capture_formation_placement(
    App::Controllers::CommandController* command_controller,
    Game::Session::SessionContext* session,
    int local_owner_id) -> std::optional<Render::GL::FormationPlacementInfo>;

void render_effects(const RenderEffectsContext& context,
                    const std::function<void()>& render_runtime_mode_effects);

enum class CursorResolution {
  None,
  CancelBarracksRallyPlacement,
  CancelCommanderFlagRally,
  ResetToNormal
};

struct SelectionPruneContext {
  Engine::Core::World* world = nullptr;
  CursorManager* cursor_manager = nullptr;
  ProductionManager* production_manager = nullptr;
  App::Controllers::CommandController* command_controller = nullptr;
  int local_owner_id = 0;
  QVariantMap hud_action_states;
};

struct SelectionPruneEffects {
  bool cancel_construction = false;
  bool cancel_formation = false;
  bool clear_patrol_first_waypoint = false;
  CursorResolution cursor_resolution = CursorResolution::None;
};

[[nodiscard]] auto prune_selection_action_context(const SelectionPruneContext& context)
    -> SelectionPruneEffects;

} // namespace App::Core::FrameUiCoordinator
