#include "strategic_world.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <utility>

namespace Game::Strategic {

namespace {

constexpr std::array<std::pair<EffectOp, const char*>, 13> k_effect_ops = {{
    {EffectOp::SetController, "set_controller"},
    {EffectOp::SetContested, "set_contested"},
    {EffectOp::SetRouteStatus, "set_route_status"},
    {EffectOp::SetPort, "set_port"},
    {EffectOp::SetFortification, "set_fortification"},
    {EffectOp::SetGarrison, "set_garrison"},
    {EffectOp::MoveArmy, "move_army"},
    {EffectOp::SetArmyStrength, "set_army_strength"},
    {EffectOp::ScaleArmy, "scale_army"},
    {EffectOp::CreateArmy, "create_army"},
    {EffectOp::DisbandArmy, "disband_army"},
    {EffectOp::SetCommander, "set_commander"},
    {EffectOp::SetFlag, "set_flag"},
}};

template <typename Items>
auto by_id(Items& items, const QString& id) -> decltype(&items.front()) {
  const auto it = std::find_if(
      items.begin(), items.end(), [&](const auto& entry) { return entry.id == id; });
  return it == items.end() ? nullptr : &*it;
}

// QVector may detach on a write. Compute the offset while the const pointer
// still refers to this vector's storage, then request the writable element.
template <typename T>
auto writable(QVector<T>& items, const T* found) -> T* {
  if (found == nullptr) {
    return nullptr;
  }
  const auto offset = found - items.constData();
  return &items[offset];
}

struct EntityLabel {
  EntityKind kind;
  const QString* name;
  const Route* unnamed_route = nullptr;
};

// The order matters for a partially edited world with overlapping ids.
// Both the editor's entity selection and its labels must agree on the winner.
auto resolve(const WorldDefinition& def, const QString& id) -> EntityLabel {
  if (const auto* site = def.site(id)) {
    return {EntityKind::Site, &site->name};
  }
  if (const auto* route = def.route(id)) {
    return {EntityKind::Route, &route->name, route->name.isEmpty() ? route : nullptr};
  }
  if (const auto* region = def.region(id)) {
    return {EntityKind::Region, &region->name};
  }
  if (const auto* army = def.initial_state.army(id)) {
    return {EntityKind::Army, &army->name};
  }
  if (const auto* commander = def.commander(id)) {
    return {EntityKind::Commander, &commander->name};
  }
  if (const auto* faction = def.faction(id)) {
    return {EntityKind::Faction, &faction->name};
  }
  if (const auto* event = def.event(id)) {
    return {EntityKind::Event, &event->name};
  }
  EntityLabel result{EntityKind::None, nullptr};
  for (const auto& event : def.events) {
    for (const auto& effect : event.effects) {
      if (effect.op != EffectOp::CreateArmy || effect.target != id) {
        continue;
      }
      result.kind = EntityKind::Army;
      if (!effect.name.isEmpty()) {
        return {result.kind, &effect.name};
      }
    }
  }
  return result;
}

auto allied(const WorldDefinition& def,
            const QString& first,
            const QString& second) -> bool {
  const auto* a = def.faction(first);
  const auto* b = def.faction(second);
  return (a != nullptr && a->allies.contains(second)) ||
         (b != nullptr && b->allies.contains(first));
}

} // namespace

auto to_string(EffectOp op) -> QString {
  for (const auto& [entry, name] : k_effect_ops) {
    if (entry == op) {
      return QString::fromLatin1(name);
    }
  }
  return {};
}

auto effect_op_from_string(const QString& text) -> std::optional<EffectOp> {
  const QString key = text.trimmed().toLower();
  for (const auto& [entry, name] : k_effect_ops) {
    if (key == QLatin1String(name)) {
      return entry;
    }
  }
  return std::nullopt;
}

auto to_string(EntityKind kind) -> QString {
  switch (kind) {
  case EntityKind::None:
    return QStringLiteral("none");
  case EntityKind::Faction:
    return QStringLiteral("faction");
  case EntityKind::Region:
    return QStringLiteral("region");
  case EntityKind::Site:
    return QStringLiteral("site");
  case EntityKind::Route:
    return QStringLiteral("route");
  case EntityKind::Army:
    return QStringLiteral("army");
  case EntityKind::Commander:
    return QStringLiteral("commander");
  case EntityKind::Event:
    return QStringLiteral("event");
  }
  return {};
}

auto ResourceProfile::total() const -> int {
  int sum = 0;
  for (const int value : values) {
    sum += value;
  }
  return sum;
}

auto WorldState::army(const QString& id) const -> const ArmyState* {
  return by_id(armies, id);
}

auto WorldState::army(const QString& id) -> ArmyState* {
  return by_id(armies, id);
}

auto WorldState::armies_at(const QString& site) const -> QVector<const ArmyState*> {
  QVector<const ArmyState*> out;
  for (const auto& entry : armies) {
    if (entry.location == site) {
      out.append(&entry);
    }
  }
  return out;
}

auto WorldEvent::date_label() const -> QString {
  QString season_name = to_string(season);
  if (!season_name.isEmpty()) {
    season_name[0] = season_name[0].toUpper();
  }
  return QStringLiteral("%1, %2").arg(format_year(year), season_name);
}

template <typename T>
auto WorldDefinition::find_in(const QVector<T>& items,
                              QHash<QString, int>& index,
                              const QString& id) const -> const T* {
  if (id.isEmpty()) {
    return nullptr;
  }
  const int cached = index.value(id, -1);
  if (cached >= 0 && cached < items.size() && items[cached].id == id) {
    return &items[cached];
  }
  // An unsuccessful lookup is common when resolving an id across kinds.
  // Leave the other hot entries intact instead of rebuilding on every miss.
  const auto* item = by_id(items, id);
  if (item == nullptr) {
    if (cached >= 0) {
      index.remove(id);
    }
    return nullptr;
  }
  if (index.size() >= items.size() && cached < 0) {
    index.clear();
  }
  index.insert(id, static_cast<int>(item - items.constData()));
  return item;
}

auto WorldDefinition::faction(const QString& id) const -> const Faction* {
  return by_id(factions, id);
}

auto WorldDefinition::region(const QString& id) const -> const Region* {
  return find_in(regions, m_region_index, id);
}

auto WorldDefinition::site(const QString& id) const -> const Site* {
  return find_in(sites, m_site_index, id);
}

auto WorldDefinition::route(const QString& id) const -> const Route* {
  return find_in(routes, m_route_index, id);
}

auto WorldDefinition::commander(const QString& id) const -> const CommanderRecord* {
  return by_id(commanders, id);
}

auto WorldDefinition::event(const QString& id) const -> const WorldEvent* {
  return by_id(events, id);
}

auto WorldDefinition::site_mut(const QString& id) -> Site* {
  return writable(sites, site(id));
}

auto WorldDefinition::route_mut(const QString& id) -> Route* {
  return writable(routes, route(id));
}

auto WorldDefinition::region_mut(const QString& id) -> Region* {
  return writable(regions, region(id));
}

auto WorldDefinition::kind_of(const QString& id) const -> EntityKind {
  return id.isEmpty() ? EntityKind::None : resolve(*this, id).kind;
}

auto WorldDefinition::display_name(const QString& id) const -> QString {
  const auto label = resolve(*this, id);
  if (label.unnamed_route == nullptr) {
    return label.name == nullptr ? id : *label.name;
  }
  // An invalid endpoint can itself name this route. Report its raw id
  // instead of recursively formatting the same route during validation.
  const auto endpoint = [&](const QString& key) {
    const auto* entry = site(key);
    return entry == nullptr ? key : entry->name;
  };
  return QStringLiteral("%1 – %2").arg(endpoint(label.unnamed_route->from),
                                       endpoint(label.unnamed_route->to));
}

auto WorldDefinition::routes_at(const QString& site_id) const -> QVector<const Route*> {
  QVector<const Route*> out;
  for (const auto& entry : routes) {
    if (entry.touches(site_id)) {
      out.append(&entry);
    }
  }
  return out;
}

auto WorldDefinition::sites_in(const QString& region_id) const -> QVector<const Site*> {
  QVector<const Site*> out;
  for (const auto& entry : sites) {
    if (entry.region == region_id) {
      out.append(&entry);
    }
  }
  return out;
}

auto WorldDefinition::resolve_campaign_region(const QString& world_region_id) const
    -> const Region* {
  if (const auto* direct = region(world_region_id)) {
    return direct;
  }
  for (const auto& entry : regions) {
    for (const auto& district : entry.districts) {
      if (district.id == world_region_id) {
        return &entry;
      }
    }
  }
  return nullptr;
}

auto WorldDefinition::site_for_mission(const QString& mission) const -> const Site* {
  if (mission.isEmpty()) {
    return nullptr;
  }
  for (const auto& entry : sites) {
    if (entry.battlefield.mission == mission) {
      return &entry;
    }
  }
  return nullptr;
}

auto WorldDefinition::route_polyline(const Route& route) const -> QVector<LonLat> {
  QVector<LonLat> out;
  if (const auto* start = site(route.from)) {
    out.append(start->position);
  }
  out.append(route.waypoints);
  if (const auto* end = site(route.to)) {
    out.append(end->position);
  }
  return out;
}

auto WorldDefinition::route_geodesic_km(const Route& route) const -> double {
  const auto* start = site(route.from);
  const auto* end = site(route.to);
  if (start == nullptr || end == nullptr) {
    return 0.0;
  }
  return great_circle_km(start->position, end->position);
}

auto WorldDefinition::route_length_km(const Route& route) const -> double {
  if (route.length_km > 0.0) {
    return route.length_km;
  }
  const QVector<LonLat> line = route_polyline(route);
  double sum = 0.0;
  for (int i = 1; i < line.size(); ++i) {
    sum += great_circle_km(line[i - 1], line[i]);
  }
  const double factor = route.waypoints.isEmpty()
                            ? route_detour_factor(route.kind)
                            : 1.0 + ((route_detour_factor(route.kind) - 1.0) * 0.5);
  return sum * factor;
}

auto WorldDefinition::route_days(const Route& route) const -> double {
  return route_length_km(route) / march_speed_km_per_day(route.kind);
}

auto WorldDefinition::unique_id(const QString& stem) const -> QString {
  QString base = stem.trimmed().toLower();
  static const QRegularExpression k_non_id(QStringLiteral("[^a-z0-9_]+"));
  base.replace(k_non_id, QStringLiteral("_"));
  if (base.isEmpty()) {
    base = QStringLiteral("entity");
  }
  QString candidate = base;
  int suffix = 2;
  while (kind_of(candidate) != EntityKind::None) {
    candidate = QStringLiteral("%1_%2").arg(base).arg(suffix++);
  }
  return candidate;
}

auto site_controller(const WorldDefinition& def,
                     const WorldState& state,
                     const QString& site) -> QString {
  const auto it = state.sites.find(site);
  if (it != state.sites.end() && !it->second.controller.isEmpty()) {
    return it->second.controller;
  }
  if (const auto* entry = def.site(site)) {
    return region_controller(def, state, entry->region);
  }
  return QString::fromLatin1(k_neutral_faction);
}

auto region_controller(const WorldDefinition&,
                       const WorldState& state,
                       const QString& region) -> QString {
  const auto it = state.regions.find(region);
  if (it != state.regions.end() && !it->second.controller.isEmpty()) {
    return it->second.controller;
  }
  return QString::fromLatin1(k_neutral_faction);
}

auto site_fortification(const WorldDefinition& def,
                        const WorldState& state,
                        const QString& site) -> int {
  const auto it = state.sites.find(site);
  if (it != state.sites.end() && it->second.fortification >= 0) {
    return it->second.fortification;
  }
  const auto* entry = def.site(site);
  return entry != nullptr ? entry->fortification : 0;
}

auto port_usable(const WorldDefinition& def,
                 const WorldState& state,
                 const QString& site) -> bool {
  const auto* entry = def.site(site);
  if (entry == nullptr || !entry->has_port()) {
    return false;
  }
  const auto it = state.sites.find(site);
  return it == state.sites.end() || it->second.port_open;
}

auto route_status(const WorldState& state, const QString& route) -> RouteStatus {
  const auto it = state.routes.find(route);
  return it == state.routes.end() ? RouteStatus::Open : it->second.status;
}

auto commander_status(const WorldState& state,
                      const QString& commander) -> CommanderStatus {
  const auto it = state.commanders.find(commander);
  return it == state.commanders.end() ? CommanderStatus::Active : it->second.status;
}

auto commander_faction(const WorldDefinition& def,
                       const WorldState& state,
                       const QString& commander) -> QString {
  const auto it = state.commanders.find(commander);
  if (it != state.commanders.end() && !it->second.faction.isEmpty()) {
    return it->second.faction;
  }
  const auto* record = def.commander(commander);
  return record != nullptr ? record->faction : QString();
}

auto are_hostile(const WorldDefinition& def,
                 const QString& faction_a,
                 const QString& faction_b) -> bool {
  if (faction_a.isEmpty() || faction_b.isEmpty() || faction_a == faction_b) {
    return false;
  }
  if (faction_a == QLatin1String(k_neutral_faction) ||
      faction_b == QLatin1String(k_neutral_faction)) {
    return false;
  }
  return !allied(def, faction_a, faction_b);
}

auto are_friendly(const WorldDefinition& def,
                  const QString& faction_a,
                  const QString& faction_b) -> bool {
  if (faction_a.isEmpty() || faction_b.isEmpty()) {
    return false;
  }
  if (faction_a == faction_b) {
    return faction_a != QLatin1String(k_neutral_faction);
  }
  return allied(def, faction_a, faction_b);
}

auto region_is_contested(const WorldDefinition& def,
                         const WorldState& state,
                         const QString& region) -> bool {
  const auto it = state.regions.find(region);
  if (it != state.regions.end() && it->second.contested) {
    return true;
  }
  QSet<QString> armed;
  for (const auto& army : state.armies) {
    const auto* where = def.site(army.location);
    if (where != nullptr && where->region == region && army.soldiers() > 0) {
      armed.insert(army.faction);
    }
  }
  for (auto a = armed.cbegin(); a != armed.cend(); ++a) {
    for (auto b = armed.cbegin(); b != a; ++b) {
      if (are_hostile(def, *a, *b)) {
        return true;
      }
    }
  }
  return false;
}

auto army_commanded_by(const WorldState& state,
                       const QString& commander) -> const ArmyState* {
  if (commander.isEmpty()) {
    return nullptr;
  }
  for (const auto& army : state.armies) {
    if (army.commander == commander) {
      return &army;
    }
  }
  return nullptr;
}

} // namespace Game::Strategic
