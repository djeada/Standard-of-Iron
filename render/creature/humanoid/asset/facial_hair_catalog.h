#pragma once

#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/humanoid_types.h"

namespace Render::Humanoid {

void register_body_variant_archetype_override(
    Render::Creature::ArchetypeId base_archetype,
    HumanoidBodyVariant variant,
    Render::Creature::ArchetypeId override_archetype,
    Render::GL::HairStyle hair = Render::GL::HairStyle::Default);

[[nodiscard]] auto
body_variant_archetype(Render::Creature::ArchetypeId base_archetype,
                       HumanoidBodyVariant variant,
                       Render::GL::HairStyle hair = Render::GL::HairStyle::Default)
    -> Render::Creature::ArchetypeId;

[[nodiscard]] auto facial_hair_body_archetype(
    Render::Creature::ArchetypeId base_archetype,
    Render::GL::FacialHairStyle style) -> Render::Creature::ArchetypeId;

auto resolve_facial_hair_archetype(Render::Creature::ArchetypeId base_archetype,
                                   const Render::GL::HumanoidVariant& variant)
    -> Render::Creature::ArchetypeId;

} // namespace Render::Humanoid
