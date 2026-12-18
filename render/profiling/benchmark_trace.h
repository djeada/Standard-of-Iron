#pragma once

#include <QFile>
#include <QString>
#include <QTextStream>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/core/simulation_timing.h"
#include "render/profiling/frame_pacing.h"
#include "render/profiling/frame_profile.h"

namespace Render::Profiling {

// Each row describes a submitted scene. The swap is observed on the following
// render, and GPU queries can arrive several frames later or never. Joining on
// the submission ID also handles missed queries and frames with no GL scene.
class BenchmarkTrace {
public:
  struct Row {
    std::int64_t start_ns{};
    std::int64_t swap_ns{};
    PacingSample timing{};
    std::uint64_t submission{};
    std::uint64_t soldiers{};
    std::uint64_t commands{};
    std::uint64_t batches{};
    std::uint64_t triangles{};
    std::uint64_t actions{};
    std::uint64_t dropped_ticks{};
    std::uint64_t simulation_tick{};
    std::uint64_t humanoid_preparation_us{};
    std::uint64_t animation_input_us{};
    std::uint64_t bpat_us{};
    std::uint64_t layout_us{};
    Engine::Core::Timing::RpgCostSample commander{};
    bool rpg{};
    bool gpu_timed{};
    double shadow_ms{};
    double color_ms{};
    double post_ms{};
  };

  void reserve(std::size_t capacity) { m_rows.reserve(capacity); }
  void reset() { m_rows.clear(); }
  [[nodiscard]] auto rows() const -> const std::vector<Row>& { return m_rows; }

  void observe(std::chrono::steady_clock::time_point start,
               std::int64_t last_swap_ns,
               const PacingSample& timing,
               const FrameProfile& profile,
               std::uint64_t actions) {
    if (!m_rows.empty() && last_swap_ns > m_rows.back().start_ns) {
      m_rows.back().swap_ns = last_swap_ns;
    }
    if (profile.gpu_sample_frame != 0) {
      // The usual distance is three. Stop on older submissions so queries
      // from loading can never attach to a playable frame.
      for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it) {
        if (it->submission == profile.gpu_sample_frame) {
          it->gpu_timed = true;
          it->shadow_ms = profile.gpu_shadow_ms;
          it->color_ms = profile.gpu_color_ms;
          it->post_ms = profile.gpu_post_ms;
          break;
        }
        if (it->submission != 0 && it->submission < profile.gpu_sample_frame) {
          break;
        }
      }
    }
    // Observe cumulative counters without clearing them under the simulation
    // thread. The trace only computes deltas when it is written out.
    namespace Timing = Engine::Core::Timing;
    m_rows.push_back(Row{
        .start_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        start.time_since_epoch())
                        .count(),
        .timing = timing,
        .submission = profile.gpu_submission_frame,
        .soldiers = profile.visible_soldiers,
        .commands = profile.draw_calls,
        .batches = profile.prepared_batches,
        .triangles = profile.triangles,
        .actions = actions,
        .dropped_ticks = profile.dropped_sim_ticks.load(std::memory_order_relaxed),
        .simulation_tick = profile.simulation_tick.load(std::memory_order_relaxed),
        .humanoid_preparation_us =
            profile.humanoid_preparation_us.load(std::memory_order_relaxed),
        .animation_input_us =
            profile.animation_input_sampling_us.load(std::memory_order_relaxed),
        .bpat_us = profile.bpat_playback_us.load(std::memory_order_relaxed),
        .layout_us =
            profile.soldier_layout_generation_us.load(std::memory_order_relaxed),
        .commander = {.motor_us = Timing::commander_motor().value(),
                      .targeting_us = Timing::commander_targeting().value(),
                      .weapon_trace_us = Timing::commander_weapon_trace().value(),
                      .engagement_us = Timing::commander_engagement().value(),
                      .camera_us = Timing::commander_camera().value()},
        .rpg = profile.rpg_view,
    });
  }

  // Defer formatting and I/O until the entire measured interval is over.
  [[nodiscard]] auto write(const QString& path) const -> bool {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
    }
    QTextStream out(&file);
    out.setRealNumberNotation(QTextStream::FixedNotation);
    out.setRealNumberPrecision(6);
    out << "start_ns,swap_ns,submission,cpu_ms,render_ms,gpu_shadow_ms,"
           "gpu_color_ms,gpu_post_ms,rpg,actions,soldiers,commands,batches,"
           "triangles,upload_bytes,asset_work,dropped_ticks,simulation_tick,"
           "humanoid_preparation_us,animation_input_us,bpat_us,layout_us,"
           "motor_us,targeting_us,weapon_trace_us,engagement_us,camera_us";
    for (std::size_t i = 0; i < static_cast<std::size_t>(Phase::_Count); ++i) {
      out << ',' << phase_name(static_cast<Phase>(i)) << "_us";
    }
    out << '\n';
    Engine::Core::Timing::RpgCostSample previous{};
    for (const auto& row : m_rows) {
      out << row.start_ns << ',' << row.swap_ns << ',' << row.submission << ','
          << row.timing.cpu_ms << ',' << row.timing.render_elapsed_ms << ',';
      if (row.gpu_timed) {
        out << row.shadow_ms << ',' << row.color_ms << ',' << row.post_ms;
      } else {
        out << ",,";
      }
      out << ',' << static_cast<int>(row.rpg) << ',' << row.actions << ','
          << row.soldiers << ',' << row.commands << ',' << row.batches << ','
          << row.triangles << ',' << static_cast<std::uint64_t>(row.timing.upload_bytes)
          << ',' << row.timing.asset_work << ',' << row.dropped_ticks << ','
          << row.simulation_tick << ',' << row.humanoid_preparation_us << ','
          << row.animation_input_us << ',' << row.bpat_us << ',' << row.layout_us;
      const auto delta = [&](std::uint64_t current, std::uint64_t before) {
        out << ',';
        if (&row != &m_rows.front() && current >= before) {
          out << current - before;
        }
      };
      delta(row.commander.motor_us, previous.motor_us);
      delta(row.commander.targeting_us, previous.targeting_us);
      delta(row.commander.weapon_trace_us, previous.weapon_trace_us);
      delta(row.commander.engagement_us, previous.engagement_us);
      delta(row.commander.camera_us, previous.camera_us);
      previous = row.commander;
      for (const auto us : row.timing.phase_us) {
        out << ',' << us;
      }
      out << '\n';
    }
    out.flush();
    return out.status() == QTextStream::Ok && file.flush();
  }

private:
  std::vector<Row> m_rows;
};

} // namespace Render::Profiling
