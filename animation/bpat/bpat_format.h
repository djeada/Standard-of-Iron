#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Render::Creature::Bpat {

inline constexpr std::array<std::uint8_t, 4> k_magic{'B', 'P', 'A', 'T'};
inline constexpr std::uint32_t k_version = 3U;

// IDs are part of the on-disk format. Append new rows to species.def.
// The baker also reads this table to declare its outputs to the build.
#define SOI_BPAT_SPECIES(name, id) inline constexpr std::uint32_t k_species_##name = id;
#include "species.def"
#undef SOI_BPAT_SPECIES

inline constexpr auto k_species_asset_names = std::to_array<std::string_view>({
#define SOI_BPAT_SPECIES(name, id) #name ".bpat",
#include "species.def"
#undef SOI_BPAT_SPECIES
});
inline constexpr std::uint32_t k_species_count =
    static_cast<std::uint32_t>(k_species_asset_names.size());
inline constexpr std::uint32_t k_max_species_id = k_species_count - 1U;

inline constexpr std::size_t k_matrix_floats = 16U;
inline constexpr std::size_t k_socket_matrix_floats = 12U;
inline constexpr std::size_t k_section_alignment = 16U;

struct BpatHeader {
  std::uint8_t magic[4];
  std::uint32_t version;
  std::uint32_t species_id;
  std::uint32_t bone_count;
  std::uint32_t socket_count;
  std::uint32_t clip_count;
  std::uint32_t frame_total;
  std::uint32_t string_table_size;
  std::uint64_t clip_table_offset;
  std::uint64_t socket_table_offset;
  std::uint64_t string_table_offset;
  std::uint64_t palette_data_offset;
};

static_assert(sizeof(BpatHeader) == 64, "BpatHeader must be exactly 64 bytes");
static_assert(alignof(BpatHeader) == 8, "BpatHeader must be 8-byte aligned");

struct BpatHeaderExtV3 {
  std::uint64_t contact_data_offset;
  std::uint32_t contact_entry_count;
  std::uint32_t reserved0;
  std::uint64_t bind_palette_offset;
  std::uint64_t bone_parent_offset;
};

inline constexpr std::uint8_t k_no_parent_bone = 0xFFU;

static_assert(sizeof(BpatHeaderExtV3) == 32,
              "BpatHeaderExtV3 must be exactly 32 bytes");

inline constexpr std::uint8_t k_clip_flag_supplies_ground_contact = 0x01U;

struct BpatFrameContact {
  float sole_y;
  float foot_y;
};

static_assert(sizeof(BpatFrameContact) == 8,
              "BpatFrameContact must be exactly 8 bytes");

struct BpatClipEntry {
  std::uint32_t name_offset;
  std::uint32_t name_length;
  std::uint32_t frame_count;
  std::uint32_t frame_offset;
  float fps;
  std::uint8_t loops;
  std::uint8_t flags;
  std::uint8_t variant_ordinal;
  std::uint8_t pad;
  std::uint16_t variant_family;
  std::uint16_t reserved;

  float marker_anticipation_start;
  float marker_weapon_release;
  float marker_contact;
  float marker_recover_unlocked;
  float marker_exit_safe;
};

static_assert(sizeof(BpatClipEntry) == 48, "BpatClipEntry must be exactly 48 bytes");

struct BpatSocketEntry {
  std::uint32_t name_offset;
  std::uint32_t name_length;
  std::uint32_t anchor_bone;
  float local_offset[3];
  std::uint32_t reserved[2];
};

static_assert(sizeof(BpatSocketEntry) == 32,
              "BpatSocketEntry must be exactly 32 bytes");

[[nodiscard]] constexpr auto
align_up(std::uint64_t value, std::uint64_t alignment) noexcept -> std::uint64_t {
  return (value + alignment - 1U) & ~(alignment - 1U);
}

} // namespace Render::Creature::Bpat
