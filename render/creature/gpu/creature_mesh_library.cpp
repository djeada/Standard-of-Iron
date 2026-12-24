#include "render/creature/gpu/creature_mesh_library.h"

#include <array>
#include <cstdio>
#include <optional>

#include "render/creature/spec.h"

namespace Render::GL {

auto body_mesh_key(const Render::Creature::CreatureSpec& spec,
                   Render::Creature::CreatureLOD lod,
                   std::uint8_t hands) -> std::string {
  std::array<char, 32> rest{};
  std::snprintf(rest.data(),
                rest.size(),
                "/%u/body/%u",
                static_cast<unsigned>(lod),
                static_cast<unsigned>(hands));
  std::string key(spec.species_name);
  key += rest.data();
  return key;
}

auto attachment_mesh_key(const Render::Creature::CreatureSpec& spec,
                         Render::Creature::CreatureLOD lod,
                         std::uint32_t skin_species_id,
                         std::string_view attachment_set_name) -> std::string {
  std::array<char, 32> middle{};
  std::snprintf(middle.data(),
                middle.size(),
                "/%u/%u/",
                static_cast<unsigned>(lod),
                skin_species_id);
  std::string key(spec.species_name);
  key += middle.data();
  key += attachment_set_name;
  return key;
}

auto far_figure_key(std::string_view body_key,
                    std::string_view attachment_key) -> std::string {
  std::string key("far/");
  key += body_key;
  key += '+';
  key += attachment_key;
  return key;
}

auto CreatureMeshLibrary::instance() -> CreatureMeshLibrary& {
  static CreatureMeshLibrary library;
  return library;
}

auto CreatureMeshLibrary::load(std::string_view key) -> std::shared_ptr<RiggedMesh> {
  const std::optional<MeshPack::Entry> entry = m_packs.find(key);
  if (!entry.has_value()) {
    return nullptr;
  }
  const std::lock_guard<std::mutex> lock(m_mutex);
  std::weak_ptr<RiggedMesh>& in_use = m_in_use[{entry->pack, entry->offset}];
  if (auto mesh = in_use.lock()) {
    return mesh;
  }
  auto model = m_packs.load<RiggedVertex>(key);
  if (!model.has_value()) {
    return nullptr;
  }
  auto mesh = std::make_shared<RiggedMesh>(std::move(model->shape.corners),
                                           std::move(model->shape.indices),
                                           DetailLevels(model->levels));
  in_use = mesh;
  return mesh;
}

void CreatureMeshLibrary::clear() {
  forget_meshes();
  m_packs.clear();
}

void CreatureMeshLibrary::start_empty() {
  forget_meshes();
  m_packs.start_empty();
}

void CreatureMeshLibrary::forget_meshes() {
  const std::lock_guard<std::mutex> lock(m_mutex);
  m_in_use.clear();
}

} // namespace Render::GL
