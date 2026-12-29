#include "render/entity/vessel_renderer.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "animation/clip_manifest.h"
#include "animation/pose_interpolation.h"
#include "animation/rig/humanoid_proportions.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/nation_id.h"
#include "game/core/vessel.h"
#include "game/core/world.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_submission_context.h"
#include "render/creature/skeleton.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/dock_ship.h"
#include "render/entity/registry.h"
#include "render/entity/rowing.h"
#include "render/entity/town_palette.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_context.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/frame/vessel_wake.h"

namespace Render::GL {
namespace {

namespace Vessels = Game::Visuals::Vessels;
using Engine::Core::VesselComponent;
using Vessels::Kind;

constexpr float k_turn = 2.0F * std::numbers::pi_v<float>;

struct NationVessels {
  std::array<std::array<const BuildingArchetypeSet*, 2>, Vessels::k_kinds.size()> hulls;
  const BuildingArchetypeSet* oar{nullptr};
};

auto vessels_of(bool punic) -> const NationVessels& {
  auto const load = [](const DockLook& look) {
    NationVessels vessels;
    for (auto const kind : Vessels::k_kinds) {
      for (bool const moored : {false, true}) {
        vessels.hulls[static_cast<std::size_t>(kind)][moored ? 1U : 0U] =
            &building_archetype_set(vessel_archetype_name(look, kind, moored));
      }
    }
    vessels.oar = &building_archetype_set(std::string(look.vessel_prefix) + "oar");
    return vessels;
  };
  static std::array<NationVessels, 2> const all{load(roman_dock_look()),
                                                load(carthage_dock_look())};
  return all[punic ? 1U : 0U];
}

auto vessel_in(const DrawContext& ctx) -> const VesselComponent* {
  return ctx.world != nullptr && ctx.entity != nullptr
             ? ctx.world->try_get<VesselComponent>(ctx.entity->get_id())
             : nullptr;
}

// The hull with its bow ahead, as the swell has it now. A small boat dances, a ship
// hardly stirs.
auto rocking(const DrawContext& ctx, const VesselComponent& vessel) -> QMatrix4x4 {
  bool const small = vessel.kind == Kind::Boat;
  float const at = (ctx.animation_time * (small ? 1.0F : 0.55F)) +
                   (static_cast<float>(ctx.entity->get_id() % 97U) * 0.71F);
  float const lively = (small ? 1.0F : 0.35F) * (1.0F + (0.5F * vessel.effort));
  QMatrix4x4 model = ctx.model;
  model.translate(0.0F, lively * 0.010F * std::sin(at * 1.3F), 0.0F);
  // The bow lifts a little with every pull.
  float const surge = vessel.effort * std::sin(vessel.stroke() * k_turn);
  model.rotate(
      (lively * 0.55F * std::sin(at * 0.9F)) - (0.7F * surge), 1.0F, 0.0F, 0.0F);
  model.rotate(lively * 1.5F * std::sin((at * 1.1F) + 1.7F), 0.0F, 0.0F, 1.0F);
  model.rotate(-90.0F, 0.0F, 1.0F, 0.0F);
  return model;
}

auto boat_deck(float x) -> float {
  auto const lines = Vessels::lines_of(Kind::Boat);
  return lines.deck(x / lines.half_length);
}

void draw(ISubmitter& out,
          const QMatrix4x4& model,
          const BuildingArchetypeSet& set,
          const TownPalette& palette) {
  RenderInstance instance;
  instance.archetype = &set.for_state(BuildingState::Normal);
  instance.world = model;
  instance.palette = palette;
  out.render_instance(instance);
}

using BoatOars = std::array<BenchOars, Vessels::k_benches.size()>;

auto draw_oars(ISubmitter& out,
               const QMatrix4x4& boat,
               const VesselComponent& vessel,
               const BuildingArchetypeSet& oar,
               const TownPalette& palette) -> BoatOars {
  BoatOars oars;
  for (std::size_t row = 0; row < oars.size(); ++row) {
    float const bench = Vessels::k_benches[row];
    for (float const side : {-1.0F, 1.0F}) {
      auto& model = oars[row][side > 0.0F ? 1U : 0U];
      model = rowing_oar(boat, bench, side, vessel.stroke(), vessel.effort);
      draw(out, model, oar, palette);
    }
  }
  return oars;
}

// Fit the arms to this bench after animation blending. The rowers need their palettes
// now, so leave the rest of the frame's deferred pose queue alone.
class RowerSubmitter final : public ForwardingSubmitter {
public:
  RowerSubmitter(ISubmitter& out, const BenchOars& oars)
      : ForwardingSubmitter(out)
      , m_oars(oars) {
    if (auto* shared = Creature::Pipeline::resolve_creature_submission(out)) {
      m_shader = shared->current_shader();
      m_immediate.emplace(shared->rigged_meshes(), m_shader);
    }
  }

  auto unwrap_submitter() noexcept -> ISubmitter* override { return this; }

  auto creature_submission() noexcept
      -> Creature::Pipeline::CreatureSubmissionContext* override {
    return m_immediate ? &*m_immediate : nullptr;
  }

  void rigged(const RiggedCreatureCmd& cmd) override { rigged(RiggedCreatureCmd(cmd)); }

  void rigged(RiggedCreatureCmd&& cmd) override {
    fit_rower(cmd, m_oars);
    inner().rigged(std::move(cmd));
  }

private:
  const BenchOars& m_oars;
  Shader* m_shader{nullptr};
  std::optional<Creature::Pipeline::CreatureSubmissionContext> m_immediate;
};

// Two men on their benches, with their backs to the bow.
void draw_rowers(const DrawContext& ctx,
                 ISubmitter& out,
                 const QMatrix4x4& boat,
                 const VesselComponent& vessel,
                 const BoatOars& oars,
                 bool punic) {
  constexpr float k_breath_seconds = 5.0F;
  auto const& rig = nation_civilian_rig(punic);
  if (!rig.valid()) {
    return;
  }
  auto const owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  for (std::uint16_t bench_index = 0; bench_index < oars.size(); ++bench_index) {
    float const bench = Vessels::k_benches[bench_index];
    std::uint32_t const seed = ambient_hash((owner * 31U) + bench_index);
    float const breath = (ctx.animation_time / k_breath_seconds) +
                         (static_cast<float>(seed & 0xFFU) / 255.0F);
    begin_civilian_actors();
    add_civilian_actor(ctx,
                       rig,
                       {.archetype = rig.rowing,
                        .clip = Animation::k_humanoid_row_clip,
                        .phase = vessel.stroke(),
                        .world = rower_seat(boat, bench),
                        .owner_id = owner,
                        .instance = bench_index,
                        .seed = seed,
                        .blend_clip = Animation::k_humanoid_row_rest_clip,
                        .blend_phase = breath - std::floor(breath),
                        .blend_weight = 1.0F - vessel.effort});
    RowerSubmitter rower(out, oars[bench_index]);
    submit_civilian_actors(rower);
  }
}

// The hull parts the surface even while coasting. Blades also stir water when
// the crew turns the boat on the spot, or one side dips lower as the hull rolls.
void draw_wake(const DrawContext& ctx,
               ISubmitter& out,
               const VesselComponent& vessel,
               const BoatOars& oars) {
  float const strength = VesselWake::strength(vessel.pace);
  if (vessel.moored || (strength == 0.0F && vessel.effort == 0.0F)) {
    return;
  }
  constexpr auto k_lines = Vessels::lines_of(Kind::Boat);
  static_assert(Vessels::k_benches.size() * 2U == VesselWake::k_blades);
  auto const forward = ctx.model.column(2).toVector3D().normalized();
  auto const heading = vessel.pace < 0.0F ? -forward : forward;
  VesselWake wake;
  wake.owner = ctx.entity->get_id();
  wake.hull = {ctx.model(0, 3), ctx.model(2, 3), heading.x(), heading.z()};
  wake.shape = {k_lines.half_length * Vessels::k_scale,
                k_lines.half_beam * Vessels::k_scale,
                strength,
                vessel.stroke()};
  std::size_t index = 0;
  for (auto const& pair : oars) {
    for (auto const& oar : pair) {
      auto const tip = oar.map(QVector3D(0.0F, 0.0F, k_rowing_tip));
      wake.dip(index++, tip, ctx.model(1, 3), vessel.effort);
    }
  }
  out.vessel_wake(wake);
}

void render_vessel(const DrawContext& ctx, ISubmitter& out) {
  auto const* vessel = vessel_in(ctx);
  if (vessel == nullptr) {
    return;
  }
  bool const punic = vessel->nation == Game::Systems::NationID::Carthage;
  auto const& vessels = vessels_of(punic);
  auto const seed = ambient_hash(static_cast<std::uint32_t>(ctx.entity->get_id()));
  auto const team = Render::team_color(vessel->owner_id);
  auto const palette = punic ? carthage_town_palette(team, seed, BuildingState::Normal)
                             : roman_town_palette(team, seed, BuildingState::Normal);
  auto const model = rocking(ctx, *vessel);
  draw(out,
       model,
       *vessels.hulls[static_cast<std::size_t>(vessel->kind)][vessel->moored ? 1U : 0U],
       palette);
  if (vessel->kind == Kind::Boat) {
    auto const oars = draw_oars(out, model, *vessel, *vessels.oar, palette);
    draw_rowers(ctx, out, model, *vessel, oars, punic);
    draw_wake(ctx, out, *vessel, oars);
  }
}

} // namespace

auto rowing_oar(const QMatrix4x4& boat,
                float bench,
                float side,
                float phase,
                float effort) -> QMatrix4x4 {
  // A rower at rest still holds both handles. The sweep stays within arm's reach
  // even where the boat is broadest. Lift the spoon clear on the return.
  constexpr float k_rest = -8.0F;
  constexpr float k_clear_of_quay = -2.0F;
  constexpr float k_catch = 15.0F;
  constexpr float k_finish = -24.0F;
  constexpr float k_in_the_water = 31.0F;
  constexpr float k_over_it = 13.0F;
  constexpr float k_dips_within = 0.07F;
  using Animation::PoseInterpolation::smoothstep;
  float const finish = Animation::k_humanoid_row_finish;
  bool const pulls = phase < finish;
  float const share =
      smoothstep(pulls ? phase / finish : (1.0F - phase) / (1.0F - finish));
  float const dipped =
      pulls ? smoothstep(std::min(phase, finish - phase) / k_dips_within) : 0.0F;
  float const forward = std::lerp(k_rest, std::lerp(k_catch, k_finish, share), effort);
  float const down =
      std::lerp(k_clear_of_quay, std::lerp(k_over_it, k_in_the_water, dipped), effort);

  auto const lines = Vessels::lines_of(Kind::Boat);
  float const x = bench - Vessels::k_reach;
  float const t = x / lines.half_length;
  QMatrix4x4 model = boat;
  model.translate(x, lines.rail(t) + 0.045F, side * (lines.beam(t) - 0.005F));
  model.rotate(side > 0.0F ? forward : 180.0F - forward, 0.0F, 1.0F, 0.0F);
  model.rotate(down, 1.0F, 0.0F, 0.0F);
  return model;
}

auto rower_seat(const QMatrix4x4& boat, float bench) -> QMatrix4x4 {
  QMatrix4x4 world = boat;
  world.translate(bench, boat_deck(bench), 0.0F);
  world.rotate(-90.0F, 0.0F, 1.0F, 0.0F);
  for (int const axis : {0, 1, 2}) {
    world.setColumn(axis,
                    QVector4D(world.column(axis).toVector3D().normalized(), 0.0F));
  }
  return world;
}

void fit_rower(RiggedCreatureCmd& rower, const BenchOars& oars) {
  namespace Ik = Render::Humanoid::PosePrimitives;
  using Bone = Render::Humanoid::HumanoidBone;
  using HP = HumanProportions;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  if (rower.bone_palette == nullptr || rower.packed_pose != nullptr ||
      rower.bone_count < bind.size() ||
      rower.bone_count > RiggedCreatureCmd::k_max_owned_bones) {
    return;
  }

  // Resident poses and cached blends belong to the whole crowd. Interpolate the
  // same two skin matrices as the shader before changing this rower's arms alone.
  if (rower.owned_bone_palette.use_count() != 1 || rower.bone_palette_next != nullptr) {
    using Palette = std::array<QMatrix4x4, RiggedCreatureCmd::k_max_owned_bones>;
    auto own = std::make_shared<Palette>();
    for (std::size_t i = 0; i < rower.bone_count; ++i) {
      auto& bone = (*own)[i];
      bone = rower.bone_palette[i];
      if (rower.bone_palette_next != nullptr && rower.palette_lerp > 0.0F) {
        bone += (rower.bone_palette_next[i] - bone) * rower.palette_lerp;
      }
    }
    rower.owned_bone_palette = std::move(own);
  }
  auto& skin = *rower.owned_bone_palette;
  rower.bone_palette = skin.data();
  rower.bone_palette_next = nullptr;
  rower.palette_block = nullptr;
  rower.palette_offset = 0U;
  rower.palette_next_offset = 0U;
  rower.palette_frames_resident = false;
  rower.palette_lerp = 0.0F;

  auto const local = rower.world.inverted();
  for (std::size_t i = 0; i < oars.size(); ++i) {
    bool const left = i == 0U;
    auto const arm = static_cast<std::size_t>(left ? Bone::UpperArmL : Bone::UpperArmR);
    auto const fore = static_cast<std::size_t>(left ? Bone::ForearmL : Bone::ForearmR);
    auto const hand = static_cast<std::size_t>(left ? Bone::HandL : Bone::HandR);
    auto const shaft = local * oars[i];
    auto const grip = shaft.map(QVector3D(0.0F, 0.0F, k_rowing_grip));
    auto const shoulder = skin[arm].map(bind[arm].column(3).toVector3D());
    auto const elbow =
        Ik::solve_arm_ik(shoulder,
                         grip,
                         {.upper_arm_len = HP::UPPER_ARM_LEN,
                          .fore_arm_len = HP::FORE_ARM_LEN,
                          .bend_preference = {left ? -0.5F : 0.5F, -1.0F, -0.4F}});
    auto const upper = Creature::make_bone_basis(shoulder, elbow, {1.0F, 0.0F, 0.0F});
    auto const lower =
        Creature::make_bone_basis(elbow, grip, upper.column(0).toVector3D());
    // The hand mesh curls around +Y, with the index finger at that end.
    // Thumbs point inboard and the mirrored knuckles face up on both hands.
    auto const end = shaft.map(QVector3D(0.0F, 0.0F, -Vessels::k_oar_loom));
    auto const palm =
        Creature::make_bone_basis(grip, end, {0.0F, left ? -1.0F : 1.0F, 0.0F});
    skin[arm] = upper * bind[arm].inverted();
    skin[fore] = lower * bind[fore].inverted();
    skin[hand] = palm * bind[hand].inverted();
  }
}

auto vessel_helm(const DrawContext& ctx) -> QVector3D {
  auto const* vessel = vessel_in(ctx);
  auto const model = vessel != nullptr ? rocking(ctx, *vessel) : ctx.model;
  return model.map(QVector3D(Vessels::k_helm, Vessels::helm_floor(), 0.0F));
}

void register_vessel_renderer(EntityRendererRegistry& registry) {
  // Their meshes have to be known before the level loads them.
  (void)vessels_of(false);
  registry.register_renderer(std::string(k_vessel_renderer), render_vessel);
}

} // namespace Render::GL
