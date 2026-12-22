#include <array>
#include <bit>
#include <cstdint>
#include <memory>

#include "render/backend/backend.h"
#include "render/backend/pipeline_draw_context.h"
#include "render/geom/instance_block.h"

namespace Render::GL {

namespace {

using Species = TerrainScatterCmd::Species;
constexpr auto species_bit(Species species) -> std::uint32_t {
  return 1U << static_cast<unsigned>(species);
}

void add_effect_samples(DrawQueue& samples) {
  using Kind = EffectBatchCmd::Kind;
  for (const auto kind : {Kind::CombatDust,
                          Kind::MetalSpark,
                          Kind::WeaponArc,
                          Kind::Lightning,
                          Kind::BloodPool,
                          Kind::Fireball,
                          Kind::HearthSmoke,
                          Kind::HealingBeam,
                          Kind::HealerAura}) {
    EffectBatchCmd effect;
    effect.kind = kind;
    effect.end_pos = {1.0F, 1.0F, 1.0F};
    effect.direction = {1.0F, 0.0F, 0.0F};
    effect.span = 0.5F;
    effect.time = 0.2F;
    samples.submit(effect);
  }
  samples.submit(GroundMarkerCmd{});
  samples.submit(ModeIndicatorCmd{});
}

} // namespace

void Backend::prewarm_draws(PipelineDrawContext& context, bool shadow) {
  const auto& request = context.queue.loading_draws();
  auto& warmed = shadow ? m_warmed_shadow_scatter : m_warmed_scatter;
  auto pending = request.scatter & ~warmed;
  if (shadow) {
    pending &= ~(species_bit(Species::Grass) | species_bit(Species::FireCamp));
  }
  if (pending == 0U &&
      (shadow || (m_warmed_effects && m_warmed_features && m_warmed_rigged))) {
    return;
  }

  DrawQueue samples;
  if (pending != 0U && !m_scatter_sample) {
    // All scatter VAOs read at most three vec4s from the first instance.
    // Use neutral values so the warmup never needs a hidden map object's data.
    constexpr auto bytes = sizeof(QVector4D) * 3U;
    static_assert(
        sizeof(GrassInstanceGpu) <= bytes && sizeof(StoneInstanceGpu) <= bytes &&
        sizeof(PlantInstanceGpu) <= bytes && sizeof(TreeInstanceGpu) <= bytes &&
        sizeof(PropInstanceGpu) <= bytes && sizeof(FireCampInstanceGpu) <= bytes);
    const std::array<QVector4D, 3> data{
        QVector4D(0, 0, 0, 1), QVector4D(1, 1, 1, 1), QVector4D(0, 1, 0, 0)};
    m_scatter_sample = std::make_unique<InstanceBlock>();
    m_scatter_sample->assign_bytes(data.data(), sizeof(data));
  }
  while (pending != 0U) {
    TerrainScatterCmd sample;
    sample.species = static_cast<Species>(std::countr_zero(pending));
    sample.instances = m_scatter_sample.get();
    sample.instance_count = 1U;
    sample.visibility = request.visibility;
    samples.submit(sample);
    warmed |= species_bit(sample.species);
    pending &= pending - 1U;
  }

  if (!shadow && !m_warmed_effects) {
    add_effect_samples(samples);
    m_warmed_effects = true;
  }
  if (!shadow && (!m_warmed_features || !m_warmed_rigged)) {
    for (const auto& batch : context.queue.prepared_batches()) {
      const auto& cmd = context.queue.get_sorted(batch.start);
      if (!m_warmed_features && batch.type == DrawCmdType::TerrainFeature) {
        auto feature = std::get<TerrainFeatureCmdIndex>(cmd);
        if (feature.mesh == nullptr) {
          continue;
        }
        for (auto kind : {LinearFeatureKind::Water,
                          LinearFeatureKind::Shoreline,
                          LinearFeatureKind::Road,
                          LinearFeatureKind::Bridge}) {
          feature.kind = kind;
          feature.alpha = kind == LinearFeatureKind::Water ? 0.9F : 1.0F;
          samples.submit(feature);
        }
        m_warmed_features = true;
      }
      if (!m_warmed_rigged && batch.type == DrawCmdType::RiggedCreature) {
        const auto& rigged = std::get<RiggedCreatureCmdIndex>(cmd);
        samples.submit(rigged);
        samples.submit(rigged);
        m_warmed_rigged = true;
      }
      if (m_warmed_features && m_warmed_rigged) {
        break;
      }
    }
  }
  if (samples.size() == 0U) {
    return;
  }
  samples.sort_for_batching();

  // Drivers can defer specialization until the first draw. Exercise the
  // actual color/depth target, bindings and VAOs, with the entire viewport
  // outside the attachment. No world pixel is touched and no readback or
  // wait is needed. This runs only behind the loading overlay.
  GLint viewport[4]{};
  GLint depth_func{};
  GLboolean depth_mask{};
  glGetIntegerv(GL_VIEWPORT, viewport);
  glGetIntegerv(GL_DEPTH_FUNC, &depth_func);
  glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
  glViewport(-2, -2, 1, 1);
  PipelineDrawContext local{samples,
                            context.frame,
                            context.state,
                            context.meshes,
                            context.instances,
                            context.textures};
  for (const auto& batch : samples.prepared_batches()) {
    switch (batch.type) {
    case DrawCmdType::TerrainScatter:
      execute_scatter_commands(batch, local);
      break;
    case DrawCmdType::TerrainFeature:
      execute_water_linear_commands(batch, local);
      break;
    case DrawCmdType::RiggedCreature: {
      execute_rigged_commands(batch, local);
      // A single commander also takes the non-instanced shader path.
      PreparedBatch single = batch;
      single.kind = PreparedBatchKind::Single;
      single.count = 1U;
      execute_rigged_commands(single, local);
      break;
    }
    default:
      execute_effects_commands(batch, local);
      break;
    }
  }
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  glDepthFunc(static_cast<GLenum>(depth_func));
  glDepthMask(depth_mask);
  context.state.forget_bindings();
}

} // namespace Render::GL
