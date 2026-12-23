#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

#include "render/cache/mesh_pack.h"
#include "render/creature/part_graph.h"
#include "render/geom/rigged_mesh.h"

namespace Render::Creature {
struct CreatureSpec;
}

namespace Render::GL {

inline constexpr std::uint32_t k_creature_mesh_pack_magic = 0x4B504D52U;
inline constexpr std::string_view k_body_mesh_pack = "bodies.rmpk";
inline constexpr std::string_view k_attachment_mesh_pack = "attachments.rmpk";
inline constexpr std::string_view k_far_figure_pack = "far_figures.rmpk";

// What a body is called in its pack. `hands` tells apart how it holds what it carries.
[[nodiscard]] auto body_mesh_key(const Render::Creature::CreatureSpec& spec,
                                 Render::Creature::CreatureLOD lod,
                                 std::uint8_t hands) -> std::string;

[[nodiscard]] auto
attachment_mesh_key(const Render::Creature::CreatureSpec& spec,
                    Render::Creature::CreatureLOD lod,
                    std::uint32_t skin_species_id,
                    std::string_view attachment_set_name) -> std::string;

// The two of them as one model for when they are far away.
[[nodiscard]] auto far_figure_key(std::string_view body_key,
                                  std::string_view attachment_key) -> std::string;

// The bodies, the equipment and the distant figures that were put together while the
// game was built, with all the versions they are drawn in.
class CreatureMeshLibrary {
public:
  static auto instance() -> CreatureMeshLibrary&;

  // What goes by several names is one mesh for as long as somebody uses it.
  [[nodiscard]] auto load(std::string_view key) -> std::shared_ptr<RiggedMesh>;

  [[nodiscard]] auto size() -> std::size_t { return m_packs.size(); }

  // Forgets what is open. The next question opens the packs anew.
  void clear();
  // From now on there are none, whatever lies in the folder.
  void start_empty();

private:
  void forget_meshes();

  MeshPack::Library m_packs{".rmpk", k_creature_mesh_pack_magic, sizeof(RiggedVertex)};
  std::mutex m_mutex;
  // By the pack they are in and where in it.
  std::map<std::pair<std::uint32_t, std::uint64_t>, std::weak_ptr<RiggedMesh>> m_in_use;
};

} // namespace Render::GL
