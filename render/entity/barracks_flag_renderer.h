#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>

#include "game/core/component_gameplay.h"
#include "game/visuals/team_colors.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/standard_pole.h"
#include "render/equipment/renderer_constants.h"
#include "render/frame/banner_shader_scope.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/submitter.h"
#include "render/geom/banner_cloth.h"
#include "render/geom/flag.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace Render::GL {

namespace BarracksFlagRenderer {

struct FlagColors {
  QVector3D team;
  QVector3D team_trim;
  QVector3D timber;
  QVector3D timber_light;
  QVector3D wood_dark;
};

struct ClothBannerResources {
  Mesh* cloth_mesh = nullptr;
  Shader* banner_shader = nullptr;
};

inline void draw_rally_flag_if_any(const DrawContext& p,
                                   ISubmitter& out,
                                   Texture* white,
                                   const FlagColors& colors,
                                   const ClothBannerResources* cloth = nullptr) {
  if (!p.order_markers_visible) {
    return;
  }

  if (auto* prod = p.entity->get_component<Engine::Core::ProductionComponent>()) {
    if (prod->rally_set && (p.resources != nullptr)) {

      auto flag = Render::Geom::Flag::create(prod->rally_x,
                                             prod->rally_z,
                                             QVector3D(1.0F, 0.95F, 0.3F),
                                             colors.wood_dark,
                                             1.6F);

      Mesh* unit = p.resources->unit();
      out.mesh(get_unit_cylinder(),
               Render::Geom::cylinder_between(
                   flag.pole_start, flag.pole_end, flag.pole_radius),
               flag.pole_color,
               white,
               1.0F);
      out.mesh(get_unit_cylinder(),
               Render::Geom::cylinder_between(
                   flag.crossbeam_start, flag.crossbeam_end, flag.crossbeam_radius),
               colors.timber_light,
               white,
               1.0F);
      if (cloth != nullptr && cloth->cloth_mesh != nullptr &&
          cloth->banner_shader != nullptr) {
        BannerShaderScope const shader_scope(out, cloth->banner_shader);
        out.banner(cloth->cloth_mesh,
                   flag.pennant,
                   flag.pennant_color,
                   flag.pennant_trim_color,
                   white,
                   1.0F);
      } else {
        out.mesh(unit, flag.pennant_fallback, flag.pennant_color, white, 1.0F);
      }
    }
  }
}

inline void draw_banner_with_tassels(const DrawContext& p,
                                     ISubmitter& out,
                                     Mesh* unit,
                                     Texture* white,
                                     const QVector3D& banner_center,
                                     float half_width,
                                     float half_height,
                                     const QVector3D& banner_color,
                                     const QVector3D& trim_color,
                                     const ClothBannerResources* cloth = nullptr,
                                     int material_id = 0) {
  QMatrix4x4 banner_transform;
  banner_transform.translate(banner_center);

  banner_transform.rotate(90.0F, 1.0F, 0.0F, 0.0F);
  banner_transform.scale(half_width * 2.0F, half_height * 2.0F, 1.0F);

  if (cloth != nullptr && cloth->cloth_mesh != nullptr &&
      cloth->banner_shader != nullptr) {
    BannerShaderScope const shader_scope(out, cloth->banner_shader);
    out.banner(cloth->cloth_mesh,
               p.model * banner_transform,
               banner_color,
               trim_color,
               white,
               1.0F,
               material_id);
  } else {

    QMatrix4x4 const box_transform =
        Render::Geom::BannerCloth::generate_banner_transform(
            banner_center, half_width, half_height, 0.02F);
    out.mesh(unit, p.model * box_transform, banner_color, white, 1.0F, material_id);
  }
}

struct CaptureColors {
  QVector3D team_color;
  QVector3D team_trim_color;
  float lowering_offset;
};

// A standard on its pole: the cloth hangs from a crossbar under a leaf-shaped head.
struct HangingBannerStyle {
  QVector3D pole_base;
  float pole_height{3.0F};
  float pole_radius{0.045F};
  float banner_width{0.9F};
  float banner_height{0.6F};
  float banner_z_offset{0.02F};
  // How much of its pole it sinks down while another hand takes the place.
  float capture_lowering_ratio{0.85F};
  QVector3D wood;
  QVector3D metal;
};

inline CaptureColors get_capture_colors(const DrawContext& p,
                                        const QVector3D& base_team_color,
                                        const QVector3D& base_team_trim,
                                        float max_lowering = 0.0F) {
  CaptureColors result{base_team_color, base_team_trim, 0.0F};

  if (p.entity != nullptr) {
    auto* capture = p.entity->get_component<Engine::Core::CaptureComponent>();
    if ((capture != nullptr) && capture->is_being_captured) {
      float const progress =
          std::clamp(capture->capture_progress / capture->required_time, 0.0F, 1.0F);

      QVector3D const new_team_color =
          Game::Visuals::team_colorForOwner(capture->capturing_player_id);
      result.team_color = QVector3D(
          base_team_color.x() * (1.0F - progress) + new_team_color.x() * progress,
          base_team_color.y() * (1.0F - progress) + new_team_color.y() * progress,
          base_team_color.z() * (1.0F - progress) + new_team_color.z() * progress);
      result.team_trim_color = QVector3D(
          base_team_trim.x() * (1.0F - progress) + new_team_color.x() * 0.6F * progress,
          base_team_trim.y() * (1.0F - progress) + new_team_color.y() * 0.6F * progress,
          base_team_trim.z() * (1.0F - progress) +
              new_team_color.z() * 0.6F * progress);
      result.lowering_offset = progress * max_lowering;
    }
  }

  return result;
}

inline void draw_hanging_banner(const DrawContext& p,
                                ISubmitter& out,
                                Mesh* unit,
                                Texture* white,
                                const QVector3D& base_team_color,
                                const QVector3D& base_team_trim,
                                const HangingBannerStyle& style,
                                const ClothBannerResources* cloth = nullptr) {
  const auto turned =
      [&](Mesh* mesh, const QVector3D& from, const QVector3D& to, float radius) {
        const bool metal = mesh == standard_head();
        out.mesh(mesh,
                 p.model * Render::Geom::cylinder_between(from, to, radius),
                 metal ? style.metal : style.wood,
                 white,
                 1.0F,
                 metal ? k_building_material_metal : k_building_material_wood);
      };
  const QVector3D top = style.pole_base + QVector3D(0.0F, style.pole_height, 0.0F);
  turned(standard_pole(), style.pole_base, top, style.pole_radius);
  turned(standard_head(),
         top - QVector3D(0.0F, style.pole_radius, 0.0F),
         top + QVector3D(0.0F, style.pole_radius * 7.0F, 0.0F),
         style.pole_radius * 1.7F);

  auto capture_colors =
      get_capture_colors(p,
                         base_team_color,
                         base_team_trim,
                         style.pole_height * style.capture_lowering_ratio);
  // The bar crosses the pole, and the cloth hangs down from it.
  const float half_width = style.banner_width * 0.5F;
  const QVector3D bar =
      top + QVector3D(0.0F,
                      -(style.pole_radius * 2.0F) - capture_colors.lowering_offset,
                      style.pole_radius * 1.2F);
  const QVector3D reach(half_width * 1.12F, 0.0F, 0.0F);
  turned(standard_crossbar(), bar - reach, bar + reach, style.pole_radius * 0.95F);
  draw_banner_with_tassels(
      p,
      out,
      unit,
      white,
      bar + QVector3D(0.0F, -style.banner_height * 0.5F, style.banner_z_offset),
      half_width,
      style.banner_height * 0.5F,
      capture_colors.team_color,
      capture_colors.team_trim_color,
      cloth);
}

} // namespace BarracksFlagRenderer

} // namespace Render::GL
