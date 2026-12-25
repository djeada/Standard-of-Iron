// Photographs the miniatures that stand on the wall at the foot of the screen: the
// game's own people, buildings and goods, drawn by the game's own renderer.
//
//   miniatures FIGURES.json OUTPUT_DIRECTORY [PART_OF_A_NAME]...
//
// docs/UI_DESIGN_SYSTEM.md says how the pictures are used and how to add one.

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QSurfaceFormat>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <optional>

#include "cast.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_id.h"
#include "game/systems/owner_registry.h"
#include "goods.h"
#include "picture.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/graphics_settings.h"
#include "render/geom/primitives.h"
#include "render/gl/context_requirements.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"
#include "scene/environment_lighting.h"

namespace {

using Game::Systems::NationID;

constexpr int k_samples = 4;
constexpr float k_look_down_degrees = 24.0F;
constexpr float k_camera_distance = 40.0F;
// One metre beside a man. Buildings are drawn to the width their stone has for them.
constexpr float k_pixels_per_metre = 150.0F;
constexpr int k_nobody = 0;
constexpr float k_dark_board = 0.10F;
constexpr float k_light_board = 0.80F;
constexpr float k_survey_pixels_per_metre = 12.0F;

struct Frame {
  float pixels_per_metre{k_pixels_per_metre};
  // The picture around the feet, in pixels.
  int left{0};
  int right{0};
  int above{0};
  int below{0};
};

struct Figure {
  QString name;
  NationID nation{NationID::RomanRepublic};
  QJsonObject plan;
  int goods{0};
};

auto daylight() -> Render::EnvironmentLightingState {
  Render::EnvironmentLightingState light;
  light.primary_direction = QVector3D(0.72F, 0.62F, 0.52F);
  light.primary_color = QVector3D(1.0F, 0.94F, 0.82F);
  light.primary_intensity = 0.90F;
  light.sky_color = QVector3D(0.62F, 0.62F, 0.66F);
  light.ground_bounce_color = QVector3D(0.36F, 0.29F, 0.21F);
  light.ambient_intensity = 0.36F;
  light.fog_density = 0.0F;
  light.shadow_tint = QVector3D(0.42F, 0.34F, 0.36F);
  light.shadow_strength = 0.45F;
  return light;
}

class Studio {
public:
  explicit Studio(Game::Session::SessionContext& session)
      : m_session(session) {}

  auto open() -> bool {
    m_session.owners().register_owner_with_id(
        Miniatures::k_owner, Game::Systems::OwnerType::Player, "The wall");
    m_gl.setFormat(QSurfaceFormat::defaultFormat());
    if (!m_gl.create()) {
      return false;
    }
    m_surface.setFormat(m_gl.format());
    m_surface.create();
    if (!m_gl.makeCurrent(&m_surface)) {
      return false;
    }
    m_renderer = std::make_unique<Render::GL::Renderer>(
        Render::GraphicsSettings::instance().backend_kind());
    return m_renderer->initialize();
  }

  ~Studio() {
    if (m_renderer != nullptr) {
      m_renderer->shutdown();
    }
  }

  // Takes the picture so that the middle of the ground stands at the feet.
  auto shoot(const Figure& figure,
             const Frame& frame,
             int samples) -> std::optional<Miniatures::Shot> {
    const QVector3D dye = Miniatures::dye_of(figure.nation);
    m_session.owners().set_owner_color(Miniatures::k_owner, dye.x(), dye.y(), dye.z());
    Miniatures::Cast cast;
    if (!cast.assemble(figure.plan.value("cast").toArray(), figure.nation)) {
      return std::nullopt;
    }
    const QSize size((frame.left + frame.right) * samples,
                     (frame.above + frame.below) * samples);
    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::Depth);
    QOpenGLFramebufferObject target(size, format);
    if (!target.isValid() || !target.bind()) {
      return std::nullopt;
    }
    const Render::Creature::RuntimeBakeAllowScope allow_bakes;
    // The first frame starts the clips, the second finds everybody in his pose.
    for (int i = 0; i < 2; ++i) {
      m_seconds += 1.0F;
      draw(figure, *cast.world(), frame, size, k_dark_board);
    }

    Miniatures::Shot shot;
    shot.on_dark = target.toImage();
    draw(figure, *cast.world(), frame, size, k_light_board);
    shot.on_light = target.toImage();
    shot.samples = samples;
    shot.feet = QPoint(frame.left, frame.above);
    return shot;
  }

private:
  void aim(const Frame& frame) {
    const float pitch = k_look_down_degrees * std::numbers::pi_v<float> / 180.0F;
    const QVector3D back(0.0F, std::sin(pitch), std::cos(pitch));
    const QVector3D up(0.0F, std::cos(pitch), -std::sin(pitch));
    const auto metres = [&frame](int pixels) {
      return static_cast<float>(pixels) / frame.pixels_per_metre;
    };
    const QVector3D middle = up * (0.5F * metres(frame.above - frame.below));
    m_camera.place(middle + (back * k_camera_distance), middle);
    // A narrow lens from far away, and not a flat one: how finely the renderer draws a
    // model follows from the angle under which it is seen.
    const float height = metres(frame.above + frame.below);
    m_camera.set_perspective(2.0F * std::atan(0.5F * height / k_camera_distance) *
                                 180.0F / std::numbers::pi_v<float>,
                             static_cast<float>(frame.left + frame.right) /
                                 static_cast<float>(frame.above + frame.below),
                             1.0F,
                             k_camera_distance * 2.0F);
  }

  // The renderer paints a sky wherever nothing stands, so a board stands there.
  void hang_backdrop(float grey) {
    constexpr float k_far = 30.0F;
    constexpr float k_half = 150.0F;
    QMatrix4x4 board;
    board.rotate(-k_look_down_degrees, 1.0F, 0.0F, 0.0F);
    board.translate(0.0F, 0.0F, -k_far);
    board.scale(k_half, k_half, 0.1F);
    m_renderer->mesh(Render::GL::get_unit_cube(), board, QVector3D(grey, grey, grey));
  }

  void draw(const Figure& figure,
            Engine::Core::World& world,
            const Frame& frame,
            const QSize& size,
            float board) {
    m_renderer->set_camera(&m_camera);
    // The renderer gives its camera a lens of its own for every new size.
    m_renderer->set_viewport(size.width(), size.height());
    aim(frame);
    m_renderer->set_environment_lighting(daylight());
    m_renderer->set_clear_color(board, board, board, 1.0F);
    // Rings and signs over the heads are for a player's own people.
    m_renderer->set_local_owner_id(k_nobody);
    m_renderer->set_force_full_creature_lod(true);
    m_renderer->set_animation_time(m_seconds);
    m_renderer->begin_frame();
    m_renderer->render_world(&world);
    hang_backdrop(board);
    if (figure.goods > 0) {
      Miniatures::pile_goods(
          *m_renderer, figure.plan.value("goods").toString(), figure.goods);
    }
    const QString beside = figure.plan.value("beside").toString();
    if (beside == QStringLiteral("boulder")) {
      Miniatures::roll_boulder(*m_renderer);
    }
    if (beside == QStringLiteral("raft")) {
      Miniatures::float_raft(*m_renderer);
    }
    const QString prop = figure.plan.value("prop").toString();
    if (prop.startsWith(QStringLiteral("jug"))) {
      Miniatures::set_down_jug(*m_renderer, prop == QStringLiteral("jug_empty"));
    }
    if (prop == QStringLiteral("shield")) {
      Miniatures::stand_shield(*m_renderer, figure.nation);
    }
    m_renderer->end_frame();
  }

  Game::Session::SessionContext& m_session;
  QOpenGLContext m_gl;
  QOffscreenSurface m_surface;
  std::unique_ptr<Render::GL::Renderer> m_renderer;
  Render::GL::Camera m_camera;
  float m_seconds{0.0F};
};

// How large a thing of any size has to be drawn to be `wide` and at most `tall` pixels.
auto fit(Studio& studio,
         const Figure& figure,
         int wide,
         int tall) -> std::optional<Frame> {
  Frame survey{.pixels_per_metre = k_survey_pixels_per_metre,
               .left = 400,
               .right = 400,
               .above = 400,
               .below = 200};
  const auto shot = studio.shoot(figure, survey, 1);
  if (!shot) {
    return std::nullopt;
  }
  int side = 1;
  int above = 1;
  for (int y = 0; y < shot->on_dark.height(); ++y) {
    for (int x = 0; x < shot->on_dark.width(); ++x) {
      if (Miniatures::is_figure(shot->on_dark.pixel(x, y),
                                shot->on_light.pixel(x, y))) {
        side = std::max(side, std::abs(x - survey.left));
        above = std::max(above, survey.above - y);
      }
    }
  }
  const float grow = std::min(static_cast<float>(wide) / static_cast<float>(2 * side),
                              static_cast<float>(tall) / static_cast<float>(above));
  return Frame{.pixels_per_metre = survey.pixels_per_metre * grow,
               .left = wide,
               .right = wide,
               .above = tall + (tall / 4),
               .below = tall / 2};
}

// The signs beside the prices are the same for everybody and are never bare.
auto is_sign(const QString& name) -> bool {
  return name.startsWith(QStringLiteral("costs/"));
}

auto save(const QImage& picture, const QString& path) -> bool {
  if (picture.isNull()) {
    std::cerr << "Nothing to see in " << path.toStdString() << "\n";
    return false;
  }
  return picture.save(path);
}

auto photograph(Studio& studio, const Figure& figure, const QDir& output) -> bool {
  Frame frame{.left = 260, .right = 260, .above = 420, .below = 160};
  if (const int wide = figure.plan.value("wide").toInt(); wide > 0) {
    const auto fitted =
        fit(studio, figure, wide, figure.plan.value("tall").toInt(wide));
    if (!fitted) {
      return false;
    }
    frame = *fitted;
  } else if (const double scale = figure.plan.value("scale").toDouble(1.0);
             scale > 0.0) {
    frame.pixels_per_metre *= static_cast<float>(scale);
  }
  const auto shot = studio.shoot(figure, frame, k_samples);
  if (!shot) {
    return false;
  }
  const QString path = output.filePath(figure.name);
  QDir().mkpath(QFileInfo(path).path());
  if (is_sign(figure.name)) {
    return save(Miniatures::finish_sign(*shot), path + QStringLiteral(".png"));
  }
  const auto pair = Miniatures::finish_pair(*shot, figure.plan.value("broken").toInt());
  return save(pair.painted, path + QStringLiteral(".png")) &&
         (figure.plan.value("always_painted").toBool() ||
          save(pair.bare, path + QStringLiteral("_bare.png")));
}

auto short_name(NationID nation) -> QString {
  return nation == NationID::Carthage ? QStringLiteral("carthage")
                                      : QStringLiteral("rome");
}

// One entry of the list is a picture for each nation, or for each count of its goods.
auto read_figures(const QString& path) -> QList<Figure> {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QList<Figure> figures;
  const auto root = QJsonDocument::fromJson(file.readAll()).object();
  for (const auto& value : root.value("figures").toArray()) {
    const auto plan = value.toObject();
    const QString name = plan.value("name").toString();
    if (is_sign(name)) {
      figures.push_back(
          {.name = name, .plan = plan, .goods = plan.value("pieces").toInt()});
      continue;
    }
    if (plan.contains("goods")) {
      for (int count = 1; count <= Miniatures::k_most_goods; ++count) {
        figures.push_back({.name = QStringLiteral("%1_%2").arg(name).arg(count),
                           .plan = plan,
                           .goods = count});
      }
      continue;
    }
    for (const auto nation : {NationID::RomanRepublic, NationID::Carthage}) {
      const QString only = plan.value("only").toString();
      if (only.isEmpty() || only == short_name(nation)) {
        figures.push_back({.name = name + QLatin1Char('_') + short_name(nation),
                           .nation = nation,
                           .plan = plan});
      }
    }
  }
  return figures;
}

} // namespace

auto main(int argc, char** argv) -> int {
  Game::Session::SessionContext session;
  const Game::Session::ScopedSession active_session(session);

  QSurfaceFormat format;
  constexpr auto gl_version = Render::GL::ContextRequirements::preferred;
  format.setVersion(gl_version.major, gl_version.minor);
  format.setProfile(QSurfaceFormat::CoreProfile);
  format.setDepthBufferSize(24);
  format.setStencilBufferSize(8);
  QSurfaceFormat::setDefaultFormat(format);
  const QGuiApplication app(argc, argv);

  const auto arguments = QCoreApplication::arguments();
  if (arguments.size() < 3) {
    std::cerr
        << "Usage: miniatures FIGURES.json OUTPUT_DIRECTORY [PART_OF_A_NAME]...\n";
    return 2;
  }
  const auto wanted = arguments.mid(3);
  Game::Systems::initialize_default_content(session.nations());
  Render::GraphicsSettings::instance().set_quality(Render::GraphicsQuality::Ultra);
  // Glow and shade would carry the board behind a figure into its edges.
  Render::GraphicsSettings::instance().set_post_process_override(false);

  Studio studio(session);
  if (!studio.open()) {
    std::cerr << "Cannot start the renderer\n";
    return 3;
  }
  int taken = 0;
  int failed = 0;
  for (const auto& figure : read_figures(arguments[1])) {
    const bool chosen =
        wanted.isEmpty() || std::ranges::any_of(wanted, [&figure](const QString& part) {
          return figure.name.contains(part);
        });
    if (!chosen) {
      continue;
    }
    ++(photograph(studio, figure, QDir(arguments[2])) ? taken : failed);
  }
  std::cout << taken << " pictures, " << failed << " failed\n";
  return failed == 0 && taken > 0 ? 0 : 1;
}
