#include "render/frame/effects_submitter.h"

#include "render/frame/draw_queue.h"

namespace Render::GL {

void EffectsSubmitter::healing_beam(DrawQueue* queue,
                                    const QVector3D& start,
                                    const QVector3D& end,
                                    const QVector3D& color,
                                    float progress,
                                    float beam_width,
                                    float intensity,
                                    float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::HealingBeam;
  cmd.position = start;
  cmd.end_pos = end;
  cmd.color = color;
  cmd.progress = progress;
  cmd.beam_width = beam_width;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::healer_aura(DrawQueue* queue,
                                   const QVector3D& position,
                                   const QVector3D& color,
                                   float radius,
                                   float intensity,
                                   float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::HealerAura;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::Normal;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::combat_dust(DrawQueue* queue,
                                   const QVector3D& position,
                                   const QVector3D& color,
                                   float radius,
                                   float intensity,
                                   float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::CombatDust;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::Low;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::hearth_smoke(DrawQueue* queue,
                                    const QVector3D& position,
                                    const QVector3D& color,
                                    float radius,
                                    float intensity,
                                    float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::HearthSmoke;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::Low;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::building_flame(DrawQueue* queue,
                                      const QVector3D& position,
                                      const QVector3D& color,
                                      float radius,
                                      float intensity,
                                      float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::BuildingFlame;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::Normal;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::burning_flame(DrawQueue* queue,
                                     const QVector3D& position,
                                     const QVector3D& color,
                                     float radius,
                                     float intensity,
                                     float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::BurningFlame;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::fireball(DrawQueue* queue,
                                const QVector3D& position,
                                const QVector3D& color,
                                float radius,
                                float intensity,
                                float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::Fireball;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::stone_impact(DrawQueue* queue,
                                    const QVector3D& position,
                                    const QVector3D& color,
                                    float radius,
                                    float intensity,
                                    float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::StoneImpact;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::metal_spark(DrawQueue* queue,
                                   const QVector3D& position,
                                   const QVector3D& color,
                                   float radius,
                                   float intensity,
                                   float time,
                                   const QVector3D& direction) const {
  // Delayed rays have not been emitted yet. Age zero is the impact frame.
  if (time < 0.0F) {
    return;
  }
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::MetalSpark;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.direction = direction;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::spatter(DrawQueue* queue,
                               const QVector3D& position,
                               const QVector3D& color,
                               float radius,
                               float intensity,
                               float time,
                               const QVector3D& way,
                               float height) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::Spatter;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.direction = way;
  cmd.span = height;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::shock_ring(DrawQueue* queue,
                                  const QVector3D& position,
                                  const QVector3D& color,
                                  float radius,
                                  float intensity,
                                  float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::ShockRing;
  cmd.position = position;
  cmd.color = color;
  cmd.radius = radius;
  cmd.intensity = intensity;
  cmd.time = time;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::dark_portal(DrawQueue* queue,
                                   const QVector3D& sill,
                                   const QVector3D& along,
                                   float half_width,
                                   float openness,
                                   float seed,
                                   float time) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::DarkPortal;
  cmd.position = sill;
  cmd.direction = along;
  cmd.radius = half_width;
  cmd.progress = openness;
  cmd.seed = seed;
  cmd.time = time;
  cmd.priority = CommandPriority::Normal;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::blade_trail(DrawQueue* queue,
                                   const Render::BladeSlice& slice,
                                   const QVector3D& color) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::BladeTrail;
  cmd.blade = slice;
  cmd.color = color;
  cmd.priority = CommandPriority::High;
  if (queue != nullptr) {
    queue->submit(std::move(cmd));
  }
}

void EffectsSubmitter::lightning(DrawQueue* queue,
                                 const QVector3D& from,
                                 const QVector3D& struck,
                                 const QVector3D& color,
                                 float width,
                                 float intensity,
                                 int strike) const {
  EffectBatchCmd cmd;
  cmd.kind = EffectBatchCmd::Kind::Lightning;
  cmd.position = struck;
  cmd.direction = from - struck;
  cmd.radius = cmd.direction.length();
  cmd.color = color;
  cmd.span = width;
  cmd.intensity = intensity;
  cmd.time = static_cast<float>(strike);
  cmd.priority = CommandPriority::High;
  if (queue != nullptr && cmd.radius > 0.01F) {
    queue->submit(std::move(cmd));
  }
}

} // namespace Render::GL
