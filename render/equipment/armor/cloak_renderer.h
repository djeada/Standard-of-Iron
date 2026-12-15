#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/i_equipment_renderer.h"
#include "render/frame/palette.h"
#include "render/geom/mesh.h"

namespace Render::GL {

struct CloakConfig {
  QVector3D primary_color{0.14F, 0.38F, 0.54F};
  QVector3D trim_color{0.75F, 0.66F, 0.42F};
  float length_scale = 1.0F;
  float width_scale = 1.0F;
  float shoulder_anchor_up = 0.18F;
  float drape_anchor_up = 0.12F;
  float drape_anchor_back = 0.54F;
  float clasp_anchor_up = 0.14F;
  float clasp_anchor_forward = 0.14F;
  bool show_clasp = true;
  bool leopard_pelt = false;

  float team_blend = 0.0F;
  float team_shade = 1.0F;
  int back_material_id = 5;
  int shoulder_material_id = 6;
};

struct CloakMeshes {
  Mesh* cloak = nullptr;
};

inline constexpr std::uint32_t k_cloak_role_count = 2;

// Separate horizontal UV bands identify the two flexible fabrics in
// cloak_motion.glsl, including when many attachments share a baked mesh.
inline constexpr float k_cloak_cloth_uv_offset = 16.0F;
inline constexpr float k_cloak_pelt_uv_offset = -16.0F;

auto cloak_fill_role_colors(const CloakConfig& config,
                            const HumanoidPalette& palette,
                            QVector3D* out,
                            std::size_t max) -> std::uint32_t;

auto cloak_mantle_color(const CloakConfig& config,
                        const HumanoidPalette& palette) -> QVector3D;

auto cloak_make_static_attachment(const CloakConfig& config,
                                  const CloakMeshes& meshes,
                                  std::uint16_t torso_socket_bone_index,
                                  std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

[[nodiscard]] auto shared_cloak_meshes(const CloakConfig& config) -> CloakMeshes;

class CloakRenderer : public IEquipmentRenderer {
public:
  explicit CloakRenderer(const CloakConfig& config = CloakConfig{});

  static void submit(const CloakConfig& config,
                     const CloakMeshes& meshes,
                     const DrawContext& ctx,
                     const BodyFrames& frames,
                     const HumanoidPalette& palette,
                     const HumanoidAnimationContext& anim,
                     EquipmentBatch& batch);

  [[nodiscard]] auto base_config() const noexcept -> const CloakConfig& {
    return m_config;
  }

  [[nodiscard]] auto meshes() const noexcept -> CloakMeshes;

  void set_config(const CloakConfig& config);

  void render(const DrawContext& ctx,
              const BodyFrames& frames,
              const HumanoidPalette& palette,
              const HumanoidAnimationContext& anim,
              EquipmentBatch& batch) override;

private:
  CloakConfig m_config;
};

} // namespace Render::GL
