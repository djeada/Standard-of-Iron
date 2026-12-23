#include "render/creature/humanoid/asset/facial_hair_catalog.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/runtime_bake_guard.h"

namespace Render::Humanoid {

namespace {

struct BodyVariantKey {
  Render::Creature::ArchetypeId base_archetype{Render::Creature::k_invalid_archetype};
  HumanoidBodyVariant variant{HumanoidBodyVariant::Clean};
  GL::HairStyle hair{GL::HairStyle::Default};

  auto operator==(const BodyVariantKey& other) const noexcept -> bool = default;
};

struct BodyVariantKeyHash {
  auto operator()(const BodyVariantKey& key) const noexcept -> std::size_t {
    return (static_cast<std::size_t>(key.base_archetype) << 16U) |
           (static_cast<std::size_t>(key.variant) << 8U) |
           static_cast<std::size_t>(key.hair);
  }
};

using BodyVariantCache = std::
    unordered_map<BodyVariantKey, Render::Creature::ArchetypeId, BodyVariantKeyHash>;

auto body_variant_cache() -> BodyVariantCache& {
  static BodyVariantCache cache;
  return cache;
}

auto body_variant_cache_mutex() -> std::mutex& {
  static std::mutex mutex;
  return mutex;
}

} // namespace

void register_body_variant_archetype_override(
    Render::Creature::ArchetypeId base_archetype,
    HumanoidBodyVariant variant,
    Render::Creature::ArchetypeId override_archetype,
    GL::HairStyle hair) {
  if (base_archetype == Render::Creature::k_invalid_archetype ||
      override_archetype == Render::Creature::k_invalid_archetype ||
      variant == HumanoidBodyVariant::Clean || variant == HumanoidBodyVariant::Count) {
    return;
  }
  BodyVariantKey const key{base_archetype, variant, hair};
  std::lock_guard<std::mutex> lock(body_variant_cache_mutex());
  body_variant_cache()[key] = override_archetype;
}

auto body_variant_archetype(Render::Creature::ArchetypeId base_archetype,
                            HumanoidBodyVariant variant,
                            GL::HairStyle hair) -> Render::Creature::ArchetypeId {
  if (variant == HumanoidBodyVariant::Clean || variant == HumanoidBodyVariant::Count) {
    return base_archetype;
  }
  if (base_archetype == Render::Creature::k_invalid_archetype) {
    base_archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  }

  BodyVariantKey key{base_archetype, variant, hair};
  std::lock_guard<std::mutex> lock(body_variant_cache_mutex());
  auto& cache = body_variant_cache();
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }
  // Field hats gather all styles into the same low knot. Unstyled units
  // (including the cast) keep the headwear in their own wardrobe.
  if (hair != GL::HairStyle::Default) {
    key.hair = GL::HairStyle::Default;
    if (auto it = cache.find(key); it != cache.end()) {
      return it->second;
    }
  }

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const* base_desc = registry.get(base_archetype);
  if (base_desc == nullptr ||
      base_desc->body_variant == static_cast<std::uint8_t>(variant)) {
    return base_archetype;
  }
  Render::Creature::ArchetypeDescriptor desc = *base_desc;
  desc.debug_name =
      base_desc->debug_name + std::string(body_variant_name_suffix(variant));
  desc.body_variant = static_cast<std::uint8_t>(variant);
  auto const id = registry.register_archetype(desc);
  if (id == Render::Creature::k_invalid_archetype) {
    return base_archetype;
  }
  cache.emplace(key, id);
  if (Render::Creature::bakes_on_first_use(base_archetype)) {
    Render::Creature::allow_bake_on_first_use(id);
  }
  return id;
}

auto facial_hair_body_archetype(Render::Creature::ArchetypeId base_archetype,
                                Render::GL::FacialHairStyle style)
    -> Render::Creature::ArchetypeId {
  return body_variant_archetype(base_archetype, body_variant_for_facial_hair(style));
}

auto resolve_facial_hair_archetype(Render::Creature::ArchetypeId base_archetype,
                                   const Render::GL::HumanoidVariant& variant)
    -> Render::Creature::ArchetypeId {
  if (variant.feminine_body) {
    return body_variant_archetype(
        base_archetype, HumanoidBodyVariant::Woman, variant.hair_style);
  }
  if (variant.facial_hair.coverage < 0.01F) {
    return base_archetype;
  }
  return facial_hair_body_archetype(base_archetype, variant.facial_hair.style);
}

} // namespace Render::Humanoid
