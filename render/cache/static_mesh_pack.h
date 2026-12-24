#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "render/cache/merged_mesh.h"
#include "render/cache/mesh_pack.h"

namespace Render::GL {

inline constexpr std::uint32_t k_static_mesh_pack_magic = 0x4B504D53U;

auto write_static_mesh_pack(const MeshPack::Target& target,
                            std::span<const MergedBuildingMesh> meshes,
                            std::string& error) -> bool;

[[nodiscard]] auto
find_baked_mesh_directory(const std::string& directory) -> std::filesystem::path;

// The houses and props that were made while the game was built. Finding one tells what
// it is like. Its corners stay where they are until somebody hands them to the
// graphics card.
class StaticMeshLibrary {
public:
  static auto instance() -> StaticMeshLibrary&;

  // Adds a model that lies in no pack. It is kept whole.
  void add(std::string name, MergedBuildingMesh mesh);

  [[nodiscard]] auto
  find(std::string_view name) -> std::shared_ptr<const MergedBuildingMesh>;

  // The model with its corners, which are gone again once nobody holds it.
  [[nodiscard]] auto
  load(std::string_view name) -> std::shared_ptr<const MergedBuildingMesh>;

  // How many models lie in packs.
  [[nodiscard]] auto size() -> std::size_t;

  void clear();

private:
  std::mutex m_mutex;
  MeshPack::Library m_packs{
      ".smpk", k_static_mesh_pack_magic, sizeof(MergedBuildingVertex)};
  std::unordered_map<std::string, std::shared_ptr<const MergedBuildingMesh>> m_known;
};

} // namespace Render::GL
