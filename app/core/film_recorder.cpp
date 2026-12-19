#include "film_recorder.h"

#include <QDataStream>
#include <QDebug>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QQuickWindow>
#include <QRect>
#include <QScreen>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>

#include "app/core/benchmark_action_fixture.h"
#include "app/core/film_action_dispatch.h"
#include "app/core/game_engine.h"
#include "app/viewmodels/commander_view_model.h"
#include "game/audio/audio_system.h"

namespace App::Core {

namespace {

constexpr int k_warmup_frames = 4;

constexpr int k_writer_threads = 3;
constexpr std::size_t k_max_pending_saves = 6;

constexpr int k_audio_sample_rate = 48000;
constexpr int k_audio_channels = 2;
constexpr int k_png_quality = 85;
constexpr int k_parked_visible_pixels = 8;

constexpr double k_cursor_lead_seconds = 0.9;
constexpr double k_ripple_seconds = 0.38;

constexpr double k_drag_seconds = 0.45;

constexpr double k_replay_drag_pixels = 6.0;

} // namespace

FilmRecorder::FilmRecorder(GameEngine* engine,
                           QQuickWindow* window,
                           FilmConfig config,
                           std::optional<BenchmarkActionFixture> fixture,
                           QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_window(window)
    , m_config(std::move(config))
    , m_fixture(fixture.has_value()
                    ? std::make_unique<BenchmarkActionFixture>(std::move(*fixture))
                    : nullptr) {
  m_timer = new QTimer(this);
  m_timer->setInterval(0);
  connect(m_timer, &QTimer::timeout, this, &FilmRecorder::pump);
  for (int i = 0; i < k_writer_threads; ++i) {
    m_writers.emplace_back([this]() {
      for (;;) {
        PendingSave job;
        {
          std::unique_lock<std::mutex> lock(m_pending_mutex);
          m_pending_changed.wait(
              lock, [this]() { return m_writers_stop || !m_pending.empty(); });
          if (m_pending.empty()) {
            return;
          }
          job = std::move(m_pending.front());
          m_pending.pop_front();
        }
        const bool ok = job.frame.save(job.path, "PNG", k_png_quality);
        {
          const std::lock_guard<std::mutex> lock(m_pending_mutex);
          if (!ok) {
            m_save_failed = true;
          }
        }
        m_pending_changed.notify_all();
      }
    });
  }
}

FilmRecorder::~FilmRecorder() {
  drain_saves();
  {
    const std::lock_guard<std::mutex> lock(m_pending_mutex);
    m_writers_stop = true;
  }
  m_pending_changed.notify_all();
  for (auto& writer : m_writers) {
    if (writer.joinable()) {
      writer.join();
    }
  }
}

void FilmRecorder::enqueue_save(QString path, QImage frame) {
  std::unique_lock<std::mutex> lock(m_pending_mutex);
  m_pending_changed.wait(lock,
                         [this]() { return m_pending.size() < k_max_pending_saves; });
  m_pending.push_back({std::move(path), std::move(frame)});
  lock.unlock();
  m_pending_changed.notify_all();
}

void FilmRecorder::drain_saves() {
  std::unique_lock<std::mutex> lock(m_pending_mutex);
  m_pending_changed.wait(lock, [this]() { return m_pending.empty(); });
}

void FilmRecorder::start() {
  if (m_window == nullptr || m_engine == nullptr) {
    finish(20);
    return;
  }
  QDir().mkpath(m_config.directory);
  if (m_config.commander_trace) {
    auto* commander = qobject_cast<App::ViewModels::CommanderViewModel*>(
        m_engine->commander_view_model());
    m_commander_trace.setFileName(
        QDir(m_config.directory).filePath(QStringLiteral("commander.jsonl")));
    if (commander == nullptr ||
        !m_commander_trace.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      qCritical() << "SOI_FILM: FAIL - cannot start commander trace"
                  << m_commander_trace.errorString();
      // start() runs before the GUI event loop can accept an exit request.
      QTimer::singleShot(0, this, [this]() { finish(21); });
      return;
    }
    commander->enable_film_trace();
  }
  m_window->setWindowState(Qt::WindowNoState);
  m_window->setWidth(m_config.width);
  m_window->setHeight(m_config.height);
  if (m_config.background) {

    m_window->setFlags(Qt::Window | Qt::FramelessWindowHint |
                       Qt::BypassWindowManagerHint | Qt::WindowDoesNotAcceptFocus);
    const QRect screen = m_window->screen() != nullptr
                             ? m_window->screen()->geometry()
                             : QRect(0, 0, m_config.width, m_config.height);
    m_window->setPosition(screen.x() + screen.width() - k_parked_visible_pixels,
                          screen.y() + screen.height() - k_parked_visible_pixels);
    m_window->setVisible(true);

    m_window->installEventFilter(this);
  }
  qInfo().noquote() << QStringLiteral("SOI_FILM: recording %1 fps for %2 s into %3")
                           .arg(m_config.fps)
                           .arg(m_config.seconds, 0, 'f', 2)
                           .arg(m_config.directory);
  m_timer->start();
}

auto FilmRecorder::grab_frame() -> bool {
  const QImage frame = m_window->grabWindow();
  if (frame.isNull()) {
    qCritical() << "SOI_FILM: FAIL - the window produced no frame";
    return false;
  }
  if (m_warmup_frames < k_warmup_frames) {
    ++m_warmup_frames;
    return true;
  }
  if (m_clock + 1e-6 < m_config.start_seconds) {
    return true;
  }
  const QString path = QStringLiteral("%1/frame_%2.png")
                           .arg(m_config.directory)
                           .arg(m_frames_written, 6, 10, QLatin1Char('0'));
  {
    const std::lock_guard<std::mutex> lock(m_pending_mutex);
    if (m_save_failed) {
      qCritical() << "SOI_FILM: FAIL - a frame could not be written under"
                  << m_config.directory;
      return false;
    }
  }
  if (m_commander_trace.isOpen()) {
    const auto* commander = qobject_cast<App::ViewModels::CommanderViewModel*>(
        m_engine->commander_view_model());
    QJsonObject sample =
        commander != nullptr ? commander->film_trace_sample() : QJsonObject{};
    sample.insert(QStringLiteral("frame"), m_frames_written);
    sample.insert(QStringLiteral("film_seconds"), m_clock);
    const auto line = QJsonDocument(sample).toJson(QJsonDocument::Compact) + '\n';
    if (!sample.contains(QStringLiteral("tick")) ||
        m_commander_trace.write(line) != line.size()) {
      qCritical() << "SOI_FILM: FAIL - missing or unwritable commander sample";
      return false;
    }
  }
  if (m_config.draw_cursor && m_cursor_valid) {
    QImage painted = frame.convertToFormat(QImage::Format_ARGB32);
    paint_cursor(painted);
    enqueue_save(path, std::move(painted));
  } else {
    enqueue_save(path, frame);
  }
  ++m_frames_written;
  return true;
}

void FilmRecorder::advance_cursor(double dt) {
  for (auto& ripple : m_ripples) {
    ripple.age += dt;
  }
  std::erase_if(m_ripples, [](const ClickRipple& ripple) {
    return ripple.age >= k_ripple_seconds;
  });
  if (m_fixture == nullptr) {
    return;
  }

  for (const auto& action : m_fixture->actions) {
    if (action.at_seconds <= m_clock) {
      continue;
    }
    if (action.at_seconds - m_clock > k_cursor_lead_seconds) {
      break;
    }
    auto target = resolve_action_pointer(m_engine, m_window, action);
    if (!target.has_value()) {
      continue;
    }
    double arrive_at = action.at_seconds;
    m_drag_active = false;
    if (const auto origin = resolve_drag_origin(m_engine, m_window, action)) {

      const double drag_start = action.at_seconds - k_drag_seconds;
      if (m_clock < drag_start) {
        target = origin;
        arrive_at = drag_start;
      } else {
        m_drag_active = true;
        m_drag_origin = *origin;
      }
    }
    if (!m_cursor_valid) {
      m_cursor = *target;
      m_cursor_valid = true;
      return;
    }
    const double remaining = std::max(0.0, arrive_at - m_clock);
    const double share = std::clamp(dt / std::max(dt, remaining), 0.0, 1.0);

    const double eased = 1.0 - std::pow(1.0 - share, 1.8);
    m_cursor += (*target - m_cursor) * eased;
    return;
  }
}

void FilmRecorder::follow_replay_pointer() {
  const auto pointer = m_engine->replay_view_pointer();
  if (!pointer.has_value()) {
    return;
  }
  const QPointF at(pointer->position.x() * m_config.width,
                   pointer->position.y() * m_config.height);
  const int pressed = pointer->buttons & ~m_replay_pointer_buttons;
  if (pressed != 0) {
    m_ripples.push_back({.at = at, .age = 0.0});
  }
  if ((pressed & App::Session::ReplayViewPointer::k_left) != 0) {
    m_drag_origin = at;
  }
  m_drag_active = (pointer->buttons & App::Session::ReplayViewPointer::k_left) != 0 &&
                  QLineF(m_drag_origin, at).length() > k_replay_drag_pixels;
  m_replay_pointer_buttons = pointer->buttons;
  m_cursor = at;
  m_cursor_valid = true;
}

void FilmRecorder::paint_cursor(QImage& frame) const {
  const qreal scale = std::max(1.0, frame.height() / 1080.0) * 1.7;
  QPainter painter(&frame);
  painter.setRenderHint(QPainter::Antialiasing, true);

  for (const auto& ripple : m_ripples) {
    const qreal t = ripple.age / k_ripple_seconds;
    const qreal radius = (6.0 + 22.0 * t) * scale;
    QColor gold(236, 204, 120);
    gold.setAlphaF(std::clamp(0.9 * (1.0 - t), 0.0, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(gold, 2.4 * scale));
    painter.drawEllipse(ripple.at, radius, radius);
  }

  if (m_drag_active) {

    const QRectF box = QRectF(m_drag_origin, m_cursor).normalized();
    painter.setPen(QPen(QColor(255, 255, 255, 235), 1.6 * scale));
    painter.setBrush(QColor(255, 255, 255, 22));
    painter.drawRect(box);
  }

  QPainterPath arrow;
  arrow.moveTo(0.0, 0.0);
  arrow.lineTo(0.0, 17.0);
  arrow.lineTo(4.2, 13.2);
  arrow.lineTo(7.2, 20.0);
  arrow.lineTo(9.8, 18.8);
  arrow.lineTo(6.9, 12.2);
  arrow.lineTo(12.4, 12.2);
  arrow.closeSubpath();
  painter.translate(m_cursor);
  painter.scale(scale, scale);
  painter.setPen(
      QPen(QColor(12, 10, 8), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  painter.setBrush(QColor(250, 246, 236));
  painter.drawPath(arrow);
}

auto FilmRecorder::eventFilter(QObject* watched, QEvent* event) -> bool {

  if (m_config.background && m_started && watched == m_window &&
      (event->type() == QEvent::UpdateRequest ||
       (event->spontaneous() && event->isInputEvent()))) {
    return true;
  }
  return QObject::eventFilter(watched, event);
}

void FilmRecorder::pump() {
  if (m_engine == nullptr || m_window == nullptr) {
    finish(20);
    return;
  }
  if (m_engine->is_loading()) {
    m_seen_loading = true;

    m_engine->film_step(0.0F);
    return;
  }
  if (!m_seen_loading) {
    return;
  }
  if (!m_started) {
    m_started = true;
    qInfo() << "SOI_FILM: match loaded, film clock starts";
  }

  if (m_warmup_frames < k_warmup_frames) {
    if (!grab_frame()) {
      finish(21);
    }
    return;
  }

  const double dt = 1.0 / static_cast<double>(std::max(1, m_config.fps));
  m_previous_clock = m_clock;
  m_clock += dt;

  if (m_fixture != nullptr) {
    for (const auto& action : actions_between(*m_fixture, m_previous_clock, m_clock)) {
      if (m_config.draw_cursor) {
        if (const auto at = resolve_action_pointer(m_engine, m_window, action)) {
          m_cursor = *at;
          m_cursor_valid = true;
          if (action_is_click(action)) {
            m_ripples.push_back({.at = *at, .age = 0.0});
          }
          m_drag_active = false;
        }
      }
      apply_benchmark_action(m_engine, m_window, action);
    }
  }
  if (m_config.draw_cursor) {
    advance_cursor(dt);
  }
  const auto step_start = std::chrono::steady_clock::now();
  m_engine->film_step(static_cast<float>(dt));
  if (m_config.draw_cursor) {
    follow_replay_pointer();
  }
  const auto step_end = std::chrono::steady_clock::now();

  const int written_before = m_frames_written;
  if (!grab_frame()) {
    finish(21);
    return;
  }

  mix_audio(dt, m_frames_written > written_before);
  const auto grab_end = std::chrono::steady_clock::now();
  if (m_frames_written % 30 == 1) {
    qInfo().noquote()
        << QStringLiteral("SOI_FILM: frame %1 step %2 ms grab+save %3 ms")
               .arg(m_frames_written)
               .arg(std::chrono::duration<double, std::milli>(step_end - step_start)
                        .count(),
                    0,
                    'f',
                    1)
               .arg(std::chrono::duration<double, std::milli>(grab_end - step_end)
                        .count(),
                    0,
                    'f',
                    1);
  }

  const int total_frames =
      static_cast<int>(std::lround(m_config.seconds * m_config.fps));
  if (m_frames_written >= total_frames) {
    finish(0);
  }
}

void FilmRecorder::mix_audio(double dt, bool record) {
  if (!m_config.audio) {
    return;
  }
  m_audio_carry += dt * k_audio_sample_rate;
  const auto frames = static_cast<unsigned>(std::floor(m_audio_carry));
  m_audio_carry -= frames;
  if (frames == 0U) {
    return;
  }
  m_audio_scratch.resize(static_cast<std::size_t>(frames) * k_audio_channels);
  AudioSystem::get_instance().render_offline(m_audio_scratch.data(), frames);
  if (record) {
    m_audio.insert(m_audio.end(), m_audio_scratch.begin(), m_audio_scratch.end());
  }
}

auto FilmRecorder::write_audio() const -> bool {
  QFile file(m_config.directory + QStringLiteral("/audio.wav"));
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return false;
  }
  const auto data_bytes = static_cast<quint32>(m_audio.size() * sizeof(qint16));
  QDataStream out(&file);
  out.setByteOrder(QDataStream::LittleEndian);
  out.writeRawData("RIFF", 4);
  out << static_cast<quint32>(36 + data_bytes);
  out.writeRawData("WAVE", 4);
  out.writeRawData("fmt ", 4);
  out << static_cast<quint32>(16) << static_cast<quint16>(1)
      << static_cast<quint16>(k_audio_channels)
      << static_cast<quint32>(k_audio_sample_rate)
      << static_cast<quint32>(k_audio_sample_rate * k_audio_channels * sizeof(qint16))
      << static_cast<quint16>(k_audio_channels * sizeof(qint16))
      << static_cast<quint16>(16);
  out.writeRawData("data", 4);
  out << data_bytes;
  std::vector<qint16> pcm(m_audio.size());
  for (std::size_t index = 0; index < m_audio.size(); ++index) {
    pcm[index] = static_cast<qint16>(
        std::lround(std::clamp(m_audio[index], -1.0F, 1.0F) * 32767.0F));
  }
  out.writeRawData(reinterpret_cast<const char*>(pcm.data()),
                   static_cast<int>(pcm.size() * sizeof(qint16)));
  return out.status() == QDataStream::Ok;
}

void FilmRecorder::finish(int exit_code) {
  m_timer->stop();
  drain_saves();
  if (m_commander_trace.isOpen() && !m_commander_trace.flush()) {
    qCritical() << "SOI_FILM: FAIL - could not flush commander trace";
    exit_code = 21;
  }
  if (m_config.audio && !write_audio() && exit_code == 0) {
    qCritical() << "SOI_FILM: FAIL - the soundtrack could not be written";
    exit_code = 21;
  }
  {
    const std::lock_guard<std::mutex> lock(m_pending_mutex);
    if (m_save_failed && exit_code == 0) {
      exit_code = 21;
    }
  }
  QJsonObject manifest;
  manifest.insert(QStringLiteral("fps"), m_config.fps);
  manifest.insert(QStringLiteral("frames"), m_frames_written);
  manifest.insert(QStringLiteral("start_seconds"), m_config.start_seconds);
  manifest.insert(QStringLiteral("seconds"),
                  static_cast<double>(m_frames_written) / std::max(1, m_config.fps));
  manifest.insert(QStringLiteral("width"), m_config.width);
  manifest.insert(QStringLiteral("height"), m_config.height);
  QFile file(m_config.directory + QStringLiteral("/film.json"));
  if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    file.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
  }
  if (exit_code == 0) {
    qInfo().noquote() << QStringLiteral("SOI_FILM: PASS - %1 frames in %2")
                             .arg(m_frames_written)
                             .arg(m_config.directory);
  } else {
    qCritical().noquote() << QStringLiteral("SOI_FILM: FAIL - stopped after %1 frames")
                                 .arg(m_frames_written);
  }
  QGuiApplication::exit(exit_code);
}

} // namespace App::Core
