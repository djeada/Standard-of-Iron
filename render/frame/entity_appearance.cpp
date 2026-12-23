#include "render/frame/entity_appearance.h"

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "game/visuals/team_colors.h"
#include "render/frame/upgrade_transition.h"

namespace Render {

auto equipment_progress(const Engine::Core::Entity* entity) -> float {
  auto const* registry = entity != nullptr ? entity->registry() : nullptr;
  auto const* unit =
      registry != nullptr
          ? registry->try_get<Engine::Core::UnitComponent>(entity->get_id())
          : nullptr;
  if (unit == nullptr || !unit->is_veteran()) {
    return 0.0F;
  }
  const float t = std::clamp(Render::upgrade_progress(entity) * 2.0F, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto team_color(int owner_id) -> QVector3D {

  return Game::Visuals::team_colorForOwner(owner_id);
}

auto coat_color(Game::Units::SpawnType spawn_type) -> QVector3D {
  switch (spawn_type) {
  case Game::Units::SpawnType::Sheep:
    return {0.88F, 0.86F, 0.80F};
  case Game::Units::SpawnType::Wolf:
    return {0.47F, 0.46F, 0.45F};
  case Game::Units::SpawnType::Monkey:
    return {0.62F, 0.50F, 0.32F};
  default:
    break;
  }
  return {0.8F, 0.8F, 0.8F};
}

auto entity_color(const Engine::Core::Entity& entity) -> QVector3D {
  const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {

    if (const auto* registry = entity.registry(); registry != nullptr) {
      if (const auto* preview =
              registry->try_get<Engine::Core::ConstructionPreviewComponent>(
                  entity.get_id())) {
        return team_color(preview->owner_id);
      }
    }
    return {1.0F, 1.0F, 1.0F};
  }
  if (Game::Units::is_wildlife_spawn(unit->spawn_type)) {
    return coat_color(unit->spawn_type);
  }
  return team_color(unit->owner_id);
}

} // namespace Render
