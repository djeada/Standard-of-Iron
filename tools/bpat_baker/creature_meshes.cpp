#include "creature_meshes.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_reader.h"
#include "animation/bpat/bpat_registry.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "render/cache/in_parallel.h"
#include "render/creature/gpu/creature_mesh_library.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/frame/graphics_settings.h"
#include "render/frame/world_view.h"
#include "render/geom/detail_levels.h"
#include "render/geom/far_figure.h"
#include "render/geom/rigged_detail.h"
#include "render/scene/scene_renderer.h"

namespace {

namespace bpat = Render::Creature::Bpat;
using Render::GL::RiggedMesh;
using Render::GL::RiggedMeshCache;
using Render::GL::RiggedVertex;

// How many poses a coarser version is looked at in, besides the one it is made in.
constexpr std::size_t k_poses = 5U;
// There are thousands of frames, and neighbours hardly differ.
constexpr std::size_t k_frames_compared = 2500U;

struct Poses {
  std::vector<QMatrix4x4> palettes;
  std::size_t bone_count{0};
};

// The frames in which the joints are furthest from where they are in all the others, as
// seen from the hips. They are taken from all animations of everybody with the same
// bones, because one body goes with many of those.
auto telling_poses(const bpat::BpatBlob& who) -> Poses {
  const std::size_t bones = who.bone_count();
  const auto bind = who.bind_palette();
  struct Frame {
    std::span<const QMatrix4x4> palette;
    std::vector<QVector3D> joints;
    float nearest{std::numeric_limits<float>::max()};
  };
  const auto joints_of = [&](std::span<const QMatrix4x4> palette) {
    const QMatrix4x4 from_hips =
        palette.empty() ? bind[0].inverted() : (palette[0] * bind[0]).inverted();
    std::vector<QVector3D> joints;
    joints.reserve(bones);
    for (std::size_t bone = 0; bone < bones; ++bone) {
      const QMatrix4x4 at = palette.empty() ? bind[bone] : palette[bone] * bind[bone];
      joints.push_back((from_hips * at).column(3).toVector3D());
    }
    return joints;
  };

  std::vector<Frame> frames;
  for (std::uint32_t id = 0; id < bpat::k_species_count; ++id) {
    const bpat::BpatBlob* const blob = bpat::BpatRegistry::instance().blob(id);
    if (blob == nullptr || blob->bone_count() != bones ||
        !std::equal(bind.begin(), bind.end(), blob->bind_palette().begin())) {
      continue;
    }
    const std::size_t step =
        std::max<std::size_t>(blob->frame_total() / k_frames_compared, 1U);
    for (std::size_t i = 0; i < blob->frame_total(); i += step) {
      const auto palette = blob->frame_palette_view(static_cast<std::uint32_t>(i));
      frames.push_back({.palette = palette, .joints = joints_of(palette)});
    }
  }

  Poses poses{.bone_count = bones};
  std::vector<QVector3D> last = joints_of({});
  for (std::size_t n = 0; n < std::min(k_poses, frames.size()); ++n) {
    for (Frame& frame : frames) {
      float apart = 0.0F;
      for (std::size_t bone = 0; bone < bones; ++bone) {
        apart += (frame.joints[bone] - last[bone]).lengthSquared();
      }
      frame.nearest = std::min(frame.nearest, apart);
    }
    const auto next = std::max_element(
        frames.begin(), frames.end(), [](const Frame& a, const Frame& b) {
          return a.nearest < b.nearest;
        });
    poses.palettes.insert(poses.palettes.end(),
                          next->palette.begin(),
                          next->palette.begin() + static_cast<std::ptrdiff_t>(bones));
    last = next->joints;
  }
  return poses;
}

void add_every_troop(Engine::Core::World& world,
                     const Game::Systems::NationRegistry& nations) {
  int owner_id = 1;
  for (const auto& nation : nations.get_all_nations()) {
    for (int type = 0; type < Game::Units::k_troop_type_count; ++type) {
      const auto troop = static_cast<Game::Units::TroopType>(type);
      const auto profile =
          Game::Systems::TroopProfileService::instance().get_profile(nation.id, troop);
      if (profile.visuals.renderer_id.empty()) {
        continue;
      }
      const Engine::Core::EntityID id = world.create_entity()->get_id();
      auto* unit = world.emplace<Engine::Core::UnitComponent>(id);
      unit->spawn_type = Game::Units::spawn_typeFromTroopType(troop);
      unit->nation_id = nation.id;
      unit->owner_id = owner_id;
      unit->health = 100;
      unit->max_health = 100;
      world.emplace<Engine::Core::TransformComponent>(id);
      auto* renderable = world.emplace<Engine::Core::RenderableComponent>(id);
      renderable->renderer_id = profile.visuals.renderer_id;
      renderable->visible = true;
    }
    ++owner_id;
  }
}

using Model = Render::MeshPack::Model<RiggedVertex>;

// A model with all its versions, once for each name it has.
struct Finished {
  Model model;
  std::vector<std::string> names;
};

void set_versions(Model& model, const Render::GL::DetailLevels& levels) {
  const auto all = levels.all();
  model.levels.assign(all.begin(), all.end());
}

auto write_pack(const Render::MeshPack::Target& target,
                std::span<const Finished> meshes) -> bool {
  std::vector<Model> models;
  std::size_t triangles = 0;
  for (const Finished& mesh : meshes) {
    for (const std::string& name : mesh.names) {
      models.push_back(mesh.model);
      models.back().name = name;
      triangles += mesh.model.levels.front().index_count / 3U;
    }
  }
  std::sort(models.begin(), models.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.name < rhs.name;
  });
  std::string error;
  if (models.empty() ||
      !Render::MeshPack::write<RiggedVertex>(
          target, Render::GL::k_creature_mesh_pack_magic, models, error)) {
    std::cerr << "[bpat_baker] " << target.file << ": " << error << "\n";
    return false;
  }
  std::cout << "[bpat_baker] ready " << target.file << " (" << models.size()
            << " meshes, " << triangles << " tris in full)\n";
  return true;
}

using PosesBySpecies = std::map<std::uint32_t, Poses>;

auto find_poses(const RiggedMeshCache& creatures) -> PosesBySpecies {
  PosesBySpecies poses;
  creatures.for_each_entry([&](const RiggedMeshCache::Key& key,
                               const Render::GL::RiggedMeshEntry&) {
    const auto [found, is_new] = poses.try_emplace(key.skin_species_id);
    const auto* const who = bpat::BpatRegistry::instance().blob(key.skin_species_id);
    if (is_new && who != nullptr) {
      found->second = telling_poses(*who);
    }
  });
  return poses;
}

struct Pieces {
  std::vector<Finished> bodies;
  std::vector<Finished> equipment;
};

auto with_coarser_versions(const RiggedMeshCache& creatures,
                           const PosesBySpecies& poses) -> Pieces {
  struct Piece {
    Finished finished;
    bool is_body{false};
    std::uint32_t species{0};
  };
  std::map<const RiggedMesh*, std::size_t> known;
  std::vector<Piece> pieces;
  creatures.for_each_named_mesh(
      [&](const std::string& name, const RiggedMesh& mesh, std::uint32_t species) {
        if (mesh.index_count() == 0U) {
          return;
        }
        const auto [found, is_new] = known.try_emplace(&mesh, pieces.size());
        if (is_new) {
          pieces.push_back(
              {.finished = {.model = {.shape = {.corners = mesh.get_vertices(),
                                                .indices = mesh.get_indices()}}},
               .is_body = name.find("/body/") != std::string::npos,
               .species = species});
        }
        pieces[found->second].finished.names.push_back(name);
      });
  Render::in_parallel(pieces.size(), [&](std::size_t i) {
    Model& model = pieces[i].finished.model;
    const Poses& seen_in = poses.at(pieces[i].species);
    set_versions(model,
                 Render::GL::add_coarser_versions(model.shape.corners,
                                                  model.shape.indices,
                                                  seen_in.palettes,
                                                  seen_in.bone_count));
  });
  Pieces sorted;
  for (Piece& piece : pieces) {
    (piece.is_body ? sorted.bodies : sorted.equipment)
        .push_back(std::move(piece.finished));
  }
  return sorted;
}

auto make_far_figures(const RiggedMeshCache& creatures,
                      const PosesBySpecies& poses) -> std::vector<Finished> {
  using Outfit = std::tuple<const RiggedMesh*, const RiggedMesh*, std::uint32_t>;
  std::map<Outfit, std::vector<std::string>> outfits;
  creatures.for_each_entry(
      [&](const RiggedMeshCache::Key& key, const Render::GL::RiggedMeshEntry& entry) {
        if (key.lod == Render::Creature::CreatureLOD::Full &&
            !entry.far_figure_name.empty()) {
          outfits[{entry.mesh.get(), entry.worn.get(), key.skin_species_id}].push_back(
              entry.far_figure_name);
        }
      });
  std::vector<Outfit> made_from;
  std::vector<Finished> figures;
  for (auto& [outfit, names] : outfits) {
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    made_from.push_back(outfit);
    figures.push_back({.model = {}, .names = std::move(names)});
  }
  Render::in_parallel(figures.size(), [&](std::size_t i) {
    const auto& [body, worn, species] = made_from[i];
    std::vector<Render::GL::FigurePart> parts;
    for (const RiggedMesh* const mesh : {body, worn}) {
      if (mesh != nullptr) {
        parts.push_back(
            {.vertices = mesh->get_vertices(), .indices = mesh->get_indices()});
      }
    }
    const Poses& seen_in = poses.at(species);
    auto figure =
        Render::GL::make_far_figure(parts, seen_in.palettes, seen_in.bone_count);
    Model& model = figures[i].model;
    model.shape = {.corners = std::move(figure.vertices),
                   .indices = std::move(figure.indices)};
    set_versions(model, figure.levels);
  });
  std::erase_if(figures,
                [](const Finished& figure) { return figure.model.levels.empty(); });
  return figures;
}

} // namespace

auto write_creature_meshes(Game::Session::SessionContext& session,
                           const Render::MeshPack::Target& bodies,
                           const Render::MeshPack::Target& equipment,
                           const Render::MeshPack::Target& far_figures) -> bool {
  auto& nations = session.nations();
  Game::Systems::initialize_default_content(nations);
  Game::Systems::TroopProfileService::instance().clear();
  Game::Systems::TroopProfileService::instance().prime();
  Render::GL::CreatureMeshLibrary::instance().start_empty();

  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  if (!renderer.initialize()) {
    std::cerr << "[bpat_baker] creature meshes: renderer failed to initialise\n";
    return false;
  }
  Engine::Core::World world;
  add_every_troop(world, nations);
  renderer.set_world_view(Render::WorldView::of(session));
  // The weakest computers draw what is far away from simpler meshes of its own.
  auto& settings = Render::GraphicsSettings::instance();
  settings.set_quality(Render::GraphicsQuality::Low);
  renderer.prewarm_unit_templates(&world);

  const RiggedMeshCache& creatures = renderer.rigged_mesh_cache();
  const PosesBySpecies poses = find_poses(creatures);
  const Pieces pieces = with_coarser_versions(creatures, poses);
  return write_pack(bodies, pieces.bodies) && write_pack(equipment, pieces.equipment) &&
         write_pack(far_figures, make_far_figures(creatures, poses));
}
