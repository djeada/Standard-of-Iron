#include "render/creature/gpu/rigged_mesh_cache.h"

#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <limits>
#include <sstream>
#include <utility>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_reader.h"
#include "render/creature/gpu/creature_mesh_library.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/species_contract.h"
#include "render/creature/rigged_mesh_registry.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/spec.h"
#include "render/geom/packed_pose.h"

namespace Render::GL {

namespace {

auto describe_rigged_key(const RiggedMeshCache::Key& key) -> std::string {
  std::ostringstream out;
  out << "spec=" << key.spec << " lod=" << static_cast<int>(key.lod)
      << " skin_species_id=" << key.skin_species_id
      << " attachment_set_id=" << key.attachment_set_id << " attachments_hash=0x"
      << std::hex << key.attachments_hash;
  return out.str();
}

} // namespace

void rigged_entry_ensure_skin_ubo(const RiggedMeshEntry& entry) {
  if (entry.skin_atlas == nullptr) {
    return;
  }
  auto& atlas = *entry.skin_atlas;
  if (atlas.palette_block != nullptr) {
    return;
  }
  if (atlas.palettes.empty() || atlas.frame_total == 0 || atlas.bone_count == 0) {
    return;
  }
  if (Render::Creature::runtime_bake_forbidden()) {
    Render::Creature::report_runtime_bake_violation(
        Render::Creature::RuntimeBakeOperation::SkinUboUpload,
        "skin palette UBO missing for rigged mesh entry");
    return;
  }

  const std::size_t stride = atlas.bone_count * k_bone_bytes;
  const std::size_t bones = std::size_t{atlas.frame_total} * atlas.bone_count;
  const auto baked = atlas.palettes.first(std::min(bones, atlas.palettes.size()));
  atlas.palette_range = pose_range(baked);
  atlas.palette_range.axes = std::max(atlas.palette_range.axes, 1.0F);

  auto writer = [storage = atlas.palette_storage, baked, range = atlas.palette_range](
                    std::span<std::byte> destination) {
    (void)storage;
    auto* const out = reinterpret_cast<PoseTexel*>(destination.data());
    pack_pose(baked, range, out);
    // Frames the atlas lacks show the bind pose.
    const std::array<QMatrix4x4, 1> bind{};
    const std::size_t bones = destination.size() / k_bone_bytes;
    for (std::size_t bone = baked.size(); bone < bones; ++bone) {
      pack_pose(bind, range, out + (bone * k_bone_texels));
    }
  };
  auto block = std::make_shared<InstanceBlock>();
  block->set_target(InstanceBlock::Target::Poses);
  block->assign_generated(bones * k_bone_bytes, std::move(writer));
  atlas.palette_block = std::move(block);
  atlas.frame_stride_bytes = stride;
}

auto RiggedMeshCache::get_or_bake(
    const Render::Creature::CreatureSpec& spec,
    Render::Creature::CreatureLOD lod,
    std::span<const QMatrix4x4> rest_palette,
    std::uint16_t variant_bucket,
    std::span<const Render::Creature::StaticAttachmentSpec> attachments)
    -> const RiggedMeshEntry* {
  return get_or_bake(spec, lod, rest_palette, variant_bucket, attachments, 0);
}

auto RiggedMeshCache::get_or_bake(
    const Render::Creature::CreatureSpec& spec,
    Render::Creature::CreatureLOD lod,
    std::span<const QMatrix4x4> rest_palette,
    std::uint16_t variant_bucket,
    std::span<const Render::Creature::StaticAttachmentSpec> attachments,
    std::uint32_t skin_species_id) -> const RiggedMeshEntry* {
  return get_or_bake_prehashed(
      spec,
      lod,
      rest_palette,
      variant_bucket,
      attachments,
      Render::Creature::static_attachments_hash(attachments.data(), attachments.size()),
      0U,
      skin_species_id);
}

auto RiggedMeshCache::get_or_bake_prehashed(
    const Render::Creature::CreatureSpec& spec,
    Render::Creature::CreatureLOD lod,
    std::span<const QMatrix4x4> rest_palette,
    std::uint16_t variant_bucket,
    std::span<const Render::Creature::StaticAttachmentSpec> attachments,
    std::uint64_t attachments_hash,
    std::uint32_t attachment_set_id,
    std::uint32_t skin_species_id) -> const RiggedMeshEntry* {
  Key const key{&spec, lod, skin_species_id, attachment_set_id, attachments_hash};
  return create_rigged_asset(key, rest_palette, attachments, variant_bucket);
}

auto RiggedMeshCache::find_rigged_asset(const Key& key) const noexcept
    -> const RiggedMeshEntry* {
  auto it = m_entries.find(key);
  if (it == m_entries.end()) {
    return nullptr;
  }
  it->second.last_used_frame = m_frame_index;
  ++m_frame_stats.hits;
  return &it->second;
}

auto RiggedMeshCache::require_rigged_asset(const Key& key) const
    -> const RiggedMeshEntry* {
  const auto* entry = find_rigged_asset(key);
  if (entry == nullptr) {
    ++m_frame_stats.misses;
    Render::Creature::report_missing_preloaded_asset(describe_rigged_key(key));
  }
  return entry;
}

auto RiggedMeshCache::create_rigged_asset(
    const Key& key,
    std::span<const QMatrix4x4> rest_palette,
    std::span<const Render::Creature::StaticAttachmentSpec> attachments,
    std::uint16_t,
    std::string_view attachment_set_name) -> const RiggedMeshEntry* {
  const Render::Creature::CreatureSpec& spec = *key.spec;
  const Render::Creature::CreatureLOD lod = key.lod;
  const std::uint32_t skin_species_id = key.skin_species_id;
  const std::uint64_t attachments_hash = key.attachments_hash;
  if (auto it = m_entries.find(key); it != m_entries.end()) {
    ++m_frame_stats.hits;
    return &it->second;
  }
  RiggedMeshEntry entry;

  auto const& rigged_registry =
      Render::Creature::Rigged::RiggedMeshRegistry::instance();
  const Render::Creature::Rigged::RiggedMeshBlob* prebaked =
      spec.body_variant != 0U ? rigged_registry.body(spec.species_name, lod)
                              : rigged_registry.blob(skin_species_id, lod);

  namespace Pipeline = Render::Creature::Pipeline;
  auto const* species = Pipeline::species_contract(
      Pipeline::creature_kind_for_bpat_species(skin_species_id));
  auto const pose = species != nullptr && species->loadout_pose != nullptr
                        ? species->loadout_pose(spec, lod, attachments)
                        : Pipeline::LoadoutPose{};
  const BaseMeshKey base_key{&spec, lod, pose.cache_key, skin_species_id};
  const AttachmentMeshKey attachment_key{&spec, lod, skin_species_id, attachments_hash};
  const std::string body_name = body_mesh_key(spec, lod, pose.cache_key);
  const std::string attachment_name =
      attachments.empty() || attachment_set_name.empty()
          ? std::string()
          : attachment_mesh_key(spec, lod, skin_species_id, attachment_set_name);

  // Somebody may be using it already. If not, it was most likely made with the game.
  auto& library = CreatureMeshLibrary::instance();
  const auto find_or_load =
      [&library](const auto& in_use, const auto& mesh_key, const std::string& name) {
        const auto it = in_use.find(mesh_key);
        auto mesh = it != in_use.end() ? it->second.lock() : nullptr;
        return mesh != nullptr || name.empty() ? mesh : library.load(name);
      };
  auto body = find_or_load(m_base_meshes, base_key, body_name);
  auto attachment =
      attachments.empty()
          ? nullptr
          : find_or_load(m_attachment_meshes, attachment_key, attachment_name);
  if (Render::Creature::runtime_bake_forbidden() &&
      ((body == nullptr && prebaked == nullptr) ||
       (attachment == nullptr && !attachments.empty()))) {
    ++m_frame_stats.misses;
    Render::Creature::report_runtime_bake_violation(
        Render::Creature::RuntimeBakeOperation::RiggedMeshBake,
        describe_rigged_key(key));
    return nullptr;
  }

  if (body == nullptr) {
    ++m_meshes_not_in_packs;
    Render::Creature::BakedRiggedMeshCpu made;
    if (prebaked != nullptr) {
      auto const vertices = prebaked->vertices_view();
      auto const indices = prebaked->indices_view();
      made.vertices.assign(vertices.begin(), vertices.end());
      made.indices.assign(indices.begin(), indices.end());
    } else {
      Render::Creature::BakeInput input{};
      input.graph = &Render::Creature::part_graph_for(spec, lod);
      input.bind_pose = rest_palette;
      input.lod = lod;
      made = Render::Creature::bake_rigged_mesh_cpu(input);
    }
    if (pose.apply) {
      pose.apply(made, spec, rest_palette);
    }
    body =
        std::make_shared<RiggedMesh>(std::move(made.vertices), std::move(made.indices));
  }
  entry.mesh = share_geometry(std::move(body), false);
  m_base_meshes.insert_or_assign(base_key, entry.mesh);
  m_named_meshes.insert_or_assign(body_name, NamedMesh{entry.mesh, skin_species_id});

  if (!attachments.empty()) {
    if (attachment == nullptr) {
      ++m_meshes_not_in_packs;
      Render::Creature::BakeInput input{};
      input.bind_pose = rest_palette;
      input.attachments = attachments;
      input.lod = lod;
      attachment = Render::Creature::bake_rigged_mesh(input);
    }
    attachment = share_geometry(std::move(attachment), true);
    m_attachment_meshes.insert_or_assign(attachment_key, attachment);
    if (!attachment_name.empty()) {
      m_named_meshes.insert_or_assign(attachment_name,
                                      NamedMesh{attachment, skin_species_id});
    }
    if (attachment->index_count() != 0U) {
      entry.worn = std::move(attachment);
    }
  }

  // Those with the simpler bodies of the weakest computers look the same from afar as
  // the others, so there is one for both.
  if (attachments.empty() || !attachment_set_name.empty()) {
    constexpr auto k_full = Render::Creature::CreatureLOD::Full;
    const auto full_pose =
        lod != k_full && species != nullptr && species->loadout_pose != nullptr
            ? species->loadout_pose(spec, k_full, attachments)
            : pose;
    entry.far_figure_name = far_figure_key(
        body_mesh_key(spec, k_full, full_pose.cache_key),
        attachments.empty()
            ? std::string()
            : attachment_mesh_key(spec, k_full, skin_species_id, attachment_set_name));
    if (auto figure = library.load(entry.far_figure_name)) {
      entry.from_afar = share_geometry(std::move(figure), true);
    } else {
      ++m_meshes_not_in_packs;
    }
  }

  const SkinAtlasKey atlas_key{&spec, skin_species_id};
  auto [atlas_it, atlas_inserted] = m_skin_atlases.try_emplace(atlas_key);
  if (atlas_inserted || atlas_it->second == nullptr) {
    atlas_it->second = std::make_shared<RiggedSkinAtlas>();
  }
  entry.skin_atlas = atlas_it->second;

  ++m_frame_stats.bakes;
  entry.last_used_frame = m_frame_index;
  auto [it, _] = m_entries.emplace(key, std::move(entry));
  recount_residency();
  return &it->second;
}

auto RiggedMeshCache::share_geometry(std::shared_ptr<RiggedMesh> mesh,
                                     bool attachment) -> std::shared_ptr<RiggedMesh> {
  // Match the final triangle ordering too. Vertex count only selects candidates.
  // The bytes include bone weights, roles, UVs and normals.
  const auto [first, last] = m_geometry.equal_range(mesh->vertex_count());
  for (auto it = first; it != last; ++it) {
    const auto& candidate = it->second;
    if (candidate.attachment != attachment) {
      continue;
    }
    if (candidate.mesh == mesh) {
      return mesh;
    }
    if (candidate.mesh->levels() == mesh->levels() &&
        candidate.mesh->get_indices() == mesh->get_indices() &&
        (mesh->vertex_count() == 0U ||
         std::memcmp(mesh->get_vertices().data(),
                     candidate.mesh->get_vertices().data(),
                     mesh->vertex_count() * sizeof(RiggedVertex)) == 0)) {
      return candidate.mesh;
    }
  }
  m_geometry.emplace(mesh->vertex_count(), Geometry{mesh, attachment});
  return mesh;
}

void RiggedMeshCache::for_each_named_mesh(const NamedMeshVisitor& visit) const {
  for (const auto& [name, named] : m_named_meshes) {
    if (const auto mesh = named.mesh.lock()) {
      visit(name, *mesh, named.skin_species_id);
    }
  }
}

void RiggedMeshCache::for_each_entry(const EntryVisitor& visit) const {
  for (const auto& [key, entry] : m_entries) {
    visit(key, entry);
  }
}

namespace {

auto mesh_bytes(const RiggedMesh& mesh) -> std::uint64_t {
  const auto cpu =
      static_cast<std::uint64_t>(mesh.get_vertices().size() * sizeof(RiggedVertex)) +
      static_cast<std::uint64_t>(mesh.get_indices().size() * sizeof(std::uint32_t));
  return cpu * 2U;
}

} // namespace

void RiggedMeshCache::recount_residency() {
  std::uint64_t base = 0;
  std::uint64_t attachments = 0;
  for (const auto& [_, geometry] : m_geometry) {
    (geometry.attachment ? attachments : base) += mesh_bytes(*geometry.mesh);
  }
  std::uint64_t atlases = 0;
  for (const auto& [_, atlas] : m_skin_atlases) {
    if (atlas == nullptr) {
      continue;
    }
    const auto palette_bytes =
        atlas->palette_storage != nullptr
            ? static_cast<std::uint64_t>(atlas->palette_storage->size() *
                                         sizeof(QMatrix4x4))
            : 0U;
    const auto ubo_bytes =
        atlas->palette_block != nullptr
            ? static_cast<std::uint64_t>(atlas->palette_block->size_bytes())
            : 0U;
    atlases += palette_bytes + ubo_bytes;
  }
  m_residency.mesh_bytes = base;
  m_residency.attachment_bytes = attachments;
  m_residency.atlas_bytes = atlases;
  m_residency.high_water_bytes =
      std::max(m_residency.high_water_bytes, m_residency.total_bytes());
}

void RiggedMeshCache::begin_frame() {
  ++m_frame_index;
  release_retired_palette_blocks();
  if (m_residency.budget_bytes == 0U) {
    return;
  }
  if (m_residency.total_bytes() > m_residency.budget_bytes) {
    evict_unused_over_budget();
  }
}

auto RiggedMeshCache::evict_unused_over_budget() -> std::uint64_t {
  constexpr std::uint64_t k_min_idle_frames = 240U;
  if (m_frame_index < k_min_idle_frames || Render::Creature::runtime_bake_forbidden()) {
    return 0;
  }
  const std::uint64_t before = m_residency.total_bytes();

  // Many cold entries may refer to a single body. Only external owners pin it.
  std::unordered_map<const RiggedMesh*, long> users;
  for (const auto& [_, entry] : m_entries) {
    ++users[entry.mesh.get()];
  }
  std::vector<Key> cold;
  for (const auto& [key, entry] : m_entries) {
    if (m_frame_index - entry.last_used_frame < k_min_idle_frames) {
      continue;
    }
    if (entry.mesh != nullptr &&
        entry.mesh.use_count() > users.at(entry.mesh.get()) + 1) {
      continue;
    }
    cold.push_back(key);
  }
  std::sort(cold.begin(), cold.end(), [this](const Key& lhs, const Key& rhs) {
    return m_entries.at(lhs).last_used_frame < m_entries.at(rhs).last_used_frame;
  });

  for (const Key& key : cold) {
    if (m_residency.total_bytes() <= m_residency.budget_bytes) {
      break;
    }
    m_entries.erase(key);
    ++m_invalidation_epoch;
    ++m_frame_stats.evictions;
    std::erase_if(m_geometry,
                  [](const auto& item) { return item.second.mesh.use_count() == 1; });
    const auto expired = [](const auto& item) {
      return item.second.expired();
    };
    std::erase_if(m_base_meshes, expired);
    std::erase_if(m_attachment_meshes, expired);
    std::erase_if(m_named_meshes,
                  [](const auto& item) { return item.second.mesh.expired(); });
    recount_residency();
  }

  const std::uint64_t freed = before - m_residency.total_bytes();
  m_frame_stats.evicted_bytes += freed;
  return freed;
}

void RiggedMeshCache::release_retired_palette_blocks() {
  constexpr std::uint64_t k_retired_block_frames = 8U;
  for (auto& [_, atlas] : m_skin_atlases) {
    if (atlas == nullptr || atlas->retired_palette_blocks.empty()) {
      continue;
    }
    if (atlas->retired_since_frame == 0U) {
      atlas->retired_since_frame = m_frame_index;
    } else if (m_frame_index - atlas->retired_since_frame >= k_retired_block_frames) {
      atlas->retired_palette_blocks.clear();
      atlas->retired_since_frame = 0U;
    }
  }
}

void RiggedMeshCache::release_skin_atlases() {
  for (auto& [_, atlas] : m_skin_atlases) {
    if (atlas != nullptr) {
      atlas->palette_block.reset();
    }
  }
}

RiggedMeshCache::~RiggedMeshCache() {
  release_skin_atlases();
}

auto RiggedMeshCache::prepare_gpu_data() -> bool {
  if (!m_palette_blocks_enabled) {
    return false;
  }
  Render::Creature::RuntimeBakeAllowScope const loading_scope;
  bool ready = true;
  for (auto& [_, entry] : m_entries) {
    const auto* atlas = entry.skin_atlas.get();
    if (atlas != nullptr && atlas->palette_block == nullptr &&
        !atlas->palettes.empty() && atlas->frame_total > 0 && atlas->bone_count > 0) {
      rigged_entry_ensure_skin_ubo(entry);
      if (atlas->palette_block != nullptr) {
        record_skin_ubo_upload(atlas->palette_block->size_bytes());
      } else {
        ready = false;
      }
    }
  }
  return ready;
}

void RiggedMeshCache::for_each_mesh(
    const std::function<void(const RiggedMesh&)>& visit) const {
  for (const auto& [_, geometry] : m_geometry) {
    if (geometry.mesh->index_count() != 0U) {
      visit(*geometry.mesh);
    }
  }
}

void RiggedMeshCache::for_each_palette_block(const InstanceBlockVisitor& visit) const {
  for (const auto& [_, entry] : m_entries) {
    if (entry.skin_atlas != nullptr && entry.skin_atlas->palette_block != nullptr) {
      visit(*entry.skin_atlas->palette_block);
    }
  }
}

void RiggedMeshCache::upload_pending_skin_ubos() {
  if (!m_has_pending_skin_ubo_uploads || !m_palette_blocks_enabled) {
    return;
  }

  Render::Creature::RuntimeBakeAllowScope const initialization_scope;
  m_has_pending_skin_ubo_uploads = false;
  for (auto& [_, entry] : m_entries) {
    if (entry.skin_atlas == nullptr || entry.skin_atlas->palette_block != nullptr ||
        entry.skin_atlas->palettes.empty() || entry.skin_atlas->frame_total == 0U ||
        entry.skin_atlas->bone_count == 0U) {
      continue;
    }

    rigged_entry_ensure_skin_ubo(entry);
    if (entry.skin_atlas->palette_block == nullptr) {
      m_has_pending_skin_ubo_uploads = true;
      continue;
    }
    record_skin_ubo_upload(entry.skin_atlas->palette_block->size_bytes());
  }
}

void rigged_entry_ensure_skin_atlas_from_blob(
    const RiggedMeshEntry& entry, const Render::Creature::Bpat::BpatBlob& blob) {
  if (!blob.loaded() || entry.skin_atlas == nullptr) {
    return;
  }
  auto& atlas = *entry.skin_atlas;
  auto storage = blob.palette_storage();
  if (storage == nullptr || storage->empty() || atlas.palette_storage == storage) {
    return;
  }
  if (atlas.palette_block != nullptr) {
    atlas.retired_palette_blocks.push_back(std::move(atlas.palette_block));
    atlas.retired_since_frame = 0;
    atlas.palette_block.reset();
    atlas.frame_stride_bytes = 0;
  }
  atlas.palette_storage = std::move(storage);
  atlas.palettes = blob.palette_matrices();
  atlas.frame_total = blob.frame_total();
  atlas.bone_count = blob.bone_count();
}

} // namespace Render::GL
