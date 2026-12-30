#include <QCoreApplication>

#include <algorithm>
#include <cmath>

#include "app/mission/mission_runtime.h"
#include "app/viewmodels/mission_view_model.h"
#include "app/world/minimap_manager.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/mission/campaign_manager.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/spawn_type.h"
#include "game/util/asset_text.h"

namespace App::Mission {
namespace {

using namespace Engine::Core;

auto commander_position(World& world, int owner) -> std::optional<QVector3D> {
  for (auto [id, commander, unit, transform] : world.view<const CommanderComponent,
                                                          const UnitComponent,
                                                          const TransformComponent>()) {
    (void)commander;
    if (unit.owner_id == owner && unit.health > 0 &&
        !world.has<PendingRemovalComponent>(id)) {
      return QVector3D(transform.position.x, 0, transform.position.z);
    }
  }
  return std::nullopt;
}

auto post_at(World& world, const QVector3D& site) -> EntityID {
  for (auto [id, capture, unit, transform] : world.view<const CaptureComponent,
                                                        const UnitComponent,
                                                        const TransformComponent>()) {
    (void)capture;
    if (unit.health > 0 && !world.has<PendingRemovalComponent>(id) &&
        std::hypot(transform.position.x - site.x(), transform.position.z - site.z()) <
            4.0F) {
      return id;
    }
  }
  return NULL_ENTITY;
}

} // namespace

// The watch has no prescribed route. Keep the primary objectives on the map
// while giving the nearest rescue or active fight the commander's attention.
void MissionRuntime::publish_watch(const MissionBinding& binding) {
  if (binding.world == nullptr || binding.campaign == nullptr ||
      !binding.campaign->current_mission_definition().has_value()) {
    return;
  }
  auto& world = *binding.world;
  auto& rings = world.render_effects_frame().capture_rings;
  rings.clear();
  const auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  if (undead == nullptr) {
    return;
  }
  const auto& mission = *binding.campaign->current_mission_definition();
  const auto commander = commander_position(world, binding.local_owner_id);
  const auto shrines = undead->shrine_markers();
  QVariantList sites;
  QVariantList pins;
  QVariantMap focus;
  int best_rank = 0;
  int nearest = 0;
  int rescued = 0;
  bool first_post = true;

  const auto add_site = [&](QVariantMap site, const QVector3D& at, EntityID id) {
    const int distance =
        commander ? static_cast<int>(std::lround(
                        std::hypot(at.x() - commander->x(), at.z() - commander->z())))
                  : -1;
    site["world_x"] = at.x();
    site["world_y"] = at.y();
    site["world_z"] = at.z();
    site["distance"] = distance;
    const auto* capture = world.try_get<CaptureComponent>(id);
    if (capture && !capture->capture_blocked && !site.value("complete").toBool()) {
      site["contested"] = capture->contested;
      site["radius"] = static_cast<int>(CaptureComponent::k_radius);
      if ((distance >= 0 && distance <= 24) ||
          capture->capturing_player_id == binding.local_owner_id) {
        rings.push_back({.position = at + QVector3D(0.0F, 0.08F, 0.0F),
                         .radius = CaptureComponent::k_radius,
                         .contested = capture->contested || capture->receding});
      }
    }
    if (capture && capture->capturing_player_id == binding.local_owner_id &&
        capture->capture_progress > 0 && capture->required_time > 0) {
      site["receding"] = capture->receding;
      site["progress"] = std::clamp(
          static_cast<int>(100 * capture->capture_progress / capture->required_time),
          1,
          100);
    }
    sites.append(site);
    if (site.value("complete").toBool()) {
      return;
    }
    const bool post = site.value("post").toBool();
    const bool side = site.value("optional").toBool();
    if (binding.minimap != nullptr && binding.minimap->has_minimap()) {
      float nx = 0.0F;
      float ny = 0.0F;
      if (binding.minimap->world_to_normalized(at.x(), at.z(), nx, ny)) {
        pins.append(QVariantMap{{"nx", std::clamp(nx, 0.0F, 1.0F)},
                                {"ny", std::clamp(ny, 0.0F, 1.0F)},
                                {"id", site.value("id")},
                                {"title", site.value("name")},
                                {"lost", site.value("lost").toBool()},
                                {"post", post},
                                {"optional", side}});
      }
    }
    // A close fight or capture takes precedence. Further out, point to
    // the next primary objective unless a post is within a short march.
    int rank = !post && !side ? 1 : 0;
    if (distance >= 0) {
      if (post && distance <= (site.value("first_post").toBool() ? 54 : 22)) {
        rank = 2;
      }
      if (!post && distance <= 26) {
        rank = 3;
      }
      if (site.contains("progress") || (post && distance <= 12)) {
        rank = 4;
      }
    }
    if (rank > best_rank || (rank > 1 && rank == best_rank && distance < nearest)) {
      best_rank = rank;
      nearest = distance;
      focus = site;
    }
  };

  const auto add_shrines = [&](const auto& conditions, bool optional) {
    for (const auto& goal : conditions) {
      if (!goal.zone_id) {
        continue;
      }
      const auto shrine = std::ranges::find(
          shrines,
          *goal.zone_id,
          &Game::Systems::UndeadAwakeningSystem::ShrineMarker::zone_id);
      if (shrine == shrines.end()) {
        continue;
      }
      const bool hold = goal.type == QStringLiteral("purify_shrine");
      const auto name =
          shrine->name.isEmpty()
              ? Game::Util::tr_asset(Game::Util::k_missions_context, goal.description)
              : Game::Util::tr_asset(Game::Util::k_maps_context, shrine->name);
      int guards = 0;
      for (const auto& group : shrine->supporting_groups) {
        guards += group.count;
      }
      const auto threat =
          shrine->supporting_groups.size() == 1
              ? Game::Units::spawn_typeToQString(shrine->supporting_groups.front().type)
              : QString{};
      add_site(
          {{"name", name},
           {"threat", threat},
           {"support", guards},
           {"id", shrine->zone_id},
           {"optional", optional},
           {"awakened", shrine->awakened},
           {"cleared", shrine->cleared},
           {"hold", hold},
           {"complete", hold ? shrine->purified : shrine->cleared},
           {"wave", shrine->wave},
           {"waves", shrine->waves},
           {"guardians", shrine->guardians},
           {"next_rising", static_cast<int>(std::ceil(shrine->next_rising_seconds))}},
          shrine->world_position,
          undead->anchor_entity(shrine->zone_id));
    }
  };
  add_shrines(mission.victory_conditions, false);
  add_shrines(mission.optional_objectives, true);

  for (const auto& wave : m_waves.pending_waves()) {
    if (!wave.reinforcement || !wave.capture_site ||
        wave.owner_id != binding.local_owner_id) {
      continue;
    }
    const bool opening_rescue = first_post;
    first_post = false;
    // Rescue happens only once. The same post may need retaking many times.
    if (wave.spawned) {
      ++rescued;
    }
    const auto id = post_at(world, *wave.capture_site);
    const auto* unit = world.try_get<UnitComponent>(id);
    const auto* at = world.try_get<TransformComponent>(id);
    if (!unit || !at || unit->owner_id == binding.local_owner_id) {
      continue;
    }
    int squads = 0;
    for (const auto& group : wave.composition) {
      squads += group.count;
    }
    add_site(
        {{"post", true},
         {"id", QStringLiteral("post/") + wave.label},
         {"first_post", opening_rescue},
         {"name", Game::Util::tr_asset(Game::Util::k_missions_context, wave.label)},
         {"squads", wave.spawned ? 0 : squads},
         {"lost", unit->owner_id > 0}},
        QVector3D(at->position.x, at->position.y, at->position.z),
        id);
  }
  const auto tale = m_waves.watch_status(world, binding.local_owner_id);
  const auto muster = tale.value("muster").toMap();
  if (!muster.isEmpty() && binding.minimap && binding.minimap->has_minimap()) {
    float nx = 0.0F;
    float ny = 0.0F;
    if (binding.minimap->world_to_normalized(
            muster.value("x").toFloat(), muster.value("z").toFloat(), nx, ny)) {
      pins.append(
          QVariantMap{{"nx", std::clamp(nx, 0.0F, 1.0F)},
                      {"ny", std::clamp(ny, 0.0F, 1.0F)},
                      {"id", QStringLiteral("iron_way")},
                      {"title", QCoreApplication::translate("WatchField", "Iron Way")},
                      {"optional", true}});
    }
  }
  m_mission_view_model->set_watch({{"sites", sites},
                                   {"tale", tale},
                                   {"focus", focus},
                                   {"pins", pins},
                                   {"rescued", rescued},
                                   {"elapsed", static_cast<int>(m_waves.elapsed())}});
}

} // namespace App::Mission
