#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/tracked_bone.h"
#include "render/entity/combat_dust_renderer_internal.h"

namespace Render::GL::combat_dust_detail {

// Lightning gathers in the philosopher's throwing hand and leaves with the
// throw. `action` runs 0..1 over the clip he shares with the velites.
void render_gathered_lightning(FrameSubmitter* renderer,
                               std::uint32_t caster_id,
                               float size_scale,
                               float action,
                               float animation_time) {
  constexpr float k_loaded = 0.34F;
  constexpr float k_release = 0.46F;
  if (action >= k_release) {
    return;
  }
  auto const tracked = Render::Creature::Pipeline::tracked_bone(
      caster_id, static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::HandR));
  if (!tracked) {
    return;
  }
  QVector3D const hand = *tracked;
  QVector3D const blue(0.42F, 0.62F, 1.0F);
  float const gather = std::clamp(action / k_loaded, 0.0F, 1.0F);
  float const reach = size_scale * (0.10F + 0.26F * gather);
  int const strike = static_cast<int>(animation_time * 20.0F);
  constexpr int k_arcs = 6;
  for (int arc = 0; arc < k_arcs; ++arc) {
    float const turn = (static_cast<float>(arc) * 2.0F * std::numbers::pi_v<float> /
                        static_cast<float>(k_arcs)) +
                       (animation_time * 9.0F);
    float const rise = std::sin((turn * 2.3F) + 1.0F);
    QVector3D const way(std::cos(turn), 0.8F * rise, std::sin(turn));
    renderer->lightning(hand + way * reach,
                        hand,
                        blue,
                        0.009F * size_scale / 0.56F,
                        0.35F + 0.65F * gather,
                        (strike * 7) + arc);
  }
  Render::LocalLight glow;
  glow.position = hand;
  glow.color = QVector3D(0.55F, 0.72F, 1.0F);
  glow.radius = 2.8F;
  glow.intensity = 1.1F * gather;
  renderer->local_light(glow);
}

} // namespace Render::GL::combat_dust_detail
