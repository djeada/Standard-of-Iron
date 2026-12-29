#pragma once

#include "render/creature/horse/horse_components.h"

namespace Render::GL {

struct DrawContext;
struct HumanoidAnimationContext;
struct SiegeTravelState;

struct DraughtHorseState {
  Render::Creature::HorseAnimationStateComponent animation;
  QVector3D position;
  float speed{0.0F};
  bool backing{false};

  [[nodiscard]] auto advance(const DrawContext& ctx, const SiegeTravelState& previous)
      -> HumanoidAnimationContext;
};

class EntityRendererRegistry;
void register_supply_wagon_renderer(EntityRendererRegistry& registry);

} // namespace Render::GL
