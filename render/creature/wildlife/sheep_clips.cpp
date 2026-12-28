#include <array>

#include "animation/bpat/bpat_format.h"
#include "game/core/component_economy.h"
#include "render/creature/wildlife/sheep.h"
#include "render/creature/wildlife/sheep_build.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/creature/wildlife/wildlife_curves.h"

namespace Render::Wildlife {

namespace {

using namespace Curve;

constexpr float k_graze_reach = -2.02F;

constexpr Gait k_walk{.stride = 0.30F,
                      .stance = 0.64F,
                      .lift = 0.042F,
                      .reach = 0.070F,
                      .flex = 0.55F,
                      .footfall = {0.75F, 0.25F, 0.0F, 0.5F},
                      .bob = 0.011F,
                      .sway = 0.013F,
                      .nod = 0.07F,
                      .tail = 0.16F};
constexpr Gait k_trot{.stride = 0.29F,
                      .stance = 0.44F,
                      .lift = 0.066F,
                      .reach = 0.080F,
                      .flex = 0.80F,
                      .footfall = {0.0F, 0.5F, 0.5F, 0.0F},
                      .bob = -0.021F,
                      .sway = 0.009F,
                      .nod = 0.06F,
                      .tail = 0.30F,
                      .ears = 0.20F};
constexpr Gait k_run{.stride = 0.385F,
                     .stance = 0.32F,
                     .lift = 0.095F,
                     .reach = 0.150F,
                     .flex = 1.00F,
                     .footfall = {0.0F, 0.88F, 0.52F, 0.42F},
                     .bob = -0.024F,
                     .rock = 0.034F,
                     .arch = 0.022F,
                     .crouch = 0.014F,
                     .nod = 0.09F,
                     .tail = 0.34F,
                     .ears = 0.45F};

auto breathing(float t, float breaths) -> Posture {
  Posture p;
  p.chest.setY(0.007F * wave(t * breaths));
  p.hips.setY(0.004F * wave(t * breaths));
  return p;
}

auto idle(float t) -> Posture {
  constexpr std::array<Key, 7> k_gaze{{{0.00F, 0.0F},
                                       {0.14F, 0.34F},
                                       {0.36F, 0.34F},
                                       {0.48F, -0.10F},
                                       {0.70F, -0.30F},
                                       {0.88F, 0.0F},
                                       {1.00F, 0.0F}}};
  float const chewing = 0.5F + (0.5F * wave(t * 7.0F));
  Posture p = breathing(t, 3.0F);
  p.hips.setX(0.016F * wave(t));
  p.chest.setX(0.009F * wave(t));
  p.neck_yaw = 0.55F * keyed(t, k_gaze);
  p.head_yaw = 0.50F * keyed(t, k_gaze);
  p.neck_pitch = -0.10F + (0.03F * wave(t * 3.0F));
  p.jaw = 0.16F * chewing * swell(t, 0.05F, 0.10F, 0.60F, 0.68F);
  p.ear_swivel = (0.55F * blip(t, 0.22F, 0.05F)) - (0.55F * blip(t, 0.74F, 0.05F));
  p.tail_sway = 0.70F * wave(t * 14.0F) * swell(t, 0.52F, 0.56F, 0.62F, 0.68F);
  return p;
}

auto graze(float t) -> Posture {
  float const down = sheep_graze_amount(t);
  float const crop = wave(t * 9.0F) * down;
  Posture p = breathing(t, 3.0F);
  p.chest.setY(p.chest.y() - (0.052F * down));
  p.hips.setY(p.hips.y() - (0.006F * down));
  p.neck_pitch = k_graze_reach * down;
  p.neck_yaw = 0.16F * wave((t - 0.3F) * 2.5F) * down;
  p.head_pitch = (1.04F * down) + (0.09F * crop);
  p.jaw = 0.10F * (down + crop);
  p.ear_swivel = (0.5F * blip(t, 0.45F, 0.03F)) - (0.4F * blip(t, 0.62F, 0.03F));
  p.tail_sway = 0.75F * wave(t * 18.0F) * swell(t, 0.36F, 0.39F, 0.44F, 0.48F);
  // One forefoot rests ahead of the other so the muzzle can reach the grass.
  p.feet[0].shift.setZ(0.055F * down);
  p.feet[1].shift.setZ(-0.040F * down);
  return p;
}

auto walk(float t) -> Posture {
  Posture p;
  add_stride(p, k_walk, t);
  p.neck_pitch -= 0.16F;
  p.head_pitch += 0.10F;
  return p;
}

auto trot(float t) -> Posture {
  Posture p;
  add_stride(p, k_trot, t);
  p.tail_lift += 0.35F;
  return p;
}

auto run(float t) -> Posture {
  Posture p;
  add_stride(p, k_run, t);
  p.neck_pitch -= 0.30F;
  p.head_pitch += 0.34F;
  p.tail_lift += 0.70F;
  return p;
}

// The one death in the game that is played for a laugh: a hop, a wobble, and over it
// goes onto its back with its legs in the air, where they spring to a stop.
auto die(float t) -> Posture {
  constexpr float k_landing = 0.56F;
  float const since = std::max(t - k_landing, 0.0F) / (1.0F - k_landing);
  float const fade = std::exp(-2.6F * since) * (1.0F - ease(since));
  float const tip =
      std::pow(std::clamp((t - 0.14F) / (k_landing - 0.14F), 0.0F, 1.0F), 3.0F);
  float const hop = 0.085F * blip(t, 0.15F, 0.15F);
  float const bounce = 0.045F * std::fabs(wave(since * 1.5F)) * std::exp(-5.0F * since);
  float const splay = rise(t, 0.42F, 0.70F);
  float const spring = wave(since * 2.9F) * fade;

  Posture p;
  for (Foot& foot : p.feet) {
    foot.shift.setY(hop);
  }
  p.hips.setY(hop);
  p.chest.setY(hop);
  roll_over(p,
            k_sheep_anatomy,
            -3.02F * tip,
            {0.006F * wave(t * 14.0F) * swell(t, 0.0F, 0.03F, 0.06F, 0.16F),
             (-0.255F * tip) + bounce,
             0.0F});
  p.neck_pitch = 0.30F * tip;
  p.head_yaw = 0.12F * spring;
  p.head_pitch = 0.25F * hop / 0.085F;
  p.jaw = 0.25F * splay;
  p.ears_turned = blip(t, 0.15F, 0.15F);
  p.tail_lift = 0.6F * blip(t, 0.2F, 0.2F);
  p.tail_sway = 0.25F * spring;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    float const out = i % 2U == 0U ? 1.0F : -1.0F;
    float const along = i < 2U ? 1.0F : -1.0F;
    p.feet[i].shift += QVector3D(
        out * ((0.050F * splay) + (0.055F * spring * (i % 2U == 0U ? 1.0F : -0.8F))),
        -0.02F * splay,
        along * ((0.045F * splay) + (0.050F * spring)));
  }
  return p;
}

auto dead(float) -> Posture {
  return die(1.0F);
}

// All four feet off the ground and a shove sideways, landing back where it stood.
auto startle(float t) -> Posture {
  float const shy = swell(t, 0.0F, 0.16F, 0.34F, 1.0F);
  float const hop = swell(t, 0.04F, 0.24F, 0.26F, 0.56F);
  float const land = blip(t, 0.62F, 0.14F);
  Posture p;
  p.hips = {0.130F * shy, (0.080F * hop) - (0.030F * land), 0.0F};
  p.chest = {0.075F * shy, (0.090F * hop) - (0.036F * land), 0.0F};
  p.neck_pitch = 0.42F * shy;
  p.neck_yaw = -0.45F * shy;
  p.head_pitch = -0.22F * shy;
  p.jaw = 0.30F * shy;
  p.ears_turned = shy;
  p.tail_lift = 0.80F * shy;
  p.tail_sway = -0.40F * shy;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    bool const front = i < 2U;
    p.feet[i].shift = {(front ? 0.075F : 0.130F) * rise(hop, 0.0F, 0.6F) * shy,
                       0.105F * hop,
                       (front ? 0.030F : -0.055F) * hop};
    p.feet[i].flex = 0.80F * hop;
  }
  return p;
}

// Head high, ears pricked, now and then a stamp of the forefoot.
auto alert(float t) -> Posture {
  float const stamp = swell(t, 0.44F, 0.52F, 0.54F, 0.58F);
  Posture p = breathing(t, 4.0F);
  p.neck_pitch = 0.20F + (0.02F * wave(t * 2.0F));
  p.neck_yaw = 0.26F * wave(t);
  p.head_pitch = -0.08F;
  p.head_yaw = 0.18F * wave(t);
  p.ears_turned = 1.0F;
  p.ear_swivel = 0.35F * wave((t * 2.0F) + 0.2F);
  p.tail_lift = 0.18F;
  p.feet[1].shift = {0.0F, 0.075F * stamp, 0.030F * stamp};
  p.feet[1].flex = 0.70F * stamp;
  return p;
}

// Legs folded underneath, chewing the cud.
auto rest(float t) -> Posture {
  float const doze = swell(t, 0.58F, 0.68F, 0.86F, 0.95F);
  Posture p = breathing(t, 4.0F);
  p.hips += QVector3D(0.014F, -0.222F, 0.0F);
  p.chest += QVector3D(0.0F, -0.240F, 0.0F);
  p.neck_pitch = -0.12F - (0.40F * doze);
  p.neck_yaw = 0.30F * swell(t, 0.08F, 0.16F, 0.34F, 0.44F);
  p.head_pitch = 0.10F * doze;
  p.jaw = (0.09F + (0.09F * wave(t * 13.0F))) * swell(t, 0.02F, 0.06F, 0.50F, 0.56F);
  p.ear_swivel = (0.6F * blip(t, 0.26F, 0.03F)) - (0.6F * blip(t, 0.80F, 0.03F));
  p.tail_lift = 0.25F;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    bool const front = i < 2U;
    p.feet[i].shift = {0.0F, 0.022F, front ? -0.030F : 0.045F};
    p.feet[i].flex = front ? 1.80F : -0.95F;
  }
  return p;
}

constexpr float k_butt_contact = Engine::Core::WildlifeComponent::k_bite_impact_phase;

// Rocks back on its haunches, drops its head and throws all it weighs into its brow.
auto butt(float t) -> Posture {
  float const coil = swell(t, 0.0F, 0.14F, 0.17F, k_butt_contact);
  float const ram = swell(t, 0.17F, k_butt_contact, 0.36F, 0.72F);
  float const jolt = blip(t, k_butt_contact + 0.05F, 0.06F);
  float const shake = wave((t - 0.62F) * 7.0F) * swell(t, 0.62F, 0.68F, 0.84F, 0.96F);

  Posture p;
  p.hips = (QVector3D(0.0F, -0.040F, -0.070F) * coil) +
           (QVector3D(0.0F, 0.050F, 0.150F) * ram);
  p.chest = (QVector3D(0.0F, 0.045F, -0.080F) * coil) +
            (QVector3D(0.0F, -0.045F, 0.190F) * ram);
  p.chest.setZ(p.chest.z() - (0.045F * jolt));
  p.neck_pitch = (0.34F * coil) - (0.62F * ram);
  p.head_pitch = (0.10F * coil) - (0.42F * ram) + (0.18F * jolt);
  p.head_yaw = 0.30F * shake;
  p.neck_yaw = 0.12F * shake;
  p.ears_turned = std::max(coil, ram);
  p.ear_swivel = 0.6F * shake;
  p.tail_lift = 0.7F * ram;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    bool const front = i < 2U;
    float const lead = i % 2U == 0U ? 1.0F : 0.82F;
    p.feet[i].shift = {0.0F,
                       front ? (0.085F * coil * lead) : 0.0F,
                       front ? (0.150F * ram * lead) - (0.030F * coil) : 0.0F};
    p.feet[i].flex = front ? 0.8F * coil : 0.0F;
  }
  return p;
}

using Animation::StateId;

constexpr std::array k_clips{
    Clip{StateId::Idle, {"idle", 72U, 12.0F, true}, &idle},
    Clip{StateId::Hold, {"graze", 168U, 24.0F, true}, &graze},
    Clip{StateId::Walk, {"walk", 28U, 28.0F, true}, &walk, &k_walk},
    Clip{StateId::Run, {"run", 24U, 40.0F, true}, &run, &k_run},
    Clip{StateId::Die, {"die", 48U, 40.0F, false}, &die},
    Clip{StateId::Dead, {"dead", 1U, 1.0F, true}, &dead},
    Clip{StateId::WildlifeStartle, {"startle", 26U, 30.0F, false}, &startle},
    Clip{StateId::WildlifeTense, {"alert", 84U, 24.0F, true}, &alert},
    Clip{StateId::WildlifeTrot, {"trot", 22U, 36.0F, true}, &trot, &k_trot},
    Clip{StateId::WildlifeRest, {"rest", 108U, 12.0F, true}, &rest},
    Clip{StateId::AttackMelee,
         {"butt", 32U, 30.0F, false},
         &butt,
         nullptr,
         k_butt_contact},
};
static_assert(clips_follow(k_clips, Animation::k_sheep_clip_states));

} // namespace

auto sheep_graze_amount(float phase) noexcept -> float {
  return swell(phase, 0.0F, 0.28F, 0.72F, 1.0F);
}

constinit const Breed k_sheep_breed{
    .name = "sheep",
    .bpat_species = Render::Creature::Bpat::k_species_sheep,
    .kind = Render::Creature::Pipeline::CreatureKind::Sheep,
    .asset = Render::Creature::Pipeline::k_sheep_asset,
    .role_count = static_cast<std::uint8_t>(SheepRole::Count),
    .anatomy = &k_sheep_anatomy,
    .clips = k_clips,
    .skin = &grow_sheep,
};

} // namespace Render::Wildlife
