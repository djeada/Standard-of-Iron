#pragma once

#include <QVector3D>

#include "render/frame/blade_slice.h"

namespace Render::GL {

class DrawQueue;

class EffectsSubmitter {
public:
  void healing_beam(DrawQueue* queue,
                    const QVector3D& start,
                    const QVector3D& end,
                    const QVector3D& color,
                    float progress,
                    float beam_width,
                    float intensity,
                    float time) const;
  void healer_aura(DrawQueue* queue,
                   const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) const;
  void hearth_smoke(DrawQueue* queue,
                    const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) const;
  void combat_dust(DrawQueue* queue,
                   const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time) const;
  void building_flame(DrawQueue* queue,
                      const QVector3D& position,
                      const QVector3D& color,
                      float radius,
                      float intensity,
                      float time) const;
  void burning_flame(DrawQueue* queue,
                     const QVector3D& position,
                     const QVector3D& color,
                     float radius,
                     float intensity,
                     float time) const;
  void fireball(DrawQueue* queue,
                const QVector3D& position,
                const QVector3D& color,
                float radius,
                float intensity,
                float time) const;
  void stone_impact(DrawQueue* queue,
                    const QVector3D& position,
                    const QVector3D& color,
                    float radius,
                    float intensity,
                    float time) const;
  void metal_spark(DrawQueue* queue,
                   const QVector3D& position,
                   const QVector3D& color,
                   float radius,
                   float intensity,
                   float time,
                   const QVector3D& direction = {}) const;
  void spatter(DrawQueue* queue,
               const QVector3D& position,
               const QVector3D& color,
               float radius,
               float intensity,
               float time,
               const QVector3D& way,
               float height) const;
  void shock_ring(DrawQueue* queue,
                  const QVector3D& position,
                  const QVector3D& color,
                  float radius,
                  float intensity,
                  float time) const;
  void dark_portal(DrawQueue* queue,
                   const QVector3D& sill,
                   const QVector3D& along,
                   float half_width,
                   float openness,
                   float seed,
                   float time) const;
  void blade_trail(DrawQueue* queue,
                   const Render::BladeSlice& slice,
                   const QVector3D& color) const;
  void lightning(DrawQueue* queue,
                 const QVector3D& from,
                 const QVector3D& struck,
                 const QVector3D& color,
                 float width,
                 float intensity,
                 int strike) const;
};

} // namespace Render::GL
