#include "building_research.h"

#include <QCoreApplication>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

#include "audio/cue_ids.h"
#include "core/component_gameplay.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "systems/spawn_flare.h"
#include "units/spawn_type.h"

namespace Game::Systems {
namespace {

auto valid_topic(ResearchTopic topic) -> bool {
  return topic == ResearchTopic::Housing || topic == ResearchTopic::Masonry;
}

auto living_philosopher(const Engine::Core::World& world,
                        int owner,
                        Engine::Core::EntityID id) -> bool {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return owner > 0 && unit != nullptr && unit->health > 0 && unit->owner_id == owner &&
         unit->spawn_type == Game::Units::SpawnType::Philosopher &&
         !world.has<Engine::Core::PendingRemovalComponent>(id) &&
         !world.has<Engine::Core::DeathAnimationComponent>(id);
}

void notify_completion(int owner, ResearchTopic topic) {
  const auto message =
      topic == ResearchTopic::Housing
          ? QCoreApplication::translate(
                "BuildingResearch",
                "Housing complete. Each home can now raise %1 civilians.")
                .arg(BuildingResearch::k_upgraded_home_civilians)
          : QCoreApplication::translate(
                "BuildingResearch",
                "Masonry complete. Buildings other than homes gain %1% health.")
                .arg(BuildingResearch::k_masonry_health_percent);
  auto& events = Engine::Core::EventManager::instance();
  events.publish(Engine::Core::MissionAnnouncementEvent::for_owner(owner, message));
  events.publish(Engine::Core::AudioCueEvent::for_owner(
      owner, Game::Audio::Cue::k_alert_objective_complete));
}

} // namespace

auto BuildingResearch::project(int owner, ResearchTopic topic) const -> Project {
  const auto it = m_projects.find({owner, topic});
  return it == m_projects.end() ? Project{} : it->second;
}

auto BuildingResearch::busy(Engine::Core::EntityID philosopher) const -> bool {
  return philosopher != Engine::Core::NULL_ENTITY &&
         std::ranges::any_of(m_projects, [philosopher](const auto& entry) {
           return entry.second.philosopher == philosopher;
         });
}

auto BuildingResearch::can_start(const Engine::Core::World& world,
                                 int owner,
                                 Engine::Core::EntityID philosopher,
                                 ResearchTopic topic) const -> bool {
  const auto status = project(owner, topic);
  return valid_topic(topic) && !status.active() && !status.completed() &&
         living_philosopher(world, owner, philosopher) && !busy(philosopher);
}

auto BuildingResearch::start(const Engine::Core::World& world,
                             int owner,
                             Engine::Core::EntityID philosopher,
                             ResearchTopic topic) -> bool {
  if (!can_start(world, owner, philosopher, topic)) {
    return false;
  }
  m_projects[{owner, topic}].philosopher = philosopher;
  return true;
}

void BuildingResearch::update(Engine::Core::World& world,
                              float seconds,
                              bool check_new_buildings) {
  if (m_projects.empty() || seconds <= 0.0F) {
    return;
  }
  bool refresh = false;
  for (auto& [key, study] : m_projects) {
    const auto [owner, topic] = key;
    if (study.completed()) {
      refresh |= check_new_buildings;
      continue;
    }
    if (!study.active()) {
      continue;
    }
    if (!living_philosopher(world, owner, study.philosopher)) {
      study.philosopher = Engine::Core::NULL_ENTITY;
      const auto message = QCoreApplication::translate(
          "BuildingResearch", "Research paused. Select another philosopher to resume.");
      Engine::Core::EventManager::instance().publish(
          Engine::Core::MissionAnnouncementEvent::for_owner(owner, message));
      continue;
    }
    study.elapsed = std::min(study.elapsed + seconds, k_study_seconds);
    if (study.completed()) {
      study.philosopher = Engine::Core::NULL_ENTITY;
      refresh = true;
      notify_completion(owner, topic);
    }
  }
  if (refresh) {
    apply_upgrades(world);
  }
}

void BuildingResearch::apply_upgrades(Engine::Core::World& world) const {
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.building_upgraded || unit.health <= 0 ||
        !Game::Units::is_building_spawn(unit.spawn_type)) {
      continue;
    }
    const bool home = unit.spawn_type == Game::Units::SpawnType::Home;
    const auto topic = home ? ResearchTopic::Housing : ResearchTopic::Masonry;
    if (!project(unit.owner_id, topic).completed()) {
      continue;
    }
    if (home) {
      auto* prod = world.try_get<Engine::Core::ProductionComponent>(id);
      if (prod == nullptr) {
        continue;
      }
      // Only fund the extra slots. Orders already in the queue have been paid for.
      const int extra = std::max(0, k_upgraded_home_civilians - prod->max_units);
      prod->max_units += extra;
      prod->manpower_available += extra * std::max(0, prod->villager_cost);
    } else {
      // Preserve the fraction of health remaining, including on damaged walls.
      const int before = std::max(1, unit.max_health);
      unit.max_health = before + before * k_masonry_health_percent / 100;
      unit.health =
          std::clamp(static_cast<int>(std::lround(static_cast<double>(unit.health) *
                                                  unit.max_health / before)),
                     1,
                     unit.max_health);
    }
    unit.building_upgraded = true;
    if (world.presentation_enabled()) {
      attach_spawn_flare(
          world, id, unit.spawn_type, Engine::Core::SpawnFlareStyle::Upgrade);
    }
  }
}

auto BuildingResearch::serialize() const -> QJsonArray {
  QJsonArray entries;
  for (const auto& [key, study] : m_projects) {
    entries.append(QJsonObject{{"owner", key.first},
                               {"topic", static_cast<int>(key.second)},
                               {"philosopher", QString::number(study.philosopher)},
                               {"elapsed", static_cast<double>(study.elapsed)}});
  }
  return entries;
}

void BuildingResearch::restore(const QJsonArray& projects) {
  m_projects.clear();
  for (const auto entry : projects) {
    const auto obj = entry.toObject();
    const int owner = obj.value("owner").toInt();
    const int topic = obj.value("topic").toInt(-1);
    if (owner <= 0 || topic < 0 || topic > static_cast<int>(ResearchTopic::Masonry)) {
      continue;
    }
    auto& study = m_projects[{owner, static_cast<ResearchTopic>(topic)}];
    study.elapsed = std::clamp(
        static_cast<float>(obj.value("elapsed").toDouble()), 0.0F, k_study_seconds);
    const auto id = obj.value("philosopher").toString().toULongLong();
    if (!study.completed() && !busy(id)) {
      study.philosopher = id;
    }
  }
}

} // namespace Game::Systems
