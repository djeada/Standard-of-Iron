#include "render/equipment/horse/horse_attachment_archetype.h"

#include "render/creature/horse/horse_anatomy.h"

namespace Render::GL {

namespace {

auto anatomy() -> const Render::Horse::HorseAnatomy& {
  static const auto baseline = Render::Horse::make_horse_anatomy({});
  return baseline;
}

} // namespace

auto horse_baseline_back_center_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().saddle_center};
}

auto horse_baseline_barrel_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().barrel_center};
}

auto horse_baseline_chest_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().chest};
}

auto horse_baseline_rump_frame() noexcept -> HorseAttachmentFrame {
  auto const& a = anatomy();
  return {.origin = {0.0F, a.rear_leg_root.y(), a.croup.z()}};
}

auto horse_baseline_neck_base_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().neck_base};
}

auto horse_baseline_head_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().poll};
}

auto horse_baseline_muzzle_frame() noexcept -> HorseAttachmentFrame {
  return {.origin = anatomy().face_tip};
}

} // namespace Render::GL
