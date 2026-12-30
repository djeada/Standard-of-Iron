#include "render/entity/civilian_actor_prewarm.h"

#include <algorithm>
#include <initializer_list>

#include "render/creature/archetype_variant_table.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/farm_activity.h"
#include "render/entity/home_activity.h"

namespace Render::GL {

namespace {

void append_target(std::vector<HumanoidPrewarmTarget>& out,
                   Render::Creature::Pipeline::CreatureAssetId asset,
                   Render::Creature::ArchetypeId archetype) {
  if (asset == Render::Creature::Pipeline::k_invalid_creature_asset ||
      archetype == Render::Creature::k_invalid_archetype) {
    return;
  }
  HumanoidPrewarmTarget const target{.asset = asset, .archetype = archetype};
  if (std::find(out.begin(), out.end(), target) == out.end()) {
    out.push_back(target);
  }
}

auto resolved_asset(const Render::Creature::Pipeline::UnitVisualSpec& spec)
    -> Render::Creature::Pipeline::CreatureAssetId {
  const auto* asset =
      Render::Creature::Pipeline::CreatureAssetRegistry::instance().resolve(spec);
  return asset != nullptr ? asset->id
                          : Render::Creature::Pipeline::k_invalid_creature_asset;
}

void append_civilian(std::vector<HumanoidPrewarmTarget>& out,
                     Render::Creature::Pipeline::CreatureAssetId asset,
                     bool carthage,
                     Render::Creature::ArchetypeId archetype) {
  if (archetype == Render::Creature::k_invalid_archetype) {
    return;
  }
  append_target(out, asset, archetype);
  if (carthage) {
    append_target(out,
                  asset,
                  Render::Humanoid::facial_hair_body_archetype(
                      archetype, FacialHairStyle::ShortBeard));
  }
  for (auto style : {HairStyle::Default, HairStyle::Braided, HairStyle::Wavy}) {
    append_target(out,
                  asset,
                  Render::Humanoid::body_variant_archetype(
                      archetype, Render::Humanoid::HumanoidBodyVariant::Woman, style));
  }
}

void append_rig_targets(std::vector<HumanoidPrewarmTarget>& out,
                        const NationCivilianRig& rig) {
  if (!rig.valid()) {
    return;
  }
  auto const asset = resolved_asset(rig.spec);
  for (auto id : {rig.idle, rig.working, rig.armed}) {
    if (id == Render::Creature::k_invalid_archetype) {
      continue;
    }
    append_target(out, asset, id);
    if (rig.healer || rig.carthage) {
      append_target(out,
                    asset,
                    Render::Humanoid::facial_hair_body_archetype(
                        id, FacialHairStyle::ShortBeard));
    }
    if (rig.carthage) {
      append_target(
          out,
          asset,
          Render::Humanoid::facial_hair_body_archetype(id, FacialHairStyle::FullBeard));
      if (rig.healer) {
        append_target(
            out,
            asset,
            Render::Humanoid::facial_hair_body_archetype(id, FacialHairStyle::Goatee));
        append_target(out,
                      asset,
                      Render::Humanoid::facial_hair_body_archetype(
                          id, FacialHairStyle::MustacheAndBeard));
      }
    }
  }
}

} // namespace

auto variant_table_prewarm_targets(const Render::Creature::Pipeline::UnitVisualSpec&
                                       spec) -> std::vector<HumanoidPrewarmTarget> {
  std::vector<HumanoidPrewarmTarget> out;
  const auto* table = spec.animation_manifest.variant_table;
  if (table == nullptr) {
    return out;
  }
  auto const asset = resolved_asset(spec);

  auto append_with_beards = [&](Render::Creature::ArchetypeId archetype) {
    if (archetype == Render::Creature::k_invalid_archetype) {
      return;
    }
    for (bool carthage : {false, true}) {
      auto const& rig = nation_civilian_rig(carthage);
      if (rig.valid() && spec.archetype_id == rig.idle) {
        append_civilian(out, asset, carthage, archetype);
        return;
      }
    }
    append_target(out, asset, archetype);
    for (auto const style : {FacialHairStyle::ShortBeard,
                             FacialHairStyle::FullBeard,
                             FacialHairStyle::Goatee,
                             FacialHairStyle::MustacheAndBeard}) {
      append_target(
          out, asset, Render::Humanoid::facial_hair_body_archetype(archetype, style));
    }
  };
  append_with_beards(spec.archetype_id);
  for (auto const archetype : table->archetype_for_pose) {
    append_with_beards(archetype);
  }
  for (auto const archetype : table->archetype_for_variant) {
    append_with_beards(archetype);
  }
  return out;
}

auto civilian_actor_prewarm_targets() -> std::vector<HumanoidPrewarmTarget> {
  std::vector<HumanoidPrewarmTarget> out;
  append_rig_targets(out, sepulcher_ram_crew_rig());
  for (bool const carthage : {false, true}) {
    append_rig_targets(out, nation_crew_rig(carthage));
    append_rig_targets(out, nation_priest_rig(carthage));

    const auto& civilian = nation_civilian_rig(carthage);
    if (!civilian.valid()) {
      continue;
    }
    const auto& farm = farm_worker_visual(carthage);
    auto const asset = resolved_asset(civilian.spec);
    for (auto const archetype : {civilian.idle,
                                 civilian.working,
                                 civilian.armed,
                                 civilian.rowing,
                                 farm.hatted_tending,
                                 farm.hatted_reaping,
                                 farm.hatted_gathering,
                                 farm.bare_gathering,
                                 farm.napping,
                                 home_bowl_archetype(carthage)}) {
      append_civilian(out, asset, carthage, archetype);
    }
  }
  return out;
}

} // namespace Render::GL
