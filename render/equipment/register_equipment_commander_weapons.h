#pragma once

#include "render/creature/humanoid/runtime/spear_pose_utils.h"
#include "render/creature/humanoid/runtime/sword_pose_utils.h"
#include "render/equipment/weapons/bow_renderer.h"
#include "render/equipment/weapons/commander_weapon_looks.h"

// The weapons a commander can hold, listed once. Each row is the render id and
// the function that gives its look; the registration and the icon table are
// both written from these lists, so a weapon added here is a model in the hand
// and a picture in the pack at the same time.
namespace Render::GL::EquipmentRegistration {

auto roman_bow_config() -> const BowRenderConfig&;
auto carthage_bow_config() -> const BowRenderConfig&;
auto marcellus_bow_config() -> const BowRenderConfig&;
auto hasdrubal_bow_config() -> const BowRenderConfig&;
auto roman_sword_config() -> const SwordRenderConfig&;
auto scipio_sword_config() -> const SwordRenderConfig&;
auto carthage_sword_config() -> const SwordRenderConfig&;
auto hannibal_sword_config() -> const SwordRenderConfig&;
auto sepulcher_sword_config() -> const SwordRenderConfig&;
auto gallic_sword_config() -> const SwordRenderConfig&;
auto falcata_config() -> const SwordRenderConfig&;
auto fabius_spear_config() -> const SpearRenderConfig&;
auto hanno_spear_config() -> const SpearRenderConfig&;

using Render::GL::gaesum_config;
using Render::GL::numidian_javelin_config;
using Render::GL::plain_spear_config;
using Render::GL::saguntine_sword_config;
using Render::GL::sarissa_config;
using Render::GL::sepulcher_spear_config;

void register_commander_weapon_equipment();

} // namespace Render::GL::EquipmentRegistration

// id, config function, scabbard girth in thousandths of the standard sheath.
// Zero is no scabbard: the barrow blade is carried bare and canted, as the
// dead carry it.
#define SOI_COMMANDER_SWORDS(X)                                                        \
  X("sword_roman", roman_sword_config, 1000)                                           \
  X("sword_scipio", scipio_sword_config, 1080)                                         \
  X("sword_carthage", carthage_sword_config, 1000)                                     \
  X("sword_hannibal", hannibal_sword_config, 1020)                                     \
  X("sword_falcata", falcata_config, 1080)                                             \
  X("sword_gallic", gallic_sword_config, 920)                                          \
  X("sword_saguntine", saguntine_sword_config, 1000)                                   \
  X("sword_sepulcher", sepulcher_sword_config, 0)

#define SOI_COMMANDER_SPEARS(X)                                                        \
  X("spear", plain_spear_config)                                                       \
  X("spear_fabius", fabius_spear_config)                                               \
  X("spear_hanno", hanno_spear_config)                                                 \
  X("spear_numidian", numidian_javelin_config)                                         \
  X("spear_gaesum", gaesum_config)                                                     \
  X("spear_sarissa", sarissa_config)                                                   \
  X("spear_sepulcher", sepulcher_spear_config)

#define SOI_COMMANDER_BOWS(X)                                                          \
  X("bow_roman", roman_bow_look)                                                       \
  X("bow_carthage", carthage_bow_look)                                                 \
  X("bow_marcellus", marcellus_bow_look)                                               \
  X("bow_hasdrubal", hasdrubal_bow_look)                                               \
  X("bow_cretan", cretan_bow_look)                                                     \
  X("bow_scythian", scythian_bow_look)                                                 \
  X("bow_sepulcher", sepulcher_bow_look)
