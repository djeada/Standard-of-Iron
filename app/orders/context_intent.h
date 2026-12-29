#pragma once

#include <QString>
#include <QVariantMap>
#include <QVector3D>

#include <cstdint>
#include <vector>

#include "app/input/cursor_mode.h"
#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace App::Core {

enum class ContextIntent : std::uint8_t {
  None,
  Invalid,
  Move,
  Attack,
  Interact,
  SetRally
};

[[nodiscard]] auto context_intent_name(ContextIntent intent) -> const char*;

struct ContextIntentRequest {
  Engine::Core::World* world = nullptr;
  const std::vector<Engine::Core::EntityID>* selection = nullptr;
  int local_owner_id = 0;
  CursorMode cursor_mode = CursorMode::Normal;
  bool spectator_mode = false;
  bool placing_construction = false;
  bool placing_formation = false;

  Engine::Core::EntityID hovered_entity_id = 0;
  bool hovered_is_enemy_unit = false;

  bool interaction_available = false;
  QString interaction_product_type;

  bool has_ground = false;
  QVector3D ground;
  bool ground_is_walkable = true;
  QString ground_refusal;
  // Set when the cursor is over a wall walk: why the selection cannot go up,
  // or what going up will do.
  QString wall_refusal;
  QString wall_hint;
  // Set when the cursor is over a wood some of the selection may not enter.
  QString forest_hint;
};

struct ContextIntentResolution {
  ContextIntent intent = ContextIntent::None;
  Engine::Core::EntityID target = 0;
  bool has_position = false;
  QVector3D position;
  QString reason;

  [[nodiscard]] auto valid() const -> bool {
    return intent != ContextIntent::Invalid && intent != ContextIntent::None;
  }

  [[nodiscard]] auto advises() const -> bool { return intent != ContextIntent::None; }
};

[[nodiscard]] auto
resolve_context_intent(const ContextIntentRequest& request) -> ContextIntentResolution;

[[nodiscard]] auto
to_variant_map(const ContextIntentResolution& resolution) -> QVariantMap;

} // namespace App::Core
