#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <memory>

#include "render/backend/backend.h"
#include "render/backend/creature_pipeline.h"
#include "render/backend/mesh_instancing_pipeline.h"
#include "render/backend/pipeline_draw_context.h"
#include "render/backend/post_process_pipeline.h"
#include "render/backend/sky_box_pipeline.h"
#include "render/backend/state_scopes.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/cache/static_building_batch.h"
#include "render/geom/instance_block.h"
#include "render/gl/draw_tally.h"
#include "render/gl/render_state.h"
#include "render/gl/resources.h"
#include "render/gl/shader.h"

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
                          Kind::ShockRing,
                          Kind::BladeTrail,
                          Kind::Lightning,
                          Kind::BloodPool,
                          Kind::BuildingFlame,
                          Kind::BurningFlame,
                          Kind::StoneImpact,
                          Kind::Fireball,
                          Kind::HearthSmoke,
                          Kind::HealingBeam,
                          Kind::HealerAura,
                          Kind::DarkPortal}) {
    EffectBatchCmd effect;
    effect.kind = kind;
    effect.end_pos = {1.0F, 1.0F, 1.0F};
    effect.direction = {1.0F, 0.0F, 0.0F};
    effect.span = 0.5F;
    effect.blade = {.from_tip = {0.0F, 1.0F, 0.0F},
                    .to_base = {1.0F, 0.0F, 0.0F},
                    .to_tip = {1.0F, 1.0F, 0.0F},
                    .from_light = 1.0F,
                    .to_light = 1.0F};
    effect.time = 0.2F;
    samples.submit(effect);
  }
  samples.submit(GroundMarkerCmd{});
  // One on its own, and two of another kind that are drawn together.
  samples.submit(ModeIndicatorCmd{.mode_type = 0});
  samples.submit(ModeIndicatorCmd{.mode_type = 1});
  samples.submit(ModeIndicatorCmd{.mode_type = 1});
  samples.submit(GridCmd{});
  samples.submit(CylinderCmd{});
  samples.submit(RainBatchCmd{});
  for (const auto type :
       {PrimitiveType::Sphere, PrimitiveType::Cylinder, PrimitiveType::Cone}) {
    PrimitiveBatchCmd batch;
    batch.type = type;
    batch.instances.resize(1U);
    samples.submit(batch);
  }
}

// Two of each look, solid and see-through: drawn together they take the instanced
// path, and the caller draws the first one again on its own.
void add_mesh_samples(DrawQueue& samples, Mesh* mesh, Shader* shader) {
  if (mesh == nullptr) {
    return;
  }
  for (const float alpha : {1.0F, 0.5F}) {
    MeshCmd sample;
    sample.mesh = mesh;
    sample.shader = shader;
    sample.alpha = alpha;
    samples.submit(sample);
    samples.submit(sample);
  }
}

auto alone(const PreparedBatch& batch) -> PreparedBatch {
  PreparedBatch single = batch;
  single.kind = PreparedBatchKind::Single;
  single.count = 1U;
  return single;
}

// Puts what is drawn outside the target. Drivers can defer specialization until
// the first draw: this exercises the actual color/depth target, bindings and VAOs
// without touching a world pixel, and nothing is read back or waited for.
class OutsideThePicture {
public:
  OutsideThePicture()
      : m_viewport(render_state().viewport())
      , m_depth_func(render_state().depth_func())
      , m_depth_mask(render_state().depth_write()) {
    render_state().set_viewport(-2, -2, 1, 1);
  }
  ~OutsideThePicture() { render_state().set_viewport(m_viewport); }

  OutsideThePicture(const OutsideThePicture&) = delete;
  auto operator=(const OutsideThePicture&) -> OutsideThePicture& = delete;

private:
  RenderState::Viewport m_viewport;
  DepthFuncScope m_depth_func;
  DepthMaskScope m_depth_mask;
};

} // namespace

void Backend::prewarm_building_draws(PipelineDrawContext& context) {
  const StaticBuildingBatch* const batch =
      supports_static_batch() ? context.queue.static_batch() : nullptr;
  if (m_warm_up.buildings || batch == nullptr || batch->draws().empty()) {
    return;
  }
  const StaticBatchDraw& draw = batch->draws().front();
  const auto place = m_frame_stream.write(batch->instances().data() + draw.first,
                                          sizeof(BuildingInstanceGpu));
  if (!place) {
    return;
  }
  bool complete = true;
  OutsideThePicture const outside;
  for (const bool ghost : {false, true}) {
    BlendScope const seen_through(ghost);
    Shader* const shader = ghost ? m_building_ghost_shader : m_building_merged_shader;
    if (bind_mesh_shader(shader, nullptr, 0, MeshDrawMode::Single, context).shader ==
            nullptr ||
        !m_mesh_instancing_pipeline->draw_merged(*draw.mesh, place, 1U, draw.level)) {
      complete = false;
    }
  }
  m_warm_up.buildings = complete;
  context.state.forget_bindings();
}

void Backend::prewarm_shadow_casters(const QMatrix4x4& light_view_projection) {
  Mesh* const mesh =
      m_context.resources() != nullptr ? m_context.resources()->unit() : nullptr;
  if (m_warm_up.shadow_casters || mesh == nullptr) {
    return;
  }
  m_warm_up.shadow_casters = true;
  OutsideThePicture const outside;
  m_creature_pipeline->draw_shadow_sample(light_view_projection);
  const QMatrix4x4 model;
  const ShadowStaticCaster caster{.mesh = mesh, .model = &model, .world_center = {}};
  ShadowDepthBinding binding{.bound = nullptr,
                             .light_view_projection = light_view_projection};
  draw_shadow_casters({&caster}, binding);
  draw_shadow_casters({&caster, &caster}, binding);
}

void Backend::try_out_remaining_programs() {
  // A driver takes long for some of them, and the loading screen should go on moving.
  constexpr auto k_long_enough = std::chrono::milliseconds(100);
  const auto started = std::chrono::steady_clock::now();
  if (!m_no_corners) {
    m_no_corners = VertexArrayHandle::create();
  }
  OutsideThePicture const outside;
  glBindVertexArray(m_no_corners.id());
  bool all = true;
  // Its own ones only: a portrait has a backend too, and does not know which plants the
  // battle beside it left out.
  for (Shader* const shader : m_context.shaders()->cold()) {
    // No need to wait for plants and props that this map does not have.
    if (m_vegetation_pipeline != nullptr &&
        m_vegetation_pipeline->is_for_scatter(*shader)) {
      continue;
    }
    if (std::chrono::steady_clock::now() - started > k_long_enough) {
      all = false;
      break;
    }
    shader->use();
    glDrawArrays(GL_TRIANGLES, 0, 3);
    tally_draw(3U);
  }
  glBindVertexArray(0);
  m_gl_state.forget_bindings();
  if (all) {
    m_has_cold_programs.store(false, std::memory_order_release);
  }
}

void Backend::prewarm_draws(PipelineDrawContext& context, bool shadow) {
  if (!shadow && m_warm_up.effects) {
    // The frame before this one had a sample of everything there are samples of.
    try_out_remaining_programs();
  }
  if (shadow) {
    prewarm_shadow_casters(context.frame.view_proj);
  } else {
    prewarm_building_draws(context);
  }
  const auto& request = context.queue.loading_draws();
  auto& warmed = shadow ? m_warm_up.shadow_scatter : m_warm_up.scatter;
  auto pending = request.scatter & ~warmed;
  if (shadow) {
    pending &= ~(species_bit(Species::Grass) | species_bit(Species::FireCamp));
  }
  if (pending == 0U && (shadow || (m_warm_up.effects && m_warm_up.features))) {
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

  if (!shadow && !m_warm_up.effects) {
    {
      OutsideThePicture const outside;
      m_creature_pipeline->draw_sample(context.frame.view_proj,
                                       context.frame.camera->get_position());
      if (m_sky_box_pipeline != nullptr && m_post_process_pipeline != nullptr) {
        m_sky_box_pipeline->draw(context.frame.view,
                                 context.frame.projection,
                                 {.size = {m_viewport_width, m_viewport_height},
                                  .depth = m_post_process_pipeline->scene_depth()},
                                 m_animation_time,
                                 1.0F);
      }
      context.state.forget_bindings();
    }
    add_effect_samples(samples);
    if (ResourceManager* const resources = m_context.resources()) {
      for (Shader* const shader : {m_basic_shader, m_shadow_shader, banner_shader()}) {
        add_mesh_samples(samples, resources->unit(), shader);
      }
    }
    m_warm_up.effects = true;
  }
  if (!shadow && !m_warm_up.features) {
    for (const auto& batch : context.queue.prepared_batches()) {
      if (batch.type != DrawCmdType::TerrainFeature) {
        continue;
      }
      auto feature =
          std::get<TerrainFeatureCmdIndex>(context.queue.get_sorted(batch.start));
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
      m_warm_up.features = true;
      break;
    }
  }
  if (samples.size() == 0U) {
    return;
  }
  samples.sort_for_batching();

  OutsideThePicture const outside;
  PipelineDrawContext local{samples,
                            context.frame,
                            context.state,
                            context.meshes,
                            context.instances,
                            context.textures,
                            context.stream};
  for (const auto& batch : samples.prepared_batches()) {
    switch (batch.type) {
    case DrawCmdType::TerrainScatter:
      execute_scatter_commands(batch, local);
      break;
    case DrawCmdType::TerrainFeature:
      execute_water_linear_commands(batch, local);
      break;
    case DrawCmdType::Mesh:
      execute_mesh_commands(batch, local);
      execute_mesh_commands(alone(batch), local);
      break;
    case DrawCmdType::Cylinder:
      execute_cylinder_commands(batch, local);
      break;
    default:
      execute_effects_commands(batch, local);
      break;
    }
  }
  context.state.forget_bindings();
}

} // namespace Render::GL
