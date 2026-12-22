#include <array>

#include "animation/bpat/bpat_format.h"
#include "game/core/component_economy.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/creature/wildlife/wildlife_curves.h"
#include "render/creature/wildlife/wolf.h"
#include "render/creature/wildlife/wolf_build.h"

namespace Render::Wildlife {

namespace {

using namespace Curve;

constexpr float k_bite_contact = Engine::Core::WildlifeComponent::k_bite_impact_phase;

constexpr Gait k_stalk{.stride = 0.26F,
                       .stance = 0.70F,
                       .lift = 0.040F,
                       .reach = 0.060F,
                       .flex = 0.95F,
                       .footfall = {0.75F, 0.25F, 0.0F, 0.5F},
                       .bob = 0.005F,
                       .sway = 0.016F,
                       .crouch = 0.085F,
                       .nod = 0.01F,
                       .tail = 0.05F};
constexpr Gait k_walk{.stride = 0.40F,
                      .stance = 0.62F,
                      .lift = 0.052F,
                      .reach = 0.092F,
                      .flex = 0.70F,
                      .footfall = {0.75F, 0.25F, 0.0F, 0.5F},
                      .bob = 0.013F,
                      .sway = 0.018F,
                      .nod = 0.05F,
                      .tail = 0.12F,
                      .ears = 0.05F};
constexpr Gait k_trot{.stride = 0.42F,
                      .stance = 0.42F,
                      .lift = 0.085F,
                      .reach = 0.120F,
                      .flex = 1.00F,
                      .footfall = {0.0F, 0.5F, 0.5F, 0.0F},
                      .bob = -0.017F,
                      .sway = 0.007F,
                      .crouch = 0.012F,
                      .nod = 0.03F,
                      .tail = 0.10F,
                      .ears = 0.12F};
constexpr Gait k_run{.stride = 0.52F,
                     .stance = 0.29F,
                     .lift = 0.120F,
                     .reach = 0.230F,
                     .flex = 1.15F,
                     .footfall = {0.0F, 0.90F, 0.50F, 0.40F},
                     .bob = -0.016F,
                     .rock = 0.042F,
                     .arch = 0.040F,
                     .crouch = 0.040F,
                     .nod = 0.07F,
                     .tail = 0.16F,
                     .ears = 0.35F};

auto idle(float t) -> Posture {
  constexpr std::array<Key, 9> k_gaze{{{0.00F, 0.05F},
                                       {0.08F, 0.38F},
                                       {0.27F, 0.38F},
                                       {0.36F, 0.00F},
                                       {0.50F, 0.00F},
                                       {0.58F, -0.42F},
                                       {0.78F, -0.42F},
                                       {0.90F, 0.05F},
                                       {1.00F, 0.05F}}};
  float const lean =
      swell(t, 0.90F, 1.00F, 2.0F, 3.0F) + (1.0F - rise(t, 0.30F, 0.40F));
  float const scenting = swell(t, 0.36F, 0.41F, 0.47F, 0.54F);
  Posture p;
  p.chest = {(lean - 0.5F) * 0.022F, 0.009F * wave(t * 3.0F), 0.0F};
  p.hips = {(lean - 0.5F) * 0.034F, 0.004F * wave(t * 3.0F), 0.0F};
  p.neck_yaw = keyed(t, k_gaze) * 0.6F;
  p.head_yaw = keyed(t, k_gaze) * 0.5F;
  p.neck_pitch = (0.10F * wave(t * 3.0F - 0.1F)) * 0.3F + (0.14F * scenting) -
                 (0.10F * blip(t, 0.88F, 0.06F));
  p.head_pitch = scenting * (0.22F + (0.04F * wave(t * 28.0F)));
  p.ear_swivel = (0.7F * blip(t, 0.05F, 0.04F)) - (0.7F * blip(t, 0.55F, 0.04F));
  p.tail_sway = (0.10F * wave(t * 2.0F)) + (0.04F * wave((t * 5.0F) + 0.2F));
  return p;
}

auto stalk(float t) -> Posture {
  Posture p;
  add_stride(p, k_stalk, t);
  p.neck_pitch -= 0.92F;
  p.head_pitch += 0.86F;
  p.ears_turned = 0.35F;
  p.tail_lift = -0.12F;
  return p;
}

auto walk(float t) -> Posture {
  Posture p;
  add_stride(p, k_walk, t);
  p.neck_pitch -= 0.22F;
  p.head_pitch += 0.14F;
  return p;
}

auto trot(float t) -> Posture {
  Posture p;
  add_stride(p, k_trot, t);
  p.neck_pitch -= 0.42F;
  p.head_pitch += 0.36F;
  p.tail_lift += 0.15F;
  return p;
}

auto run(float t) -> Posture {
  Posture p;
  add_stride(p, k_run, t);
  p.neck_pitch -= 0.62F;
  p.head_pitch += 0.56F;
  p.ears_turned += 0.30F;
  p.tail_lift += 0.42F;
  p.tail_curl = 0.18F;
  return p;
}

auto bite(float t) -> Posture {
  float const strike = swell(t, 0.13F, k_bite_contact, 0.52F, 1.0F);
  float const coil = rise(t, 0.0F, 0.13F) * (1.0F - rise(t, 0.13F, k_bite_contact));
  float const grip = swell(t, k_bite_contact, 0.36F, 0.52F, 0.76F);
  float const worry = wave((t - k_bite_contact) * 3.0F) * grip;

  Posture p;
  p.hips = QVector3D(0.0F, -0.030F, -0.050F) * coil +
           QVector3D(0.0F, 0.016F, 0.200F) * strike;
  p.chest = QVector3D(0.0F, -0.055F, -0.030F) * coil +
            QVector3D(0.05F * worry, -0.075F, 0.275F) * strike;
  p.hips.setY(p.hips.y() - 0.030F);
  p.chest.setY(p.chest.y() - 0.030F);
  p.neck_pitch = -0.55F + (0.30F * coil) - (0.10F * strike);
  p.head_pitch = 0.45F + (0.25F * coil) - (0.25F * strike);
  p.neck_yaw = 0.35F * worry;
  p.head_yaw = 0.40F * worry;
  p.head_roll = -0.30F * grip;
  p.jaw = 0.80F * coil;
  p.ears_turned = 1.0F;
  p.tail_lift = 0.35F * strike;
  p.tail_sway = -0.20F * worry;
  for (std::size_t front : {0U, 1U}) {
    float const lead = front == 0U ? 1.0F : 0.86F;
    p.feet[front].shift = {0.0F,
                           0.05F * blip(strike, 0.5F, 0.5F) * (t < 0.4F ? 1.0F : 0.6F),
                           0.25F * strike * lead};
  }
  return p;
}

auto die(float t) -> Posture {
  float const buckle = rise(t, 0.0F, 0.22F);
  float const fall = rise(t, 0.05F, 0.58F) * rise(t, 0.0F, 0.58F);
  float const tip = rise(t, 0.18F, 0.70F);
  float const head = rise(t, 0.20F, 0.78F);
  float const settle = t > 0.58F
                           ? std::exp(-9.0F * (t - 0.58F)) * wave((t - 0.58F) * 3.2F) *
                                 (1.0F - rise(t, 0.8F, 1.0F))
                           : 0.0F;
  Posture p;
  roll_over(p,
            k_wolf_anatomy,
            -1.46F * tip,
            {0.16F * tip,
             (-0.372F * fall) - (0.03F * buckle * (1.0F - tip)) + (0.02F * settle),
             0.0F});
  p.neck_pitch = -0.55F * head;
  p.neck_yaw = 0.34F * head;
  p.head_pitch = 0.20F * head;
  p.jaw = 0.22F * head;
  p.ears_turned = 1.0F - (0.5F * head);
  p.tail_lift = 0.30F * blip(t, 0.35F, 0.35F);
  p.tail_sway = 0.45F * head;
  float const kick = wave(t * 3.5F) * swell(t, 0.0F, 0.06F, 0.12F, 0.34F);
  constexpr std::array<float, k_leg_count> k_sprawl{0.10F, -0.02F, -0.09F, 0.05F};
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    p.feet[i].shift +=
        QVector3D(0.14F * tip, 0.0F, (k_sprawl[i] * tip) + (0.03F * kick));
    p.feet[i].flex = 0.55F * tip;
  }
  return p;
}

auto dead(float) -> Posture {
  return die(1.0F);
}

auto crouch(float t) -> Posture {
  Posture p;
  p.chest = {0.010F * wave(t), -0.100F + (0.007F * wave(t * 3.0F)), 0.010F};
  p.hips = {-0.010F * wave(t), -0.065F + (0.004F * wave(t * 3.0F)), 0.0F};
  p.neck_pitch = -0.95F + (0.05F * wave((t * 2.0F) + 0.2F));
  p.head_pitch = 0.92F;
  p.neck_yaw = 0.16F * wave(t);
  p.head_yaw = 0.12F * wave(t);
  p.ears_turned = 0.70F;
  p.ear_swivel = (0.5F * blip(t, 0.18F, 0.05F)) - (0.5F * blip(t, 0.62F, 0.05F));
  p.jaw = 0.16F + (0.05F * wave(t * 6.0F));
  p.tail_lift = 0.12F;
  p.tail_sway = 0.10F * wave((t * 2.0F) + 0.1F);
  return p;
}

auto flinch(float t) -> Posture {
  float const recoil = swell(t, 0.0F, 0.14F, 0.20F, 1.0F);
  Posture p;
  p.chest = QVector3D(0.05F, -0.050F, -0.075F) * recoil;
  p.hips = QVector3D(-0.02F, -0.060F, -0.040F) * recoil;
  p.spine_arch = 0.03F * recoil;
  p.neck_pitch = -0.30F + (0.55F * recoil);
  p.head_pitch = 0.25F;
  p.neck_yaw = 0.40F * recoil;
  p.head_roll = 0.30F * recoil;
  p.jaw = 0.45F * recoil;
  p.ears_turned = 1.0F;
  p.tail_lift = -0.45F * recoil;
  return p;
}

// Lying like a sphinx, head up, now and then dropping it onto the forepaws.
auto rest(float t) -> Posture {
  float const doze = swell(t, 0.35F, 0.47F, 0.82F, 0.94F);
  float const breath = wave(t * 4.0F);
  Posture p;
  p.hips = {0.022F, -0.318F + (0.004F * breath), 0.0F};
  p.chest = {0.0F, -0.288F + (0.008F * breath), 0.0F};
  p.neck_pitch = -0.18F - (1.05F * doze) + (0.02F * breath);
  p.head_pitch = 0.08F + (0.92F * doze);
  p.neck_yaw = 0.32F * swell(t, 0.04F, 0.10F, 0.18F, 0.26F);
  p.ear_swivel = (0.7F * blip(t, 0.12F, 0.04F)) - (0.6F * blip(t, 0.66F, 0.03F));
  p.ears_turned = 0.15F * doze;
  p.tail_lift = 0.42F;
  p.tail_sway = 0.55F + (0.10F * blip(t, 0.55F, 0.05F));
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    bool const front = i < 2U;
    p.feet[i].shift = {0.0F, 0.0F, front ? 0.150F : 0.125F};
    p.feet[i].flex = front ? -1.05F : -0.95F;
  }
  return p;
}

auto howl(float t) -> Posture {
  float const raised = swell(t, 0.02F, 0.22F, 0.78F, 0.98F);
  float const voice = swell(t, 0.18F, 0.28F, 0.70F, 0.84F);
  Posture p;
  p.hips = QVector3D(0.0F, -0.050F, 0.020F) * raised;
  p.chest = {0.0F, (0.012F * raised) + (0.006F * wave(t * 2.0F)), -0.012F * raised};
  p.neck_pitch = (0.34F * raised) + (0.012F * wave(t * 12.0F) * voice);
  p.head_pitch = 0.72F * raised;
  p.head_yaw = 0.10F * wave(t) * voice;
  p.jaw = 0.42F * voice;
  p.ears_turned = 0.80F * raised;
  p.tail_lift = -0.10F * raised;
  return p;
}

using Animation::StateId;

constexpr std::array k_clips{
    Clip{StateId::Idle, {"idle", 84U, 12.0F, true}, &idle},
    Clip{StateId::Hold, {"stalk", 32U, 22.0F, true}, &stalk, &k_stalk},
    Clip{StateId::Walk, {"walk", 28U, 28.0F, true}, &walk, &k_walk},
    Clip{StateId::Run, {"run", 24U, 44.0F, true}, &run, &k_run},
    Clip{StateId::AttackMelee,
         {"bite", 32U, 30.0F, false},
         &bite,
         nullptr,
         k_bite_contact},
    Clip{StateId::Die, {"die", 32U, 26.0F, false}, &die},
    Clip{StateId::Dead, {"dead", 1U, 1.0F, true}, &dead},
    Clip{StateId::WildlifeTense, {"crouch", 72U, 24.0F, true}, &crouch},
    Clip{StateId::WildlifeStartle, {"flinch", 20U, 36.0F, false}, &flinch},
    Clip{StateId::WildlifeTrot, {"trot", 24U, 36.0F, true}, &trot, &k_trot},
    Clip{StateId::WildlifeRest, {"rest", 108U, 12.0F, true}, &rest},
    Clip{StateId::WildlifeCall, {"howl", 55U, 12.0F, true}, &howl},
};
static_assert(clips_follow(k_clips, Animation::k_wolf_clip_states));

} // namespace

constinit const Breed k_wolf_breed{
    .name = "wolf",
    .bpat_species = Render::Creature::Bpat::k_species_wolf,
    .kind = Render::Creature::Pipeline::CreatureKind::Wolf,
    .asset = Render::Creature::Pipeline::k_wolf_asset,
    .role_count = static_cast<std::uint8_t>(WolfRole::Count),
    .anatomy = &k_wolf_anatomy,
    .clips = k_clips,
    .skin = &grow_wolf,
};

} // namespace Render::Wildlife
