#include "render/entity/civilian_actor.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_render_batch.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/sepulcher_palette.h"
#include "render/entity/nations/civilian_clothing.h"
#include "render/entity/registry.h"
#include "render/equipment/helmets/hair_bun.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/render_archetype.h"
#include "render/frame/world_view.h"
#include "render/math/hash.h"

namespace Render::GL {
namespace {
auto rigs() -> std::array<NationCivilianRig, 2>& {
  static std::array<NationCivilianRig, 2> registered{};
  return registered;
}

auto priest_rigs() -> std::array<NationCivilianRig, 2>& {
  static std::array<NationCivilianRig, 2> registered{};
  return registered;
}

auto crew_rigs() -> std::array<NationCivilianRig, 2>& {
  static std::array<NationCivilianRig, 2> registered{};
  return registered;
}

// Leather wound around the narrow end of each loom. Like the haft of a tool,
// the binding is rigid in the palm and selects a closed hand in the mesh baker.
auto register_rower(Creature::ArchetypeId idle,
                    bool carthage) -> Creature::ArchetypeId {
  auto& registry = Creature::ArchetypeRegistry::instance();
  auto const* base = registry.get(idle);
  constexpr auto k_limit = Creature::Pipeline::k_max_attachment_set_specs;
  if (base == nullptr || base->bake_attachment_count + 2U > k_limit) {
    return Creature::k_invalid_archetype;
  }

  static const auto binding = [] {
    RenderArchetypeBuilder builder("oar_binding");
    builder.add_palette_cylinder(
        {0.0F, -0.065F, 0.0F}, {0.0F, 0.071F, 0.0F}, 0.019F, 0U);
    builder.add_palette_cylinder(
        {0.0F, -0.084F, 0.0F}, {0.0F, -0.055F, 0.0F}, 0.022F, 1U);
    return std::move(builder).build();
  }();

  using Bone = Humanoid::HumanoidBone;
  auto const bind = Humanoid::humanoid_bind_palette();
  auto rower = *base;
  rower.debug_name += "/rower";
  for (auto hand : {Bone::HandL, Bone::HandR}) {
    rower.bake_attachments[rower.bake_attachment_count++] = {
        .archetype = &binding,
        .socket_bone_index = static_cast<std::uint16_t>(hand),
        .local_offset = bind[static_cast<std::size_t>(hand)],
        .palette_role_remap = {Humanoid::k_humanoid_leather_role,
                               Humanoid::k_humanoid_leather_dark_role},
        .grip = Creature::AttachmentGrip::Upright};
  }
  return register_civilian_outfit(registry.register_archetype(rower), carthage);
}

auto batch() -> Render::Creature::Pipeline::CreatureRenderBatch& {
  static thread_local Render::Creature::Pipeline::CreatureRenderBatch shared;
  return shared;
}
} // namespace

auto ambient_hash(std::uint32_t value) noexcept -> std::uint32_t {
  value ^= value >> 16U;
  value *= 0x7feb352dU;
  value ^= value >> 15U;
  value *= 0x846ca68bU;
  return value ^ (value >> 16U);
}

auto civilian_render_scale(const DrawContext& ctx,
                           const NationCivilianRig& rig) -> float {
  constexpr float k_fallback_civilian_scale = 0.56F;
  constexpr float k_fallback_builder_scale = 0.57F;
  if (rig.spec.creature_asset_id == Creature::Pipeline::k_skeleton_humanoid_asset) {
    return ctx.world_view.troop_render_scale(Game::Systems::NationID::IronSepulcher,
                                             Game::Units::TroopType::SkeletonSwordsman,
                                             k_fallback_civilian_scale);
  }
  const auto type = rig.builder  ? Game::Units::TroopType::Builder
                    : rig.healer ? Game::Units::TroopType::Healer
                                 : Game::Units::TroopType::Civilian;
  return ctx.world_view.troop_render_scale(
      rig.carthage ? Game::Systems::NationID::Carthage
                   : Game::Systems::NationID::RomanRepublic,
      type,
      rig.builder ? k_fallback_builder_scale : k_fallback_civilian_scale);
}

void register_nation_priest_rig(bool carthage, NationCivilianRig rig) {
  rig.carthage = carthage;
  rig.healer = true;
  priest_rigs()[carthage ? 1U : 0U] = rig;
}

auto nation_priest_rig(bool carthage) -> const NationCivilianRig& {
  return priest_rigs()[carthage ? 1U : 0U];
}

void register_nation_crew_rig(bool carthage, NationCivilianRig rig) {
  rig.carthage = carthage;
  rig.builder = true;
  crew_rigs()[carthage ? 1U : 0U] = rig;
}

auto nation_crew_rig(bool carthage) -> const NationCivilianRig& {
  return crew_rigs()[carthage ? 1U : 0U];
}

auto sepulcher_ram_crew_rig() -> const NationCivilianRig& {
  static const auto rig = [] {
    // Crew clips need empty hands. Use the skeleton body without a soldier's
    // weapons or the builder's apron, hair and tools.
    NationCivilianRig crew{};
    crew.spec.debug_name = "iron_sepulcher/ram_crew";
    crew.spec.creature_asset_id = Creature::Pipeline::k_skeleton_humanoid_asset;
    crew.spec.animation_manifest.pose_policy =
        Render::Humanoid::HumanoidPosePolicy::SkeletonProportions;
    crew.spec.archetype_id = Creature::ArchetypeRegistry::k_humanoid_base;
    crew.idle = crew.spec.archetype_id;
    crew.working = crew.idle;
    crew.fill_variant = [](const DrawContext&, std::uint32_t seed, HumanoidVariant& v) {
      v.palette.skin = Sepulcher::k_bone;
      seed_missing_humanoid_wear(v, seed);
    };
    return crew;
  }();
  return rig;
}

void seed_civilian_appearance(HumanoidVariant& variant, std::uint32_t seed) {
  // Keep the existing body roll stable across activities. A separate mixed
  // roll prevents a short run of nearby seeds from sharing the same hair.
  variant.feminine_body = hash_01(seed ^ 0x57A1U) < 0.5F;
  variant.hair_style = HairStyle::Default;
  variant.facial_hair = {};
  if (variant.feminine_body) {
    variant.facial_hair.coverage = 0.0F;
    float const roll = hash_01(ambient_hash(seed ^ 0xBA1DU));
    if (roll < 0.25F) {
      variant.hair_style = HairStyle::Braided;
    } else if (roll < 0.50F) {
      variant.hair_style = HairStyle::Wavy;
    }
  }
}

auto register_civilian_outfit(Render::Creature::ArchetypeId base,
                              bool carthage,
                              bool hatted) -> Render::Creature::ArchetypeId {
  using namespace Render::Creature;
  using namespace Render::Humanoid;
  auto& registry = ArchetypeRegistry::instance();
  auto const* original = registry.get(base);
  if (!original) {
    return base;
  }
  constexpr auto head = static_cast<std::uint16_t>(HumanoidBone::Head);
  auto const& bind = humanoid_bind_palette()[head];
  // The civilian hair precedes any extra head prop (a field hat or its
  // tilted version). Change only that first attachment, preserving the prop.
  auto const parts = original->attachments_view();
  auto it = std::find_if(parts.begin(), parts.end(), [](auto const& part) {
    return part.socket_bone_index == head;
  });
  if (it == parts.end()) {
    return base;
  }
  auto const slot = static_cast<std::size_t>(it - parts.begin());
  if (hatted && carthage) {
    auto field = *original;
    field.debug_name += "_unwrapped";
    field.bake_attachments[slot] =
        hair_crop_make_static_attachment(head, k_humanoid_hair_role, bind);
    base = registry.register_archetype(field);
  }
  auto const fit = woman_head_fit(bind);
  auto woman = [&](HairStyle look, GatheredHair style, std::string_view suffix) {
    auto desc = *original;
    desc.debug_name += suffix;
    desc.body_variant = static_cast<std::uint8_t>(HumanoidBodyVariant::Woman);
    desc.bake_attachments[slot] = civilian_hair_attachment(style);
    for (std::size_t i = 0; i < desc.bake_attachment_count; ++i) {
      auto& part = desc.bake_attachments[i];
      if (part.socket_bone_index == head) {
        part.local_offset = fit * part.local_offset;
      }
      if (part.archetype == &CivilianClothing::waist_wrap(carthage, false)) {
        part.archetype = &CivilianClothing::waist_wrap(carthage, true);
      } else if (part.archetype == &CivilianClothing::mantle(carthage)) {
        part.archetype = &CivilianClothing::mantle(carthage, true);
      }
    }
    register_body_variant_archetype_override(
        base, HumanoidBodyVariant::Woman, registry.register_archetype(desc), look);
  };
  woman(
      HairStyle::Default, hatted ? GatheredHair::Tied : GatheredHair::Swept, "_woman");
  if (!hatted) {
    woman(HairStyle::Braided,
          carthage ? GatheredHair::Beaded : GatheredHair::Braided,
          "_woman_braided");
    woman(HairStyle::Wavy, GatheredHair::Wavy, "_woman_wavy");
  }
  return base;
}

void register_nation_civilian_rig(bool carthage, NationCivilianRig rig) {
  rig.carthage = carthage;
  auto& current = rigs()[carthage ? 1U : 0U];
  rig.rowing =
      current.idle == rig.idle ? current.rowing : register_rower(rig.idle, carthage);
  current = rig;
}

auto nation_civilian_rig(bool carthage) -> const NationCivilianRig& {
  return rigs()[carthage ? 1U : 0U];
}

auto civilian_actor_minimal_lod_allowed() -> bool {
  return Render::GraphicsSettings::instance().creature_lod_enabled();
}

void begin_civilian_actors() {
  batch().clear();
}

void add_civilian_actor(const DrawContext& ctx,
                        const NationCivilianRig& rig,
                        const CivilianActor& actor) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::CreatureLOD;
  namespace Pipeline = Render::Creature::Pipeline;

  if (!rig.valid() || actor.archetype == Render::Creature::k_invalid_archetype) {
    return;
  }
  Pipeline::CreatureGraphOutput output{};

  output.lod = actor.distant && civilian_actor_minimal_lod_allowed()
                   ? CreatureLOD::Minimal
                   : CreatureLOD::Full;
  output.pass_intent = Pipeline::RenderPassIntent::Main;
  output.seed = actor.seed;

  QMatrix4x4 world = actor.world;
  world.scale(civilian_render_scale(ctx, rig));
  output.world_matrix = world;
  output.world_already_grounded = true;
  output.entity_id = static_cast<Pipeline::EntityId>(actor.owner_id);
  output.instance_index = actor.instance;
  output.spec = rig.spec;
  HumanoidVariant variant{};
  rig.fill_variant(ctx, actor.seed, variant);
  if (actor.dress) {
    variant.palette.cloth = actor.dress->tunic;
    variant.palette.team_cloth = actor.dress->mantle;
  }
  auto const resolved =
      Render::Humanoid::resolve_facial_hair_archetype(actor.archetype, variant);
  Pipeline::HumanoidAnimationSelection selection{};
  selection.requested_archetype = actor.archetype;
  selection.resolved_archetype = resolved;
  selection.state = AnimationStateId::Idle;
  selection.phase = actor.phase;
  selection.clip_id = actor.clip;
  if (actor.blend_weight > 0.0F && actor.blend_clip != 0xFFFFU) {
    Pipeline::blend_out_interrupted_clip(
        selection, actor.blend_clip, actor.blend_phase, actor.blend_weight);
  }
  if (actor.overlay_clip != 0xFFFFU && actor.overlay_weight > 0.0F) {
    Pipeline::HumanoidPlaybackLayerSelection overlay{};
    overlay.archetype = resolved;
    overlay.state = AnimationStateId::Idle;
    overlay.phase = actor.overlay_phase;
    overlay.clip_id = actor.overlay_clip;
    overlay.weight = std::clamp(actor.overlay_weight, 0.0F, 1.0F);
    overlay.mode = Render::Creature::PlaybackLayerMode::UpperBodyOverlay;
    selection.upper_body_overlay = overlay;
  }
  const Render::GL::HumanoidPose pose{};
  HumanoidAnimationContext anim{};
  anim.inputs.time = ctx.animation_time;
  output.humanoid_selection = selection;
  const auto first = batch().requests().size();
  add_humanoid(batch(), output, pose, variant, anim);
  // A subsequent actor can reuse this stack address with a different palette.
  batch().reuse_cache().variant = nullptr;
  const float clear = ctx.submission_visibility != nullptr
                          ? ctx.submission_visibility->lens_gap_visibility(
                                actor.world.column(3).toVector3D(), actor.owner_id)
                          : 1.0F;
  batch().fade_requests_from(first, clear * actor.visibility);
}

void submit_civilian_actors(ISubmitter& out, float visibility) {
  if (batch().empty()) {
    return;
  }
  if (visibility > 0.0F) {
    batch().fade_requests_from(0, visibility);
    (void)Render::Creature::Pipeline::CreaturePipeline::submit_requests(
        batch().requests(), out);
  }
  batch().clear();
}

auto take_civilian_requests() -> std::vector<Render::Creature::CreatureRenderRequest> {
  const auto requests = batch().requests();
  std::vector<Render::Creature::CreatureRenderRequest> taken(requests.begin(),
                                                             requests.end());
  batch().clear();
  return taken;
}

} // namespace Render::GL
