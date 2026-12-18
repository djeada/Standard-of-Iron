#pragma once

#include "render/profiling/asset_counters.h"

class QOpenGLDebugLogger;

#include <QOpenGLTextureBlitter>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickFramebufferObject>
#include <QString>
#include <QStringList>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/core/presentation_coverage.h"
#include "render/frame/frame_cadence.h"
#include "render/profiling/benchmark_trace.h"
#include "render/profiling/frame_pacing.h"
#include "render/profiling/frame_profile.h"

class GameEngine;

class GLView : public QQuickFramebufferObject {
  Q_OBJECT
  QML_ELEMENT
public:
  GLView();

  [[nodiscard]] auto createRenderer() const -> Renderer* override;

  Q_PROPERTY(QObject* engine READ engine WRITE set_engine NOTIFY engine_changed)
  Q_PROPERTY(bool rendererReady READ is_renderer_ready NOTIFY renderer_ready)
  [[nodiscard]] auto engine() const -> QObject*;
  void set_engine(QObject* eng);
  [[nodiscard]] auto is_renderer_ready() const noexcept -> bool {
    return m_renderer_ready;
  }

protected:
  auto updatePaintNode(QSGNode* node, UpdatePaintNodeData* data) -> QSGNode* override;
  void itemChange(ItemChange change, const ItemChangeData& value) override;

signals:
  void engine_changed();
  void renderer_ready();

private slots:
  void notify_renderer_ready();

private:
  static constexpr int k_interface_wait_limit_ms = 1000;

  void release_renderer_creation();

  QPointer<GameEngine> m_engine;
  bool m_renderer_ready = false;
  bool m_interface_presented = false;
  QMetaObject::Connection m_frame_counter;

  class GLRenderer : public QQuickFramebufferObject::Renderer {
  public:
    explicit GLRenderer(QPointer<GLView> view, QPointer<GameEngine> engine);
    ~GLRenderer() override;
    void render() override;
    auto
    createFramebufferObject(const QSize& size) -> QOpenGLFramebufferObject* override;
    void synchronize(QQuickFramebufferObject* item) override;

  private:
    QPointer<GLView> m_view;
    QPointer<GameEngine> m_engine;
    Render::FrameCadence m_cadence;

    QSize m_item_pixel_size;
    bool m_resize_requested = false;
    QOpenGLTextureBlitter m_software_blitter;
    bool m_ready_reported = false;

    bool m_item_visible = true;
    QStringList m_pending_commander_speakers;
    QSize m_size;
    std::chrono::steady_clock::time_point m_last_frame_time{};
    std::chrono::steady_clock::time_point m_last_render_end{};
    std::chrono::steady_clock::time_point m_benchmark_created_time{};
    std::chrono::steady_clock::time_point m_benchmark_ready_time{};
    std::chrono::steady_clock::time_point m_benchmark_previous_frame_time{};
    Render::Profiling::FramePacing m_frame_pacing;
    Render::Profiling::BenchmarkTrace m_benchmark_trace;
    QString m_benchmark_trace_path;
    Render::Profiling::PacingSample m_previous_pacing_sample;
    std::uint64_t m_pacing_upload_bytes = 0;
    std::uint64_t m_pacing_asset_work = 0;
    std::array<std::uint64_t, Render::Profiling::AssetCounters::k_count>
        m_playable_asset_baseline{};
    std::array<std::uint64_t, Engine::Core::PresentationCoverage::k_count>
        m_playable_coverage_baseline{};
    std::int64_t m_pacing_previous_swap_ns = 0;
    double m_benchmark_seconds = 0.0;
    QString m_benchmark_output;
    bool m_benchmark_complete = false;
    bool m_benchmark_use_preset_scale = false;
    std::vector<double> m_benchmark_render_ms;
    std::vector<double> m_benchmark_update_ms;
    std::vector<double> m_benchmark_thread_cpu_ms;
    std::unique_ptr<QOpenGLDebugLogger> m_gl_debug_logger;
    bool m_gl_debug_checked = false;
    std::vector<double> m_benchmark_gpu_shadow_ms;
    std::vector<double> m_benchmark_gpu_color_ms;
    std::vector<double> m_benchmark_gpu_wait_ms;
    std::vector<double> m_benchmark_wall_interval_ms;
    std::uint64_t m_benchmark_draw_calls = 0;
    std::uint64_t m_benchmark_visible_soldiers = 0;
    std::uint64_t m_benchmark_soldiers_lod_full = 0;
    std::uint64_t m_benchmark_soldiers_lod_minimal = 0;
    std::array<std::uint64_t, Render::Profiling::FrameProfile::k_draw_cmd_slots>
        m_benchmark_draw_cmd_counts{};
    std::uint64_t m_benchmark_snapshot_cache_bytes = 0;
    std::uint64_t m_benchmark_prepared_batches = 0;
    std::uint64_t m_benchmark_instanced_batches = 0;
    std::uint64_t m_benchmark_rigged_commands = 0;
    std::uint64_t m_benchmark_rigged_instanced_draws = 0;
    std::uint64_t m_benchmark_rigged_instanced_instances = 0;
    std::uint64_t m_benchmark_rigged_single_draws = 0;
    std::uint64_t m_benchmark_shadow_cache_hits = 0;
    std::uint64_t m_benchmark_shadow_casters_dropped = 0;
    std::uint64_t m_benchmark_shadow_cache_misses = 0;
    std::uint64_t m_benchmark_shadow_cache_bypasses = 0;
    std::array<std::uint64_t, 16> m_benchmark_triangles_by_type{};
    std::array<std::uint64_t,
               static_cast<std::size_t>(Render::Profiling::Phase::_Count)>
        m_benchmark_phase_us{};
    std::uint64_t m_benchmark_world_us = 0;
    std::uint64_t m_benchmark_visibility_us = 0;
    std::uint64_t m_benchmark_minimap_us = 0;
    std::uint64_t m_benchmark_weather_us = 0;
    std::uint64_t m_benchmark_victory_us = 0;
    std::uint64_t m_benchmark_view_model_us = 0;
    double m_benchmark_loading_seconds = 0.0;
    std::uint64_t m_benchmark_render_allocations = 0;
    std::uint64_t m_benchmark_render_allocated_bytes = 0;
    std::uint64_t m_benchmark_post_load_work_seen = 0;
    std::uint64_t m_benchmark_frames_with_post_load_work = 0;
    std::int64_t m_benchmark_first_post_load_frame = -1;
    std::int64_t m_benchmark_last_post_load_frame = -1;

    void reset_runtime_benchmark_samples();

    int m_film_fps{0};

    void warm_commander_portraits();
    [[nodiscard]] auto scaled_framebuffer_size(const QSize& item_pixels) const -> QSize;
    void observe_runtime_benchmark(std::chrono::steady_clock::time_point frame_start,
                                   double update_ms,
                                   double render_ms,
                                   double thread_cpu_ms);
    void finish_runtime_benchmark();
  };
};
