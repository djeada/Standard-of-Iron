#include "render/creature/horse/horse_clip_contact.h"

#include <algorithm>
#include <cmath>

#include "animation/bpat/bpat_playback.h"
#include "animation/bpat/bpat_registry.h"

namespace Render::Creature::Pipeline {

auto horse_clip_contact_y(std::uint16_t clip_id,
                          float phase) noexcept -> std::optional<float> {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(
      Render::Creature::Bpat::k_species_horse);
  if (blob == nullptr || clip_id >= blob->clip_count()) {
    return std::nullopt;
  }

  auto const playback = resolve_bpat_playback(blob, clip_id, phase);
  if (!playback.valid()) {
    return std::nullopt;
  }

  auto const contacts = blob->frame_contacts();
  if (playback.global_frame >= contacts.size()) {
    return std::nullopt;
  }
  float const current = contacts[playback.global_frame].foot_y;
  if (playback.next_global_frame >= contacts.size()) {
    return current;
  }
  // Both the baked frame and the interpolated pose can be drawn. Clear
  // the lower of the two without pulling a rising hoof back to the floor.
  float const blended = std::lerp(current,
                                  contacts[playback.next_global_frame].foot_y,
                                  std::clamp(playback.frame_lerp, 0.0F, 1.0F));
  return std::min(current, blended);
}

} // namespace Render::Creature::Pipeline
