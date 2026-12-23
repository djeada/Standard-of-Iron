#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

#include "animation/bpat/bpat_playback.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"

namespace Render::Creature {

struct ArchetypeDescriptor {
  ArchetypeId id{k_invalid_archetype};
  std::string debug_name{};

  Render::Creature::Pipeline::CreatureKind species{
      Render::Creature::Pipeline::CreatureKind::Humanoid};

  static constexpr std::uint16_t k_unmapped_clip = 0xFFFFu;
  std::array<std::uint16_t, animation_state_count()> bpat_clip{};
  std::array<std::uint8_t, animation_state_count()> bpat_clip_variant_count{};

  std::array<bool, animation_state_count()> snapshot{};

  std::uint8_t role_count{0};

  std::uint8_t body_variant{0};

  using ExtraRoleColorsFn = std::uint32_t (*)(const void* variant,
                                              QVector3D* out,
                                              std::uint32_t base_count,
                                              std::size_t max_count);
  static constexpr std::size_t k_max_extra_role_color_fns = 8;
  std::array<ExtraRoleColorsFn, k_max_extra_role_color_fns> extra_role_color_fns{};
  std::uint8_t extra_role_color_fn_count{0};

  static constexpr std::size_t k_max_bake_attachments = 24;
  std::array<StaticAttachmentSpec, k_max_bake_attachments> bake_attachments{};
  std::uint8_t bake_attachment_count{0};

  [[nodiscard]] auto
  attachments_view() const noexcept -> std::span<const StaticAttachmentSpec> {
    return {bake_attachments.data(), static_cast<std::size_t>(bake_attachment_count)};
  }

  void append_extra_role_colors_fn(ExtraRoleColorsFn fn) noexcept {
    if (fn == nullptr || extra_role_color_fn_count >=
                             static_cast<std::uint8_t>(extra_role_color_fns.size())) {
      return;
    }
    extra_role_color_fns[extra_role_color_fn_count++] = fn;
  }
};

class ArchetypeRegistry {
public:
  [[nodiscard]] static auto instance() noexcept -> ArchetypeRegistry&;

  [[nodiscard]] auto get(ArchetypeId id) const -> const ArchetypeDescriptor*;

  [[nodiscard]] auto
  species(ArchetypeId id) const noexcept -> Render::Creature::Pipeline::CreatureKind;

  [[nodiscard]] auto bpat_clip(ArchetypeId id,
                               AnimationStateId state) const noexcept -> std::uint16_t;

  [[nodiscard]] auto
  clip_variant_count(ArchetypeId id,
                     AnimationStateId state) const noexcept -> std::uint8_t;

  [[nodiscard]] auto
  resolve_bpat_clip(ArchetypeId id,
                    AnimationStateId state,
                    std::uint8_t clip_variant = 0U) const noexcept -> std::uint16_t;

  [[nodiscard]] auto is_snapshot(ArchetypeId id,
                                 AnimationStateId state) const noexcept -> bool;

  static constexpr ArchetypeId k_humanoid_base = 0;
  static constexpr ArchetypeId k_horse_base = 1;
  static constexpr ArchetypeId k_elephant_base = 2;
  static constexpr ArchetypeId k_rider_base = 3;
  static constexpr ArchetypeId k_sheep_base = 4;
  static constexpr ArchetypeId k_wolf_base = 5;
  static constexpr ArchetypeId k_monkey_base = 6;

  [[nodiscard]] static auto
  base_for(Render::Creature::Pipeline::CreatureKind kind) noexcept -> ArchetypeId;

  auto register_archetype(ArchetypeDescriptor desc) -> ArchetypeId;

  auto register_unit_archetype(
      std::string_view debug_name,
      Render::Creature::Pipeline::CreatureKind species,
      std::span<const StaticAttachmentSpec> attachments,
      ArchetypeDescriptor::ExtraRoleColorsFn extra_role_colors_fn = nullptr,
      std::uint8_t body_variant = 0) -> ArchetypeId;

  [[nodiscard]] auto size() const noexcept -> std::size_t {
    return m_count.load(std::memory_order_acquire);
  }

private:
  ArchetypeRegistry();
  void seed_baseline();

  static constexpr std::size_t k_max_archetypes = 1024;
  // Each descriptor has member defaults. With a braced initializer GCC 11
  // expands the attachment setup 1,024 times in the registry constructor.
  std::array<ArchetypeDescriptor, k_max_archetypes> m_table;
  std::atomic<std::size_t> m_count{0};
  std::mutex m_register_mutex;
};

} // namespace Render::Creature
