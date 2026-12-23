#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstddef>
#include <cstdint>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/i_equipment_renderer.h"
#include "render/frame/palette.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

struct ShieldRenderConfig {
  QVector3D shield_color{0.7F, 0.3F, 0.2F};
  QVector3D trim_color{0.72F, 0.73F, 0.78F};
  QVector3D metal_color{0.72F, 0.73F, 0.78F};
  float shield_radius = 0.18F;
  float shield_aspect = 1.0F;
  // How far the face bulges, against the smaller half of the shield.
  float dome_depth = 0.12F;
  // A long shield with a rib and a winged boss, painted with curls. Without it
  // a round shield with a bronze bowl for a boss, painted with rays.
  bool has_spine = false;
};

class ShieldRenderer : public IEquipmentRenderer {
public:
  explicit ShieldRenderer(ShieldRenderConfig config = {});

  static void submit(const ShieldRenderConfig& config,
                     const DrawContext& ctx,
                     const BodyFrames& frames,
                     const HumanoidPalette& palette,
                     const HumanoidAnimationContext& anim,
                     EquipmentBatch& batch);

  [[nodiscard]] auto base_config() const noexcept -> const ShieldRenderConfig& {
    return m_base;
  }

  void render(const DrawContext& ctx,
              const BodyFrames& frames,
              const HumanoidPalette& palette,
              const HumanoidAnimationContext& anim,
              EquipmentBatch& batch) override;

private:
  ShieldRenderConfig m_base;
};

inline constexpr std::uint32_t k_shield_role_count = 6;

auto shield_fill_role_colors(const HumanoidPalette& palette,
                             const ShieldRenderConfig& config,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t;

auto shield_make_static_attachment(const ShieldRenderConfig& config,
                                   std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec;

} // namespace Render::GL
