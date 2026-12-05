// Renders the commander message portraits offscreen, exactly as the HUD draws
// them (the same UI::CommanderPortraitStage), and lays the frames out as a
// contact sheet: one row per commander, one column per moment of a spoken line.
//
//   commander_portrait_preview --out <dir> [--commander <troop type>]...
//       [--size WxH] [--columns N] [--step seconds] [--settle seconds]
//       [--pose cynical|dismissive] [--silent] [--talk-seconds s] [--frames]
//       [--tune key=value]...
//
// --tune tries another look without a rebuild: fov, distance, direction=x,y,z,
// drop, light=x,y,z, intensity, ambient, shadow, softness, tint, backdrop,
// move=<showcase move number>, face=0|1.
//
// --frames also writes every simulated frame of each commander as numbered
// PNGs (for a video); the sheet alone is the quick review.

#include <QGuiApplication>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QPainter>
#include <QString>
#include <QStringList>
#include <QSurfaceFormat>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/units/commander_catalog.h"
#include "game/units/troop_type.h"
#include "render/frame/graphics_settings.h"
#include "render/gl/context_requirements.h"
#include "ui/commander_portrait_stage.h"
#include "ui/commander_portrait_tuning.h"

namespace {

constexpr float k_frame_seconds = 1.0F / 60.0F;

auto apply_tune(const QString& assignment) -> bool {
  const int split = assignment.indexOf(QLatin1Char('='));
  if (split <= 0) {
    return false;
  }
  const QString key = assignment.left(split);
  const QStringList values = assignment.mid(split + 1).split(QLatin1Char(','));
  auto& tune = UI::commander_portrait_tuning();
  auto scalar = [&values]() {
    return values.value(0).toFloat();
  };
  auto vector = [&values]() {
    return QVector3D(values.value(0).toFloat(),
                     values.value(1).toFloat(),
                     values.value(2).toFloat());
  };
  if (key == QStringLiteral("fov")) {
    tune.field_of_view = scalar();
  } else if (key == QStringLiteral("distance")) {
    tune.camera_distance = scalar();
  } else if (key == QStringLiteral("direction")) {
    tune.camera_direction = vector();
  } else if (key == QStringLiteral("drop")) {
    tune.focus_drop = scalar();
  } else if (key == QStringLiteral("light")) {
    tune.light_direction = vector();
  } else if (key == QStringLiteral("intensity")) {
    tune.light_intensity = scalar();
  } else if (key == QStringLiteral("ambient")) {
    tune.ambient_intensity = scalar();
  } else if (key == QStringLiteral("shadow")) {
    tune.shadow_strength = scalar();
  } else if (key == QStringLiteral("softness")) {
    tune.shadow_softness = scalar();
  } else if (key == QStringLiteral("tint")) {
    tune.key_tint = scalar();
  } else if (key == QStringLiteral("backdrop")) {
    tune.backdrop_gain = scalar();
  } else if (key == QStringLiteral("move")) {
    tune.forced_move = values.value(0).toInt();
  } else if (key == QStringLiteral("face")) {
    tune.animate_face = values.value(0).toInt() != 0;
  } else {
    return false;
  }
  return true;
}

} // namespace

auto main(int argc, char** argv) -> int {
  Game::Session::SessionContext session;
  Game::Session::ScopedSession const active_session(session);

  QSurfaceFormat format;
  constexpr auto gl_version = Render::GL::ContextRequirements::preferred;
  format.setVersion(gl_version.major, gl_version.minor);
  format.setProfile(QSurfaceFormat::CoreProfile);
  format.setDepthBufferSize(24);
  format.setStencilBufferSize(8);
  QSurfaceFormat::setDefaultFormat(format);

  QGuiApplication const app(argc, argv);

  std::string out_dir = "build/commander_portrait_preview";
  QStringList commanders;
  QSize size(240, 288);
  int columns = 6;
  float step = 0.35F;
  float settle = 0.6F;
  QString pose = QStringLiteral("cynical");
  bool talking = true;
  bool write_frames = false;
  float talk_seconds = -1.0F;
  int supersample = 2;
  QString quality = QStringLiteral("high");
  const QStringList args = QCoreApplication::arguments();
  for (int i = 1; i < args.size(); ++i) {
    const QString& arg = args[i];
    const bool has_value = i + 1 < args.size();
    if (arg == QStringLiteral("--out") && has_value) {
      out_dir = args[++i].toStdString();
    } else if (arg == QStringLiteral("--commander") && has_value) {
      commanders.push_back(args[++i]);
    } else if (arg == QStringLiteral("--size") && has_value) {
      const QStringList parts = args[++i].split(QLatin1Char('x'));
      size = QSize(parts.value(0).toInt(), parts.value(1).toInt());
    } else if (arg == QStringLiteral("--columns") && has_value) {
      columns = std::max(1, args[++i].toInt());
    } else if (arg == QStringLiteral("--step") && has_value) {
      step = args[++i].toFloat();
    } else if (arg == QStringLiteral("--settle") && has_value) {
      settle = args[++i].toFloat();
    } else if (arg == QStringLiteral("--pose") && has_value) {
      pose = args[++i];
    } else if (arg == QStringLiteral("--supersample") && has_value) {
      supersample = std::clamp(args[++i].toInt(), 1, 4);
    } else if (arg == QStringLiteral("--quality") && has_value) {
      quality = args[++i];
    } else if (arg == QStringLiteral("--silent")) {
      talking = false;
    } else if (arg == QStringLiteral("--talk-seconds") && has_value) {
      talk_seconds = args[++i].toFloat();
    } else if (arg == QStringLiteral("--frames")) {
      write_frames = true;
    } else if (arg == QStringLiteral("--tune") && has_value) {
      if (!apply_tune(args[++i])) {
        std::cerr << "Unknown --tune assignment: " << args[i].toStdString() << "\n";
        return 2;
      }
    } else {
      std::cerr << "Unknown argument: " << arg.toStdString() << "\n";
      return 2;
    }
  }
  if (size.width() <= 0 || size.height() <= 0) {
    std::cerr << "--size needs WIDTHxHEIGHT\n";
    return 2;
  }

  Game::Systems::initialize_default_content(session.nations());
  auto& graphics = Render::GraphicsSettings::instance();
  graphics.set_quality(
      quality == QStringLiteral("ultra")    ? Render::GraphicsQuality::Ultra
      : quality == QStringLiteral("medium") ? Render::GraphicsQuality::Medium
      : quality == QStringLiteral("low")    ? Render::GraphicsQuality::Low
                                            : Render::GraphicsQuality::High);

  if (commanders.isEmpty()) {
    for (const auto& commander : Game::Units::all_commander_definitions()) {
      commanders.push_back(Game::Units::troop_typeToQString(commander.troop_type));
    }
  }

  QOpenGLContext gl;
  gl.setFormat(format);
  if (!gl.create()) {
    std::cerr << "Failed to create GL context\n";
    return 3;
  }
  QOffscreenSurface surface;
  surface.setFormat(gl.format());
  surface.create();
  if (!gl.makeCurrent(&surface)) {
    std::cerr << "Failed to make GL context current\n";
    return 3;
  }

  std::filesystem::create_directories(out_dir);
  const QSize target = size * supersample;
  int failures = 0;
  {
    QOpenGLFramebufferObjectFormat fbo_format;
    fbo_format.setAttachment(QOpenGLFramebufferObject::Depth);
    QOpenGLFramebufferObject fbo(target, fbo_format);

    QImage sheet(size.width() * columns,
                 size.height() * static_cast<int>(commanders.size()),
                 QImage::Format_RGB32);
    sheet.fill(Qt::black);
    QPainter painter(&sheet);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    UI::CommanderPortraitStage stage;
    for (int row = 0; row < commanders.size(); ++row) {
      const QString& troop_type = commanders[row];
      stage.rest();
      const int settle_frames = static_cast<int>(std::lround(settle / k_frame_seconds));
      const int step_frames =
          std::max(1, static_cast<int>(std::lround(step / k_frame_seconds)));
      const int total_frames = settle_frames + step_frames * (columns - 1) + 1;
      int column = 0;
      for (int frame = 0; frame < total_frames; ++frame) {
        fbo.bind();
        const bool drawn = stage.render(
            {.troop_type = troop_type,
             .nation = {},
             .pose = pose,
             .target = target,
             .delta = frame == 0 ? 0.0F : k_frame_seconds,
             .talking = talking &&
                        (talk_seconds < 0.0F ||
                         static_cast<float>(frame) * k_frame_seconds < talk_seconds)});
        if (!drawn) {
          std::cerr << "No portrait for " << troop_type.toStdString() << "\n";
          ++failures;
          break;
        }
        const bool sample =
            frame >= settle_frames && (frame - settle_frames) % step_frames == 0;
        if (!sample && !write_frames) {
          continue;
        }
        const QImage image = fbo.toImage().convertToFormat(QImage::Format_RGB32);
        if (write_frames) {
          const QString path = QStringLiteral("%1/%2_%3.png")
                                   .arg(QString::fromStdString(out_dir), troop_type)
                                   .arg(frame, 4, 10, QLatin1Char('0'));
          image.save(path);
        }
        if (sample && column < columns) {
          painter.drawImage(QRect(column * size.width(),
                                  row * size.height(),
                                  size.width(),
                                  size.height()),
                            image);
          ++column;
        }
      }
    }
    painter.end();
    QOpenGLFramebufferObject::bindDefault();
    const QString sheet_path = QString::fromStdString(out_dir) + "/sheet.png";
    sheet.save(sheet_path);
    std::cout << "Wrote " << sheet_path.toStdString() << "\n";
  }
  gl.doneCurrent();
  return failures == 0 ? 0 : 4;
}
