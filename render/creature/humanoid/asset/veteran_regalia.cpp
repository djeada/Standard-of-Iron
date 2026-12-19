#include "render/creature/humanoid/asset/veteran_regalia.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <numbers>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/core/component_core.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/render_archetype.h"
#include "render/geom/primitives.h"
#include "render/geom/sheet_mesh.h"

namespace Render::Humanoid {
namespace {

constexpr std::uint8_t k_gold = 0;
constexpr std::uint8_t k_dye = 1;
constexpr std::uint8_t k_team = 2;
constexpr float k_pi = std::numbers::pi_v<float>;

struct Regalia {
  // RenderArchetype holds non-owning mesh views. Keep the two sets of
  // tailored panels alive for the lifetime of the baked attachments.
  std::vector<std::unique_ptr<GL::Mesh>> panels;
  GL::RenderArchetype crest;
  GL::RenderArchetype mantle;

  void panel(GL::RenderArchetypeBuilder& builder,
             std::uint8_t slot,
             int across,
             int down,
             float thickness,
             const auto& position) {
    GL::SheetGrid grid;
    grid.columns = across + 1;
    grid.rows = down + 1;
    for (int row = 0; row <= down; ++row) {
      const float v = static_cast<float>(row) / static_cast<float>(down);
      for (int column = 0; column <= across; ++column) {
        const float u = static_cast<float>(column) / static_cast<float>(across);
        grid.positions.push_back(position(2.0F * u - 1.0F, v));
        grid.uvs.emplace_back(u, v);
      }
    }
    panels.push_back(GL::make_thick_sheet_mesh(grid, false, thickness));
    builder.add_palette_mesh(panels.back().get(), {}, slot);
  }
};

void stud(GL::RenderArchetypeBuilder& builder,
          const QVector3D& center,
          const QVector3D& radii,
          std::uint8_t slot) {
  builder.add_palette_mesh(
      GL::get_unit_sphere(6, 10), GL::box_local_model(center, radii), slot);
}

void roman_crest(Regalia& gear, GL::RenderArchetypeBuilder& crest) {
  // The transverse crest is readable head-on. The base follows the dome
  // of the helmet and the horsehair flares out to either side.
  auto fan = [](float u, float v) {
    return QVector3D(u * (0.155F + 0.195F * v),
                     0.18F + 0.38F * v - (0.072F + 0.061F * v) * u * u +
                         0.009F * v * std::cos(12.0F * k_pi * u),
                     -0.07F * v * v + 0.005F * std::cos(12.0F * k_pi * u));
  };
  gear.panel(crest, k_gold, 12, 1, 0.116F, [fan](float u, float v) {
    return fan(u, 0.23F * v);
  });
  gear.panel(crest, k_dye, 24, 4, 0.096F, [fan](float u, float v) {
    return fan(u, 0.215F + 0.785F * v);
  });
}

void punic_crest(Regalia& gear, GL::RenderArchetypeBuilder& crest) {
  stud(crest, {0.0F, 0.196F, 0.0F}, {0.104F, 0.075F, 0.105F}, k_gold);
  // Three swept plumes, with the taller centre feather set slightly forward.
  for (const float side : {-1.0F, 0.0F, 1.0F}) {
    const auto feather = [side](float u, float v) {
      const float width = 0.012F + 0.084F * std::sin(k_pi * v);
      const float spread = std::abs(side);
      return QVector3D(side * (0.034F + 0.227F * v) + width * u,
                       0.195F + (0.422F - spread * 0.105F) * std::sin(v * 1.88F),
                       0.025F - spread * 0.045F - v * v * 0.325F -
                           width * u * u * 0.5F);
    };
    gear.panel(crest, k_dye, 4, 8, 0.035F, feather);
    gear.panel(crest, k_gold, 1, 8, 0.056F, [feather](float u, float v) {
      return feather(0.13F * u, v);
    });
  }
}

void dress_mantle(Regalia& gear, GL::RenderArchetypeBuilder& mantle, bool roman) {
  // Folded back panel with a square Roman hem or a pointed Punic one.
  const auto cape = [roman](float u, float v) {
    float const fold = std::cos(5.0F * k_pi * u);
    float const cut = roman ? 0.045F * u * u : 0.225F * std::abs(u);
    return QVector3D(u * (0.243F + 0.117F * v),
                     0.052F - (0.81F - cut) * v,
                     -0.133F - 0.198F * v + 0.061F * u * u + 0.026F * fold);
  };
  gear.panel(mantle, k_dye, 20, 3, 0.019F, cape);
  gear.panel(mantle, k_gold, 20, 1, 0.029F, [cape](float u, float v) {
    return cape(u, 0.885F + 0.063F * v);
  });
  gear.panel(mantle, k_team, 4, 3, 0.026F, [cape](float u, float v) {
    return cape(0.2F * u, v * 0.89F);
  });

  // Wrap the cloth over the shoulders, with a pair of gilded brooches at
  // the ends of the collar. The front opening leaves the team tunic visible.
  for (const float side : {-1.0F, 1.0F}) {
    const auto shoulder = [side](float u, float v) {
      return QVector3D(side * (0.202F + 0.10F * u),
                       0.133F - 0.095F * u * u - 0.173F * v * v,
                       -0.15F + 0.295F * v);
    };
    gear.panel(mantle, k_dye, 6, 4, 0.032F, shoulder);
    gear.panel(mantle, k_gold, 1, 4, 0.041F, [shoulder](float u, float v) {
      return shoulder(0.73F + 0.145F * u, v);
    });
    stud(mantle, {side * 0.188F, -0.018F, 0.155F}, {0.058F, 0.061F, 0.031F}, k_gold);
    stud(mantle, {side * 0.188F, -0.018F, 0.182F}, {0.028F, 0.029F, 0.015F}, k_team);
  }
  auto collar = [roman](float u, float v) {
    float const dip = roman ? u * u : std::abs(u);
    return QVector3D(u * 0.205F,
                     -0.031F - 0.091F * v - (1.0F - dip) * 0.102F,
                     0.196F - 0.048F * u * u);
  };
  gear.panel(mantle, k_dye, 10, 1, 0.021F, collar);
  gear.panel(mantle, k_gold, 10, 1, 0.026F, [collar](float u, float v) {
    return collar(u, 0.81F + 0.19F * v);
  });
}

auto make_regalia(bool roman) -> Regalia {
  Regalia gear;
  GL::RenderArchetypeBuilder crest(roman ? "transverse_crest" : "punic_plumes");
  if (roman) {
    roman_crest(gear, crest);
  } else {
    punic_crest(gear, crest);
  }
  gear.crest = std::move(crest).build();
  GL::RenderArchetypeBuilder mantle(roman ? "paludamentum" : "punic_mantle");
  dress_mantle(gear, mantle, roman);
  gear.mantle = std::move(mantle).build();
  return gear;
}

// A Punic crest has a separate socket. Other helmet patterns bake theirs
// directly into the shell. Keep each shell in its original bind transform.
void prepare_helmet(Creature::ArchetypeDescriptor& desc) {
  static std::unordered_map<const GL::RenderArchetype*, GL::RenderArchetype> shells;
  auto& parts = desc.bake_attachments;
  auto end = parts.begin() + desc.bake_attachment_count;
  const bool full = desc.bake_attachment_count == parts.size();
  for (auto it = parts.begin(); it != end;) {
    auto*& model = it->archetype;
    if (model == nullptr ||
        it->socket_bone_index != static_cast<std::uint16_t>(HumanoidBone::Head)) {
      ++it;
      continue;
    }
    const auto& pattern = model->debug_name;
    // The full archer loadout trades its decorative rivets for the mantle,
    // keeping all the guard, bow and quiver attachments.
    if (pattern == "carthage_light_crest_high" || pattern == "carthage_heavy_crest" ||
        (full &&
         (pattern == "carthage_light_rivets" || pattern == "carthage_heavy_rivets"))) {
      *it = *--end;
      continue;
    }
    if (pattern == "roman_light_helmet" || pattern == "roman_heavy_helmet" ||
        pattern == "roman_montefortino_helmet" ||
        pattern == "roman_boeotian_cavalry_helmet" ||
        pattern == "carthage_thracian_crested_helmet" ||
        pattern == "iberian_sinew_cap_helmet") {
      const auto [shell, inserted] = shells.try_emplace(model, *model);
      if (inserted) {
        shell->second.debug_name += "_unplumed";
        const auto crest_slot = pattern == "roman_light_helmet" ? 2U : 3U;
        for (auto& lod : shell->second.lods) {
          std::erase_if(lod.draws, [crest_slot](const auto& draw) {
            return draw.palette_slot == crest_slot;
          });
        }
      }
      model = &shell->second;
    }
    ++it;
  }
  desc.bake_attachment_count = static_cast<std::uint8_t>(end - parts.begin());
}

auto attachment(const GL::RenderArchetype& model,
                HumanoidBone socket,
                const QVector3D& origin) -> Creature::StaticAttachmentSpec {
  Creature::StaticAttachmentSpec part;
  part.archetype = &model;
  part.socket_bone_index = static_cast<std::uint16_t>(socket);
  part.local_offset.translate(origin);
  part.palette_role_remap = {k_humanoid_metal_role, k_humanoid_leather_dark_role, 1U};
  return part;
}

} // namespace

auto veteran_dye(Game::Systems::NationID nation) -> QVector3D {
  using Game::Systems::NationID;
  switch (nation) {
  case NationID::RomanRepublic:
    return {0.96F, 0.095F, 0.064F};
  case NationID::IronSepulcher:
    return {0.69F, 0.35F, 0.99F};
  case NationID::Gauls:
    return {0.31F, 0.84F, 0.31F};
  case NationID::Iberians:
    return {0.96F, 0.42F, 0.11F};
  case NationID::Carthage:
    return {0.035F, 0.82F, 0.77F};
  }
  return {};
}

auto veteran_archetype(Creature::ArchetypeId base,
                       Game::Systems::NationID nation,
                       bool overhead_shield) -> Creature::ArchetypeId {
  const bool roman = nation == Game::Systems::NationID::RomanRepublic;
  static std::mutex mutex;
  static std::unordered_map<std::uint32_t, Creature::ArchetypeId> cache;
  std::lock_guard lock(mutex);
  const bool folded = roman && overhead_shield;
  std::uint32_t const key = static_cast<std::uint32_t>(base) * 4U +
                            static_cast<unsigned>(roman) * 2U + folded;
  if (const auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  auto& registry = Creature::ArchetypeRegistry::instance();
  const auto* source = registry.get(base);
  if (!source) {
    return base;
  }
  auto desc = *source;
  prepare_helmet(desc);
  if (desc.bake_attachment_count + 2U > desc.bake_attachments.size()) {
    return base;
  }

  static const auto roman_gear = make_regalia(true);
  static const auto punic_gear = make_regalia(false);
  const auto& gear = roman ? roman_gear : punic_gear;
  const auto& bind = humanoid_bind_body_frames();
  auto mantle = attachment(gear.mantle, HumanoidBone::Chest, bind.torso.origin);
  mantle.drape = {.enabled = true,
                  .pelvis_bone = static_cast<std::uint16_t>(HumanoidBone::Pelvis),
                  .leg_l_bone = static_cast<std::uint16_t>(HumanoidBone::HipL),
                  .leg_r_bone = static_cast<std::uint16_t>(HumanoidBone::HipR),
                  .top_y = bind.torso.origin.y() - 0.21F,
                  .bottom_y = bind.torso.origin.y() - 0.74F,
                  .leg_share = 0.08F};
  desc.debug_name += roman ? "_veteran_roman" : "_veteran_punic";
  auto crest = attachment(gear.crest, HumanoidBone::Head, bind.head.origin);
  if (folded) {
    // Fold the horsehair onto the dome, inside the helmet's normal width.
    // The scutum stays in its authored hand grip throughout the manoeuvre.
    desc.debug_name += "_folded";
    crest.local_offset.translate(0.0F, 0.13F, 0.0F);
    crest.local_offset.scale(0.46F, 0.12F, 0.80F);
  }
  desc.bake_attachments[desc.bake_attachment_count++] = mantle;
  desc.bake_attachments[desc.bake_attachment_count++] = crest;
  const auto id = registry.register_archetype(std::move(desc));
  if (id == Creature::k_invalid_archetype) {
    return base;
  }
  if (Creature::bakes_on_first_use(base)) {
    Creature::allow_bake_on_first_use(id);
  }
  cache.emplace(key, id);
  return id;
}

} // namespace Render::Humanoid
