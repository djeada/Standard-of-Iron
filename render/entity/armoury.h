#pragma once

#include <QVector3D>

#include <optional>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/town_dress.h"

// What stands wherever soldiers are fitted out, the same in a barracks, a camp and a
// workshop: their shields, their colours, and the forge with its anvil.
namespace Render::GL::Armoury {

// Rome's shield is long and curves round its man; Carthage's is round and domed.
struct Shield {
  // The middle of its back, and the way its face looks in degrees from +z towards +x.
  QVector3D at;
  float height{0.40F};
  float facing{0.0F};
  // A fixed metal facing replaces the usual dyed leather on shipboard.
  std::optional<QVector3D> metal_facing{};
};
void add_shield(BuildingArchetypeDesc& desc,
                const Dress::Style& style,
                const Shield& shield,
                BuildingStateMask states = k_building_state_mask_intact);

// The owner's cloth, hanging from a bar before a wall.
struct Banner {
  // Where its middle lies along the wall, which looks along z (2) or x (0).
  float at{0.0F};
  float half{0.10F};
  float top{1.0F};
  float length{0.5F};
  float face{0.0F};
  float out{1.0F};
  int axis{2};
};
void add_banner(BuildingArchetypeDesc& desc,
                const Dress::Style& style,
                const Banner& banner,
                BuildingStateMask states = k_building_state_mask_intact);

// A brick hearth under a hood that gathers the smoke into a flue. Its fuel hole looks
// towards `out` along z, and it stands with its back to a wall.
struct Forge {
  QVector3D foot;
  float scale{1.0F};
  float flue_top{4.0F};
  float out{1.0F};
  // The coals lie on it, and a flame that stays the same stands over them.
  bool coals{true};
  bool flame{true};
};
inline constexpr float k_forge_top = 0.80F;
// Where its coals lie.
inline constexpr float k_forge_bed = k_forge_top + 0.07F;
void add_forge(BuildingArchetypeDesc& desc,
               const Dress::Style& style,
               const Forge& forge);

// An anvil on its block, the horn towards +x.
inline constexpr float k_anvil_top = 0.645F;
void add_anvil(BuildingArchetypeDesc& desc,
               const Dress::Style& style,
               const QVector3D& foot,
               float scale = 1.0F);

} // namespace Render::GL::Armoury
