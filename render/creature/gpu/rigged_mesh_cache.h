#pragma once

#include <QMatrix4x4>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/part_graph.h"
#include "render/geom/instance_block.h"
#include "render/geom/packed_pose.h"
#include "render/geom/rigged_mesh.h"

namespace Render::Creature {
struct CreatureSpec;
}

namespace Render::GL {

struct RiggedSkinAtlas {
  std::shared_ptr<const std::vector<QMatrix4x4>> palette_storage;
  std::span<const QMatrix4x4> palettes;
  std::uint32_t frame_total{0};
  std::uint32_t bone_count{0};

  std::shared_ptr<InstanceBlock> palette_block;
  PoseRange palette_range{};
  std::size_t frame_stride_bytes{0};

  std::vector<std::shared_ptr<InstanceBlock>> retired_palette_blocks;
  std::uint64_t retired_since_frame{0};
};

struct RiggedMeshEntry {
  // The body.
  std::shared_ptr<RiggedMesh> mesh;
  // What it wears and carries, if anything.
  std::shared_ptr<RiggedMesh> worn;
  // Both as one for when they are small on the screen, if the packs have that, and what
  // it is called there.
  std::shared_ptr<RiggedMesh> from_afar;
  std::string far_figure_name;

  std::shared_ptr<RiggedSkinAtlas> skin_atlas;
  mutable std::uint64_t last_used_frame{0};
};

class RiggedMeshCache {
public:
  struct Key {
    const Render::Creature::CreatureSpec* spec{nullptr};
    Render::Creature::CreatureLOD lod{Render::Creature::CreatureLOD::Full};
    std::uint32_t skin_species_id{0};
    std::uint32_t attachment_set_id{0};
    std::uint64_t attachments_hash{0};

    auto operator==(const Key& o) const noexcept -> bool {
      return spec == o.spec && lod == o.lod && skin_species_id == o.skin_species_id &&
             attachment_set_id == o.attachment_set_id &&
             attachments_hash == o.attachments_hash;
    }
  };

  struct KeyHash {
    auto operator()(const Key& k) const noexcept -> std::size_t {
      const auto spec_bits = reinterpret_cast<std::uintptr_t>(k.spec);
      return (spec_bits * 0x9E3779B97F4A7C15ULL) ^
             (static_cast<std::size_t>(k.lod) << 1U) ^
             (static_cast<std::size_t>(k.skin_species_id) << 24U) ^
             (static_cast<std::size_t>(k.attachment_set_id) * 0x9E3779B185EBCA87ULL) ^
             static_cast<std::size_t>(k.attachments_hash);
    }
  };

  struct FrameStats {
    std::uint32_t hits{0};
    std::uint32_t misses{0};
    std::uint32_t bakes{0};
    std::uint32_t skin_atlas_builds{0};
    std::uint32_t skin_ubo_uploads{0};
    std::uint64_t skin_ubo_bytes_uploaded{0};
    std::uint32_t evictions{0};
    std::uint64_t evicted_bytes{0};
  };

  struct Residency {
    std::uint64_t mesh_bytes{0};
    std::uint64_t attachment_bytes{0};
    std::uint64_t atlas_bytes{0};
    std::uint64_t budget_bytes{0};
    std::uint64_t high_water_bytes{0};

    [[nodiscard]] auto total_bytes() const noexcept -> std::uint64_t {
      return mesh_bytes + attachment_bytes + atlas_bytes;
    }
  };

  RiggedMeshCache() = default;
  ~RiggedMeshCache();
  RiggedMeshCache(const RiggedMeshCache&) = delete;
  auto operator=(const RiggedMeshCache&) -> RiggedMeshCache& = delete;

  void reset_frame_stats() noexcept { m_frame_stats = {}; }
  [[nodiscard]] auto frame_stats() const noexcept -> const FrameStats& {
    return m_frame_stats;
  }
  void reserve_for_frame(std::size_t expected_entries) {
    m_entries.reserve(m_entries.size() + expected_entries);
  }

  void record_skin_atlas_build() noexcept { ++m_frame_stats.skin_atlas_builds; }
  void record_skin_ubo_upload(std::uint64_t bytes) noexcept {
    ++m_frame_stats.skin_ubo_uploads;
    m_frame_stats.skin_ubo_bytes_uploaded += bytes;
  }
  void mark_skin_ubo_upload_pending() noexcept {
    m_has_pending_skin_ubo_uploads = true;
  }
  [[nodiscard]] auto has_pending_skin_ubo_uploads() const noexcept -> bool {
    return m_has_pending_skin_ubo_uploads;
  }

  void upload_pending_skin_ubos();

  [[nodiscard]] auto prepare_gpu_data() -> bool;

  void for_each_mesh(const std::function<void(const RiggedMesh&)>& visit) const;
  void for_each_palette_block(const InstanceBlockVisitor& visit) const;

  void set_palette_blocks_enabled(bool enabled) noexcept {
    m_palette_blocks_enabled = enabled;
  }
  [[nodiscard]] auto palette_blocks_enabled() const noexcept -> bool {
    return m_palette_blocks_enabled;
  }

  auto get_or_bake(const Render::Creature::CreatureSpec& spec,
                   Render::Creature::CreatureLOD lod,
                   std::span<const QMatrix4x4> rest_palette,
                   std::uint16_t variant_bucket = 0,
                   std::span<const Render::Creature::StaticAttachmentSpec> attachments =
                       {}) -> const RiggedMeshEntry*;

  auto get_or_bake(const Render::Creature::CreatureSpec& spec,
                   Render::Creature::CreatureLOD lod,
                   std::span<const QMatrix4x4> rest_palette,
                   std::uint16_t variant_bucket,
                   std::span<const Render::Creature::StaticAttachmentSpec> attachments,
                   std::uint32_t skin_species_id) -> const RiggedMeshEntry*;

  auto get_or_bake_prehashed(
      const Render::Creature::CreatureSpec& spec,
      Render::Creature::CreatureLOD lod,
      std::span<const QMatrix4x4> rest_palette,
      std::uint16_t variant_bucket,
      std::span<const Render::Creature::StaticAttachmentSpec> attachments,
      std::uint64_t attachments_hash,
      std::uint32_t attachment_set_id,
      std::uint32_t skin_species_id) -> const RiggedMeshEntry*;

  auto create_rigged_asset(
      const Key& key,
      std::span<const QMatrix4x4> rest_palette,
      std::span<const Render::Creature::StaticAttachmentSpec> attachments,
      std::uint16_t variant_bucket,
      std::string_view attachment_set_name = {}) -> const RiggedMeshEntry*;

  [[nodiscard]] auto
  find_rigged_asset(const Key& key) const noexcept -> const RiggedMeshEntry*;

  [[nodiscard]] auto
  require_rigged_asset(const Key& key) const -> const RiggedMeshEntry*;

  [[nodiscard]] auto invalidation_epoch() const noexcept -> std::uint64_t {
    return m_invalidation_epoch;
  }

  void clear() {
    ++m_invalidation_epoch;
    release_skin_atlases();
    m_entries.clear();
    m_skin_atlases.clear();
    m_geometry.clear();
    m_base_meshes.clear();
    m_attachment_meshes.clear();
    m_named_meshes.clear();
    m_has_pending_skin_ubo_uploads = false;
    m_residency.mesh_bytes = 0;
    m_residency.attachment_bytes = 0;
    m_residency.atlas_bytes = 0;
  }

  [[nodiscard]] auto size() const noexcept -> std::size_t { return m_entries.size(); }

  // How many meshes no pack had. A body or equipment is put together here then and
  // drawn in full detail however small it is.
  [[nodiscard]] auto meshes_not_in_packs() const noexcept -> std::uint64_t {
    return m_meshes_not_in_packs;
  }

  void begin_frame();

  void set_residency_budget_bytes(std::uint64_t bytes) noexcept {
    m_residency.budget_bytes = bytes;
  }

  [[nodiscard]] auto residency() const noexcept -> const Residency& {
    return m_residency;
  }

  auto evict_unused_over_budget() -> std::uint64_t;

  // Every body and set of equipment there is, by the name it has in its pack, and with
  // the species whose animations move it.
  using NamedMeshVisitor = std::function<void(
      const std::string& name, const RiggedMesh& mesh, std::uint32_t skin_species_id)>;
  void for_each_named_mesh(const NamedMeshVisitor& visit) const;
  // Everybody there is.
  using EntryVisitor =
      std::function<void(const Key& key, const RiggedMeshEntry& entry)>;
  void for_each_entry(const EntryVisitor& visit) const;

private:
  struct SkinAtlasKey {
    const Render::Creature::CreatureSpec* spec{nullptr};
    std::uint32_t skin_species_id{0};

    auto operator==(const SkinAtlasKey& other) const noexcept -> bool {
      return spec == other.spec && skin_species_id == other.skin_species_id;
    }
  };

  struct BaseMeshKey {
    const Render::Creature::CreatureSpec* spec{nullptr};
    Render::Creature::CreatureLOD lod{Render::Creature::CreatureLOD::Full};
    std::uint8_t body_pose{0};
    std::uint32_t skin_species_id{0};

    auto operator==(const BaseMeshKey& other) const noexcept -> bool {
      return spec == other.spec && lod == other.lod &&
             skin_species_id == other.skin_species_id && body_pose == other.body_pose;
    }
  };

  struct BaseMeshKeyHash {
    auto operator()(const BaseMeshKey& key) const noexcept -> std::size_t {
      const auto spec_bits = reinterpret_cast<std::uintptr_t>(key.spec);
      return (spec_bits * 0x9E3779B97F4A7C15ULL) ^
             (static_cast<std::size_t>(key.lod) << 1U) ^
             (static_cast<std::size_t>(key.body_pose) << 4U) ^
             (static_cast<std::size_t>(key.skin_species_id) * 0x85EBCA77ULL);
    }
  };

  struct AttachmentMeshKey {
    const Render::Creature::CreatureSpec* spec{nullptr};
    Render::Creature::CreatureLOD lod{Render::Creature::CreatureLOD::Full};
    std::uint32_t skin_species_id{0};
    std::uint64_t attachments_hash{0};

    auto operator==(const AttachmentMeshKey& other) const noexcept -> bool {
      return spec == other.spec && lod == other.lod &&
             skin_species_id == other.skin_species_id &&
             attachments_hash == other.attachments_hash;
    }
  };

  struct AttachmentMeshKeyHash {
    auto operator()(const AttachmentMeshKey& key) const noexcept -> std::size_t {
      const auto spec_bits = reinterpret_cast<std::uintptr_t>(key.spec);
      return (spec_bits * 0x9E3779B97F4A7C15ULL) ^
             (static_cast<std::size_t>(key.lod) << 1U) ^
             (static_cast<std::size_t>(key.skin_species_id) * 0x85EBCA77ULL) ^
             static_cast<std::size_t>(key.attachments_hash);
    }
  };

  struct SkinAtlasKeyHash {
    auto operator()(const SkinAtlasKey& key) const noexcept -> std::size_t {
      const auto spec_bits = reinterpret_cast<std::uintptr_t>(key.spec);
      return (spec_bits * 0x9E3779B97F4A7C15ULL) ^
             (static_cast<std::size_t>(key.skin_species_id) * 0x85EBCA77ULL);
    }
  };

  std::uint64_t m_invalidation_epoch = 0;
  void release_skin_atlases();
  void release_retired_palette_blocks();
  void recount_residency();

  // The lookup keys describe an animation or equipment variant. Different
  // variants can have exactly the same geometry. Keep one strong owner per
  // distinct buffer so eviction and residency count the actual allocations.
  struct Geometry {
    std::shared_ptr<RiggedMesh> mesh;
    bool attachment;
  };
  auto share_geometry(std::shared_ptr<RiggedMesh> mesh,
                      bool attachment) -> std::shared_ptr<RiggedMesh>;
  std::unordered_multimap<std::size_t, Geometry> m_geometry;

  std::unordered_map<Key, RiggedMeshEntry, KeyHash> m_entries;
  std::unordered_map<SkinAtlasKey, std::shared_ptr<RiggedSkinAtlas>, SkinAtlasKeyHash>
      m_skin_atlases;
  std::unordered_map<BaseMeshKey, std::weak_ptr<RiggedMesh>, BaseMeshKeyHash>
      m_base_meshes;
  std::
      unordered_map<AttachmentMeshKey, std::weak_ptr<RiggedMesh>, AttachmentMeshKeyHash>
          m_attachment_meshes;

  struct NamedMesh {
    std::weak_ptr<RiggedMesh> mesh;
    std::uint32_t skin_species_id{0};
  };
  std::map<std::string, NamedMesh, std::less<>> m_named_meshes;

  mutable FrameStats m_frame_stats;
  bool m_has_pending_skin_ubo_uploads{false};
  bool m_palette_blocks_enabled{false};
  std::uint64_t m_meshes_not_in_packs{0};
  std::uint64_t m_frame_index{0};
  Residency m_residency;
};

void rigged_entry_ensure_skin_ubo(const RiggedMeshEntry& entry);

} // namespace Render::GL

namespace Render::Creature::Bpat {
class BpatBlob;
}

namespace Render::GL {

void rigged_entry_ensure_skin_atlas_from_blob(
    const RiggedMeshEntry& entry, const Render::Creature::Bpat::BpatBlob& blob);

}
