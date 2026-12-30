#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QVector3D>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "app/commander/commander_control_controller.h"
#include "arena_viewport.h"
#include "arena_viewport_internal.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/session_context.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/geom/arrow.h"
#include "render/profiling/frame_profile.h"
#include "scene/camera.h"
#include "ui/preferences.h"
#include "ui/theme.h"
#include "ui/widget_shell.h"

using namespace arena_viewport_internal;

namespace {

auto hud_font(int pixels, bool bold = false) -> QFont {
  QFont font(Theme::textFamily());
  font.setPixelSize(std::max(13, Theme::scaled(pixels)));
  font.setBold(bold);
  return font;
}

// Both cached readouts use the same lettering and ruled parchment. Keep the
// image in device pixels but do all fitting and alignment in logical pixels.
auto render_slip(const QString& title, const QStringList& lines, qreal dpr) -> QImage {
  const auto colors = Theme::toolPalette();
  QFont heading = hud_font(17, true);
  heading.setFamily(QStringLiteral("Alegreya"));
  const QFont body = hud_font(14);
  const QFontMetrics title_metrics(heading);
  const QFontMetrics metrics(body);
  const int pad = Theme::spacingSmall();
  const int line = metrics.height() + 2;
  int width = title_metrics.horizontalAdvance(title);
  for (const auto& text : lines) {
    width = std::max(width, metrics.horizontalAdvance(text));
  }
  const int top = title_metrics.height() + 2 * pad;
  const QSize size(width + 2 * pad, top + static_cast<int>(lines.size()) * line + pad);
  QImage image(size * dpr, QImage::Format_ARGB32_Premultiplied);
  image.setDevicePixelRatio(dpr);
  image.fill(colors.paper);
  QPainter painter(&image);
  painter.fillRect(QRect(QPoint(), size), UiShell::parchment_brush());
  painter.setFont(heading);
  painter.setPen(colors.rubric);
  painter.drawText(pad, pad + title_metrics.ascent(), title);
  painter.fillRect(pad, top - pad / 2, width, 1, colors.pigment);
  painter.setFont(body);
  painter.setPen(colors.ink);
  int y = top + metrics.ascent();
  for (const auto& text : lines) {
    painter.drawText(pad, y, text);
    y += line;
  }
  return image;
}

void draw_slip(QPainter& painter, const QImage& image, QRect area, bool right) {
  if (area.isEmpty() || image.isNull()) {
    return;
  }
  QSizeF size = image.deviceIndependentSize();
  if (size.width() > area.width() || size.height() > area.height()) {
    size.scale(area.size(), Qt::KeepAspectRatio);
  }
  const qreal left = right ? area.right() + 1 - size.width() : area.left();
  painter.save();
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.drawImage(QRectF(QPointF(left, area.top()), size), image);
  painter.restore();
}

auto sample_grid(const Game::Map::TerrainField& field, int x, int z) -> float {
  if (field.heights.empty() || field.width <= 0 || field.height <= 0) {
    return 0.0F;
  }
  x = std::clamp(x, 0, field.width - 1);
  z = std::clamp(z, 0, field.height - 1);
  return field.heights[static_cast<size_t>(z * field.width + x)];
}

auto terrain_world_position(const Game::Map::TerrainField& field,
                            int x,
                            int z) -> QVector3D {
  float const half_width = static_cast<float>(field.width) * 0.5F - 0.5F;
  float const half_height = static_cast<float>(field.height) * 0.5F - 0.5F;
  float const world_x = (static_cast<float>(x) - half_width) * field.tile_size;
  float const world_z = (static_cast<float>(z) - half_height) * field.tile_size;
  float const world_y = sample_grid(field, x, z);
  return {world_x, world_y, world_z};
}

} // namespace

void ArenaViewport::draw_debug_overlay(QPainter& painter) {
  if (!m_clean_capture && !m_terrain_review_mode &&
      (m_scenario_runner == nullptr ||
       !m_scenario_runner->definition().suppress_spawn_anchor)) {
    draw_spawn_anchor_marker(painter);
  }
  draw_selection_marquee(painter);
  if (m_normals_overlay_enabled) {
    draw_terrain_normals(painter);
  }
  if (m_pose_overlay_enabled) {
    draw_pose_overlay(painter);
  }
  if (m_combat_debug_overlay_enabled && !m_controls_overlay_visible) {
    draw_combat_animation_overlay(painter);
  }
}

void ArenaViewport::draw_floating_numbers(QPainter& painter) {
  if (m_camera == nullptr || width() <= 0 || height() <= 0) {
    return;
  }
  m_feedback.draw(
      painter,
      [this](float x, float y, float z, QPointF& out) {
        return m_camera->world_to_screen(QVector3D(x, y, z), width(), height(), out);
      },
      static_cast<float>(UiPreferences::instance()->ui_scale()));
}

void ArenaViewport::draw_spawn_anchor_marker(QPainter& painter) {
  if (m_camera == nullptr || width() <= 0 || height() <= 0) {
    return;
  }

  QPointF screen_anchor;
  if (!Game::Systems::PickingService::world_to_screen(
          *m_camera, width(), height(), resolve_spawn_anchor_world(), screen_anchor)) {
    return;
  }

  const QColor marker_color =
      m_spawn_anchor_world_valid ? Theme::accent() : Theme::limewash();
  QString const label = m_spawn_anchor_world_valid ? QStringLiteral("Spawn")
                                                   : QStringLiteral("Spawn (default)");

  painter.save();
  painter.setPen(QPen(marker_color, 2.0));
  painter.setBrush(Qt::NoBrush);
  painter.drawEllipse(screen_anchor, 10.0, 10.0);
  painter.drawLine(screen_anchor + QPointF(-15.0, 0.0),
                   screen_anchor + QPointF(-4.0, 0.0));
  painter.drawLine(screen_anchor + QPointF(4.0, 0.0),
                   screen_anchor + QPointF(15.0, 0.0));
  painter.drawLine(screen_anchor + QPointF(0.0, -15.0),
                   screen_anchor + QPointF(0.0, -4.0));
  painter.drawLine(screen_anchor + QPointF(0.0, 4.0),
                   screen_anchor + QPointF(0.0, 15.0));
  painter.setBrush(marker_color);
  painter.drawEllipse(screen_anchor, 3.0, 3.0);

  painter.restore();
  UiShell::draw_field_label(
      painter, rect(), screen_anchor.toPoint() - QPoint(0, Theme::scaled(34)), label);
}

void ArenaViewport::draw_selection_marquee(QPainter& painter) {
  if (!m_selection_drag_active) {
    return;
  }

  QRect const rect = QRect(m_selection_anchor, m_selection_current).normalized();
  if (rect.width() < k_selection_drag_threshold &&
      rect.height() < k_selection_drag_threshold) {
    return;
  }

  UiShell::draw_selection_box(painter, rect);
}

void ArenaViewport::draw_terrain_normals(QPainter& painter) {
  if (m_camera == nullptr || width() <= 0 || height() <= 0) {
    return;
  }
  const auto& field = m_session.terrain().terrain_field();
  if (field.empty()) {
    return;
  }

  painter.setPen(QPen(QColor(80, 230, 180, 180), 1.0));

  int const step = std::max(4, std::min(field.width, field.height) / 18);
  for (int z = 0; z < field.height; z += step) {
    for (int x = 0; x < field.width; x += step) {
      float const h_l = sample_grid(field, x - 1, z);
      float const h_r = sample_grid(field, x + 1, z);
      float const h_d = sample_grid(field, x, z - 1);
      float const h_u = sample_grid(field, x, z + 1);

      QVector3D normal(-(h_r - h_l) / (2.0F * field.tile_size),
                       1.0F,
                       -(h_u - h_d) / (2.0F * field.tile_size));
      if (normal.lengthSquared() <= std::numeric_limits<float>::epsilon()) {
        continue;
      }
      normal.normalize();

      QVector3D const start = terrain_world_position(field, x, z);
      QVector3D const end = start + normal * 1.5F;

      QPointF screen_start;
      QPointF screen_end;
      if (!m_camera->world_to_screen(start, width(), height(), screen_start) ||
          !m_camera->world_to_screen(end, width(), height(), screen_end)) {
        continue;
      }
      painter.drawLine(screen_start, screen_end);
    }
  }
}

void ArenaViewport::draw_pose_overlay(QPainter& painter) {
  if (m_camera == nullptr || m_world == nullptr || width() <= 0 || height() <= 0) {
    return;
  }

  auto ids = selected_unit_ids_or_fallback();
  if (ids.empty()) {
    return;
  }

  for (auto entity_id : ids) {
    auto* entity = m_world->get_entity(entity_id);
    auto* transform = entity != nullptr
                          ? entity->get_component<Engine::Core::TransformComponent>()
                          : nullptr;
    if (transform == nullptr) {
      continue;
    }

    QVector3D const origin(
        transform->position.x, transform->position.y + 1.0F, transform->position.z);
    float const yaw_rad = qDegreesToRadians(transform->rotation.y);
    float const axis_length = std::max(0.8F, transform->scale.y * 1.5F);
    QVector3D const forward(std::sin(yaw_rad), 0.0F, std::cos(yaw_rad));
    QVector3D const right(std::cos(yaw_rad), 0.0F, -std::sin(yaw_rad));
    QVector3D const up(0.0F, 1.0F, 0.0F);

    struct AxisLine {
      QVector3D end;
      QColor color;
    };

    std::array<AxisLine, 3> const axes{
        AxisLine{origin + right * axis_length, QColor(255, 120, 120, 220)},
        AxisLine{origin + up * axis_length, QColor(120, 220, 255, 220)},
        AxisLine{origin + forward * axis_length, QColor(160, 255, 120, 220)}};

    QPointF screen_origin;
    if (!m_camera->world_to_screen(origin, width(), height(), screen_origin)) {
      continue;
    }

    for (const auto& axis : axes) {
      QPointF screen_end;
      if (!m_camera->world_to_screen(axis.end, width(), height(), screen_end)) {
        continue;
      }
      painter.setPen(QPen(axis.color, 2.0));
      painter.drawLine(screen_origin, screen_end);
    }
  }
}

void ArenaViewport::draw_combat_animation_overlay(QPainter& painter) {
  if (m_world == nullptr || width() <= 0 || height() <= 0) {
    return;
  }

  auto ids = selected_unit_ids_or_fallback();
  if (ids.empty()) {
    return;
  }

  auto const* debug_unit =
      Render::Profiling::CombatAnimationDiagnostics::instance().find_unit(ids.front());
  if (debug_unit == nullptr) {
    return;
  }

  const QFont font = hud_font(13);
  painter.setFont(font);
  QFontMetrics const fm(font);
  int const line_h = fm.height() + 2;
  const int pad = Theme::spacingSmall();

  QStringList lines;
  auto const& unit = debug_unit->unit;
  lines << QStringLiteral("Combat Debug")
        << QStringLiteral("phase=%1 %2  attack=%3  var=%4  locomotion=%5")
               .arg(QString::fromLatin1(
                   Render::Profiling::combat_phase_name(unit.combat_phase)))
               .arg(unit.combat_phase_progress, 0, 'f', 2)
               .arg(unit.is_attacking ? QStringLiteral("on") : QStringLiteral("off"))
               .arg(unit.attack_variant)
               .arg(QString::fromLatin1(
                   Render::Profiling::locomotion_state_name(unit.locomotion_state)))
        << QStringLiteral("attackPhase=%1  meleeLock=%2  target=%3")
               .arg(unit.attack_phase, 0, 'f', 2)
               .arg(unit.is_in_melee_lock ? QStringLiteral("yes")
                                          : QStringLiteral("no"))
               .arg(unit.attack_target_id)
        << QStringLiteral("sources combat=%1 meleeLock=%2 elephant=%3")
               .arg(unit.attack_from_combat_state ? QStringLiteral("1")
                                                  : QStringLiteral("0"))
               .arg(unit.attack_from_melee_lock ? QStringLiteral("1")
                                                : QStringLiteral("0"))
               .arg(unit.elephant_attack_override ? QStringLiteral("1")
                                                  : QStringLiteral("0"));

  if (m_attack_scrub_enabled && ids.front() == m_attack_scrub_entity_id) {
    lines << QStringLiteral("scrub=%1").arg(m_attack_scrub_phase, 0, 'f', 2);
  }

  int soldier_lines = 0;
  for (const auto& soldier : debug_unit->soldiers) {
    if (soldier_lines >= 8) {
      lines << QStringLiteral("... %1 more soldiers")
                   .arg(static_cast<int>(debug_unit->soldiers.size()) - soldier_lines);
      break;
    }

    QStringList flags;
    if (soldier.transient_recovery_override) {
      flags << QStringLiteral("recovery");
    }
    if (soldier.visual_state_changed) {
      flags << QStringLiteral("state");
    }
    if (soldier.attack_phase_reset) {
      flags << QStringLiteral("phase-reset");
    }
    if (soldier.variant_changed) {
      flags << QStringLiteral("variant");
    }
    if (soldier.lod_changed) {
      flags << QStringLiteral("lod");
    }
    if (soldier.movement_state_changed) {
      flags << QStringLiteral("move");
    }
    if (soldier.churn_flagged) {
      flags << QStringLiteral("churn");
    }
    lines << QStringLiteral("#%1 %2 %3 ap=%4 state=%5 lod=%6 cull=%7 tps=%8 %9")
                 .arg(soldier.soldier_index)
                 .arg(QString::fromLatin1(Render::Profiling::soldier_visual_state_name(
                     soldier.visual_state)))
                 .arg(QString::fromLatin1(
                     Render::Profiling::combat_phase_name(soldier.combat_phase)))
                 .arg(soldier.attack_phase, 0, 'f', 2)
                 .arg(QString::fromLatin1(
                     Render::Profiling::animation_state_name(soldier.animation_state)))
                 .arg(soldier.lod)
                 .arg(QString::fromLatin1(
                     Render::Profiling::soldier_cull_reason_name(soldier.cull_reason)))
                 .arg(soldier.transitions_last_second)
                 .arg(flags.join(QLatin1Char(',')));
    ++soldier_lines;
  }

  int max_w = 0;
  for (const auto& line : lines) {
    max_w = std::max(max_w, fm.horizontalAdvance(line));
  }
  const int box_width = std::min(max_w + pad * 2, width() - 2 * pad);
  const int rows = std::min(static_cast<int>(lines.size()),
                            std::max(0, (height() - 4 * pad) / line_h));
  const QRect box(width() - box_width - pad, pad, box_width, rows * line_h + 2 * pad);
  painter.fillRect(box, UiShell::parchment_brush());
  const auto colors = Theme::toolPalette();
  for (int i = 0; i < rows; ++i) {
    painter.setPen(i == 0 ? colors.rubric : colors.ink);
    painter.drawText(box.left() + pad,
                     box.top() + pad + i * line_h + fm.ascent(),
                     fm.elidedText(lines[i], Qt::ElideRight, box_width - 2 * pad));
  }
}

void ArenaViewport::draw_stats_overlay(QPainter& painter) {
  if (width() <= 0 || height() <= 0) {
    return;
  }

  constexpr qint64 k_stats_refresh_ms = 250;
  qreal const dpr = devicePixelRatioF();
  bool const stale = m_stats_overlay_image.isNull() ||
                     !m_stats_overlay_clock.isValid() ||
                     m_stats_overlay_clock.elapsed() >= k_stats_refresh_ms ||
                     m_stats_overlay_paused != m_paused ||
                     !qFuzzyCompare(m_stats_overlay_image.devicePixelRatio(), dpr);
  if (stale) {
    m_stats_overlay_clock.restart();
    m_stats_overlay_paused = m_paused;

    int player_count = 0;
    int enemy_count = 0;
    if (m_world != nullptr) {
      for (auto [entity_id, uc] : m_world->view<Engine::Core::UnitComponent>()) {
        (void)entity_id;
        if (uc.health <= 0) {
          continue;
        }
        if (uc.owner_id == k_local_owner_id) {
          ++player_count;
        } else {
          ++enemy_count;
        }
      }
    }

    QStringList lines;
    auto const& profile = Render::Profiling::global_profile();
    const QString title = m_paused ? tr("Paused")
                                   : tr("Arena · %1 FPS").arg(qRound(m_fps));
    lines << lighting_readout();
    lines << tr("Player %1   ·   Enemy %2").arg(player_count).arg(enemy_count);
    lines << QStringLiteral("Avg/P95: %1 / %2 ms")
                 .arg(profile.average_frame_ms, 0, 'f', 2)
                 .arg(profile.p95_frame_ms, 0, 'f', 2);
    lines << QStringLiteral("Visible Soldiers: %1").arg(profile.visible_soldiers);
    lines << QStringLiteral("Cache Misses: %1").arg(profile.render_asset_cache_misses);
    lines << QStringLiteral("Anim Prep: %1 ms")
                 .arg(static_cast<double>(profile.humanoid_preparation_us) / 1000.0,
                      0,
                      'f',
                      2);
    if (m_combat_debug_overlay_enabled) {
      lines << QStringLiteral("Churn Flags: %1")
                   .arg(static_cast<int>(
                       Render::Profiling::CombatAnimationDiagnostics::instance()
                           .flagged_unit_count()));
    }
    m_stats_overlay_image = render_slip(title, lines, dpr);
  }
  const int pad = Theme::spacingSmall();
  QRect area = rect().adjusted(pad, pad, -pad, -pad);
  if (m_combat_debug_overlay_enabled) {
    // Leave the top of the field for per-soldier diagnostics.
    area.setTop(height() * 2 / 3);
  }
  if (m_rpg_interactive) {
    area.setBottom(height() - Theme::scaled(112));
  }
  draw_slip(painter, m_stats_overlay_image, area, false);
}

void ArenaViewport::draw_rpg_hud(QPainter& painter) {
  if (!m_rpg_interactive || m_world == nullptr || m_rpg_commander_id == 0 ||
      width() <= 0 || height() <= 0) {
    return;
  }
  auto const status = rpg_commander_status();
  if (!status.value("has_commander").toBool()) {
    return;
  }
  bool const bow = status.value("weapon_stance").toString() == QStringLiteral("bow");

  painter.save();
  const auto colors = Theme::toolPalette();
  const int pad = Theme::spacingSmall();
  const int bar_width = std::min(Theme::scaled(246), width() - 4 * pad);
  const int bar_height = Theme::scaled(6);
  painter.setFont(hud_font(14, true));
  const auto metrics = painter.fontMetrics();
  const int line = metrics.height();
  const int row = line + bar_height + pad / 2;
  const int panel_height = 2 * pad + 2 * row + line;
  const QRect panel(
      pad, height() - pad - panel_height, bar_width + 2 * pad, panel_height);
  painter.fillRect(panel, UiShell::parchment_brush());
  int y = panel.top() + pad;
  const auto draw_bar = [&](float ratio, const QColor& fill, const QString& label) {
    painter.setPen(colors.ink);
    painter.drawText(2 * pad, y + metrics.ascent(), label);
    QRect track(2 * pad, y + line, bar_width, bar_height);
    painter.fillRect(track, colors.paper.darker(125));
    track.setWidth(qRound(static_cast<float>(bar_width) *
                          std::clamp(ratio, 0.0F, 1.0F)));
    painter.fillRect(track, fill);
    y += row;
  };
  draw_bar(status.value("health_ratio").toFloat(),
           colors.pigment,
           tr("Health   %1 / %2")
               .arg(status.value("health").toInt())
               .arg(status.value("max_health").toInt()));
  const float stamina = std::clamp(status.value("stamina_ratio").toFloat(), 0.0F, 1.0F);
  draw_bar(stamina,
           status.value("is_running").toBool() ? colors.warning : colors.good,
           tr("Stamina   %1%").arg(qRound(stamina * 100.0F)));

  QStringList state_parts{bow ? QStringLiteral("BOW") : QStringLiteral("MELEE")};
  for (auto const& state : {std::pair{"is_running", "RUN"},
                            std::pair{"dodge_active", "DODGE"},
                            std::pair{"guard_active", "GUARD"},
                            std::pair{"guard_broken", "GUARD BREAK"},
                            std::pair{"is_attacking", "ATTACK"},
                            std::pair{"focus_marker_locked", "LOCKED"}}) {
    if (status.value(QLatin1String(state.first)).toBool()) {
      state_parts << QString::fromLatin1(state.second);
    }
  }

  painter.setPen(colors.rubric);
  const QString state = state_parts.join(QStringLiteral("  ·  "));
  painter.drawText(2 * pad,
                   y + metrics.ascent(),
                   metrics.elidedText(state, Qt::ElideRight, bar_width));

  QPoint const center(width() / 2, height() / 2);
  painter.setPen(Theme::limewash());
  painter.drawLine(center.x() - 7, center.y(), center.x() - 2, center.y());
  painter.drawLine(center.x() + 2, center.y(), center.x() + 7, center.y());
  painter.drawLine(center.x(), center.y() - 7, center.x(), center.y() - 2);
  painter.drawLine(center.x(), center.y() + 2, center.x(), center.y() + 7);
  if (bow) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    float const fov = m_camera != nullptr ? m_camera->get_fov() : 68.0F;
    float const focal_pixels =
        height() * 0.5F / std::tan(qDegreesToRadians(fov * 0.5F));
    float const spread =
        std::clamp(status.value("bow_spread_degrees").toFloat(), 0.0F, 28.0F);
    float const radius = std::clamp(
        focal_pixels * std::tan(qDegreesToRadians(spread)), 10.0F, height() * 0.24F);
    bool const strained = status.value("bow_hold_strained").toBool();
    const QColor accent = strained ? Theme::danger() : Theme::accent();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Theme::limewash(), 1.0));
    painter.drawEllipse(QPointF(center), radius, radius);
    if (status.value("bow_drawing").toBool()) {
      float const draw =
          std::clamp(status.value("bow_draw_progress").toFloat(), 0.0F, 1.0F);
      painter.setPen(QPen(accent, 3.0));
      painter.drawArc(QRectF(center.x() - 16, center.y() - 16, 32, 32),
                      90 * 16,
                      -static_cast<int>(draw * 360.0F * 16.0F));
      QString const label =
          strained ? QStringLiteral("Aim strained - release")
          : status.value("bow_full_draw").toBool()
              ? QStringLiteral("Full draw - release")
              : QStringLiteral("Drawing %1%").arg(static_cast<int>(draw * 100.0F));
      UiShell::draw_field_label(
          painter, rect(), center + QPoint(0, Theme::scaled(40)), label);
    }
    painter.restore();
  }
  painter.restore();
}

void ArenaViewport::draw_controls_overlay(QPainter& painter) {
  if (width() <= 0 || height() <= 0) {
    return;
  }

  qreal const dpr = devicePixelRatioF();
  QString key;
  bool bow = false;
  if (m_rpg_interactive) {
    bow = rpg_commander_status().value("weapon_stance").toString() ==
          QStringLiteral("bow");
    key = bow ? QStringLiteral("rpg-bow") : QStringLiteral("rpg-melee");
  } else {
    key = QStringLiteral("arena");
  }
  if (m_controls_overlay_image.isNull() || m_controls_overlay_key != key ||
      !qFuzzyCompare(m_controls_overlay_image.devicePixelRatio(), dpr)) {
    m_controls_overlay_key = key;
    if (m_rpg_interactive) {
      m_controls_overlay_image = render_slip(
          QStringLiteral("RPG Commander Controls"),
          QStringList{
              QStringLiteral("W A S D: move (relative to view)"),
              QStringLiteral("Mouse: look"),
              QStringLiteral("Shift: run"),
              bow ? QStringLiteral("LMB: hold to draw, release to fire")
                  : QStringLiteral("LMB: attack (hold to chain)"),
              QStringLiteral("MMB: heavy attack"),
              QStringLiteral("RMB: guard"),
              QStringLiteral("Space: jump, climb and leap"),
              QStringLiteral("V: dodge"),
              QStringLiteral("R: cycle lock-on"),
              QStringLiteral("C: close camera"),
              QStringLiteral("F: weapon special (guard + F: shield bash)"),
              QStringLiteral("X: switch weapon stance"),
              QStringLiteral("1: vanguard rush"),
              QStringLiteral("2: second wind"),
              QStringLiteral("Esc / Tab: leave RPG control"),
              QStringLiteral("F1 or ?: toggle this help"),
          },
          dpr);
    } else {
      m_controls_overlay_image = render_slip(
          QStringLiteral("Arena Controls"),
          QStringList{
              QStringLiteral("Tab: take direct RPG control of a commander"),
              QStringLiteral("LMB click: select + set spawn anchor"),
              QStringLiteral("LMB drag: box select"),
              QStringLiteral("Shift+LMB: add to selection"),
              QStringLiteral("RMB: move / attack like the main game"),
              QStringLiteral("Wheel: smooth zoom to the cursor (Shift: faster)"),
              QStringLiteral("Middle drag: orbit"),
              QStringLiteral("Shift+Middle / Alt+RMB drag: grab the ground and pan"),
              QStringLiteral("Arrow keys: pan camera"),
              QStringLiteral("Shift+Arrows: faster pan"),
              QStringLiteral("Q / E: yaw"),
              QStringLiteral("R / F: tilt overhead / towards the horizon"),
              QStringLiteral("Home: show whole terrain"),
              QStringLiteral("X: select local army"),
              QStringLiteral("Space: pause"),
              QStringLiteral("F1 or ?: toggle this help"),
          },
          dpr);
    }
  }
  const int pad = Theme::spacingSmall();
  const int bottom = m_rpg_interactive ? Theme::scaled(112) : pad;
  const QRect area = rect().adjusted(pad, pad, -pad, -bottom);
  draw_slip(painter, m_controls_overlay_image, area, true);
}
