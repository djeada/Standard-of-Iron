#include "promo_runner.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPainter>
#include <QPen>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "app/world/world_feedback_events.h"
#include "arena_audio_recorder.h"
#include "arena_casting.h"
#include "arena_scenario.h"
#include "arena_typography.h"
#include "arena_viewport.h"
#include "game/audio/audio_system.h"
#include "game/audio/cue_trace.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/visuals/team_colors.h"
#include "promo_camera_export.h"
#include "promo_casting_overlay.h"
#include "promo_rpg_hud.h"
#include "render/creature/humanoid/runtime/runtime_stats.h"
#include "render/frame/graphics_settings.h"
#include "video_encoder.h"

namespace Arena::Promo {
namespace {

constexpr float k_scenario_tail_seconds = 2.0F;
constexpr int k_pass_watchdog_ms = 1'800'000;
constexpr float k_pass_watchdog_scale = 10.0F;
constexpr float k_fast_forward_margin_seconds = 3.0F;
constexpr int k_pass_warmup_frames = 3;

constexpr double k_card_dissolve_seconds = 0.55;
constexpr int k_first_frame_min_peak = 8;
constexpr int k_max_black_frames_skipped = 45;

auto format_clock(float seconds) -> QString {
  const int total = std::max(0, static_cast<int>(std::lround(seconds)));
  return QStringLiteral("%1:%2")
      .arg(total / 60)
      .arg(total % 60, 2, 10, QLatin1Char('0'));
}

auto side_display_name(QString label) -> QString {
  return label.replace(QLatin1Char('_'), QLatin1Char(' ')).toUpper();
}

auto census_display(const QString& census) -> QString {
  QStringList parts;
  for (const QString& entry : census.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
    const qsizetype split = entry.lastIndexOf(QLatin1Char('x'));
    if (split <= 0) {
      parts.push_back(entry.toUpper());
      continue;
    }
    parts.push_back(QStringLiteral("%1 × %2").arg(
        entry.mid(split + 1),
        entry.left(split).replace(QLatin1Char('_'), QLatin1Char(' ')).toUpper()));
  }
  return parts.join(QStringLiteral("   "));
}

auto card_font(double ui, double pixels) -> QFont {
  QFont font = Arena::Typography::small_label(1.0);
  font.setPixelSize(static_cast<int>(std::lround(pixels * ui)));
  return font;
}

auto paint_matchup_card(const Spec& spec,
                        const Arena::ArenaScenarioReport* report) -> QImage {
  QImage card(spec.width, spec.height, QImage::Format_RGB32);
  card.fill(QColor(11, 10, 8));

  const double width = card.width();
  const double height = card.height();
  const double ui = std::clamp(width / 1080.0, 0.4, 2.4);

  const QColor parchment(238, 232, 218);
  const QColor faded(168, 158, 138);
  const QColor gold(214, 186, 116);
  const QColor blood(206, 74, 56);

  QPainter painter(&card);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);

  constexpr int k_text_flags = Qt::AlignHCenter | Qt::AlignVCenter;
  const auto text =
      [&](double y, double pixels, const QColor& color, const QString& value) {
        const QRectF box(width * 0.06, y, width * 0.88, pixels * ui * 1.6);
        QFont font = card_font(ui, pixels);
        for (int attempt = 0; attempt < 8; ++attempt) {
          painter.setFont(font);
          const double drawn = painter.boundingRect(box, k_text_flags, value).width();
          if (drawn <= box.width() || drawn <= 0.0) {
            break;
          }
          const int shrunk = std::max(
              8,
              static_cast<int>(std::floor(font.pixelSize() * (box.width() / drawn))));
          if (shrunk >= font.pixelSize()) {
            break;
          }
          font.setPixelSize(shrunk);
        }
        painter.setFont(font);
        painter.setPen(color);
        painter.drawText(box, k_text_flags, value);
        return y + (pixels * ui * 1.6);
      };

  const bool tracked_sides =
      report != nullptr && report->battle.tracked && report->battle.sides.size() >= 2U;

  constexpr double k_heading_block = 41.6 + 10.0 + 89.6 + 20.0;
  constexpr double k_verdict_block = 99.2 + 6.0 + 38.4 + 46.0;
  constexpr double k_side_block = 54.4 + 6.0 + 44.8 + 2.0 + 30.4 + 10.0 + 18.0 + 52.0;
  const double content =
      (k_heading_block + k_verdict_block + (tracked_sides ? 2.0 * k_side_block : 0.0)) *
      ui;

  double y = std::max(height * 0.10, (height - content) * 0.5);
  y = text(y, 26.0, faded, spec.title);
  y += 10.0 * ui;
  y = text(y, 56.0, parchment, QStringLiteral("BATTLE REPORT"));
  y += 20.0 * ui;

  const bool tracked = tracked_sides;

  QString verdict = QStringLiteral("NO CONTEST");
  QColor verdict_color = faded;
  QString clock_line;
  if (tracked) {
    const auto& battle = report->battle;
    if (battle.decided && !battle.victor_label.isEmpty()) {
      verdict = QStringLiteral("%1 WIN").arg(side_display_name(battle.victor_label));
      verdict_color = gold;
      clock_line =
          QStringLiteral("DECIDED AT %1").arg(format_clock(battle.decided_at_seconds));
    } else if (battle.decided) {
      verdict = QStringLiteral("BOTH SIDES FELL");
      verdict_color = blood;
      clock_line =
          QStringLiteral("DECIDED AT %1").arg(format_clock(battle.decided_at_seconds));
    } else {
      const auto& first = battle.sides[0];
      const auto& second = battle.sides[1];
      const auto& ahead = first.living_units >= second.living_units ? first : second;
      verdict = first.living_units == second.living_units
                    ? QStringLiteral("STILL LEVEL")
                    : QStringLiteral("%1 AHEAD").arg(side_display_name(ahead.label));
      clock_line = QStringLiteral("NO DECISION AFTER %1")
                       .arg(format_clock(report->elapsed_seconds));
    }
  }
  y = text(y, 62.0, verdict_color, verdict);
  if (!clock_line.isEmpty()) {
    y += 6.0 * ui;
    y = text(y, 24.0, faded, clock_line);
  }
  y += 46.0 * ui;

  if (!tracked) {
    return card;
  }

  for (std::size_t index = 0;
       index < std::min<std::size_t>(2U, report->battle.sides.size());
       ++index) {
    const auto& side = report->battle.sides[index];
    const int started = std::max(side.peak_units, side.living_units);
    const QVector3D team = Game::Visuals::team_colorForOwner(side.owner_id);
    const QColor team_color(static_cast<int>(std::lround(team.x() * 255.0F)),
                            static_cast<int>(std::lround(team.y() * 255.0F)),
                            static_cast<int>(std::lround(team.z() * 255.0F)));

    const int men_started = std::max(side.peak_soldiers, side.living_soldiers);
    const bool have_men = men_started > 0;

    y = text(y, 34.0, parchment, side_display_name(side.label));
    y += 6.0 * ui;
    y = text(y,
             28.0,
             side.living_units > 0 ? gold : blood,
             side.living_units <= 0 ? QStringLiteral("WIPED OUT")
             : have_men             ? QStringLiteral("%1 OF %2 MEN LEFT STANDING")
                              .arg(side.living_soldiers)
                              .arg(men_started)
                        : QStringLiteral("%1 OF %2 LEFT STANDING")
                              .arg(side.living_units)
                              .arg(started));
    if (have_men) {
      y += 2.0 * ui;
      y = text(y,
               19.0,
               faded,
               QStringLiteral("%1 OF %2 UNITS").arg(side.living_units).arg(started));
    }

    const double bar_height = 18.0 * ui;
    const QRectF track(width * 0.14, y + (10.0 * ui), width * 0.72, bar_height);
    const double share = have_men ? static_cast<double>(side.living_soldiers) /
                                        static_cast<double>(men_started)
                         : started > 0 ? static_cast<double>(side.living_units) /
                                             static_cast<double>(started)
                                       : 0.0;
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(46, 42, 36));
    painter.drawRect(track);
    painter.setBrush(team_color);
    painter.drawRect(
        QRectF(track.left(), track.top(), track.width() * share, track.height()));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(0, 0, 0, 150), std::max(1.0, 2.0 * ui)));
    painter.drawRect(track);

    y = track.bottom() + (52.0 * ui);
  }

  return card;
}

auto paint_report_card(const Spec& spec,
                       const Arena::ArenaScenarioReport* report) -> QImage {
  QImage card(spec.width, spec.height, QImage::Format_RGB32);
  card.fill(QColor(11, 10, 8));

  const double width = card.width();
  const double height = card.height();
  const double ui = std::clamp(height / 1080.0, 0.4, 2.4);

  const QColor parchment(238, 232, 218);
  const QColor faded(168, 158, 138);
  const QColor gold(214, 186, 116);
  const QColor blood(206, 74, 56);
  const QColor laurel(122, 178, 112);

  QPainter painter(&card);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);

  const auto line = [&](double y, const QColor& color) {
    painter.setPen(QPen(color, std::max(1.0, 2.0 * ui)));
    painter.drawLine(QPointF(width * 0.14, y), QPointF(width * 0.86, y));
  };
  const auto text = [&](double y,
                        double pixels,
                        const QColor& color,
                        const QString& value,
                        double left = 0.0,
                        double right = 1.0) {
    painter.setFont(card_font(ui, pixels));
    painter.setPen(color);
    painter.drawText(QRectF(width * left, y, width * (right - left), pixels * ui * 1.6),
                     Qt::AlignHCenter | Qt::AlignVCenter,
                     value);
    return y + (pixels * ui * 1.6);
  };

  double y = height * 0.16;
  y = text(y, 20.0, faded, spec.title);
  y += 6.0 * ui;
  y = text(y, 46.0, parchment, QStringLiteral("BATTLE REPORT"));
  y += 14.0 * ui;
  line(y, QColor(gold.red(), gold.green(), gold.blue(), 140));
  y += 26.0 * ui;

  const bool tracked =
      report != nullptr && report->battle.tracked && !report->battle.sides.empty();

  QString verdict = QStringLiteral("SCENARIO COMPLETE");
  QString clock_line;
  QColor verdict_color = parchment;
  if (tracked) {
    const auto& battle = report->battle;
    if (battle.decided && !battle.victor_label.isEmpty()) {
      verdict = QStringLiteral("%1 WINS").arg(side_display_name(battle.victor_label));
      verdict_color = gold;
      clock_line =
          QStringLiteral("DECIDED AT %1").arg(format_clock(battle.decided_at_seconds));
    } else if (battle.decided) {
      verdict = QStringLiteral("MUTUAL DESTRUCTION");
      verdict_color = blood;
      clock_line =
          QStringLiteral("DECIDED AT %1").arg(format_clock(battle.decided_at_seconds));
    } else {
      verdict = QStringLiteral("STALEMATE");
      clock_line = QStringLiteral("NO DECISION AFTER %1")
                       .arg(format_clock(report->elapsed_seconds));
    }
  }
  y = text(y, 52.0, verdict_color, verdict);
  if (!clock_line.isEmpty()) {
    y += 4.0 * ui;
    y = text(y, 20.0, faded, clock_line);
  }
  y += 24.0 * ui;

  if (!tracked) {
    return card;
  }

  const std::size_t columns = std::min<std::size_t>(report->battle.sides.size(), 2U);
  const double column_top = y;
  double column_bottom = y;
  for (std::size_t index = 0; index < columns; ++index) {
    const auto& side = report->battle.sides[index];
    const double left = index == 0 ? 0.10 : 0.52;
    const double right = index == 0 ? 0.48 : 0.90;

    double row = column_top;
    row = text(row, 30.0, parchment, side_display_name(side.label), left, right);
    row += 4.0 * ui;
    const QString doctrine =
        QStringLiteral("%1 · %2").arg(side.strategy.toUpper(), side.posture.toUpper());
    row = text(row, 17.0, gold, doctrine.trimmed(), left, right);
    row += 14.0 * ui;
    row = text(row,
               19.0,
               parchment,
               QStringLiteral("UNITS RAISED %1  ·  PEAK ARMY %2")
                   .arg(side.units_produced)
                   .arg(side.peak_units),
               left,
               right);
    row = text(row,
               19.0,
               parchment,
               QStringLiteral("BUILDINGS RAISED %1").arg(side.buildings_constructed),
               left,
               right);
    if (!side.building_census.isEmpty()) {
      painter.setFont(card_font(ui, 14.0));
      painter.setPen(faded);
      const QRectF census_rect(
          width * left, row, width * (right - left), 14.0 * ui * 4.0);
      const int census_flags = Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap;
      const QString census = census_display(side.building_census);
      painter.drawText(census_rect, census_flags, census);
      row +=
          painter.boundingRect(census_rect, census_flags, census).height() + (6.0 * ui);
    }
    row += 10.0 * ui;
    row = text(row,
               19.0,
               parchment,
               QStringLiteral("STANDING %1 UNITS  ·  %2 BUILDINGS")
                   .arg(side.living_units)
                   .arg(side.living_buildings),
               left,
               right);
    row = text(row,
               19.0,
               parchment,
               QStringLiteral("TIME ON THE ATTACK %1")
                   .arg(format_clock(side.seconds_attacking)),
               left,
               right);
    row += 12.0 * ui;
    if (side.eliminated_at >= 0.0F) {
      row = text(row,
                 21.0,
                 blood,
                 QStringLiteral("FELL AT %1").arg(format_clock(side.eliminated_at)),
                 left,
                 right);
    } else {
      row = text(row, 21.0, laurel, QStringLiteral("STANDS AT THE END"), left, right);
    }
    column_bottom = std::max(column_bottom, row);
  }

  painter.setPen(QPen(QColor(faded.red(), faded.green(), faded.blue(), 90),
                      std::max(1.0, 2.0 * ui)));
  painter.drawLine(QPointF(width * 0.5, column_top + (6.0 * ui)),
                   QPointF(width * 0.5, column_bottom));

  line(column_bottom + (26.0 * ui), QColor(gold.red(), gold.green(), gold.blue(), 140));
  return card;
}

auto brightest_sample(const QImage& frame) -> int {
  if (frame.isNull()) {
    return 0;
  }
  const QImage probe =
      frame.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::FastTransformation)
          .convertToFormat(QImage::Format_Grayscale8);
  int peak = 0;
  for (int y = 0; y < probe.height(); ++y) {
    const uchar* line = probe.constScanLine(y);
    for (int x = 0; x < probe.width(); ++x) {
      peak = std::max(peak, int(line[x]));
    }
  }
  return peak;
}

struct FocusTrack {
  QVector3D smoothed;
  QVector3D last_raw;
  QVector3D raw_velocity;
  QVector3D velocity;
  bool valid{false};

  float pair_yaw{0.0F};
  float pair_yaw_rate{0.0F};
  bool pair_yaw_valid{false};
};

struct ShotResult {
  QString name;
  QString scenario;
  QString clip_path;
  QString poster_path;
  int frames{0};
  float scene_duration{0.0F};
  float clip_duration{0.0F};

  int edge_frames{0};
  float worst_edge_extent{0.0F};

  QString camera_path;
  QString terrain_path;

  struct Variant {
    QString name;
    int width{0};
    int height{0};
    QString clip_path;
    QString camera_path;
    QString poster_path;
    int frames{0};
  };
  std::vector<Variant> variants;
};

auto clip_base(std::size_t shot_index, const QString& shot_name) -> QString {
  return QStringLiteral("%1_%2")
      .arg(shot_index + 1U, 2, 10, QLatin1Char('0'))
      .arg(shot_name);
}

auto terrain_file_name(const QString& scenario, int seed) -> QString {
  return QStringLiteral("terrain_%1_%2.json").arg(scenario).arg(seed);
}

auto with_size(const Spec& spec, int width, int height) -> Spec {
  Spec sized = spec;
  sized.width = width;
  sized.height = height;
  return sized;
}

auto dissolve_card(const QImage& card,
                   const std::optional<QImage>& from,
                   int written,
                   int dissolve_frames) -> QImage {
  if (!from.has_value() || written >= dissolve_frames || from->size() != card.size()) {
    return card;
  }
  const double linear =
      static_cast<double>(written + 1) / static_cast<double>(dissolve_frames);
  const double eased = linear * linear * (3.0 - 2.0 * linear);
  QImage composed = *from;
  if (composed.format() != QImage::Format_RGB32 &&
      composed.format() != QImage::Format_ARGB32) {
    composed = composed.convertToFormat(QImage::Format_RGB32);
  }
  QPainter painter(&composed);
  painter.setOpacity(eased);
  painter.drawImage(0, 0, card);
  return composed;
}

struct MatchTimeline {
  QString scenario;
  int seed{0};
  float elapsed_seconds{0.0F};
  bool tracked{false};
  bool decided{false};
  QString victor;
  float decided_at{-1.0F};
  std::vector<std::pair<QString, float>> events;
  std::vector<Arena::ArenaBattleSideResult> sides;

  [[nodiscard]] auto event_time(const QString& key) const -> std::optional<float> {
    for (const auto& [name, at] : events) {
      if (name == key) {
        return at;
      }
    }
    return std::nullopt;
  }

  void note(const QString& key, float at) {
    if (!event_time(key).has_value()) {
      events.emplace_back(key, at);
    }
  }
};

constexpr float k_contact_radius = 14.0F;

class Recorder {
public:
  Recorder(ArenaViewport& viewport, const Spec& spec, RunOptions options)
      : m_viewport(viewport)
      , m_spec(spec)
      , m_options(std::move(options))
      , m_passes(plan_passes(spec))
      , m_results(spec.shots.size()) {}

  [[nodiscard]] auto wants_precheck() const -> bool {
    return m_options.force_precheck || m_options.precheck_only ||
           m_spec.require_decision || uses_start_events(m_spec);
  }

  auto start(QString* error) -> bool {
    if (!VideoEncoder::ffmpeg_available()) {
      if (error != nullptr) {
        *error = QStringLiteral("ffmpeg is required for --promo-spec but was not "
                                "found on PATH");
      }
      return false;
    }
    if (!QDir().mkpath(m_options.output_directory)) {
      if (error != nullptr) {
        *error = QStringLiteral("could not create promo output directory %1")
                     .arg(m_options.output_directory);
      }
      return false;
    }

    m_viewport.set_promo_mode(true);

    if (std::any_of(m_spec.shots.begin(), m_spec.shots.end(), [](const Shot& shot) {
          return shot.rpg_hud;
        })) {
      RpgHud::select_software_scene_graph();
      m_rpg_hud = std::make_unique<RpgHud>();
      if (!m_rpg_hud->ready()) {
        if (error != nullptr) {
          *error = QStringLiteral("the RPG HUD overlay could not be loaded: %1")
                       .arg(m_rpg_hud->error());
        }
        return false;
      }

      m_rpg_hud_hits =
          Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent>(
              [this](const Engine::Core::CombatHitEvent& event) {
                if (!m_shot_active || !current_shot().rpg_hud ||
                    m_viewport.world() == nullptr ||
                    m_viewport.rpg_commander_id() == 0 ||
                    event.attacker_id != m_viewport.rpg_commander_id()) {
                  return;
                }
                if (auto tick = App::Core::combat_feedback_tick(
                        *m_viewport.world(), event, App::Core::FeedbackStyle::Struck)) {
                  m_rpg_hud->push_feedback(*tick);
                }
              });
    }

    if (!m_viewport.has_graphics_quality_override()) {
      m_viewport.set_graphics_quality_override(Render::GraphicsQuality::Ultra);
    }
    if (qEnvironmentVariableIsEmpty("SOI_PROMO_ALLOW_LOW_QUALITY")) {
      if (m_viewport.graphics_quality_override() != Render::GraphicsQuality::Ultra) {
        if (error != nullptr) {
          *error =
              QStringLiteral("promo capture renders at Ultra only; drop "
                             "--graphics-quality or set SOI_PROMO_ALLOW_LOW_QUALITY");
        }
        return false;
      }
      m_viewport.makeCurrent();
      const auto* context = QOpenGLContext::currentContext();
      const auto* name = context != nullptr
                             ? reinterpret_cast<const char*>(
                                   context->functions()->glGetString(GL_RENDERER))
                             : nullptr;
      const QString renderer = name != nullptr ? QString::fromLatin1(name) : QString();
      if (renderer.isEmpty() ||
          renderer.contains(QStringLiteral("llvmpipe"), Qt::CaseInsensitive) ||
          renderer.contains(QStringLiteral("softpipe"), Qt::CaseInsensitive) ||
          renderer.contains(QStringLiteral("software"), Qt::CaseInsensitive)) {
        if (error != nullptr) {
          *error =
              QStringLiteral("promo capture needs a hardware GPU, got '%1'; run on "
                             "the real display, or set SOI_PROMO_ALLOW_LOW_QUALITY")
                  .arg(renderer.isEmpty() ? QStringLiteral("no GL context") : renderer);
        }
        return false;
      }
      qInfo().noquote() << QStringLiteral("Promo capture on %1 at Ultra").arg(renderer);
    }

    m_viewport.set_capture_resolution(m_spec.width * m_spec.supersample,
                                      m_spec.height * m_spec.supersample);
    m_viewport.set_capture_sink([this](const QImage& frame) { on_frame(frame); });
    m_viewport.set_frame_hook([this](float scenario_time) { on_tick(scenario_time); });
    if (wants_precheck()) {
      for (const Shot& shot : m_spec.shots) {
        const auto key = std::make_pair(shot.scenario, shot.seed);
        if (std::find(m_precheck_targets.begin(), m_precheck_targets.end(), key) ==
            m_precheck_targets.end()) {
          m_precheck_targets.push_back(key);
        }
      }
      QTimer::singleShot(250, [this]() { begin_next_precheck(); });
    } else {
      QTimer::singleShot(250, [this]() { begin_next_pass(); });
    }
    return true;
  }

private:
  [[nodiscard]] auto current_shot() const -> const Shot& {
    return m_spec.shots[m_passes[m_pass_index].shots[m_slot_index]];
  }

  [[nodiscard]] auto current_shot_index() const -> std::size_t {
    return m_passes[m_pass_index].shots[m_slot_index];
  }

  void begin_next_precheck() {
    if (m_precheck_index >= m_precheck_targets.size()) {
      finish_precheck();
      return;
    }
    const auto& [scenario_id, seed] = m_precheck_targets[m_precheck_index];
    const auto* definition = Arena::Scenarios::find_definition(scenario_id);
    if (definition == nullptr) {
      qCritical().noquote()
          << QStringLiteral("Promo spec names unknown scenario '%1'").arg(scenario_id);
      m_failed = true;
      ++m_precheck_index;
      QTimer::singleShot(0, [this]() { begin_next_precheck(); });
      return;
    }
    // An invalid scenario never starts, and its shots would film an empty field.
    if (auto const errors = Arena::validate_scenario(*definition); !errors.empty()) {
      qCritical().noquote()
          << QStringLiteral("Promo scenario '%1' is invalid: %2 -- %3")
                 .arg(scenario_id, errors.front().field, errors.front().message);
      QCoreApplication::exit(2);
      return;
    }

    m_timelines.push_back(MatchTimeline{});
    m_timelines.back().scenario = scenario_id;
    m_timelines.back().seed = seed;
    m_precheck_peak_buildings.clear();
    m_precheck_active = true;
    m_precheck_frames = 0;
    m_viewport.set_terrain_seed(seed);
    m_viewport.set_batch_fixed_step(idle_step());
    m_viewport.set_capture_active(false);
    m_viewport.clear_cinematic_view();
    m_viewport.set_scenario_duration_override(definition->duration_seconds);
    m_viewport.load_scenario(scenario_id);
    m_viewport.set_batch_render_suppressed(true);

    qInfo().noquote() << QStringLiteral("Promo dry run %1/%2: %3 (seed %4), up to %5 s "
                                        "of match")
                             .arg(m_precheck_index + 1U)
                             .arg(m_precheck_targets.size())
                             .arg(scenario_id)
                             .arg(seed)
                             .arg(
                                 QString::number(definition->duration_seconds, 'f', 0));

    const std::size_t guarded = m_precheck_index;
    const int watchdog_ms = std::max(k_pass_watchdog_ms,
                                     static_cast<int>(definition->duration_seconds *
                                                      1000.0F * k_pass_watchdog_scale));
    QTimer::singleShot(watchdog_ms, [this, guarded]() {
      if (m_precheck_active && m_precheck_index == guarded) {
        qCritical().noquote() << QStringLiteral("Promo dry run of '%1' exceeded its "
                                                "watchdog")
                                     .arg(m_precheck_targets[guarded].first);
        m_failed = true;
        end_precheck();
      }
    });
  }

  void tick_precheck(float scenario_time) {
    ++m_precheck_frames;
    if (m_precheck_frames <= k_pass_warmup_frames) {
      return;
    }
    MatchTimeline& timeline = m_timelines.back();
    const auto snapshot = m_viewport.casting_snapshot();
    if (snapshot.valid) {
      for (const auto& side : snapshot.sides) {
        const auto& census = side.census;
        if (census.wave_committed && census.wave_size > 0) {
          timeline.note(QLatin1String(k_event_first_wave), scenario_time);
          timeline.note(QStringLiteral("%1:%2").arg(QLatin1String(k_event_first_wave),
                                                    census.label),
                        scenario_time);
        }
        int& peak = m_precheck_peak_buildings[census.owner_id];
        if (census.living_buildings < peak) {
          timeline.note(QLatin1String(k_event_first_building_lost), scenario_time);
          timeline.note(QStringLiteral("%1:%2").arg(
                            QLatin1String(k_event_first_building_lost), census.label),
                        scenario_time);
        }
        peak = std::max(peak, census.living_buildings);
      }
    }
    if (m_viewport.scenario_battle_center(0, k_contact_radius).has_value()) {
      timeline.note(QLatin1String(k_event_first_contact), scenario_time);
    }
    if (m_viewport.active_scenario_finished()) {
      end_precheck();
    }
  }

  void end_precheck() {
    if (!m_precheck_active) {
      return;
    }
    m_precheck_active = false;
    MatchTimeline& timeline = m_timelines.back();
    if (const auto* report = m_viewport.active_scenario_report(); report != nullptr) {
      timeline.elapsed_seconds = report->elapsed_seconds;
      timeline.tracked = report->battle.tracked;
      timeline.decided = report->battle.decided;
      timeline.victor = report->battle.victor_label;
      timeline.decided_at = report->battle.decided_at_seconds;
      timeline.sides = report->battle.sides;
      if (timeline.decided) {
        timeline.note(QLatin1String(k_event_decision), timeline.decided_at);
      }
      for (const auto& event : report->events) {
        timeline.note(event.name, event.time_seconds);
      }
    }
    std::stable_sort(
        timeline.events.begin(),
        timeline.events.end(),
        [](const auto& lhs, const auto& rhs) { return lhs.second < rhs.second; });

    qInfo().noquote() << QStringLiteral("  %1 after %2 s: %3")
                             .arg(timeline.scenario)
                             .arg(QString::number(timeline.elapsed_seconds, 'f', 1))
                             .arg(timeline.decided
                                      ? QStringLiteral("%1 wins at %2 s")
                                            .arg(side_display_name(timeline.victor))
                                            .arg(QString::number(
                                                timeline.decided_at, 'f', 1))
                                      : QStringLiteral("no decision"));
    for (const auto& [name, at] : timeline.events) {
      qInfo().noquote() << QStringLiteral("    %1 s  %2")
                               .arg(QString::number(at, 'f', 1), 7)
                               .arg(name);
    }
    for (const auto& side : timeline.sides) {
      qInfo().noquote() << QStringLiteral("    %1: %2 units raised, peak army %3, %4 "
                                          "buildings raised, %5 s on the attack%6")
                               .arg(side_display_name(side.label))
                               .arg(side.units_produced)
                               .arg(side.peak_units)
                               .arg(side.buildings_constructed)
                               .arg(QString::number(side.seconds_attacking, 'f', 0))
                               .arg(side.eliminated_at >= 0.0F
                                        ? QStringLiteral(", fell at %1 s")
                                              .arg(QString::number(
                                                  side.eliminated_at, 'f', 0))
                                        : QString{});
    }

    m_viewport.set_batch_render_suppressed(false);
    ++m_precheck_index;
    QTimer::singleShot(0, [this]() { begin_next_precheck(); });
  }

  [[nodiscard]] auto timeline_for(const QString& scenario,
                                  int seed) const -> const MatchTimeline* {
    for (const MatchTimeline& timeline : m_timelines) {
      if (timeline.scenario == scenario && timeline.seed == seed) {
        return &timeline;
      }
    }
    return nullptr;
  }

  [[nodiscard]] auto resolve_from_timelines() -> bool {
    bool ok = true;
    for (Shot& shot : m_spec.shots) {
      if (!shot.start_on.has_value()) {
        continue;
      }
      const MatchTimeline* timeline = timeline_for(shot.scenario, shot.seed);
      const QString key =
          shot.start_on->side.isEmpty()
              ? shot.start_on->event
              : QStringLiteral("%1:%2").arg(shot.start_on->event, shot.start_on->side);
      const auto at = timeline != nullptr ? timeline->event_time(key) : std::nullopt;
      if (!at.has_value()) {
        qCritical().noquote()
            << QStringLiteral("Promo shot '%1' starts on '%2', which never happened in "
                              "the dry run of %3")
                   .arg(shot.name, key, shot.scenario);
        ok = false;
        continue;
      }
      shot.start_seconds = std::max(0.0F, *at + shot.start_on->offset_seconds);
      qInfo().noquote() << QStringLiteral("  shot %1 starts at %2 s (%3 %4 s)")
                               .arg(shot.name)
                               .arg(QString::number(shot.start_seconds, 'f', 1))
                               .arg(key)
                               .arg(QString::number(
                                   shot.start_on->offset_seconds, 'f', 1));
    }
    if (m_spec.require_decision) {
      for (const MatchTimeline& timeline : m_timelines) {
        if (timeline.tracked && !timeline.decided) {
          qCritical().noquote()
              << QStringLiteral("Promo spec requires a decision, but %1 (seed %2) ran "
                                "%3 s without one; not recording a stalemate")
                     .arg(timeline.scenario)
                     .arg(timeline.seed)
                     .arg(QString::number(timeline.elapsed_seconds, 'f', 0));
          ok = false;
        }
      }
    }
    return ok;
  }

  void write_timelines() const {
    QJsonArray matches;
    for (const MatchTimeline& timeline : m_timelines) {
      QJsonArray events;
      for (const auto& [name, at] : timeline.events) {
        events.append(QJsonObject{{QStringLiteral("event"), name},
                                  {QStringLiteral("at"), static_cast<double>(at)}});
      }
      QJsonArray sides;
      for (const auto& side : timeline.sides) {
        sides.append(QJsonObject{
            {QStringLiteral("label"), side.label},
            {QStringLiteral("owner_id"), side.owner_id},
            {QStringLiteral("units_produced"), side.units_produced},
            {QStringLiteral("peak_units"), side.peak_units},
            {QStringLiteral("peak_soldiers"), side.peak_soldiers},
            {QStringLiteral("buildings_constructed"), side.buildings_constructed},
            {QStringLiteral("peak_buildings"), side.peak_buildings},
            {QStringLiteral("living_units"), side.living_units},
            {QStringLiteral("living_buildings"), side.living_buildings},
            {QStringLiteral("seconds_attacking"),
             static_cast<double>(side.seconds_attacking)},
            {QStringLiteral("eliminated_at"), static_cast<double>(side.eliminated_at)},
            {QStringLiteral("strategy"), side.strategy},
            {QStringLiteral("posture"), side.posture}});
      }
      matches.append(QJsonObject{
          {QStringLiteral("scenario"), timeline.scenario},
          {QStringLiteral("seed"), timeline.seed},
          {QStringLiteral("elapsed_seconds"),
           static_cast<double>(timeline.elapsed_seconds)},
          {QStringLiteral("decided"), timeline.decided},
          {QStringLiteral("victor"), timeline.victor},
          {QStringLiteral("decided_at"), static_cast<double>(timeline.decided_at)},
          {QStringLiteral("events"), events},
          {QStringLiteral("sides"), sides}});
    }
    QFile file(
        QDir(m_options.output_directory).filePath(QStringLiteral("timeline.json")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      file.write(QJsonDocument(QJsonObject{{QStringLiteral("id"), m_spec.id},
                                           {QStringLiteral("matches"), matches}})
                     .toJson(QJsonDocument::Indented));
    }
  }

  void finish_precheck() {
    write_timelines();
    if (!resolve_from_timelines()) {
      m_failed = true;
      finish_run();
      return;
    }
    if (m_options.precheck_only) {
      qInfo().noquote() << QStringLiteral("Promo dry run complete; timeline in %1")
                               .arg(QDir(m_options.output_directory).absolutePath());
      finish_run();
      return;
    }
    m_passes = plan_passes(m_spec);
    m_pass_index = 0;
    begin_next_pass();
  }

  void begin_next_pass() {
    if (m_pass_index >= m_passes.size()) {
      finish_run();
      return;
    }
    const CapturePass& pass = m_passes[m_pass_index];
    if (Arena::Scenarios::find_definition(pass.scenario) == nullptr) {
      qCritical().noquote() << QStringLiteral("Promo pass names unknown scenario '%1'")
                                   .arg(pass.scenario);
      m_failed = true;
      ++m_pass_index;
      QTimer::singleShot(0, [this]() { begin_next_pass(); });
      return;
    }

    float last_end = 0.0F;
    for (std::size_t index : pass.shots) {
      const Shot& shot = m_spec.shots[index];
      last_end = std::max(last_end, shot.start_seconds + shot.duration_seconds);
    }

    m_slot_index = 0;
    m_pass_active = true;
    m_pass_frames = 0;
    m_viewport.set_terrain_seed(pass.seed);
    m_viewport.set_batch_fixed_step(idle_step());
    m_viewport.set_batch_render_suppressed(false);
    m_viewport.set_scenario_duration_override(last_end + k_scenario_tail_seconds);
    m_viewport.set_capture_active(false);
    m_viewport.clear_cinematic_view();
    m_viewport.load_scenario(pass.scenario);
    if (m_spec.audio) {
      m_audio = std::make_unique<AudioRecorder>();
      if (!m_audio->start(m_viewport.world(),
                          m_viewport.session().nations(),
                          m_viewport.scenario_map_path(),
                          m_spec.record_music)) {
        qWarning().noquote() << QStringLiteral(
                                    "Promo pass over '%1' runs without audio")
                                    .arg(pass.scenario);
        m_audio.reset();
      } else if (m_spec.record_music) {
        m_audio->play_music_bed(m_spec.music_track, m_spec.music_volume);
      }
    }

    qInfo().noquote() << QStringLiteral("Promo pass %1/%2: %3, %4 shot(s) across "
                                        "%5 s of scenario")
                             .arg(m_pass_index + 1U)
                             .arg(m_passes.size())
                             .arg(pass.scenario)
                             .arg(pass.shots.size())
                             .arg(QString::number(last_end, 'f', 1));

    const std::size_t guarded_pass = m_pass_index;
    const int watchdog_ms =
        std::max(k_pass_watchdog_ms,
                 static_cast<int>(last_end * 1000.0F * k_pass_watchdog_scale));
    QTimer::singleShot(watchdog_ms, [this, guarded_pass]() {
      if (m_pass_active && m_pass_index == guarded_pass) {
        qCritical().noquote() << QStringLiteral("Promo pass over scenario '%1' "
                                                "exceeded its watchdog")
                                     .arg(m_passes[guarded_pass].scenario);
        m_failed = true;
        end_shot();
        end_pass();
      }
    });
    begin_shot();
  }

  [[nodiscard]] auto idle_step() const -> float {
    return 1.0F / static_cast<float>(m_spec.fps);
  }

  void begin_shot() {
    if (!m_pass_active) {
      return;
    }
    if (m_slot_index >= m_passes[m_pass_index].shots.size()) {
      end_pass();
      return;
    }
    const Shot& shot = current_shot();
    const QDir output(m_options.output_directory);
    const QString base = clip_base(current_shot_index(), shot.name);
    m_clip_path = output.filePath(base + QStringLiteral(".mp4"));
    QString encoder_error;
    m_encoder = std::make_unique<VideoEncoder>();
    if (!m_encoder->open(
            m_clip_path, m_spec.width, m_spec.height, m_spec.fps, &encoder_error)) {
      qCritical().noquote()
          << QStringLiteral("Promo shot '%1': %2").arg(shot.name, encoder_error);
      m_failed = true;
      m_encoder.reset();
      ++m_slot_index;
      begin_shot();
      return;
    }

    m_step_seconds = 1.0F / (static_cast<float>(m_spec.fps) * shot.slow_motion);
    m_target_frames = std::max(
        1, static_cast<int>(std::lround(shot.duration_seconds / m_step_seconds)));
    m_frames_written = 0;
    m_black_frames_skipped = 0;
    m_focus = {};
    m_logged_framing = false;
    m_shot_active = true;
    m_shot_armed = false;
    m_card_active = false;
    m_card_frames_written = 0;
    m_card_frames_target = 0;
    m_card_image.reset();
    m_last_frame.reset();
    m_edge_frames = 0;
    m_worst_edge_extent = 0.0F;
    m_floor_half_extent = 0.0F;
    if (const auto* definition = Arena::Scenarios::find_definition(shot.scenario);
        definition != nullptr) {
      m_floor_half_extent = definition->arena_floor_half_extent;
    }
    m_viewport.set_batch_fixed_step(idle_step());
    m_viewport.set_flame_card(shot.flame_card, shot.flame_speed, shot.flame_intensity);
    m_viewport.set_capture_stabilization(shot.gameplay_camera ? shot.stabilize_seconds
                                                              : 0.0F);
    m_viewport.set_capture_gameplay_ui(shot.gameplay_ui && !shot.flame_card,
                                       shot.gameplay_ui_all_owners);
    m_viewport.set_cinematic_lens(
        shot.near_plane, shot.ground_clearance, shot.street_level);
    m_viewport.set_promo_lighting(shot.lighting);
    open_tracks(shot, base);

    qInfo().noquote() << QStringLiteral("  shot %1: %2 (%3 frames at %4x%5, from "
                                        "%6 s)")
                             .arg(current_shot_index() + 1U)
                             .arg(shot.name)
                             .arg(m_target_frames)
                             .arg(m_spec.width)
                             .arg(m_spec.height)
                             .arg(QString::number(shot.start_seconds, 'f', 1));
  }

  [[nodiscard]] auto track_header(const Shot& shot,
                                  const QString& variant,
                                  const QString& clip,
                                  int width,
                                  int height) const -> TrackHeader {
    TrackHeader header;
    header.spec_id = m_spec.id;
    header.shot = shot.name;
    header.variant = variant;
    header.scenario = shot.scenario;
    header.seed = shot.seed;
    header.clip = clip;
    header.fps = m_spec.fps;
    header.width = width;
    header.height = height;
    header.supersample = m_spec.supersample;
    header.slow_motion = shot.slow_motion;
    header.start_seconds = shot.start_seconds;
    header.terrain = terrain_file_name(shot.scenario, shot.seed);
    if (const auto* definition = Arena::Scenarios::find_definition(shot.scenario);
        definition != nullptr && !shot.overlay_groups.none()) {
      for (const auto& group : definition->groups) {
        if (shot.overlay_groups.all || shot.overlay_groups.names.contains(group.name)) {
          header.groups.push_back(group.name);
        }
      }
    }
    return header;
  }

  void open_tracks(const Shot& shot, const QString& base) {
    const QDir output(m_options.output_directory);
    QString error;
    if (!m_track.open(output.filePath(base + QStringLiteral(".camera.jsonl")),
                      track_header(shot,
                                   QString{},
                                   base + QStringLiteral(".mp4"),
                                   m_spec.width,
                                   m_spec.height),
                      &error)) {
      qWarning().noquote()
          << QStringLiteral("Promo shot '%1': %2").arg(shot.name, error);
    }
    m_frame_groups.clear();
    m_primary_wrote_frame = false;

    m_variants.clear();
    std::vector<ArenaViewport::CaptureVariant> targets;
    for (const ShotVariant& variant : shot.variants) {
      auto recording = std::make_unique<VariantRecording>();
      recording->name = variant.name;
      recording->width = variant.width;
      recording->height = variant.height;
      const QString variant_base = QStringLiteral("%1.%2").arg(base, variant.name);
      recording->clip_path = output.filePath(variant_base + QStringLiteral(".mp4"));
      recording->camera_path =
          output.filePath(variant_base + QStringLiteral(".camera.jsonl"));
      recording->encoder = std::make_unique<VideoEncoder>();
      QString encoder_error;
      if (!recording->encoder->open(recording->clip_path,
                                    variant.width,
                                    variant.height,
                                    m_spec.fps,
                                    &encoder_error)) {
        qCritical().noquote() << QStringLiteral("Promo shot '%1' variant '%2': %3")
                                     .arg(shot.name, variant.name, encoder_error);
        m_failed = true;
        continue;
      }
      QString track_error;
      if (!recording->track.open(recording->camera_path,
                                 track_header(shot,
                                              variant.name,
                                              variant_base + QStringLiteral(".mp4"),
                                              variant.width,
                                              variant.height),
                                 &track_error)) {
        qWarning().noquote()
            << QStringLiteral("Promo shot '%1': %2").arg(shot.name, track_error);
      }
      const std::size_t slot = m_variants.size();
      ArenaViewport::CaptureVariant target;
      target.width = variant.width * m_spec.supersample;
      target.height = variant.height * m_spec.supersample;
      target.lens = m_viewport.cinematic_state();
      target.sink = [this, slot](const QImage& frame) {
        on_variant_frame(slot, frame);
      };
      targets.push_back(std::move(target));
      recording->spec_index = static_cast<std::size_t>(&variant - shot.variants.data());
      m_variants.push_back(std::move(recording));
      qInfo().noquote() << QStringLiteral("    + %1 variant at %2x%3")
                               .arg(variant.name)
                               .arg(variant.width)
                               .arg(variant.height);
    }
    m_viewport.set_capture_variants(std::move(targets));
  }

  [[nodiscard]] auto place_camera(const Shot& shot,
                                  const QVector3D& focus,
                                  float shot_time,
                                  std::optional<GroundFootprint>* footprint,
                                  float turn = 0.0F) -> QVector3D {
    QVector3D target;
    if (shot.rig == Rig::Free) {
      const QVector3D anchor = focus + shot.focus.offset;
      const FreePose free = evaluate_free(shot.free_keys, shot_time, shot.ends);
      auto place = [&](const QVector3D& local, Space space) {
        if (space == Space::Focus) {
          return anchor + local;
        }
        QVector3D world = local;
        if (shot.terrain_relative) {
          world.setY(world.y() + smoothed_ground(world.x(), world.z()));
        }
        return world;
      };
      const QVector3D eye = place(free.eye, shot.eye_space);
      target = place(free.look, shot.look_space);
      if (shot.shake > 0.0F) {
        target += shake_offset(m_frames_written, shot.shake);
      }
      aim(shot, shot_time, eye, target, free.fov, free.roll);
      return target;
    }
    Pose pose = shot.interp == Interp::Spline
                    ? evaluate_spline(shot.keys, shot_time, shot.ends)
                    : evaluate(shot.keys, shot_time);
    pose.yaw += turn;
    target = focus + shot.focus.offset + QVector3D(0.0F, pose.height, 0.0F);
    if (shot.shake > 0.0F) {
      target += shake_offset(m_frames_written, shot.shake);
    }
    if (shot.handheld.degrees > 0.0F || !shot.jolts.empty()) {
      const float pitch = qDegreesToRadians(pose.pitch);
      const float yaw = qDegreesToRadians(pose.yaw);
      const float horizontal = pose.distance * std::cos(pitch);
      const QVector3D eye = target + QVector3D(std::sin(yaw) * horizontal,
                                               pose.distance * std::sin(pitch),
                                               std::cos(yaw) * horizontal);
      aim(shot, shot_time, eye, target, pose.fov, pose.roll);
    } else {
      m_viewport.set_cinematic_view(
          target, pose.distance, pose.pitch, pose.yaw, pose.fov, pose.roll);
    }
    if (footprint != nullptr) {
      *footprint =
          view_ground_footprint(pose,
                                focus + shot.focus.offset,
                                static_cast<float>(m_spec.width) /
                                    static_cast<float>(std::max(1, m_spec.height)),
                                0.0F);
    }
    return target;
  }

  void on_tick(float scenario_time) {
    ++m_pass_frames;
    static const bool log_progress =
        !qEnvironmentVariableIsEmpty("SOI_PROMO_LOG_SIDES");
    if (log_progress) {
      const int bucket = static_cast<int>(scenario_time / 15.0F);
      if (bucket != m_logged_bucket) {
        m_logged_bucket = bucket;
        const auto describe = [](const std::optional<QVector3D>& point) {
          return point.has_value() ? QStringLiteral("(%1, %2)")
                                         .arg(QString::number(point->x(), 'f', 1),
                                              QString::number(point->z(), 'f', 1))
                                   : QStringLiteral("none");
        };
        qInfo().noquote()
            << QStringLiteral("  sides at %1 s: %2 battle %3 army2 %4 army3 %5")
                   .arg(QString::number(scenario_time, 'f', 1))
                   .arg(m_viewport.ai_activity_summary())
                   .arg(describe(m_viewport.scenario_battle_center(0, 30.0F)))
                   .arg(describe(m_viewport.scenario_army_center(2, 24.0F)))
                   .arg(describe(m_viewport.scenario_army_center(3, 24.0F)));
      }
    }
    if (m_precheck_active) {
      tick_precheck(scenario_time);
      return;
    }
    if (!m_shot_active) {
      return;
    }
    if (m_card_active) {
      tick_report_card();
      return;
    }
    const Shot& shot = current_shot();
    const float shot_time = std::max(0.0F, scenario_time - shot.start_seconds);

    QVector3D target;
    std::optional<GroundFootprint> footprint;
    m_tick_shot_time = shot_time;
    if (!shot.lighting.hours.empty()) {
      const auto& keys = shot.lighting.hours;
      float hour = keys.front().second;
      if (shot_time >= keys.back().first) {
        hour = keys.back().second;
      } else {
        for (std::size_t k = 0; k + 1 < keys.size(); ++k) {
          if (shot_time >= keys[k].first && shot_time < keys[k + 1].first) {
            const float span = std::max(keys[k + 1].first - keys[k].first, 1e-3F);
            const float t = (shot_time - keys[k].first) / span;
            hour = keys[k].second + (keys[k + 1].second - keys[k].second) * t;
            break;
          }
        }
      }
      LightingOverride moving = shot.lighting;
      moving.hour = hour - 24.0F * std::floor(hour / 24.0F);
      m_viewport.set_promo_lighting(moving);
    } else if (shot.lighting.hour.has_value() && shot.lighting.hour_end.has_value()) {
      // The clock runs through the shot: the long way round is never taken, so
      // 22 to 5 passes midnight.
      float span = *shot.lighting.hour_end - *shot.lighting.hour;
      if (span > 12.0F) {
        span -= 24.0F;
      } else if (span < -12.0F) {
        span += 24.0F;
      }
      const float progress =
          std::clamp(shot_time / std::max(shot.duration_seconds, 1e-3F), 0.0F, 1.0F);
      LightingOverride moving = shot.lighting;
      float hour = *shot.lighting.hour + span * progress;
      hour = hour < 0.0F ? hour + 24.0F : (hour >= 24.0F ? hour - 24.0F : hour);
      moving.hour = hour;
      m_viewport.set_promo_lighting(moving);
    }
    if (shot.gameplay_camera || shot.flame_card) {

      m_viewport.clear_cinematic_view();
      const auto chase_lens = m_viewport.cinematic_state();
      std::optional<QVector3D> focus;
      for (std::size_t slot = 0; slot < m_variants.size(); ++slot) {
        const Shot& camera = shot.variants[m_variants[slot]->spec_index].camera;
        if (camera.gameplay_camera || shot.flame_card) {
          m_viewport.set_capture_variant_lens(slot, chase_lens);
          continue;
        }
        if (!focus.has_value()) {
          focus = resolve_focus(camera, m_focus);
        }
        place_variant(slot, camera, *focus, shot_time);
      }
      m_viewport.set_cinematic_state(chase_lens);
      m_viewport.clear_cinematic_view();
    } else {
      const QVector3D focus = resolve_focus(shot, m_focus);
      const auto primary_lens = m_viewport.cinematic_state();
      for (std::size_t slot = 0; slot < m_variants.size(); ++slot) {
        place_variant(
            slot, shot.variants[m_variants[slot]->spec_index].camera, focus, shot_time);
      }
      m_viewport.set_cinematic_state(primary_lens);
      target = place_camera(shot, focus, shot_time, &footprint, m_focus.pair_yaw);
    }

    const bool in_window =
        scenario_time >= shot.start_seconds && m_pass_frames > k_pass_warmup_frames;
    const bool far_from_window =
        !in_window && m_pass_frames > k_pass_warmup_frames &&
        shot.start_seconds - scenario_time > k_fast_forward_margin_seconds;
    static const bool fast_forward_enabled =
        qEnvironmentVariableIsEmpty("SOI_PROMO_NO_FASTFORWARD");
    m_viewport.set_batch_render_suppressed(fast_forward_enabled && far_from_window);
    if (m_audio != nullptr) {
      const auto& cap_cam = m_viewport.capture_camera();
      QVector3D listener_pos = cap_cam.valid ? cap_cam.target : target;
      const char* listener_mode = "rts";
      // City flights and the simulated walking tour follow independent routes.
      // Keep local ambience and stereo direction on the same camera.
      if (shot.rig == Rig::Free &&
          shot.scenario.startsWith(QStringLiteral("city_film_"))) {
        listener_pos = cap_cam.valid ? cap_cam.eye : target;
        listener_mode = "camera";
      } else if (const auto rpg_id = m_viewport.rpg_commander_id();
                 rpg_id != 0 && m_viewport.world() != nullptr) {
        if (const auto* transform =
                m_viewport.world()->try_get<Engine::Core::TransformComponent>(rpg_id)) {
          listener_pos = QVector3D(transform->position.x,
                                   transform->position.y + 1.65F,
                                   transform->position.z);
          listener_mode = "commander";
        }
      }
      float right_x = 1.0F;
      float right_z = 0.0F;
      if (cap_cam.valid) {
        const float fx = cap_cam.target.x() - cap_cam.eye.x();
        const float fz = cap_cam.target.z() - cap_cam.eye.z();
        const float len = std::hypot(fx, fz);
        if (len > 1e-4F) {
          right_x = -fz / len;
          right_z = fx / len;
        }
      }
      Game::Audio::CueTrace::instance().set_listener({.x = listener_pos.x(),
                                                      .y = listener_pos.y(),
                                                      .z = listener_pos.z(),
                                                      .mode = listener_mode});
      AudioSystem::get_instance().set_listener(
          {.position = {listener_pos.x(), listener_pos.y(), listener_pos.z()},
           .right_x = right_x,
           .right_z = right_z,
           .valid = true});
      m_audio->set_darkness_amount(m_viewport.active_lighting().darkness_amount());
    }
    if (in_window && !m_shot_armed) {
      m_shot_armed = true;
      m_viewport.set_batch_fixed_step(m_step_seconds);
      m_viewport.set_capture_active(false);
      if (m_audio != nullptr) {
        m_audio->advance(idle_step(), false);
        m_audio->begin_clip();
      }
      return;
    }
    const bool recording = in_window && m_frames_written < m_target_frames;
    m_viewport.set_capture_active(recording);
    if (m_audio != nullptr) {

      const bool time_lapse = shot.slow_motion < 1.0F;
      const float audio_step =
          (m_shot_armed && !time_lapse) ? m_step_seconds : idle_step();
      m_audio->advance(audio_step, recording);
    }
    if (recording && footprint.has_value() && m_floor_half_extent > 0.0F &&
        frames_world_edge(*footprint, m_floor_half_extent)) {
      ++m_edge_frames;
      m_worst_edge_extent = std::max(m_worst_edge_extent, footprint->max_abs_extent);
      if (footprint->horizon_visible) {
        m_worst_edge_extent = std::max(m_worst_edge_extent, 1e6F);
      }
    }

    if (recording && !m_logged_framing) {
      m_logged_framing = true;
      qInfo().noquote() << QStringLiteral("  at %1 s: %2")
                               .arg(QString::number(scenario_time, 'f', 1))
                               .arg(m_viewport.ai_activity_summary());
      const auto& stats = Render::GL::get_humanoid_render_stats();
      qInfo().noquote() << QStringLiteral(
                               "  focus (%1, %2, %3) %4; soldiers %5/%6 drawn, culled "
                               "frustum %7 fog %8 lod %9")
                               .arg(QString::number(target.x(), 'f', 1),
                                    QString::number(target.y(), 'f', 1),
                                    QString::number(target.z(), 'f', 1),
                                    m_focus.valid ? QStringLiteral("tracked")
                                                  : QStringLiteral("UNRESOLVED"))
                               .arg(stats.soldiers_rendered)
                               .arg(stats.soldiers_total)
                               .arg(stats.soldiers_skipped_frustum)
                               .arg(stats.soldiers_skipped_fog)
                               .arg(stats.soldiers_skipped_lod);
    }

    if (!recording && m_frames_written >= m_target_frames) {
      if (begin_report_card()) {
        return;
      }
      end_shot();
      advance_within_pass();
      return;
    }

    if (m_viewport.active_scenario_finished() && m_frames_written < m_target_frames) {
      qWarning().noquote() << QStringLiteral(
                                  "Promo shot '%1' ended early with %2 of %3 frames")
                                  .arg(shot.name)
                                  .arg(m_frames_written)
                                  .arg(m_target_frames);
      if (begin_report_card()) {
        return;
      }
      end_shot();
      end_pass();
    }
  }

  void write_variant_cards(int dissolve_frames) {
    for (auto& pointer : m_variants) {
      VariantRecording& recording = *pointer;
      if (recording.encoder == nullptr) {
        continue;
      }
      if (!recording.card.has_value()) {
        const Spec sized = with_size(m_spec, recording.width, recording.height);
        recording.card =
            m_spec.report_card_style == ReportCardStyle::Matchup
                ? paint_matchup_card(sized, m_viewport.active_scenario_report())
                : paint_report_card(sized, m_viewport.active_scenario_report());
        recording.card_from = recording.last_frame;
        recording.last_frame = recording.card;
      }
      const QImage composed = dissolve_card(
          *recording.card, recording.card_from, m_card_frames_written, dissolve_frames);
      QString error;
      if (!recording.encoder->write_frame(composed, &error)) {
        qCritical().noquote() << QStringLiteral("Promo variant '%1' encode failed: %2")
                                     .arg(recording.name, error);
        m_failed = true;
        recording.encoder.reset();
        continue;
      }
      recording.track.write(camera_frame_json(
          frame_stamp(m_frames_written, recording.width, recording.height),
          CameraSample{},
          {}));
      ++recording.frames_written;
    }
  }

  [[nodiscard]] auto begin_report_card() -> bool {
    if (m_card_active || m_encoder == nullptr || m_frames_written == 0 ||
        current_shot().report_card_seconds <= 0.0F) {
      return false;
    }
    m_card_active = true;
    m_card_frames_written = 0;
    m_card_dissolve_from = m_last_frame;
    m_card_frames_target =
        std::max(1,
                 static_cast<int>(std::lround(current_shot().report_card_seconds *
                                              static_cast<float>(m_spec.fps))));
    m_viewport.set_capture_active(false);
    m_viewport.set_batch_render_suppressed(true);
    qInfo().noquote() << QStringLiteral("  closing on the battle report (%1 s)")
                             .arg(QString::number(
                                 current_shot().report_card_seconds, 'f', 1));
    return true;
  }

  void tick_report_card() {
    m_viewport.set_capture_active(false);
    if (!m_viewport.active_scenario_finished()) {

      return;
    }
    if (!m_card_image.has_value()) {
      m_card_image =
          m_spec.report_card_style == ReportCardStyle::Matchup
              ? paint_matchup_card(m_spec, m_viewport.active_scenario_report())
              : paint_report_card(m_spec, m_viewport.active_scenario_report());
      m_last_frame = m_card_image;

      if (m_audio != nullptr) {
        const auto* report = m_viewport.active_scenario_report();
        const bool decided = report != nullptr && report->battle.tracked &&
                             report->battle.decided &&
                             !report->battle.victor_label.isEmpty();
        const QString& sound =
            decided ? m_spec.report_sound_decided : m_spec.report_sound_undecided;
        m_audio->play_one_shot(sound, m_spec.report_sound_volume);
      }
    }

    const QImage& card = *m_card_image;
    const int dissolve_frames =
        std::max(1,
                 static_cast<int>(std::lround(static_cast<double>(m_spec.fps) *
                                              k_card_dissolve_seconds)));
    const QImage composed = dissolve_card(
        card, m_card_dissolve_from, m_card_frames_written, dissolve_frames);
    write_variant_cards(dissolve_frames);

    QString error;
    if (!m_encoder->write_frame(composed, &error)) {
      qCritical().noquote() << QStringLiteral("Promo encode failed: %1").arg(error);
      m_failed = true;
      m_card_active = false;
      end_shot();
      end_pass();
      return;
    }
    m_track.write(
        camera_frame_json(frame_stamp(m_frames_written, m_spec.width, m_spec.height),
                          CameraSample{},
                          {}));
    ++m_frames_written;
    ++m_card_frames_written;
    if (m_audio != nullptr) {
      m_audio->advance(idle_step(), true);
    }
    if (m_card_frames_written >= m_card_frames_target) {
      m_card_active = false;
      end_shot();
      end_pass();
    }
  }

  // What the player's commander is doing to whom, for the cut that follows.
  [[nodiscard]] auto with_duel(QJsonObject frame) const -> QJsonObject {
    auto const duel = m_viewport.duel_sample();
    if (!duel.isEmpty()) {
      frame.insert(QStringLiteral("duel"), duel);
    }
    return frame;
  }

  void on_frame(const QImage& frame) {
    m_primary_wrote_frame = false;
    if (!m_shot_active || m_encoder == nullptr) {
      return;
    }
    QImage output = frame;
    if (m_spec.supersample > 1) {
      output = frame.scaled(
          m_spec.width, m_spec.height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (current_shot().rpg_hud && m_rpg_hud != nullptr) {
      if (output.format() != QImage::Format_ARGB32 &&
          output.format() != QImage::Format_RGB32) {
        output = output.convertToFormat(QImage::Format_ARGB32);
      }
      const QSize frame_size = output.size();
      m_rpg_hud->set_projection(
          [this, frame_size](const QVector3D& world, QPointF& out) {
            return m_viewport.project_to_capture(world, frame_size, out);
          });
      m_rpg_hud->paint(output,
                       m_viewport.rpg_commander_status(),
                       static_cast<double>(m_rpg_hud_frames++) /
                           static_cast<double>(m_spec.fps),
                       m_step_seconds);
    }

    if (m_frames_written == 0) {
      const int peak = brightest_sample(output);
      if (peak < k_first_frame_min_peak) {
        if (m_black_frames_skipped < k_max_black_frames_skipped) {
          ++m_black_frames_skipped;
          return;
        }
        qWarning().noquote() << QStringLiteral(
                                    "Promo shot '%1' is still black after %2 frames; "
                                    "recording it anyway")
                                    .arg(current_shot().name)
                                    .arg(m_black_frames_skipped);
      } else if (m_black_frames_skipped > 0) {
        qInfo().noquote() << QStringLiteral("  skipped %1 black lead-in frame(s)")
                                 .arg(m_black_frames_skipped);
      }
    }

    if (current_shot().gameplay_ui && !current_shot().flame_card &&
        !current_shot().rpg_hud) {
      if (output.format() != QImage::Format_ARGB32 &&
          output.format() != QImage::Format_RGB32) {
        output = output.convertToFormat(QImage::Format_ARGB32);
      }
      m_viewport.paint_capture_gameplay_ui(output);
    }
    if (current_shot().casting_overlay && !current_shot().flame_card) {
      paint_casting_overlay(output, m_viewport.casting_snapshot());
    }

    QString error;
    if (!m_encoder->write_frame(output, &error)) {
      qCritical().noquote() << QStringLiteral("Promo encode failed: %1").arg(error);
      m_failed = true;
      end_shot();
      end_pass();
      return;
    }
    m_frame_groups = m_viewport.scenario_group_samples(current_shot().overlay_groups);
    write_terrain_once(current_shot());
    m_track.write(with_duel(
        camera_frame_json(frame_stamp(m_frames_written, m_spec.width, m_spec.height),
                          m_viewport.capture_camera(),
                          m_frame_groups)));
    ++m_frames_written;
    m_last_frame = output;
    m_primary_wrote_frame = true;
  }

  [[nodiscard]] auto frame_stamp(int frame, int width, int height) const -> FrameStamp {
    FrameStamp stamp;
    stamp.frame = frame;
    stamp.fps = m_spec.fps;
    stamp.scene_seconds = m_viewport.scenario_elapsed_seconds();
    stamp.shot_seconds = m_tick_shot_time;
    stamp.output_width = width;
    stamp.output_height = height;
    return stamp;
  }

  void write_terrain_once(const Shot& shot) {
    const auto key = std::make_pair(shot.scenario, shot.seed);
    if (m_terrain_written.contains(key)) {
      return;
    }
    m_terrain_written.insert(key);
    float half_extent = m_viewport.terrain_half_extent();
    if (const auto* definition = Arena::Scenarios::find_definition(shot.scenario);
        definition != nullptr && definition->arena_floor_half_extent > 0.0F) {
      half_extent = std::min(half_extent, definition->arena_floor_half_extent + 16.0F);
    }
    QString error;
    if (!write_terrain_grid(
            QDir(m_options.output_directory)
                .filePath(terrain_file_name(shot.scenario, shot.seed)),
            terrain_grid_for(half_extent, 1.0F),
            [this](float x, float z) { return m_viewport.terrain_height_at(x, z); },
            &error)) {
      qWarning().noquote() << QStringLiteral("Promo terrain export: %1").arg(error);
    }
  }

  void on_variant_frame(std::size_t slot, const QImage& frame) {
    if (!m_shot_active || !m_primary_wrote_frame || slot >= m_variants.size()) {
      return;
    }
    VariantRecording& recording = *m_variants[slot];
    if (recording.encoder == nullptr) {
      return;
    }
    const Shot& camera = current_shot().variants[recording.spec_index].camera;
    QImage output = frame;
    if (output.width() != recording.width || output.height() != recording.height) {
      output = frame.scaled(recording.width,
                            recording.height,
                            Qt::IgnoreAspectRatio,
                            Qt::SmoothTransformation);
    }
    if (current_shot().gameplay_ui && !current_shot().flame_card &&
        !current_shot().rpg_hud) {
      if (output.format() != QImage::Format_ARGB32 &&
          output.format() != QImage::Format_RGB32) {
        output = output.convertToFormat(QImage::Format_ARGB32);
      }
      m_viewport.paint_capture_gameplay_ui(output);
    }
    if (camera.casting_overlay && !current_shot().flame_card) {
      paint_casting_overlay(output, m_viewport.casting_snapshot());
    }
    QString error;
    if (!recording.encoder->write_frame(output, &error)) {
      qCritical().noquote() << QStringLiteral("Promo variant '%1' encode failed: %2")
                                   .arg(recording.name, error);
      m_failed = true;
      recording.encoder.reset();
      return;
    }
    recording.track.write(with_duel(camera_frame_json(
        frame_stamp(m_frames_written - 1, recording.width, recording.height),
        m_viewport.capture_camera(),
        m_frame_groups)));
    ++recording.frames_written;
    recording.last_frame = output;
  }

  [[nodiscard]] auto smoothed_ground(float x, float z) const -> float {
    constexpr float k_reach = 2.5F;
    float total = 0.0F;
    for (int dx = -1; dx <= 1; ++dx) {
      for (int dz = -1; dz <= 1; ++dz) {
        total += m_viewport.terrain_height_at(x + (static_cast<float>(dx) * k_reach),
                                              z + (static_cast<float>(dz) * k_reach));
      }
    }
    return total / 9.0F;
  }

  void aim(const Shot& shot,
           float shot_time,
           const QVector3D& eye,
           const QVector3D& target,
           float fov,
           float roll) {
    const Wobble wobble = handheld_wobble(shot.handheld, shot.jolts, shot_time);
    QVector3D direction = target - eye;
    const float reach = std::max(0.05F, direction.length());
    direction /= reach;
    QMatrix4x4 turn;
    turn.rotate(wobble.yaw, QVector3D(0.0F, 1.0F, 0.0F));
    QVector3D right = QVector3D::crossProduct(direction, QVector3D(0.0F, 1.0F, 0.0F));
    if (right.lengthSquared() > 1e-6F) {
      turn.rotate(wobble.pitch, right.normalized());
    }
    direction = turn.map(direction).normalized();
    m_viewport.set_cinematic_eye(
        eye, eye + (direction * reach), fov, roll + wobble.roll);
  }

  void place_variant(std::size_t slot,
                     const Shot& camera,
                     const QVector3D& focus,
                     float shot_time) {
    const bool own = camera.focus.own_subject;
    const QVector3D watched =
        own ? resolve_focus(camera, m_variants[slot]->focus) : focus;
    (void)place_camera(camera,
                       watched,
                       shot_time,
                       nullptr,
                       own ? m_variants[slot]->focus.pair_yaw : m_focus.pair_yaw);
    auto lens = m_viewport.cinematic_state();
    lens.near_plane = camera.near_plane;
    lens.ground_clearance = camera.ground_clearance;
    lens.street_level = camera.street_level;
    m_viewport.set_capture_variant_lens(slot, lens);
  }

  // Settles the camera's bearing on the line between two fighters. They swap
  // sides in one step; the camera walks round to them instead of whipping.
  void turn_with_pair(const QVector3D& line, float seconds, FocusTrack& track) const {
    constexpr float k_standing_in_each_other = 0.35F;
    constexpr float k_fastest_degrees_per_second = 34.0F;
    if (std::hypot(line.x(), line.z()) < k_standing_in_each_other) {
      return;
    }
    const float bearing = qRadiansToDegrees(std::atan2(line.x(), line.z()));
    if (!track.pair_yaw_valid) {
      track.pair_yaw = bearing;
      track.pair_yaw_valid = true;
      return;
    }
    const float omega = 2.0F / seconds;
    const float away = std::remainder(bearing - track.pair_yaw, 360.0F);
    const float dt = std::max(1e-4F, m_step_seconds);
    track.pair_yaw_rate +=
        ((away * omega * omega) - (2.0F * omega * track.pair_yaw_rate)) * dt;
    track.pair_yaw_rate = std::clamp(track.pair_yaw_rate,
                                     -k_fastest_degrees_per_second,
                                     k_fastest_degrees_per_second);
    track.pair_yaw += track.pair_yaw_rate * dt;
  }

  auto resolve_focus(const Shot& shot, FocusTrack& track) -> QVector3D {
    std::optional<QVector3D> raw;
    switch (shot.focus.mode) {
    case FocusMode::Point:
      raw = shot.focus.point;
      break;
    case FocusMode::Group:
      raw = m_viewport.scenario_group_center(shot.focus.group);
      break;
    case FocusMode::GroupPair: {
      const auto first = m_viewport.scenario_group_center(shot.focus.group);
      const auto second = m_viewport.scenario_group_center(shot.focus.second_group);
      if (first.has_value() && second.has_value()) {
        raw = (*first + *second) * 0.5F;
        if (shot.focus.turn_with_pair > 0.0F) {
          turn_with_pair(*first - *second, shot.focus.turn_with_pair, track);
        }
      } else if (first.has_value()) {
        raw = first;
      } else {
        raw = second;
      }
      break;
    }
    case FocusMode::AllUnits:
      raw = m_viewport.scenario_center_of_mass();
      break;
    case FocusMode::Battle:
      raw = m_viewport.scenario_battle_center(shot.focus.owner,
                                              shot.focus.engagement_radius);
      if (!raw.has_value() && !track.valid) {
        raw = shot.focus.point;
      }
      break;
    case FocusMode::Army:
      raw = m_viewport.scenario_army_center(shot.focus.owner, shot.focus.home_radius);
      if (!raw.has_value() && !track.valid) {
        raw = shot.focus.point;
      }
      break;
    }

    if (!raw.has_value()) {
      return track.valid ? track.smoothed : QVector3D{};
    }
    if (!track.valid || shot.focus.smoothing <= 0.0F) {
      track.smoothed = *raw;
      track.last_raw = *raw;
      track.raw_velocity = {};
      track.velocity = {};
      track.valid = true;
      return track.smoothed;
    }
    const bool steady = shot.focus.spring || shot.focus.dead_zone > 0.0F ||
                        shot.focus.lead_seconds > 0.0F;
    if (steady) {
      const float dt = std::max(1e-4F, m_step_seconds);
      const QVector3D measured = (*raw - track.last_raw) / dt;
      track.last_raw = *raw;
      const float settle = 1.0F - std::exp(-dt / 0.6F);
      track.raw_velocity += (measured - track.raw_velocity) * settle;
      QVector3D desired = *raw + (track.raw_velocity * shot.focus.lead_seconds);
      if (shot.focus.dead_zone > 0.0F) {
        QVector3D delta = desired - track.smoothed;
        delta.setY(0.0F);
        const float length = delta.length();
        if (length <= shot.focus.dead_zone) {
          desired = QVector3D(track.smoothed.x(), desired.y(), track.smoothed.z());
        } else {
          const QVector3D pulled =
              track.smoothed + (delta * ((length - shot.focus.dead_zone) / length));
          desired = QVector3D(pulled.x(), desired.y(), pulled.z());
        }
      }
      const float omega = 2.0F / std::max(0.01F, shot.focus.smoothing);
      const float f = 1.0F + (2.0F * dt * omega);
      const float oo = omega * omega;
      const float hoo = dt * oo;
      const float hhoo = dt * hoo;
      const float det = 1.0F / (f + hhoo);
      const QVector3D previous = track.smoothed;
      track.smoothed =
          ((previous * f) + (track.velocity * dt) + (desired * hhoo)) * det;
      track.velocity = (track.velocity + ((desired - previous) * hoo)) * det;
      return track.smoothed;
    }
    const float blend =
        1.0F - std::exp(-m_step_seconds / std::max(0.01F, shot.focus.smoothing));
    track.smoothed += (*raw - track.smoothed) * blend;
    return track.smoothed;
  }

  void end_shot() {
    if (!m_shot_active) {
      return;
    }
    m_shot_active = false;
    m_viewport.set_capture_active(false);
    m_viewport.set_batch_fixed_step(idle_step());
    m_viewport.set_flame_card(false);
    m_viewport.set_capture_variants({});
    m_track.close();

    const std::size_t shot_index = current_shot_index();
    const Shot& shot = m_spec.shots[shot_index];
    QString error;
    if (m_encoder != nullptr && !m_encoder->close(&error)) {
      qCritical().noquote()
          << QStringLiteral("Promo shot '%1': %2").arg(shot.name, error);
      m_failed = true;
    }
    m_encoder.reset();

    std::vector<ShotResult::Variant> variant_results;
    for (auto& pointer : m_variants) {
      VariantRecording& recording = *pointer;
      recording.track.close();
      if (recording.encoder != nullptr && !recording.encoder->close(&error)) {
        qCritical().noquote() << QStringLiteral("Promo shot '%1' variant '%2': %3")
                                     .arg(shot.name, recording.name, error);
        m_failed = true;
      }
      recording.encoder.reset();
      if (recording.frames_written != m_frames_written) {
        qCritical().noquote()
            << QStringLiteral("Promo shot '%1' variant '%2' wrote %3 frames, the "
                              "shot %4")
                   .arg(shot.name, recording.name)
                   .arg(recording.frames_written)
                   .arg(m_frames_written);
        m_failed = true;
      }
      ShotResult::Variant result;
      result.name = recording.name;
      result.width = recording.width;
      result.height = recording.height;
      result.clip_path = recording.clip_path;
      result.camera_path = recording.camera_path;
      result.frames = recording.frames_written;
      if (m_options.write_posters && recording.last_frame.has_value()) {
        result.poster_path = recording.clip_path;
        result.poster_path.replace(
            result.poster_path.size() - 4, 4, QStringLiteral(".png"));
        recording.last_frame->save(result.poster_path);
      }
      variant_results.push_back(result);
    }

    if (m_audio != nullptr && m_frames_written > 0) {

      const QString wav_path = m_clip_path + QStringLiteral(".wav");
      if (!m_audio->write_clip(wav_path)) {
        qWarning().noquote() << QStringLiteral(
                                    "Promo shot '%1': audio track not written")
                                    .arg(shot.name);
      } else {
        for (const ShotResult::Variant& variant : variant_results) {
          const QString variant_wav = variant.clip_path + QStringLiteral(".wav");
          QFile::remove(variant_wav);
          if (variant.frames > 0 && QFile::copy(wav_path, variant_wav)) {
            m_pending_audio.push_back(
                PendingAudio{variant.clip_path,
                             variant_wav,
                             shot.name + QLatin1Char('.') + variant.name,
                             m_audio->clip_seconds(),
                             true,
                             shot.slow_motion});
          }
        }
        m_pending_audio.push_back(PendingAudio{m_clip_path,
                                               wav_path,
                                               shot.name,
                                               m_audio->clip_seconds(),
                                               false,
                                               shot.slow_motion});
      }
      m_audio->begin_clip();
    }
    m_variants.clear();

    ShotResult result;
    result.name = shot.name;
    result.scenario = shot.scenario;
    result.clip_path = m_clip_path;
    result.frames = m_frames_written;
    result.scene_duration = static_cast<float>(m_frames_written) * m_step_seconds;
    result.clip_duration =
        static_cast<float>(m_frames_written) / static_cast<float>(m_spec.fps);
    result.edge_frames = m_edge_frames;
    result.worst_edge_extent = m_worst_edge_extent;
    result.camera_path = QDir(m_options.output_directory)
                             .filePath(clip_base(shot_index, shot.name) +
                                       QStringLiteral(".camera.jsonl"));
    result.terrain_path = terrain_file_name(shot.scenario, shot.seed);
    result.variants = std::move(variant_results);
    if (m_edge_frames > 0) {
      const QString what =
          m_worst_edge_extent >= 1e6F
              ? QStringLiteral("sees over the horizon")
              : QStringLiteral("reaches %1 m from the centre, past the %2 m floor")
                    .arg(QString::number(m_worst_edge_extent, 'f', 1))
                    .arg(QString::number(m_floor_half_extent, 'f', 1));
      const QString message =
          QStringLiteral("Promo shot '%1' shows the world edge in %2 of %3 frames: the "
                         "view %4")
              .arg(shot.name)
              .arg(m_edge_frames)
              .arg(m_frames_written)
              .arg(what);
      if (m_spec.forbid_world_edge) {
        qCritical().noquote() << message;
        m_failed = true;
      } else {
        qWarning().noquote() << message;
      }
    }
    if (m_options.write_posters && m_last_frame.has_value()) {
      result.poster_path =
          QDir(m_options.output_directory)
              .filePath(QStringLiteral("%1_%2.png")
                            .arg(shot_index + 1U, 2, 10, QLatin1Char('0'))
                            .arg(shot.name));
      m_last_frame->save(result.poster_path);
    }
    m_results[shot_index] = result;

    qInfo().noquote() << QStringLiteral("  wrote %1 (%2 frames, %3 s)")
                             .arg(QFileInfo(m_clip_path).fileName())
                             .arg(m_frames_written)
                             .arg(QString::number(result.clip_duration, 'f', 2));
  }

  void advance_within_pass() {
    ++m_slot_index;
    begin_shot();
  }

  void mux_pass_audio() {
    if (m_pending_audio.empty()) {
      return;
    }

    float gain_db = 0.0F;
    if (m_spec.reel_loudness_lufs < 0.0F) {
      QStringList wav_paths;
      wav_paths.reserve(static_cast<int>(m_pending_audio.size()));
      for (const PendingAudio& pending : m_pending_audio) {
        if (pending.variant) {
          continue;
        }
        wav_paths << pending.wav_path;
      }
      QString measure_error;
      const std::optional<float> measured =
          AudioRecorder::measure_loudness(wav_paths, &measure_error);
      if (!measured.has_value()) {

        qCritical().noquote() << QStringLiteral(
                                     "Promo pass audio could not be measured, so it "
                                     "stays at the game's own level: %1")
                                     .arg(measure_error);
        m_failed = true;
      } else {
        gain_db = std::clamp(m_spec.reel_loudness_lufs - *measured, 0.0F, 30.0F);
        qInfo().noquote()
            << QStringLiteral("  pass audio measured %1 LUFS, lifting %2 dB to %3 LUFS")
                   .arg(QString::number(*measured, 'f', 1),
                        QString::number(gain_db, 'f', 1),
                        QString::number(m_spec.reel_loudness_lufs, 'f', 1));
      }
    }

    for (const PendingAudio& pending : m_pending_audio) {
      QString audio_error;
      if (!AudioRecorder::mux(pending.clip_path,
                              pending.wav_path,
                              gain_db,
                              pending.slow_motion,
                              &audio_error)) {
        qWarning().noquote() << QStringLiteral("Promo shot '%1': %2")
                                    .arg(pending.shot_name, audio_error);
      } else {
        qInfo().noquote() << QStringLiteral("  muxed %1 s of game audio into %2")
                                 .arg(QString::number(pending.seconds, 'f', 2),
                                      QFileInfo(pending.clip_path).fileName());

        QString peak_error;
        const std::optional<float> peak =
            AudioRecorder::measure_true_peak(pending.clip_path, &peak_error);
        const float ceiling = AudioRecorder::delivered_peak_ceiling_dbfs();
        if (!peak.has_value()) {
          qWarning().noquote()
              << QStringLiteral("Promo shot '%1': true peak not measured: %2")
                     .arg(pending.shot_name, peak_error);
        } else if (*peak > ceiling) {
          qCritical().noquote()
              << QStringLiteral("Promo shot '%1' is delivered at %2 dBFS, over the "
                                "%3 dBFS ceiling; it will clip")
                     .arg(pending.shot_name,
                          QString::number(*peak, 'f', 1),
                          QString::number(ceiling, 'f', 1));
          m_failed = true;
        }
      }
    }
    m_pending_audio.clear();
  }

  void end_pass() {
    if (!m_pass_active) {
      return;
    }
    m_pass_active = false;
    mux_pass_audio();
    m_audio.reset();
    ++m_pass_index;
    QTimer::singleShot(0, [this]() { begin_next_pass(); });
  }

  void finish_run() {
    m_viewport.set_capture_sink(nullptr);
    m_viewport.set_frame_hook(nullptr);
    m_viewport.set_batch_render_suppressed(false);
    write_manifest();
    qInfo().noquote() << QStringLiteral("Promo capture complete: %1 shot(s) in %2")
                             .arg(recorded_count())
                             .arg(QDir(m_options.output_directory).absolutePath());
    QApplication::exit(m_failed ? 1 : 0);
  }

  [[nodiscard]] auto recorded_count() const -> std::size_t {
    return static_cast<std::size_t>(
        std::count_if(m_results.begin(), m_results.end(), [](const ShotResult& result) {
          return result.frames > 0;
        }));
  }

  [[nodiscard]] auto variants_json(const ShotResult& result) const -> QJsonArray {
    QJsonArray variants;
    for (const ShotResult::Variant& variant : result.variants) {
      if (variant.frames <= 0) {
        continue;
      }
      variants.append(QJsonObject{
          {QStringLiteral("name"), variant.name},
          {QStringLiteral("width"), variant.width},
          {QStringLiteral("height"), variant.height},
          {QStringLiteral("clip"), QFileInfo(variant.clip_path).fileName()},
          {QStringLiteral("camera"), QFileInfo(variant.camera_path).fileName()},
          {QStringLiteral("poster"),
           variant.poster_path.isEmpty() ? QString{}
                                         : QFileInfo(variant.poster_path).fileName()},
          {QStringLiteral("frames"), variant.frames},
          {QStringLiteral("clip_seconds"),
           static_cast<double>(variant.frames) / static_cast<double>(m_spec.fps)}});
    }
    return variants;
  }

  void write_manifest() {
    QJsonArray shots;
    for (const ShotResult& result : m_results) {
      if (result.frames <= 0) {
        continue;
      }
      shots.append(QJsonObject{
          {QStringLiteral("name"), result.name},
          {QStringLiteral("scenario"), result.scenario},
          {QStringLiteral("clip"), QFileInfo(result.clip_path).fileName()},
          {QStringLiteral("poster"),
           result.poster_path.isEmpty() ? QString{}
                                        : QFileInfo(result.poster_path).fileName()},
          {QStringLiteral("frames"), result.frames},
          {QStringLiteral("scene_seconds"), result.scene_duration},
          {QStringLiteral("clip_seconds"), result.clip_duration},
          {QStringLiteral("edge_frames"), result.edge_frames},
          {QStringLiteral("camera"), QFileInfo(result.camera_path).fileName()},
          {QStringLiteral("terrain"), result.terrain_path},
          {QStringLiteral("variants"), variants_json(result)}});
    }
    const QJsonObject manifest{{QStringLiteral("id"), m_spec.id},
                               {QStringLiteral("title"), m_spec.title},
                               {QStringLiteral("width"), m_spec.width},
                               {QStringLiteral("height"), m_spec.height},
                               {QStringLiteral("fps"), m_spec.fps},
                               {QStringLiteral("shots"), shots}};
    QFile file(QDir(m_options.output_directory).filePath(QStringLiteral("shots.json")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      file.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
    }
  }

  ArenaViewport& m_viewport;
  Spec m_spec;
  RunOptions m_options;
  std::vector<CapturePass> m_passes;
  std::vector<std::pair<QString, int>> m_precheck_targets;
  std::vector<MatchTimeline> m_timelines;
  std::map<int, int> m_precheck_peak_buildings;
  std::size_t m_precheck_index{0};
  int m_precheck_frames{0};
  bool m_precheck_active{false};
  int m_edge_frames{0};
  float m_worst_edge_extent{0.0F};
  float m_floor_half_extent{0.0F};
  std::unique_ptr<VideoEncoder> m_encoder;
  std::vector<ShotResult> m_results;
  std::optional<QImage> m_last_frame;
  std::optional<QImage> m_card_image;
  std::optional<QImage> m_card_dissolve_from;
  int m_card_frames_written{0};
  int m_card_frames_target{0};
  bool m_card_active{false};
  QString m_clip_path;
  FocusTrack m_focus;
  std::size_t m_pass_index{0};
  std::size_t m_slot_index{0};
  int m_target_frames{0};
  int m_frames_written{0};
  int m_pass_frames{0};
  int m_black_frames_skipped{0};
  float m_step_seconds{1.0F / 60.0F};
  bool m_pass_active{false};
  bool m_shot_active{false};
  bool m_shot_armed{false};
  bool m_logged_framing{false};
  struct PendingAudio {
    QString clip_path;
    QString wav_path;
    QString shot_name;
    float seconds{0.0F};
    bool variant{false};
    float slow_motion{1.0F};
  };

  struct VariantRecording {
    QString name;
    int width{0};
    int height{0};
    std::size_t spec_index{0};
    QString clip_path;
    QString camera_path;
    std::unique_ptr<VideoEncoder> encoder;
    CameraTrackWriter track;
    FocusTrack focus;
    int frames_written{0};
    std::optional<QImage> last_frame;
    std::optional<QImage> card;
    std::optional<QImage> card_from;
  };

  std::vector<std::unique_ptr<VariantRecording>> m_variants;
  CameraTrackWriter m_track;
  std::vector<GroupSample> m_frame_groups;
  std::set<std::pair<QString, int>> m_terrain_written;
  float m_tick_shot_time{0.0F};
  bool m_primary_wrote_frame{false};

  std::vector<PendingAudio> m_pending_audio;
  std::unique_ptr<AudioRecorder> m_audio;
  std::unique_ptr<RpgHud> m_rpg_hud;
  Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent> m_rpg_hud_hits;
  int m_rpg_hud_frames = 0;
  int m_logged_bucket{-1};
  bool m_failed{false};
};

} // namespace

auto run(ArenaViewport& viewport,
         const Spec& spec,
         const RunOptions& options,
         QString* error) -> int {
  Recorder recorder(viewport, spec, options);
  if (!recorder.start(error)) {
    return 2;
  }
  return QApplication::exec();
}

} // namespace Arena::Promo
