#include "render/creature/wildlife/wildlife_breed.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

#include "render/creature/assets/creature_lod_geometry.h"
#include "render/creature/wildlife/wildlife_variant.h"

namespace Render::Wildlife {

namespace {

namespace RC = Render::Creature;
namespace RCP = Render::Creature::Pipeline;

constexpr std::array<std::size_t, k_leg_count> k_foot_bones{
    static_cast<std::size_t>(Bone::FootFL),
    static_cast<std::size_t>(Bone::FootFR),
    static_cast<std::size_t>(Bone::FootBL),
    static_cast<std::size_t>(Bone::FootBR)};

constexpr RCP::CreatureGroundingModel k_grounding{
    "wildlife.foot_grounding", 4U, 0.55F, 0.60F};
constexpr RCP::CreatureMotionController k_motion{"wildlife.gait_controller",
                                                 RCP::CreatureLocomotionMode::Idle};
constexpr RCP::CreatureAttachmentFrameExtractor k_no_attachments{
    "wildlife.no_attachments"};

auto fill_roles(const void* variant,
                QVector3D* out,
                std::size_t max_roles) -> std::uint32_t {
  const auto& coat = *static_cast<const Render::GL::WildlifeVariant*>(variant);
  auto const count = std::min<std::size_t>(coat.role_count, max_roles);
  std::copy_n(coat.roles.begin(), count, out);
  return static_cast<std::uint32_t>(count);
}

// The pipeline's registries take plain function pointers, so each breed gets its own
// set of them here and nowhere else.
template <const Breed& k_breed>
struct Rig {
  static auto bind_palette() noexcept -> std::span<const QMatrix4x4> {
    static const BonePalette palette = [] {
      BonePalette out{};
      evaluate_wildlife_skeleton(pose_animal(*k_breed.anatomy, Posture{}), out);
      return out;
    }();
    return palette;
  }

  static auto whole_mesh(SkinDetail detail,
                         std::uint8_t lod_mask) -> RC::WholeMeshLodManifest {
    static const std::string name = std::string(k_breed.name) + ".body";
    static const std::array<std::vector<RC::Quadruped::MeshNode>, 2> nodes{
        k_breed.skin(SkinDetail::Full), k_breed.skin(SkinDetail::Minimal)};
    RC::WholeMeshLodManifest lod;
    lod.primitive_name = name;
    lod.anchor_bone = bone_index(Bone::Root);
    lod.mesh_skinning = RC::MeshSkinning::Authored;
    lod.color_role = 1U;
    lod.material_id = k_wildlife_material_id;
    lod.lod_mask = lod_mask;
    lod.mesh_nodes = nodes[static_cast<std::size_t>(detail)];
    return lod;
  }

  static auto manifest() noexcept -> const RC::CreatureRuntimeManifest& {
    static const std::string poses = std::string(k_breed.name) + ".bpat";
    static const std::string snapshots = std::string(k_breed.name) + "_minimal.bpsm";
    static const RC::CreatureRuntimeManifest manifest{
        .species_name = k_breed.name,
        .species_id = k_breed.bpat_species,
        .bpat_file_name = poses,
        .minimal_snapshot_file_name = snapshots,
        .topology = &wildlife_topology(),
        .lod_full = whole_mesh(SkinDetail::Full, RC::k_lod_full),
        .lod_minimal = whole_mesh(SkinDetail::Minimal, RC::k_lod_minimal),
        .bind_palette = &bind_palette,
        .creature_spec = &spec,
    };
    return manifest;
  }

  static auto geometry() noexcept -> RC::CreatureLodGeometrySlot& {
    static RC::CreatureLodGeometrySlot slot(&manifest, k_breed.name);
    return slot;
  }

  static void initialize() { geometry().initialize(); }

  static auto spec() noexcept -> const RC::CreatureSpec& {
    static const RC::CreatureSpec spec = [] {
      RC::CreatureSpec out;
      out.species_name = k_breed.name;
      out.topology = wildlife_topology();
      out.lod_full = geometry().get().full.part_graph();
      out.lod_minimal = geometry().get().minimal.part_graph();
      return out;
    }();
    return spec;
  }

  static auto part_graph(RC::CreatureLOD lod) noexcept -> const RC::PartGraph& {
    return RC::part_graph_for(spec(), lod);
  }

  static void bake_frame(std::size_t clip_index,
                         std::uint32_t frame,
                         std::vector<QMatrix4x4>& palettes,
                         std::vector<QMatrix4x4>*) {
    const Clip& clip = k_breed.clips[clip_index];
    std::uint32_t const last =
        clip.desc.loops ? clip.desc.frame_count : clip.desc.frame_count - 1U;
    BonePalette palette{};
    evaluate_wildlife_skeleton(k_breed.pose(clip,
                                            static_cast<float>(frame) /
                                                static_cast<float>(std::max(last, 1U))),
                               palette);
    palettes.insert(palettes.end(), palette.begin(), palette.end());
  }

  static void
  mark(std::size_t clip_index, std::string_view name, Animation::ClipMarkers& out) {
    out = Animation::authored_generic_clip_markers(name);
    if (float const contact = k_breed.clips[clip_index].contact; contact >= 0.0F) {
      out.contact = contact;
      out.recover_unlocked = 0.76F;
      out.exit_safe = 1.0F;
    }
  }

  static auto recipe() -> const RC::CreatureBakeRecipe& {
    static const std::vector<RC::BakeClipDescriptor> clips = [] {
      std::vector<RC::BakeClipDescriptor> out;
      for (const Clip& clip : k_breed.clips) {
        out.push_back(clip.desc);
      }
      return out;
    }();
    static const RC::CreatureBakeRecipe recipe{
        .runtime = &manifest(),
        .clips = clips,
        .sockets = {},
        .bake_clip_frame = &bake_frame,
        .clip_markers = &mark,
    };
    return recipe;
  }

  static auto visual() -> const RCP::CreatureVisualDefinition& {
    static const RCP::CreatureMeshRecipe mesh{
        k_breed.name,
        RCP::mesh_lod_mask({RCP::CreatureMeshLod::Full, RCP::CreatureMeshLod::Minimal}),
        &spec,
        &part_graph,
        {1, 1},
    };
    static const RCP::CreatureRigDefinition rig{
        k_breed.name,
        static_cast<std::uint8_t>(k_bone_count),
        &bind_palette,
        &wildlife_topology(),
        {static_cast<std::uint8_t>(Bone::FootFL),
         static_cast<std::uint8_t>(Bone::FootFR),
         static_cast<std::uint8_t>(Bone::FootBL),
         static_cast<std::uint8_t>(Bone::FootBR)},
        static_cast<std::uint8_t>(Bone::Body),
    };
    static const RCP::CreatureLodStrategy lods{k_breed.name, mesh.lod_mask};
    static const RCP::CreatureVisualDefinition visual{
        k_breed.name,
        k_breed.kind,
        &mesh,
        &rig,
        &k_motion,
        &k_grounding,
        &k_no_attachments,
        &lods,
        k_breed.role_count,
    };
    return visual;
  }

  static void describe(std::span<RCP::CreatureAsset> assets) {
    RCP::CreatureAsset& asset = assets[k_breed.asset];
    asset = RCP::CreatureAsset{};
    asset.id = k_breed.asset;
    asset.debug_name = k_breed.name;
    asset.kind = k_breed.kind;
    asset.bpat_species_id = k_breed.bpat_species;
    asset.spec = &spec();
    asset.topology = &asset.spec->topology;
    asset.role_count = k_breed.role_count;
    asset.max_bones = static_cast<std::uint8_t>(k_bone_count);
    asset.bind_palette = &bind_palette;
    asset.fill_role_colors = &fill_roles;
    asset.snapshot_mesh_species_id = k_breed.bpat_species;
    asset.snapshot_mesh_lod_mask = RCP::creature_lod_bit(RC::CreatureLOD::Minimal);
    asset.visual_definition = &visual();
  }

  static auto contract() -> const RCP::SpeciesContract& {
    static const RCP::SpeciesContract contract{
        .kind = k_breed.kind,
        .role_count = k_breed.role_count,
        .material_id = k_wildlife_material_id,
        .bind_palette = &bind_palette,
        .foot_bones = k_foot_bones,
        .describe_assets = &describe,
        .default_asset = k_breed.asset,
        .initialize_lod_geometry = &initialize,
    };
    return contract;
  }

  static auto assets() -> BreedAssets {
    return {&k_breed, &recipe(), &visual(), &contract()};
  }
};

} // namespace

auto Breed::clip(Animation::StateId state) const noexcept -> const Clip* {
  auto const found = std::find_if(
      clips.begin(), clips.end(), [state](const Clip& c) { return c.state == state; });
  return found != clips.end() ? &*found : nullptr;
}

auto Breed::pose(const Clip& clip, float phase) const -> RigPose {
  return pose_animal(*anatomy, clip.at(phase));
}

auto breed_assets() noexcept -> std::span<const BreedAssets> {
  static const std::array<BreedAssets, 3> assets{Rig<k_sheep_breed>::assets(),
                                                 Rig<k_wolf_breed>::assets(),
                                                 Rig<k_monkey_breed>::assets()};
  return assets;
}

auto breed_assets(Render::Creature::Pipeline::CreatureKind kind) noexcept
    -> const BreedAssets& {
  auto const all = breed_assets();
  auto const found =
      std::find_if(all.begin(), all.end(), [kind](const BreedAssets& assets) {
        return assets.breed->kind == kind;
      });
  return found != all.end() ? *found : all.front();
}

void initialize_wildlife_assets() {
  for (const BreedAssets& assets : breed_assets()) {
    assets.contract->initialize_lod_geometry();
  }
}

} // namespace Render::Wildlife
