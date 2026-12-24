#include "render/cache/static_mesh_pack.h"

#include <QCoreApplication>
#include <QDebug>

#include <array>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace Render::GL {

auto find_baked_mesh_directory(const std::string& directory) -> std::filesystem::path {
  namespace fs = std::filesystem;
  const fs::path app_dir =
      QCoreApplication::instance() != nullptr
          ? fs::path{QCoreApplication::applicationDirPath().toStdString()}
          : fs::path{};
  const std::array<fs::path, 6> candidates{
      app_dir / directory,
      fs::path{directory},
      fs::current_path() / directory,
      app_dir / "../" / directory,
      fs::path{"../"} / directory,
      fs::path{"../../"} / directory,
  };
  std::error_code ec;
  for (const auto& candidate : candidates) {
    if (fs::is_directory(candidate, ec)) {
      return candidate;
    }
  }
  return fs::path{directory};
}

namespace {

auto from_entry(const MeshPack::Entry& entry, std::string name) -> MergedBuildingMesh {
  const auto vector = [](const std::array<float, 3>& value) {
    return QVector3D(value[0], value[1], value[2]);
  };
  MergedBuildingMesh mesh;
  mesh.name = std::move(name);
  mesh.levels = DetailLevels(entry.levels);
  mesh.bounds_center = vector(entry.extent.centre);
  mesh.bounds_half_size = vector(entry.extent.half_size);
  mesh.bounds_radius = entry.extent.radius;
  return mesh;
}

} // namespace

auto write_static_mesh_pack(const MeshPack::Target& target,
                            std::span<const MergedBuildingMesh> meshes,
                            std::string& error) -> bool {
  const auto floats = [](const QVector3D& value) {
    return std::array<float, 3>{value.x(), value.y(), value.z()};
  };
  std::vector<MeshPack::Model<MergedBuildingVertex>> models;
  models.reserve(meshes.size());
  for (const MergedBuildingMesh& mesh : meshes) {
    const auto levels = mesh.levels.all();
    models.push_back({.name = mesh.name,
                      .shape = {.corners = mesh.vertices, .indices = mesh.indices},
                      .levels = {levels.begin(), levels.end()},
                      .extent = {.centre = floats(mesh.bounds_center),
                                 .half_size = floats(mesh.bounds_half_size),
                                 .radius = mesh.bounds_radius}});
  }
  return MeshPack::write<MergedBuildingVertex>(
      target, k_static_mesh_pack_magic, models, error);
}

auto StaticMeshLibrary::instance() -> StaticMeshLibrary& {
  static StaticMeshLibrary library;
  return library;
}

void StaticMeshLibrary::add(std::string name, MergedBuildingMesh mesh) {
  mesh.id = next_merged_mesh_id();
  mesh.name = name;
  auto kept = std::make_shared<const MergedBuildingMesh>(std::move(mesh));
  const std::lock_guard<std::mutex> lock(m_mutex);
  m_known.insert_or_assign(std::move(name), std::move(kept));
}

auto StaticMeshLibrary::find(std::string_view name)
    -> std::shared_ptr<const MergedBuildingMesh> {
  std::string key(name);
  const std::lock_guard<std::mutex> lock(m_mutex);
  if (const auto it = m_known.find(key); it != m_known.end()) {
    return it->second;
  }
  const std::optional<MeshPack::Entry> entry = m_packs.find(name);
  if (!entry.has_value()) {
    return nullptr;
  }
  MergedBuildingMesh mesh = from_entry(*entry, key);
  mesh.id = next_merged_mesh_id();
  return m_known
      .emplace(std::move(key),
               std::make_shared<const MergedBuildingMesh>(std::move(mesh)))
      .first->second;
}

auto StaticMeshLibrary::load(std::string_view name)
    -> std::shared_ptr<const MergedBuildingMesh> {
  std::shared_ptr<const MergedBuildingMesh> known = find(name);
  if (known == nullptr || known->empty() || !known->vertices.empty()) {
    return known;
  }
  auto model = m_packs.load<MergedBuildingVertex>(name);
  if (!model.has_value()) {
    return nullptr;
  }
  MergedBuildingMesh whole = *known;
  whole.vertices = std::move(model->shape.corners);
  whole.indices = std::move(model->shape.indices);
  return std::make_shared<const MergedBuildingMesh>(std::move(whole));
}

auto StaticMeshLibrary::size() -> std::size_t {
  return m_packs.size();
}

void StaticMeshLibrary::clear() {
  const std::lock_guard<std::mutex> lock(m_mutex);
  m_known.clear();
  m_packs.clear();
}

} // namespace Render::GL
