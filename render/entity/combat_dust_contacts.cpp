#include <algorithm>
#include <cmath>

#include "game/accessibility/motion_settings.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "render/entity/combat_dust_renderer_internal.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL::combat_dust_detail {

namespace {

using Contact = Engine::Core::RpgContactPresentationComponent::Entry;
using Engine::Core::RpgContactOutcome;
using Engine::Core::StruckMatter;

struct Flying {
  QVector3D color;
  float radius{0.0F};
};

// What flies from the place where a weapon met something. A man loses paint and
// plaster, never blood: the game is for young players too. Chips are seen by the light
// of the day. Only struck metal throws light of its own.
struct Loosened {
  Flying pieces;
  Flying sparks;
  float energy{0.0F};
  float dust{0.0F};
};

constexpr QVector3D k_plaster{0.60F, 0.53F, 0.42F};
constexpr QVector3D k_bone{0.50F, 0.42F, 0.28F};
constexpr QVector3D k_stone{0.40F, 0.30F, 0.17F};
constexpr QVector3D k_struck_metal{1.00F, 0.66F, 0.24F};

[[nodiscard]] auto loosened_from(StruckMatter matter) -> Loosened {
  switch (matter) {
  case StruckMatter::Flesh:
    return {.pieces = {k_plaster, 0.30F}, .dust = 1.0F};
  case StruckMatter::Bone:
    return {.pieces = {k_bone, 0.26F}, .dust = 0.8F};
  case StruckMatter::Iron:
    return {.sparks = {k_struck_metal, 0.36F}, .energy = 1.1F};
  case StruckMatter::Scenery:
    return {.pieces = {k_stone, 0.26F},
            .sparks = {k_struck_metal, 0.26F},
            .energy = 0.85F,
            .dust = 1.8F};
  }
  return {};
}

[[nodiscard]] auto loosened_by(const Contact& contact) -> Loosened {
  if (contact.matter == StruckMatter::Scenery) {
    return loosened_from(contact.matter);
  }
  switch (contact.outcome) {
  case RpgContactOutcome::Damage:
    return loosened_from(contact.matter);
  case RpgContactOutcome::Block:
    return {.sparks = {k_struck_metal, 0.30F}, .energy = 0.95F};
  case RpgContactOutcome::PerfectGuard:
    return {.sparks = {QVector3D(1.00F, 0.90F, 0.64F), 0.44F}, .energy = 1.3F};
  case RpgContactOutcome::GuardBreak:
    return {.sparks = {k_struck_metal, 0.48F}, .energy = 1.2F, .dust = 1.0F};
  case RpgContactOutcome::Dodge:
    break;
  }
  return {};
}

void draw_contact(FrameSubmitter& renderer,
                  const Contact& contact,
                  const GroundDustAppearance& dust,
                  float animation_time) {
  bool const calm = Game::Accessibility::MotionSettings::reduced_motion();
  auto const loose = loosened_by(contact);
  float const size = std::sqrt(contact.intensity) * (calm ? 0.65F : 1.0F);
  float const force = contact.intensity * (calm ? 0.5F : 1.0F);
  QVector3D const point(contact.x, contact.y, contact.z);
  QVector3D const way(contact.way_x, contact.way_y, contact.way_z);

  if (loose.pieces.radius > 0.0F) {
    renderer.spatter(point,
                     loose.pieces.color,
                     loose.pieces.radius * size,
                     force,
                     contact.age,
                     way,
                     contact.height);
  }
  if (loose.energy > 0.0F) {
    renderer.metal_spark(point,
                         loose.sparks.color,
                         loose.sparks.radius * size,
                         loose.energy * force,
                         contact.age,
                         way);
  }
  if (loose.dust > 0.0F && !calm) {
    float const left = 1.0F - (contact.age / contact.lifetime);
    renderer.combat_dust(point - QVector3D(0.0F, 0.10F, 0.0F),
                         dust.color,
                         0.30F * loose.dust * (1.4F - (0.4F * left)),
                         0.28F * loose.dust * left * left * dust.intensity_scale,
                         animation_time + (contact.x * 0.19F) + (contact.z * 0.13F));
  }
}

} // namespace

void render_weapon_contacts(FrameSubmitter& renderer,
                            Engine::Core::World& world,
                            const EffectSight& sight,
                            const GroundDustAppearance& dust,
                            float animation_time) {
  for (auto [id, contacts] :
       world.view<const Engine::Core::RpgContactPresentationComponent>()) {
    if (world.has<Engine::Core::PendingRemovalComponent>(id)) {
      continue;
    }
    for (auto const& contact : contacts.entries) {
      if (contact.age < contact.lifetime && sight.reaches(contact.x, contact.z, 2.0F)) {
        draw_contact(renderer, contact, dust, animation_time);
      }
    }
  }
}

} // namespace Render::GL::combat_dust_detail
