#include "render/creature/wildlife/wildlife_stride.h"

#include <cmath>
#include <cstddef>

#include "render/creature/wildlife/wildlife_curves.h"

namespace Render::Wildlife {

auto foot_at(const Gait& gait, float phase) noexcept -> Foot {
  float const t = phase - std::floor(phase);
  Foot foot;
  float along = 0.5F - (t / gait.stance);
  if (t >= gait.stance) {
    // The swing leaves and meets the ground at the speed the ground is passing.
    float const u = (t - gait.stance) / (1.0F - gait.stance);
    float const slip = (1.0F - gait.stance) / gait.stance;
    along = Curve::ease(u) - (slip * u * (1.0F - u) * (1.0F - (2.0F * u))) - 0.5F;

    // Clear the ground early, then reach forward and land softly.
    float const lead = u * (1.0F - u);
    float const bell = std::sin((u + (0.28F * lead)) * Curve::k_pi);
    float const fold = std::sin((u + (0.61F * lead)) * Curve::k_pi);
    foot.shift.setY(gait.lift * bell * bell);
    foot.flex = gait.flex * fold * fold;
  }
  foot.shift.setZ(along * gait.stride);
  foot.reach = along * gait.reach;
  return foot;
}

void add_stride(Posture& posture, const Gait& gait, float phase) noexcept {
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    posture.feet[i] = foot_at(gait, phase - gait.footfall[i]);
  }

  // Each end of the trunk rides over its own pair of feet, so the spine snakes at a
  // walk and see-saws at a gallop without either being authored.
  float const middle = gait.stance * 0.5F;
  float const fore = phase - gait.footfall[0] - middle;
  float const hind = phase - gait.footfall[2] - middle;
  auto ride = [&](float over) {
    return QVector3D(-gait.sway * Curve::cycle(over),
                     (gait.bob * Curve::cycle(over * 2.0F)) -
                         (gait.rock * Curve::cycle(over)) - gait.crouch,
                     0.0F);
  };
  posture.chest += ride(fore);
  posture.hips += ride(hind);
  // The back rounds as the hind feet swing up under the body.
  posture.spine_arch += gait.arch * Curve::cycle(fore - 0.26F);

  float const beats = gait.rock > 0.0F ? 1.0F : 2.0F;
  posture.neck_pitch += gait.nod * Curve::cycle((fore * beats) - 0.15F);
  posture.neck_yaw += gait.sway * 2.0F * Curve::cycle(fore);
  posture.tail_sway += gait.tail * Curve::cycle(hind - 0.25F);
  posture.tail_lift += gait.tail * 0.5F * Curve::cycle((hind * beats) - 0.2F);
  posture.ears_turned +=
      gait.ears * (0.5F - (0.5F * Curve::cycle((fore * beats) - 0.1F)));
}

} // namespace Render::Wildlife
