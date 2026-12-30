#include <QColor>
#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "app/core/client_context.h"
#include "app/input/viewport_state.h"
#include "app/viewmodels/orders_view_model.h"
#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"
#include "scene/camera.h"

namespace App::ViewModels {
namespace {

auto owner_colour(const Game::Systems::OwnerRegistry& owners, int id) -> QColor {
  const auto rgb = owners.get_owner_color(id);
  return QColor::fromRgbF(rgb[0], rgb[1], rgb[2]);
}

} // namespace

auto OrdersViewModel::battlefield_marks(bool banners) const -> QVariantMap {
  using namespace Engine::Core;
  const auto lock = m_host.try_lock_frame();
  if (!lock.owns_lock()) {
    return {{QStringLiteral("busy"), true}};
  }
  auto* world = m_context.world;
  const auto* camera = m_context.active_camera;
  const auto* view = m_context.viewport;
  if (!world || !camera || !view || view->width <= 0 || view->height <= 0) {
    return {};
  }

  auto& session = Game::Session::session_for(*world);
  const auto& owners = session.owners();
  const auto& fog = session.visibility();
  const int local = m_context.local_owner_id;
  const auto seen = [&](int owner, float x, float z) {
    return owner == local || !fog.is_initialized() || fog.is_visible_world(x, z);
  };
  const auto projector = camera->screen_projector(view->width, view->height);
  const auto in_view = [&](const QVector3D& position, int margin) {
    QPointF p;
    return projector.project(position, p) && p.x() >= -margin &&
           p.x() <= view->width + margin && p.y() >= -margin &&
           p.y() <= view->height + margin;
  };
  const bool show_units = banners || camera->get_distance() >= 48.0F;
  QVariantMap commander;
  QVariantList units;
  QVariantList captures;
  QVariantList veins;
  for (auto [id, unit, transform] :
       world->view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || world->has<PendingRemovalComponent>(id)) {
      continue;
    }
    const auto& p = transform.position;
    const bool own = unit.owner_id == local;
    const bool leader = world->has<CommanderComponent>(id);
    if (leader && own && commander.isEmpty()) {
      // The commander's readout remains available off camera and with no selection.
      commander = {{QStringLiteral("health"), unit.health},
                   {QStringLiteral("maximum"), std::max(1, unit.max_health)}};
    }
    if (const auto* capture = world->try_get<CaptureComponent>(id);
        capture && capture->is_being_captured && capture->capture_progress > 0.0F &&
        seen(unit.owner_id, p.x, p.z)) {
      const auto site = QVector3D(p.x, p.y + 4.0F, p.z);
      if (in_view(site, 30)) {
        const auto progress =
            capture->capture_progress / std::max(0.001F, capture->required_time);
        captures.append(
            QVariantMap{{QStringLiteral("point"), site},
                        {QStringLiteral("ratio"), std::clamp(progress, 0.0F, 1.0F)},
                        {QStringLiteral("colour"),
                         owner_colour(owners, capture->capturing_player_id)},
                        {QStringLiteral("blocked"), capture->capture_blocked}});
      }
    }
    if (!show_units || !Game::Units::is_troop_spawn(unit.spawn_type) ||
        Game::Core::is_neutral_owner(unit.owner_id) || !seen(unit.owner_id, p.x, p.z)) {
      continue;
    }
    const auto* cover = world->try_get<ForestCoverComponent>(id);
    if (!own && cover && cover->hidden_from(local)) {
      continue;
    }
    const auto point = QVector3D(p.x, p.y + 2.2F * transform.scale.y, p.z);
    if (in_view(point, 20)) {
      units.append(QVariantMap{
          {QStringLiteral("point"), point},
          {QStringLiteral("colour"), owner_colour(owners, unit.owner_id)},
          {QStringLiteral("enemy"), owners.are_enemies(local, unit.owner_id)},
          {QStringLiteral("leader"), leader},
          {QStringLiteral("type"), Game::Units::spawn_typeToQString(unit.spawn_type)}});
    }
  }

  if (const auto* system = world->get_system<Game::Systems::CursedGoldVeinSystem>()) {
    for (const auto& vein : system->vein_markers()) {
      const auto& p = vein.world_position;
      if (vein.destroyed || !seen(vein.owner_id, p.x(), p.z()) || !in_view(p, 160)) {
        continue;
      }
      const bool own = vein.owner_id == local;
      veins.append(QVariantMap{
          {QStringLiteral("point"), p},
          {QStringLiteral("own"), own},
          {QStringLiteral("seconds"),
           static_cast<int>(std::ceil(vein.seconds_to_payout))},
          {QStringLiteral("gold"), Game::Systems::k_cursed_gold_vein_gold_per_tick},
          {QStringLiteral("damage"), Game::Systems::k_cursed_gold_vein_curse_damage}});
    }
  }

  return {{QStringLiteral("commander"), commander},
          {QStringLiteral("units"), units},
          {QStringLiteral("captures"), captures},
          {QStringLiteral("veins"), veins}};
}

} // namespace App::ViewModels
