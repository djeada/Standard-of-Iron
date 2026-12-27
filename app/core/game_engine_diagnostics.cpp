#include "app/core/game_engine.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "game/core/world.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/profiling/performance_report.h"
#include "render/scene/scene_renderer.h"

bool GameEngine::release_self_test_mission_ready() const {
  return renderer_initialized() && !is_loading() &&
         m_match_setup_view_model->is_mission_match() && m_world != nullptr &&
         m_world->entity_count() > 0U && m_runtime.last_error.isEmpty();
}

QString GameEngine::release_self_test_pending_reason() const {
  QStringList pending;
  if (!m_runtime.initialized) {
    pending << QStringLiteral("engine not initialized");
  }

  if (m_loading_overlay.loading_world()) {
    pending << QStringLiteral("still loading (stage: %1, progress %2%)")
                   .arg(loading_stage_text())
                   .arg(static_cast<int>(loading_progress() * 100.0F));
  }
  if (m_loading_overlay.active()) {
    pending << m_loading_overlay.describe(
        m_renderer != nullptr, m_renderer && m_renderer->resources() != nullptr);
  }
  if (!m_match_setup_view_model->is_mission_match()) {
    pending << QStringLiteral("mission context is not an authored mission");
  }
  if (m_world == nullptr) {
    pending << QStringLiteral("no world");
  } else if (m_world->entity_count() == 0U) {
    pending << QStringLiteral("world has no entities");
  }
  if (!m_runtime.last_error.isEmpty()) {
    pending << QStringLiteral("error: %1").arg(m_runtime.last_error);
  }
  if (pending.isEmpty()) {
    return QStringLiteral("nothing pending");
  }
  return pending.join(QStringLiteral("; "));
}

auto GameEngine::scatter_memory_report() -> QJsonObject {
  const auto frame_lock = lock_frame();
  if (m_scatter == nullptr) {
    return {};
  }
  struct Totals {
    qint64 instances = 0;
    qint64 cpu = 0;
    qint64 gpu = 0;
    qint64 budget = 0;
    qint64 budget_bytes = 0;
    bool budget_hit = false;

    void add(const Totals& layer) {
      instances += layer.instances;
      cpu += layer.cpu;
      gpu += layer.gpu;
      budget += layer.budget;
      budget_bytes += layer.budget_bytes;
      budget_hit = budget_hit || layer.budget_hit;
    }

    auto json() const -> QJsonObject {
      return {{QStringLiteral("instances"), instances},
              {QStringLiteral("cpu_bytes"), cpu},
              {QStringLiteral("gpu_reserved_bytes"), gpu},
              {QStringLiteral("budget_instances"), budget},
              {QStringLiteral("budget_bytes"), budget_bytes},
              {QStringLiteral("budget_hit"), budget_hit}};
    }
  };

  Totals totals;
  QJsonObject layers;
  for (const auto& layer : m_scatter->memory()) {
    const Totals usage{.instances = static_cast<qint64>(layer.instances),
                       .cpu = static_cast<qint64>(layer.cpu_bytes),
                       .gpu = static_cast<qint64>(layer.gpu_reserved_bytes),
                       .budget = static_cast<qint64>(layer.budget),
                       .budget_bytes =
                           static_cast<qint64>(layer.budget * layer.instance_stride),
                       .budget_hit = layer.budget_hit};
    totals.add(usage);
    layers.insert(QString::fromLatin1(Render::GL::scatter_species_name(layer.species)),
                  usage.json());
  }
  auto report = totals.json();
  report.insert(QStringLiteral("layers"), layers);
  return report;
}

auto GameEngine::simulation_profile_report() -> QJsonObject {
  const auto frame_lock = lock_frame();
  if (m_world == nullptr || !m_world->system_profiler().enabled()) {
    return {};
  }
  return Render::Profiling::system_profiler_json(m_world->system_profiler());
}
