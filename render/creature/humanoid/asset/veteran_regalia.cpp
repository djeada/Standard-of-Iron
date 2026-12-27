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
#include "render/geom/equipment_uv.h"
#include "render/geom/primitives.h"
#include "render/geom/sheet_mesh.h"

namespace Render::Humanoid {
namespace {

constexpr std::uint8_t k_gold = 0;
constexpr std::uint8_t k_dye = 1;
constexpr std::uint8_t k_team = 2;
constexpr float k_pi = std::numbers::pi_v<float>;

struct Panel {
  std::uint8_t slot;
  float thickness;
  float u_origin = 0.0F;
  float lift = 0.0F;
};

// The sheet grows inward. Centre the binding over the fabric so neither
// face of the trim is coplanar with the surface below it.
constexpr auto binding(Panel fabric) -> Panel {
  constexpr float k_lift = 0.002F;
  return {k_gold, fabric.thickness + 2.0F * k_lift, 0.0F, k_lift};
}

struct Regalia {
  // RenderArchetype holds non-owning mesh views. Keep the two sets of
  // tailored panels alive for the lifetime of the baked attachments.
  std::vector<std::unique_ptr<GL::Mesh>> panels;
  GL::RenderArchetype crest;
  GL::RenderArchetype mantle;

  void panel(GL::RenderArchetypeBuilder& builder,
             Panel surface,
             int across,
             int down,
             const auto& position) {
    GL::SheetGrid grid;
    grid.columns = across + 1;
    grid.rows = down + 1;
    for (int row = 0; row <= down; ++row) {
      const float v = static_cast<float>(row) / static_cast<float>(down);
      for (int column = 0; column <= across; ++column) {
        const float u = static_cast<float>(column) / static_cast<float>(across);
        grid.positions.push_back(position(2.0F * u - 1.0F, v));
        grid.uvs.emplace_back(surface.u_origin + u, v);
      }
    }
    if (surface.lift > 0.0F) {
      const auto normals = GL::sheet_grid_normals(grid, false);
      for (std::size_t i = 0; i < normals.size(); ++i) {
        grid.positions[i] += normals[i] * surface.lift;
      }
    }
    panels.push_back(GL::make_thick_sheet_mesh(grid, false, surface.thickness));
    builder.add_palette_mesh(panels.back().get(), {}, surface.slot);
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
  // Compact bronze crest box hugging the helmet crown, topped by an arched
  // transverse horsehair fan (crista transversa) with fine bristle ridging.
  auto fan = [](float u, float v) {
    float const arch = 1.0F - 0.34F * u * u;
    return QVector3D(u * (0.125F + 0.140F * v),
                     0.175F + (0.340F * arch) * v - 0.036F * u * u +
                         0.005F * v * std::cos(16.0F * k_pi * u),
                     -0.010F - 0.055F * v * v + 0.003F * std::cos(16.0F * k_pi * u));
  };
  // Slim bronze crest holder sitting cleanly on the helmet bowl.
  gear.panel(crest, {k_gold, 0.038F}, 12, 2, [fan](float u, float v) {
    return fan(u * 0.88F, 0.19F * v);
  });
  stud(crest, {0.0F, 0.192F, 0.004F}, {0.044F, 0.026F, 0.034F}, k_gold);
  // Flowing transverse horsehair crest.
  constexpr Panel k_fan{k_dye, 0.044F, GL::EquipmentUv::k_plume};
  gear.panel(crest, k_fan, 28, 5, [fan](float u, float v) {
    return fan(u, 0.175F + 0.825F * v);
  });
}

void punic_crest(Regalia& gear, GL::RenderArchetypeBuilder& crest) {
  // Compact fluted bronze plume socket with a stepped collar ring.
  stud(crest, {0.0F, 0.186F, 0.0F}, {0.052F, 0.046F, 0.052F}, k_gold);
  stud(crest, {0.0F, 0.218F, 0.0F}, {0.034F, 0.022F, 0.034F}, k_gold);
  // Three graceful, swept plumes with fine bronze quills; taller centre plume.
  for (const float side : {-1.0F, 0.0F, 1.0F}) {
    const auto feather = [side](float u, float v) {
      const float width = 0.011F + 0.062F * std::sin(k_pi * v) * (1.0F - 0.22F * v);
      const float spread = std::abs(side);
      return QVector3D(side * (0.026F + 0.162F * v) + width * u,
                       0.205F + (0.325F - spread * 0.078F) * std::sin(v * 1.92F),
                       0.018F - spread * 0.038F - v * v * 0.255F -
                           width * u * u * 0.45F);
    };
    constexpr Panel k_vane{k_dye, 0.022F, GL::EquipmentUv::k_plume};
    gear.panel(crest, k_vane, 4, 8, feather);
    gear.panel(crest, binding(k_vane), 1, 8, [feather](float u, float v) {
      return feather(0.11F * u, std::min(v, 0.90F));
    });
  }
}

void dress_mantle(Regalia& gear, GL::RenderArchetypeBuilder& mantle, bool roman) {
  // Tailored wool cloak (sagum / paludamentum) with subtle folds and an
  // embroidered gold border hem, matching the realism of commander cloaks.
  const auto cape = [roman](float u, float v) {
    float const fold = std::cos(5.0F * k_pi * u) * (0.35F + 0.65F * v);
    float const cut = roman ? 0.035F * u * u : 0.175F * std::abs(u);
    return QVector3D(u * (0.220F + 0.105F * v),
                     0.054F - (0.76F - cut) * v,
                     -0.128F - 0.175F * v + 0.056F * u * u + 0.016F * fold);
  };
  constexpr Panel k_wool{k_dye, 0.008F, GL::EquipmentUv::k_mantle};
  gear.panel(mantle, k_wool, 22, 4, cape);
  gear.panel(mantle, binding(k_wool), 22, 1, [cape](float u, float v) {
    return cape(u, 0.925F + 0.048F * v);
  });

  // Run both shoulders in the same direction so both outer faces point up.
  // Only the position of the binding is mirrored.
  for (const float side : {-1.0F, 1.0F}) {
    const auto shoulder = [side](float u, float v) {
      return QVector3D(side * 0.188F - 0.078F * u,
                       0.118F - 0.072F * u * u - 0.145F * v * v,
                       -0.142F + 0.275F * v);
    };
    constexpr Panel k_drape{k_dye, 0.012F, GL::EquipmentUv::k_mantle};
    gear.panel(mantle, k_drape, 6, 4, shoulder);
    gear.panel(mantle, binding(k_drape), 1, 4, [shoulder, side](float u, float v) {
      return shoulder(-side * 0.78F + 0.12F * u, v);
    });
    stud(mantle, {side * 0.172F, 0.006F, 0.156F}, {0.024F, 0.025F, 0.014F}, k_gold);
    stud(mantle, {side * 0.172F, 0.006F, 0.168F}, {0.012F, 0.013F, 0.007F}, k_team);
  }
  // Sculpted bronze veteran torc / collar clasp linking the brooches, with a
  // small central phalera battle-honour medallion resting clear of the cuirass.
  auto torc = [](float u, float v) {
    return QVector3D(u * 0.172F,
                     0.008F - 0.020F * v - (1.0F - u * u) * 0.054F,
                     0.188F - 0.034F * u * u);
  };
  gear.panel(mantle, {k_gold, 0.011F}, 12, 1, torc);
  stud(mantle, {0.0F, -0.054F, 0.194F}, {0.027F, 0.027F, 0.012F}, k_gold);
  stud(mantle, {0.0F, -0.054F, 0.204F}, {0.013F, 0.013F, 0.006F}, k_dye);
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
  // Deep, historically grounded natural wool and horsehair dyes that pair with
  // antique bronze metalwork and stay believable on dark leather straps/trim.
  switch (nation) {
  case NationID::RomanRepublic:
    return {0.54F, 0.085F, 0.075F};
  case NationID::IronSepulcher:
    return {0.28F, 0.15F, 0.42F};
  case NationID::Gauls:
    return {0.14F, 0.34F, 0.17F};
  case NationID::Iberians:
    return {0.58F, 0.22F, 0.08F};
  case NationID::Carthage:
    return {0.08F, 0.27F, 0.31F};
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
