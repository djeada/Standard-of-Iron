#include "render/entity/builder_renderer_common.h"

#include <string>
#include <unordered_map>

#include "animation/clip_manifest.h"

namespace Render::GL {

auto builder_tool_variants(const BuilderTools& tools)
    -> Render::Creature::ArchetypeVariantTable {
  using Role = Animation::HumanoidConstructionRole;
  using Job = Animation::HumanoidWorkJob;
  using Render::Creature::AnimationStateId;
  using Render::Creature::PoseIntent;

  Render::Creature::ArchetypeVariantTable table{};
  table.variant_trigger_pose = PoseIntent::Construct;
  table.variant_is_seed_based = true;
  table.seed_variant_limit = Animation::k_humanoid_seeded_construction_roles;
  table.state_for_pose[static_cast<std::size_t>(PoseIntent::AttackMelee)] =
      AnimationStateId::AttackMelee;

  const auto bind = [&](Role role,
                        Render::Creature::ArchetypeId tool,
                        Job job = Job::Build) {
    const auto index = Animation::humanoid_construction_tool_variant_for_job(job, role);
    table.archetype_for_variant[index] = tool;
    table.state_for_variant[index] = AnimationStateId::AttackSword;
    if (index >= table.variant_stride) {
      table.variant_stride = static_cast<std::uint8_t>(index + 1U);
    }
  };
  bind(Role::Hammer, tools.hammer);
  bind(Role::Saw, tools.saw);
  bind(Role::Chisel, tools.chisel);
  bind(Role::KneelingChisel, tools.chisel);
  bind(Role::Reap, tools.sickle);
  bind(Animation::humanoid_construction_role_for_job(Job::Chop), tools.axe, Job::Chop);
  bind(Animation::humanoid_construction_role_for_job(Job::Quarry),
       tools.pick,
       Job::Quarry);
  return table;
}

auto civilian_tool_variants(Render::Creature::ArchetypeId cudgel)
    -> Render::Creature::ArchetypeVariantTable {
  Render::Creature::ArchetypeVariantTable table{};
  constexpr auto k_attack =
      static_cast<std::size_t>(Render::Creature::PoseIntent::AttackMelee);
  table.archetype_for_pose[k_attack] = cudgel;
  table.state_for_pose[k_attack] = Render::Creature::AnimationStateId::AttackSword;
  return table;
}

namespace {

using StyleRegistry = std::unordered_map<std::string, BuilderStyleConfig>;

auto style_registry() -> StyleRegistry& {
  static StyleRegistry styles;
  return styles;
}

} // namespace

void register_builder_style(std::string_view style_key,
                            const BuilderStyleConfig& style) {
  style_registry()[std::string(style_key)] = style;
}

} // namespace Render::GL
