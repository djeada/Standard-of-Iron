

#include <QCoreApplication>
#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "animation/bpat/asset_compression.h"
#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/bpat/bpat_writer.h"
#include "animation/clip_manifest.h"
#include "creature_meshes.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "render/cache/mesh_pack.h"
#include "render/cache/static_mesh_pack.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/bake/creature_bake_recipe.h"
#include "render/creature/elephant/elephant_bake_recipe.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/gpu/creature_mesh_library.h"
#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/horse/horse_bake_recipe.h"
#include "render/creature/horse/horse_spec.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/part_graph.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/render_request.h"
#include "render/creature/rigged_mesh_asset.h"
#include "render/creature/schema/creature_runtime_manifest.h"
#include "render/creature/skeleton.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/entity/building_archetype_library.h"
#include "render/frame/world_view.h"
#include "render/scene/scene_renderer.h"

namespace {

namespace bpat = Render::Creature::Bpat;

struct AssetWriter {
  bool release_compression;
  std::filesystem::path metadata_dir;

  auto write(const std::filesystem::path& path,
             std::string_view bytes,
             int release_level = bpat::k_asset_compression_level) const -> bool {
    int const level = release_compression ? release_level : 3;
    auto sidecar = metadata_dir / path.filename();
    sidecar += ".sha256";
    std::string error;
    bool const ok = metadata_dir.empty()
                        ? bpat::write_compressed_asset(path, bytes, error, level)
                        : bpat::write_cached_asset(path, sidecar, bytes, error, level);
    if (!ok) {
      std::cerr << "[bpat_baker] " << error << "\n";
    }
    return ok;
  }

  [[nodiscard]] auto
  pack_at(const std::filesystem::path& path) const -> Render::MeshPack::Target {
    Render::MeshPack::Target target{.file = path};
    if (release_compression) {
      target.compression_level = 6;
      target.alternate_compression_level = bpat::k_asset_compression_level;
    }
    if (!metadata_dir.empty()) {
      target.sidecar = metadata_dir / path.filename();
      target.sidecar += ".sha256";
    }
    return target;
  }
};

namespace rigged = Render::Creature::Rigged;

void apply_markers(const Animation::ClipMarkers& markers, bpat::ClipDescriptor& desc) {
  desc.marker_anticipation_start = markers.anticipation_start;
  desc.marker_weapon_release = markers.weapon_release;
  desc.marker_contact = markers.contact;
  desc.marker_recover_unlocked = markers.recover_unlocked;
  desc.marker_exit_safe = markers.exit_safe;
}

void apply_generic_markers(bpat::ClipDescriptor& desc) {
  apply_markers(Animation::authored_generic_clip_markers(desc.name), desc);
}

struct ClipVariantSlot {
  std::uint16_t family{0U};
  std::uint8_t ordinal{0U};
};

using Render::Creature::Pipeline::CreatureKind;

auto clip_manifests_for_kind(CreatureKind kind)
    -> std::vector<Animation::ClipManifest> {
  switch (kind) {
  case CreatureKind::Horse:
    return {Animation::horse_clip_manifest()};
  case CreatureKind::Elephant:
    return {Animation::elephant_clip_manifest()};
  case CreatureKind::Sheep:
    return {Animation::wildlife_clip_manifest(Animation::k_sheep_clip_states)};
  case CreatureKind::Wolf:
    return {Animation::wildlife_clip_manifest(Animation::k_wolf_clip_states)};
  case CreatureKind::Monkey:
    return {Animation::wildlife_clip_manifest(Animation::k_monkey_clip_states)};
  default:
    return {Animation::humanoid_clip_manifest(), Animation::rider_clip_manifest()};
  }
}

auto build_clip_variant_table(CreatureKind kind,
                              std::size_t clip_count) -> std::vector<ClipVariantSlot> {
  std::vector<ClipVariantSlot> table(clip_count);
  for (std::size_t i = 0; i < clip_count; ++i) {
    table[i].family = static_cast<std::uint16_t>(i);
  }
  for (auto const& manifest : clip_manifests_for_kind(kind)) {
    for (std::size_t state = 0; state < manifest.clips.size(); ++state) {
      auto const base = manifest.clips[state];
      if (base == Animation::k_unmapped_clip || base >= clip_count) {
        continue;
      }
      std::uint8_t const count =
          std::max<std::uint8_t>(1U, manifest.variant_counts[state]);
      for (std::uint8_t ordinal = 0U; ordinal < count && base + ordinal < clip_count;
           ++ordinal) {
        table[base + ordinal] = {base, ordinal};
      }
    }
  }
  return table;
}

auto write_body_meshes(const std::filesystem::path& out_dir,
                       const Render::Creature::CreatureSpec& spec,
                       std::span<const QMatrix4x4> bind_palette,
                       const AssetWriter& assets) -> bool {
  auto const body_name = spec.species_name;
  for (auto const lod :
       {Render::Creature::CreatureLOD::Full, Render::Creature::CreatureLOD::Minimal}) {
    Render::Creature::BakeInput body_input{};
    body_input.graph = &Render::Creature::part_graph_for(spec, lod);
    body_input.bind_pose = bind_palette;
    body_input.lod = lod;
    auto const body = Render::Creature::bake_rigged_mesh_cpu(body_input);
    if (body.vertices.empty() || body.indices.empty()) {
      // Both levels are required outputs. Skipping one would leave a restored
      // mesh from a previous build in its place.
      std::cerr << "[bpat_baker] " << body_name << " has no geometry for the "
                << (lod == Render::Creature::CreatureLOD::Full ? "full" : "minimal")
                << " lod\n";
      return false;
    }

    rigged::RiggedMeshWriter const body_writer(lod, body.vertices, body.indices);
    auto const body_path = out_dir / rigged::asset_file_name(body_name, lod);
    std::ostringstream body_out(std::ios::binary);
    if (!body_writer.write(body_out)) {
      std::cerr << "[bpat_baker] write failed for " << body_path << "\n";
      return false;
    }
    if (!assets.write(body_path, body_out.str())) {
      return false;
    }
    std::cout << "[bpat_baker] ready " << body_path << " (" << body.vertices.size()
              << " verts, " << body.indices.size() / 3U << " tris)\n";
  }
  return true;
}

bool bake_species_manifest(const std::filesystem::path& out_dir,
                           const Render::Creature::CreatureBakeRecipe& recipe,
                           const AssetWriter& assets) {
  if (!recipe.complete()) {
    std::cerr << "[bpat_baker] bake recipe is incomplete\n";
    return false;
  }
  const Render::Creature::CreatureRuntimeManifest& manifest = *recipe.runtime;

  auto const file_name = bpat::BpatRegistry::asset_name(manifest.species_id);
  if (file_name.empty()) {
    std::cerr << "[bpat_baker] unknown species ID " << manifest.species_id << '\n';
    return false;
  }
  auto const bind_palette = manifest.bind_palette();
  if (bind_palette.empty()) {
    std::cerr << "[bpat_baker] " << manifest.species_name
              << ": runtime manifest returned an empty bind palette"
              << " (source creature package missing, unreadable, or rejected"
                 " by its integrity check); cannot bake\n";
    return false;
  }
  std::vector<QMatrix4x4> inverse_bind;
  inverse_bind.reserve(bind_palette.size());
  for (const QMatrix4x4& m : bind_palette) {
    inverse_bind.push_back(m.inverted());
  }
  bpat::BpatWriter writer(manifest.species_id,
                          static_cast<std::uint32_t>(bind_palette.size()));
  writer.set_bind_palette(bind_palette);
  {
    std::vector<std::uint8_t> parents(bind_palette.size(), bpat::k_no_parent_bone);
    auto const bones = manifest.topology->bones;
    for (std::size_t b = 0; b < parents.size() && b < bones.size(); ++b) {
      if (bones[b].parent != Render::Creature::k_invalid_bone) {
        parents[b] = static_cast<std::uint8_t>(bones[b].parent);
      }
    }
    writer.set_bone_parents(parents);
  }

  for (auto const& socket : recipe.sockets) {
    bpat::SocketDescriptor s{};
    s.name = socket.name;
    s.anchor_bone = socket.anchor_bone;
    s.local_offset = socket.local_offset;
    writer.add_socket(std::move(s));
  }

  auto const kind =
      Render::Creature::Pipeline::creature_kind_for_bpat_species(manifest.species_id);
  auto const variant_table = build_clip_variant_table(kind, recipe.clips.size());
  for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
    auto const& clip = recipe.clips[i];
    bpat::ClipDescriptor desc{};
    desc.name = clip.name;
    desc.frame_count = clip.frame_count;
    desc.fps = clip.fps;
    desc.loops = clip.loops;
    desc.supplies_ground_contact = clip.supplies_ground_contact;
    desc.variant_family = variant_table[i].family;
    desc.variant_ordinal = variant_table[i].ordinal;
    if (recipe.clip_markers != nullptr) {
      Animation::ClipMarkers markers{};
      recipe.clip_markers(i, clip.name, markers);
      apply_markers(markers, desc);
    } else {
      apply_generic_markers(desc);
    }
    writer.add_clip(std::move(desc));

    std::vector<QMatrix4x4> palettes;
    palettes.reserve(static_cast<std::size_t>(clip.frame_count) * bind_palette.size());
    std::vector<QMatrix4x4> sockets;
    if (!recipe.sockets.empty()) {
      sockets.reserve(static_cast<std::size_t>(clip.frame_count) *
                      recipe.sockets.size());
    }
    for (std::uint32_t f = 0; f < clip.frame_count; ++f) {
      recipe.bake_clip_frame(
          i, f, palettes, recipe.sockets.empty() ? nullptr : &sockets);
    }
    for (std::size_t p = 0; p < palettes.size(); ++p) {
      palettes[p] = palettes[p] * inverse_bind[p % inverse_bind.size()];
    }
    writer.append_clip_palettes(palettes);
    if (!recipe.sockets.empty()) {
      writer.append_clip_socket_transforms(sockets);
    }

    std::vector<bpat::BpatFrameContact> contacts(clip.frame_count);
    for (std::uint32_t f = 0; f < clip.frame_count; ++f) {
      std::span<const QMatrix4x4> const frame{
          palettes.data() + static_cast<std::size_t>(f) * bind_palette.size(),
          bind_palette.size()};
      contacts[f].sole_y = Render::Creature::Pipeline::palette_contact_y(kind, frame);
      contacts[f].foot_y =
          Render::Creature::Pipeline::palette_foot_contact_y(kind, frame);
    }
    writer.append_clip_contacts(contacts);
  }

  std::filesystem::create_directories(out_dir);
  std::filesystem::path const out_path = out_dir / file_name;
  std::ostringstream out(std::ios::binary);
  if (!writer.write(out)) {
    std::cerr << "[bpat_baker] write failed for " << out_path << "\n";
    return false;
  }
  if (!assets.write(out_path, out.str())) {
    return false;
  }
  std::cout << "[bpat_baker] ready " << out_path << " (" << writer.frame_total()
            << " frames, " << recipe.clips.size() << " clips, " << bind_palette.size()
            << " bones, " << recipe.sockets.size() << " sockets)\n";

  return write_body_meshes(out_dir, manifest.creature_spec(), bind_palette, assets);
}

// Run the comparison in the baker. With link-time optimization a second
// executable can round a transformed corner differently, changing which
// triangles survive simplification even when the catalog is identical.
auto verify_buildings(const std::filesystem::path& file) -> bool {
  using Render::GL::MergedBuildingVertex;
  std::string error;
  const auto pack = Render::MeshPack::Archive::open(
      file, Render::GL::k_static_mesh_pack_magic, sizeof(MergedBuildingVertex), error);
  if (!pack) {
    std::cerr << file << ": " << error << '\n';
    return false;
  }
  const auto fresh = Render::GL::bake_building_meshes();
  if (pack->table().size() != fresh.size()) {
    std::cerr << file << " has a different number of buildings from the catalog\n";
    return false;
  }
  std::set<std::string> names;
  for (const auto& mesh : fresh) {
    const auto found = pack->table().find(mesh.name);
    if (!names.insert(mesh.name).second || mesh.empty() ||
        !mesh.dynamic_draws.empty() || found == pack->table().end()) {
      std::cerr << "Invalid or missing building " << mesh.name << '\n';
      return false;
    }
    const auto& entry = found->second;
    const auto shape = pack->unpack<MergedBuildingVertex>(entry, error);
    if (!shape || shape->corners.size() != mesh.vertices.size() ||
        shape->indices != mesh.indices ||
        !std::ranges::equal(entry.levels, mesh.levels.all()) ||
        std::memcmp(shape->corners.data(),
                    mesh.vertices.data(),
                    mesh.vertices.size() * sizeof(MergedBuildingVertex)) != 0) {
      std::cerr << "Building pack differs at " << mesh.name << " " << error << '\n';
      return false;
    }
  }
  return true;
}

auto write_building_meshes(const std::filesystem::path& out_dir,
                           const AssetWriter& assets) -> bool {
  const std::vector<Render::GL::MergedBuildingMesh> meshes =
      Render::GL::bake_building_meshes();
  bool ok = true;
  for (const auto& mesh : meshes) {

    if (!mesh.dynamic_draws.empty() || mesh.indices.empty()) {
      std::cerr << "[bpat_baker] building " << mesh.name << " has "
                << mesh.dynamic_draws.size() << " unmergeable parts and "
                << mesh.indices.size() << " merged indices\n";
      ok = false;
    }
  }
  std::error_code ec;
  std::filesystem::create_directories(out_dir, ec);
  std::string error;
  if (!Render::GL::write_static_mesh_pack(
          assets.pack_at(out_dir / std::string(Render::GL::k_building_mesh_pack)),
          meshes,
          error)) {
    std::cerr << "[bpat_baker] " << error << "\n";
    return false;
  }
  return ok;
}

} // namespace

int main(int argc, char** argv) {
  QCoreApplication application(argc, argv);
  Game::Session::SessionContext session;
  Game::Session::ScopedSession const active_session(session);
  static_assert(Render::Creature::k_humanoid_idle_clip == 0U);
  static_assert(Render::Creature::k_humanoid_idle_squat_clip == 1U);
  static_assert(Render::Creature::k_humanoid_idle_jump_clip == 2U);
  static_assert(Render::Creature::k_humanoid_idle_weapon_clip == 3U);
  static_assert(Render::Creature::k_humanoid_idle_weave_clip == 4U);
  static_assert(Render::Creature::k_humanoid_idle_plant_flag_clip == 5U);
  static_assert(Render::Creature::k_humanoid_hold_clip == 8U);
  static_assert(Render::Creature::k_humanoid_hold_bow_clip == 9U);
  static_assert(Render::Creature::k_humanoid_attack_sword_a_clip == 10U);
  static_assert(Render::Creature::k_humanoid_attack_spear_a_clip == 13U);
  static_assert(Render::Creature::k_humanoid_attack_bow_clip == 16U);
  static_assert(Render::Creature::k_humanoid_riding_idle_clip == 17U);
  static_assert(Render::Creature::k_humanoid_riding_bow_shot_clip == 20U);
  static_assert(Render::Creature::k_humanoid_riding_sword_strike_clip == 21U);
  static_assert(Render::Creature::k_humanoid_riding_spear_thrust_clip == 22U);
  static_assert(Render::Creature::k_humanoid_die_infantry_clip == 23U);
  static_assert(Render::Creature::k_humanoid_dead_infantry_clip ==
                Render::Creature::k_humanoid_die_infantry_clip +
                    Render::Creature::k_humanoid_infantry_death_variant_count);
  static_assert(Render::Creature::k_humanoid_dead_mounted_clip == 30U);
  static_assert(Render::Creature::k_humanoid_rpg_sword_slash_left_clip == 31U);
  static_assert(Render::Creature::k_humanoid_rpg_sword_slash_right_clip == 32U);
  static_assert(Render::Creature::k_humanoid_rpg_sword_overhead_clip == 33U);
  static_assert(Render::Creature::k_humanoid_rpg_sword_thrust_clip == 34U);
  static_assert(Render::Creature::k_humanoid_rpg_sword_finisher_clip == 35U);
  static_assert(Render::Creature::k_humanoid_testudo_first_clip == 53U);
  static_assert(Render::Creature::k_humanoid_testudo_rear_clip ==
                Render::Creature::k_humanoid_testudo_first_clip +
                    Render::Creature::k_humanoid_testudo_clip_count - 1U);
  static_assert(Render::Creature::k_humanoid_carthage_shield_wall_first_clip == 58U);
  static_assert(Render::Creature::k_humanoid_carthage_shield_wall_right_clip ==
                Render::Creature::k_humanoid_carthage_shield_wall_first_clip +
                    Render::Creature::k_humanoid_carthage_shield_wall_clip_count - 1U);
  if (argc == 3 && std::string_view(argv[1]) == "--verify-buildings") {
    return verify_buildings(argv[2]) ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  std::filesystem::path out_dir = "assets/creatures";
  if (argc >= 2) {
    out_dir = argv[1];
  }
  std::filesystem::path mesh_dir = "assets/meshes";
  if (argc >= 3) {
    mesh_dir = argv[2];
  }
  std::string_view const compression = argc >= 4 ? argv[3] : "release";
  if (compression != "development" && compression != "release") {
    std::cerr << "[bpat_baker] expected development or release, got " << compression
              << '\n';
    return EXIT_FAILURE;
  }
  AssetWriter const assets{.release_compression = compression == "release",
                           .metadata_dir = argc >= 5 ? argv[4] : ""};

  Render::Horse::initialize_horse_asset();
  Render::Elephant::initialize_elephant_asset();
  Render::Wildlife::initialize_wildlife_assets();

  bool ok = true;
  for (auto const profile : Render::Humanoid::humanoid_bake_profiles()) {
    ok = bake_species_manifest(
             out_dir, Render::Humanoid::humanoid_bake_recipe(profile), assets) &&
         ok;
  }
  for (std::size_t variant = 1;
       variant < Render::Humanoid::k_humanoid_body_variant_count;
       ++variant) {
    // A body can appear without equipment. Register it before prewarming so
    // the pack also contains its distant figure, even without a matching troop.
    const auto id = Render::Humanoid::body_variant_archetype(
        Render::Creature::ArchetypeRegistry::k_humanoid_base,
        static_cast<Render::Humanoid::HumanoidBodyVariant>(variant));
    const auto* spec = Render::Humanoid::humanoid_creature_spec_for_body_variant(
        static_cast<std::uint8_t>(variant));
    ok = id != Render::Creature::ArchetypeRegistry::k_humanoid_base &&
         spec != nullptr &&
         write_body_meshes(
             out_dir, *spec, Render::Humanoid::humanoid_bind_palette(), assets) &&
         ok;
  }
  ok = bake_species_manifest(out_dir, Render::Horse::horse_bake_recipe(), assets) && ok;
  ok = bake_species_manifest(
           out_dir, Render::Elephant::elephant_bake_recipe(), assets) &&
       ok;
  for (const auto& animal : Render::Wildlife::breed_assets()) {
    ok = bake_species_manifest(out_dir, *animal.recipe, assets) && ok;
  }
  ok = write_building_meshes(mesh_dir, assets) && ok;
  ok = write_creature_meshes(
           session,
           assets.pack_at(mesh_dir / std::string(Render::GL::k_body_mesh_pack)),
           assets.pack_at(mesh_dir / std::string(Render::GL::k_attachment_mesh_pack)),
           assets.pack_at(mesh_dir / std::string(Render::GL::k_far_figure_pack))) &&
       ok;
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
