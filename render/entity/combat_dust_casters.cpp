#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/tracked_bone.h"
#include "render/entity/combat_dust_renderer_internal.h"
#include "render/entity/spell_effects.h"

namespace Render::GL::combat_dust_detail {

namespace {

auto casting_hand(std::uint32_t caster_id) -> std::optional<QVector3D> {
  return Render::Creature::Pipeline::tracked_bone(
      caster_id, static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::HandR));
}

} // namespace

void render_gathered_fire(FrameSubmitter& renderer,
                          std::uint32_t caster_id,
                          const QVector3D& fallback,
                          float scale,
                          float charge,
                          bool reduced_motion) {
  auto const hand = casting_hand(caster_id);
  if (charge <= 0.02F) {
    return;
  }
  // Tracking starts on the next frame. The old hand anchor covers that
  // first frame and any caster for which the rig is not being drawn.
  QVector3D const center =
      hand ? *hand + QVector3D(0.0F, 0.095F * scale, 0.0F) : fallback;
  float const time = renderer.get_animation_time();
  float const heat = charge * (reduced_motion ? 0.70F : 1.0F);
  float const radius = (0.065F + 0.14F * charge) * scale;
  Spells::draw_fireball(renderer, center, radius, heat, reduced_motion ? 0.0F : time);

  Render::LocalLight glow;
  glow.position = center;
  glow.color = QVector3D(1.0F, 0.28F, 0.05F);
  glow.radius = 1.8F;
  glow.intensity = 0.55F * heat;
  renderer.local_light(glow);
}

// Lightning gathers in the philosopher's throwing hand and leaves with the
// throw. `action` runs 0..1 over the clip he shares with the velites.
void render_gathered_lightning(FrameSubmitter* renderer,
                               std::uint32_t caster_id,
                               float size_scale,
                               float action,
                               float animation_time,
                               bool reduced_motion) {
  if (action >= Spells::k_release) {
    return;
  }
  auto const tracked = casting_hand(caster_id);
  if (!tracked) {
    return;
  }
  QVector3D const hand = *tracked;
  QVector3D const blue(0.42F, 0.62F, 1.0F);
  float const gather = Spells::gather(action);
  // The sparks gather around the palm, then collapse into the shot.
  constexpr float k_throw = Spells::k_release - Spells::k_loaded;
  float const release = std::clamp((action - Spells::k_loaded) / k_throw, 0.0F, 1.0F);
  float const reach = size_scale * (0.10F + 0.26F * gather) * (1.0F - release);
  float const power = gather * (1.0F - release * release);
  int const strike = reduced_motion ? 0 : static_cast<int>(animation_time * 9.0F);
  int const arcs = reduced_motion ? 3 : 6;
  for (int arc = 0; arc < arcs; ++arc) {
    float const angle = 2.0F * std::numbers::pi_v<float> / static_cast<float>(arcs);
    float const turn = angle * static_cast<float>(arc) + 2.0F * action;
    float const rise = std::sin(2.0F * turn + 1.0F);
    QVector3D const way(std::cos(turn), 0.8F * rise, std::sin(turn));
    renderer->lightning(hand + way * reach,
                        hand,
                        blue,
                        0.009F * size_scale / 0.56F,
                        power * (reduced_motion ? 0.45F : 1.0F),
                        (strike * 7) + arc);
  }
  Render::LocalLight glow;
  glow.position = hand;
  glow.color = QVector3D(0.55F, 0.72F, 1.0F);
  glow.radius = 2.8F;
  glow.intensity = (reduced_motion ? 0.55F : 1.1F) * power;
  renderer->local_light(glow);
}

} // namespace Render::GL::combat_dust_detail
