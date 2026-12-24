// Carves every sculpted prop and stores them, coarser versions included, in the
// pack the game loads its static meshes from.
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "render/cache/mesh_pack.h"
#include "render/cache/static_mesh_pack.h"
#include "render/geom/detail_build.h"
#include "render/geom/packed_corner.h"
#include "render/geom/props/carved_corner.h"
#include "render/geom/sculpt/workshop.h"

namespace {

using Render::GL::MergedBuildingMesh;
using Render::GL::SculptedProp;

auto bake(SculptedProp prop) -> MergedBuildingMesh {
  Render::GL::Sculpt::Mesh const carved = Render::GL::Sculpt::sculpt(prop);
  MergedBuildingMesh mesh;
  mesh.name = std::string(name_of(prop));
  mesh.indices.assign(carved.indices.begin(), carved.indices.end());

  // The versions are made while the length of a normal still says what the corner is
  // made of, so that stone and moss are told apart.
  using Carved = std::array<float, 6>;
  constexpr std::size_t k_words = sizeof(Carved) / sizeof(std::uint32_t);
  std::vector<std::uint32_t> rows(carved.vertices.size() * k_words);
  for (std::size_t i = 0; i < carved.vertices.size(); ++i) {
    auto const& [at, normal] = carved.vertices[i];
    Carved const corner{at.x(), at.y(), at.z(), normal.x(), normal.y(), normal.z()};
    std::memcpy(&rows[i * k_words], &corner, sizeof(corner));
  }
  mesh.levels = Render::GL::add_coarser_versions(
      {.words = k_words, .may_turn = true}, rows, mesh.indices);

  mesh.vertices.reserve(rows.size() / k_words);
  for (std::size_t at = 0; at < rows.size(); at += k_words) {
    Carved corner{};
    std::memcpy(&corner, &rows[at], sizeof(corner));
    QVector3D const normal(corner[3], corner[4], corner[5]);
    auto const mark = Render::GL::carved_mark(normal);
    mesh.vertices.push_back(
        {.position = {corner[0], corner[1], corner[2]},
         .normal = Render::GL::pack_direction(normal),
         .color = Render::GL::pack_color({mark.openness, mark.openness, mark.openness}),
         .material = {-1, 0, 0, mark.material}});
  }
  Render::GL::measure_extent(mesh);
  return mesh;
}

} // namespace

auto main(int argc, char** argv) -> int {
  if (argc < 3) {
    std::cerr << "usage: prop_baker <mesh-dir> <development|release> [metadata-dir]\n";
    return EXIT_FAILURE;
  }
  std::filesystem::path const out =
      std::filesystem::path(argv[1]) / Render::GL::k_sculpted_prop_pack;
  Render::MeshPack::Target target{.file = out,
                                  .compression_level =
                                      std::string_view(argv[2]) == "release" ? 19 : 3};
  if (argc >= 4) {
    target.sidecar = std::filesystem::path(argv[3]) / out.filename();
    target.sidecar += ".sha256";
    std::filesystem::create_directories(target.sidecar.parent_path());
  }

  std::vector<std::future<MergedBuildingMesh>> work;
  for (std::size_t i = 0; i < Render::GL::k_sculpted_prop_names.size(); ++i) {
    work.push_back(std::async(std::launch::async, bake, static_cast<SculptedProp>(i)));
  }
  std::vector<MergedBuildingMesh> meshes;
  for (auto& one : work) {
    meshes.push_back(one.get());
    if (meshes.back().indices.empty()) {
      std::cerr << "[prop_baker] " << meshes.back().name << " came out empty\n";
      return EXIT_FAILURE;
    }
  }

  std::filesystem::create_directories(out.parent_path());
  std::string error;
  if (!Render::GL::write_static_mesh_pack(target, meshes, error)) {
    std::cerr << "[prop_baker] " << error << "\n";
    return EXIT_FAILURE;
  }
  std::cout << "[prop_baker] ready " << out << " (" << meshes.size() << " props)\n";
  return EXIT_SUCCESS;
}
