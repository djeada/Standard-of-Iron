#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstdint>
#include <string_view>
#include <vector>

#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "render/creature/humanoid/runtime/runtime_context.h"
#include "render/creature/render_request.h"
#include "render/frame/submitter.h"
#include "render/geom/rigged_mesh.h"

namespace HumanoidTest {

auto test_runtime(std::uint32_t frame_index)
    -> Render::Humanoid::HumanoidRuntimeContext&;

auto find_archetype_id(std::string_view debug_name) -> Render::Creature::ArchetypeId;

auto render_bow_mesh_count(const char* renderer_id,
                           Game::Units::SpawnType spawn_type,
                           Game::Systems::NationID nation_id,
                           bool moving) -> int;

auto render_runtime_mesh_count(const char* renderer_id,
                               Game::Units::SpawnType spawn_type,
                               Game::Systems::NationID nation_id,
                               bool moving) -> int;

struct ScopedFlatTerrain {
  explicit ScopedFlatTerrain(float height);
  ~ScopedFlatTerrain();
};

class CountingSubmitter : public Render::GL::ISubmitter {
public:
  int rigged_calls{0};
  // Those that wear or carry something, and what.
  int dressed_calls{0};
  std::vector<const Render::GL::RiggedMesh*> worn_meshes;
  int meshes{0};
  std::vector<std::uint32_t> role_color_counts;
  std::vector<const Render::GL::RiggedMesh*> rigged_meshes;
  std::vector<float> rigged_world_y;
  std::vector<float> rigged_mesh_min_world_y;
  std::vector<std::vector<QMatrix4x4>> rigged_bone_palettes;
  const QMatrix4x4* last_bone_palette{nullptr};
  std::vector<QMatrix4x4> last_bone_palette_copy;

  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++meshes;
  }
  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override;
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

class MotionProbeSubmitter : public CountingSubmitter {
public:
  std::vector<QMatrix4x4> bones;

  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override;
};

} // namespace HumanoidTest
