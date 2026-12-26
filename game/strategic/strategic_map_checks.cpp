#include "strategic_checks.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>
#include <utility>

#include "strategic_encounter.h"
#include "strategic_graph.h"

namespace Game::Strategic {
namespace {

constexpr double k_duplicate_site_km = 3.0;
constexpr double k_sea_sample_km = 12.0;
constexpr double k_border_touch_uv = 0.01;
constexpr double k_coastal_tolerance_factor = 2.0;

auto normalise_resource(QString path) -> QString {
  if (path.startsWith(QStringLiteral(":/"))) {
    path.remove(0, 2);
  } else if (path.startsWith(QStringLiteral("qrc:/"))) {
    path.remove(0, 5);
  }
  return path;
}

struct MapChecks : Validation::Checks {
  [[nodiscard]] auto on_land(const LonLat& point, double tolerance) const -> bool {
    const QPointF uv = uv_of(def.projection, point);
    for (const auto& [id, shape] : ctx.geometry->shapes()) {
      if (ctx.geometry->contains(id, uv)) {
        return true;
      }
    }
    for (const auto& [id, shape] : ctx.geometry->shapes()) {
      if (uv.x() < shape.min_u - tolerance || uv.x() > shape.max_u + tolerance ||
          uv.y() < shape.min_v - tolerance || uv.y() > shape.max_v + tolerance) {
        continue;
      }
      if (ctx.geometry->distance_to(id, uv) <= tolerance) {
        return true;
      }
    }
    return false;
  }

  void check_regions() {
    for (const auto& region : def.regions) {
      if (region.name.isEmpty()) {
        warning(QStringLiteral("missing_name"),
                region.id,
                QStringLiteral("region has no name"));
      }
      if (region.importance < 1 || region.importance > k_importance_max) {
        error(QStringLiteral("value_out_of_range"),
              region.id,
              QStringLiteral("importance %1 is outside 1..%2")
                  .arg(region.importance)
                  .arg(k_importance_max));
      }
      if (def.sites_in(region.id).isEmpty()) {
        warning(
            QStringLiteral("region_without_sites"),
            region.id,
            QStringLiteral("%1 has no sites, so nothing can be held or supplied there")
                .arg(region.name));
      }
      for (const auto& other_id : region.adjacent) {
        const Region* other = def.region(other_id);
        if (other == nullptr) {
          error(QStringLiteral("region_adjacent_unknown"),
                region.id,
                QStringLiteral("adjacent region '%1' does not exist").arg(other_id));
          continue;
        }
        if (!other->adjacent.contains(region.id)) {
          warning(QStringLiteral("region_adjacency_asymmetric"),
                  region.id,
                  QStringLiteral("%1 lists %2 as adjacent but not the other way round")
                      .arg(region.name, other->name),
                  other_id);
        }
      }
      for (const auto& district : region.districts) {
        if (district.outline.size() < 3) {
          error(QStringLiteral("district_outline"),
                district.id,
                QStringLiteral("district %1 needs an outline of at least three points")
                    .arg(district.name));
        }
      }
      if (ctx.geometry != nullptr && ctx.geometry->shape(region.id) == nullptr) {
        warning(QStringLiteral("region_geometry_missing"),
                region.id,
                QStringLiteral("%1 has no province shape in the campaign map")
                    .arg(region.name));
      }
    }

    if (ctx.geometry == nullptr) {
      return;
    }
    for (const auto& id : ctx.geometry->region_ids()) {
      if (def.region(id) == nullptr) {
        warning(QStringLiteral("province_unmodelled"),
                id,
                QStringLiteral("campaign map province '%1' has no strategic region")
                    .arg(id));
      }
    }
  }

  // A pair without an entry has no crossing. For a known pair only the
  // presence of an overland route matters to the border check.
  using Crossings = std::map<std::pair<QString, QString>, bool>;

  void check_border(const Region& region,
                    const QString& other_id,
                    const Crossings& crossings) {
    if (other_id < region.id || def.region(other_id) == nullptr) {
      return;
    }
    const auto it = crossings.find({region.id, other_id});
    if (it == crossings.end()) {
      warning(QStringLiteral("adjacent_without_route"),
              region.id,
              QStringLiteral("%1 and %2 border each other but no route links them")
                  .arg(region.name, def.display_name(other_id)),
              other_id);
      return;
    }
    if (ctx.geometry == nullptr || !it->second) {
      return;
    }
    const double gap = ctx.geometry->border_gap(region.id, other_id);
    if (std::isfinite(gap) && gap > k_border_touch_uv) {
      warning(
          QStringLiteral("adjacency_not_on_map"),
          region.id,
          QStringLiteral(
              "%1 and %2 are linked overland but their provinces do not touch "
              "on the campaign map (gap %3)")
              .arg(region.name, def.display_name(other_id))
              .arg(gap, 0, 'f', 3),
          other_id);
    }
  }

  void check_region_links() {
    Crossings crossings;
    for (const auto& route : def.routes) {
      const Site* a = def.site(route.from);
      const Site* b = def.site(route.to);
      if (a == nullptr || b == nullptr || a->region == b->region) {
        continue;
      }
      const auto key = std::minmax(a->region, b->region);
      auto& overland = crossings[{key.first, key.second}];
      if (route.kind == RouteKind::SeaLane) {
        continue;
      }
      overland = true;
      const Region* ra = def.region(a->region);
      if (ra != nullptr && def.region(b->region) != nullptr &&
          !ra->adjacent.contains(b->region)) {
        warning(QStringLiteral("route_regions_not_adjacent"),
                route.id,
                QStringLiteral(
                    "%1 runs overland from %2 to %3, which are not declared adjacent")
                    .arg(def.display_name(route.id), a->region, b->region));
      }
    }
    for (const auto& region : def.regions) {
      for (const auto& other_id : region.adjacent) {
        check_border(region, other_id, crossings);
      }
    }
  }

  void check_site_geometry(const Site& site) {
    const QPointF uv = uv_of(def.projection, site.position);
    if (ctx.geometry->contains(site.region, uv)) {
      return;
    }
    const bool coastal = site.has_port() || site.terrain == Terrain::Coast;
    const double tolerance =
        ctx.region_tolerance_uv * (coastal ? k_coastal_tolerance_factor : 1.0);
    const double distance = ctx.geometry->distance_to(site.region, uv);
    if (distance > tolerance) {
      const QString actual = ctx.geometry->region_at(uv);
      error(QStringLiteral("site_outside_region"),
            site.id,
            actual.isEmpty()
                ? QStringLiteral("%1 lies %2 map units outside %3, in the sea")
                      .arg(site.name)
                      .arg(distance, 0, 'f', 3)
                      .arg(site.region)
                : QStringLiteral("%1 lies in %2 on the campaign map, not %3")
                      .arg(site.name, actual, site.region),
            actual);
    }
  }

  void check_district(const Site& site, const Region* region) {
    if (site.district.isEmpty()) {
      return;
    }
    const District* district = nullptr;
    if (region != nullptr) {
      for (const auto& entry : region->districts) {
        if (entry.id == site.district) {
          district = &entry;
        }
      }
    }
    if (district == nullptr) {
      error(QStringLiteral("site_district_unknown"),
            site.id,
            QStringLiteral("%1 names district '%2', which is not part of %3")
                .arg(site.name, site.district, site.region));
    } else if (district->outline.size() >= 3 &&
               !point_in_polygon(district->outline, site.position)) {
      error(QStringLiteral("site_outside_district"),
            site.id,
            QStringLiteral("%1 lies outside the outline of %2")
                .arg(site.name, district->name));
    }
  }

  void check_placement(const Site& site) {
    if (site.name.isEmpty()) {
      warning(QStringLiteral("missing_name"),
              site.id,
              QStringLiteral("site has no name"));
    }
    const Region* region = def.region(site.region);
    if (region == nullptr) {
      error(QStringLiteral("site_region_unknown"),
            site.id,
            QStringLiteral("%1 names region '%2', which does not exist")
                .arg(site.name, site.region));
    }
    check_district(site, region);
    if (!def.projection.contains(site.position)) {
      error(QStringLiteral("site_out_of_bounds"),
            site.id,
            QStringLiteral("%1 at %2, %3 is outside the campaign map")
                .arg(site.name)
                .arg(site.position.lon)
                .arg(site.position.lat));
    } else if (ctx.geometry != nullptr && region != nullptr &&
               ctx.geometry->shape(site.region) != nullptr) {
      check_site_geometry(site);
    }
  }

  void check_resources(const Site& site) {
    if (site.fortification < 0 || site.fortification > k_fortification_max) {
      error(QStringLiteral("value_out_of_range"),
            site.id,
            QStringLiteral("fortification %1 is outside 0..%2")
                .arg(site.fortification)
                .arg(k_fortification_max));
    }
    for (const Resource resource : k_all_resources) {
      const int value = site.resources.get(resource);
      if (value < 0 || value > k_resource_max) {
        error(QStringLiteral("value_out_of_range"),
              site.id,
              QStringLiteral("%1 output %2 is outside 0..%3")
                  .arg(to_string(resource))
                  .arg(value)
                  .arg(k_resource_max));
      }
    }
    if (is_settlement(site.kind) && site.resources.total() == 0) {
      warning(
          QStringLiteral("settlement_without_resources"),
          site.id,
          QStringLiteral("%1 is a settlement but produces nothing").arg(site.name));
    }
  }

  void check_sites() {
    QHash<QString, QString> mission_owner;
    for (int i = 0; i < def.sites.size(); ++i) {
      const Site& site = def.sites[i];
      check_placement(site);
      check_resources(site);
      for (int j = i + 1; j < def.sites.size(); ++j) {
        const Site& other = def.sites[j];
        const double km = great_circle_km(site.position, other.position);
        if (km < k_duplicate_site_km) {
          warning(QStringLiteral("sites_overlap"),
                  site.id,
                  QStringLiteral("%1 and %2 are only %3 km apart")
                      .arg(site.name, other.name)
                      .arg(km, 0, 'f', 1),
                  other.id);
        }
      }
      check_battlefield(site.id, site.name, site.battlefield);
      const auto& mission = site.battlefield.mission;
      if (mission.isEmpty()) {
        continue;
      }
      if (const auto it = mission_owner.constFind(mission); it != mission_owner.cend()) {
        error(QStringLiteral("mission_site_duplicate"),
              site.id,
              QStringLiteral("mission '%1' is already placed at %2").arg(mission, *it),
              *it);
      }
      mission_owner.insert(mission, site.id);
    }
  }

  void check_battlefield(const QString& entity,
                         const QString& name,
                         const BattlefieldLink& link) {
    if (!link.map.isEmpty() && ctx.resource_exists &&
        !ctx.resource_exists(normalise_resource(link.map))) {
      error(QStringLiteral("battlefield_map_missing"),
            entity,
            QStringLiteral("%1 links battlefield map '%2', which does not exist")
                .arg(name, link.map));
    }
    if (!link.mission.isEmpty() && ctx.mission_ids.has_value() &&
        !ctx.mission_ids->contains(link.mission)) {
      error(QStringLiteral("battlefield_mission_unknown"),
            entity,
            QStringLiteral("%1 links mission '%2', which does not exist")
                .arg(name, link.mission));
    }
    if (!link.mission.isEmpty() && !link.map.isEmpty() &&
        ctx.mission_maps.contains(link.mission)) {
      const QString expected = normalise_resource(ctx.mission_maps.value(link.mission));
      if (!expected.isEmpty() && expected != normalise_resource(link.map)) {
        error(QStringLiteral("battlefield_map_mismatch"),
              entity,
              QStringLiteral("%1 links map '%2' but mission '%3' is played on '%4'")
                  .arg(name, link.map, link.mission, expected));
      }
    }
    if (!link.preset.isEmpty() && !known_generator_presets().contains(link.preset)) {
      error(QStringLiteral("battlefield_preset_unknown"),
            entity,
            QStringLiteral("%1 names generator preset '%2', which does not exist")
                .arg(name, link.preset));
    }
  }

  auto first_water_sample(const LonLat& from,
                          const LonLat& to,
                          double tolerance) const -> std::optional<LonLat> {
    const double km = great_circle_km(from, to);
    const int steps = std::max(1, static_cast<int>(std::ceil(km / k_sea_sample_km)));
    for (int i = 1; i < steps; ++i) {
      const double t = static_cast<double>(i) / steps;
      const LonLat sample{from.lon + ((to.lon - from.lon) * t),
                          from.lat + ((to.lat - from.lat) * t)};
      if (!on_land(sample, tolerance)) {
        return sample;
      }
    }
    return std::nullopt;
  }

  void check_route_over_sea(const Route& route) {
    const QVector<LonLat> line = def.route_polyline(route);
    const double tolerance =
        ctx.region_tolerance_uv *
        ((route.kind == RouteKind::Coastal) ? k_coastal_tolerance_factor : 1.0);
    for (int i = 1; i < line.size(); ++i) {
      const auto sample = first_water_sample(line[i - 1], line[i], tolerance);
      if (!sample) {
        continue;
      }
      error(
          QStringLiteral("route_crosses_sea"),
          route.id,
          QStringLiteral(
              "%1 is a %2 but leaves the land near %3, %4 – add waypoints or make "
              "it a sea lane")
              .arg(def.display_name(route.id), to_string(route.kind))
              .arg(sample->lon, 0, 'f', 2)
              .arg(sample->lat, 0, 'f', 2));
      return;
    }
  }

  void check_route_fields(const Route& route, const Site* a, const Site* b) {
    if (a == nullptr) {
      error(QStringLiteral("route_endpoint_unknown"),
            route.id,
            QStringLiteral("route starts at '%1', which is not a site")
                .arg(route.from));
    }
    if (b == nullptr) {
      error(QStringLiteral("route_endpoint_unknown"),
            route.id,
            QStringLiteral("route ends at '%1', which is not a site").arg(route.to));
    }
    if (route.from == route.to) {
      error(QStringLiteral("route_self_loop"),
            route.id,
            QStringLiteral("route starts and ends at the same site"));
    }
    if (route.throughput < 1 || route.throughput > k_throughput_max) {
      error(QStringLiteral("value_out_of_range"),
            route.id,
            QStringLiteral("throughput %1 is outside 1..%2")
                .arg(route.throughput)
                .arg(k_throughput_max));
    }
    for (const auto& point : route.waypoints) {
      if (!def.projection.contains(point)) {
        error(QStringLiteral("site_out_of_bounds"),
              route.id,
              QStringLiteral("a waypoint lies outside the campaign map"));
        break;
      }
    }
    check_battlefield(route.id, def.display_name(route.id), route.battlefield);
  }

  void check_distance(const Route& route) {
    const double geodesic = def.route_geodesic_km(route);
    if (route.length_km > 0.0 && route.length_km < geodesic * 0.98) {
      error(QStringLiteral("route_shorter_than_geodesic"),
            route.id,
            QStringLiteral("%1 is authored as %2 km but its ends are %3 km apart")
                .arg(def.display_name(route.id))
                .arg(route.length_km, 0, 'f', 0)
                .arg(geodesic, 0, 'f', 0));
    }
    if (route.length_km > 0.0 && route.length_km > geodesic * 3.0 + 20.0) {
      warning(QStringLiteral("route_length_implausible"),
              route.id,
              QStringLiteral("%1 is authored as %2 km for a %3 km gap")
                  .arg(def.display_name(route.id))
                  .arg(route.length_km, 0, 'f', 0)
                  .arg(geodesic, 0, 'f', 0));
    }
  }

  void check_routes() {
    std::map<std::tuple<QString, QString, RouteKind>, QString> seen;
    for (const auto& route : def.routes) {
      const Site* a = def.site(route.from);
      const Site* b = def.site(route.to);
      check_route_fields(route, a, b);
      if (a == nullptr || b == nullptr || route.from == route.to) {
        continue;
      }
      const auto ends = std::minmax(route.from, route.to);
      const auto key = std::make_tuple(ends.first, ends.second, route.kind);
      if (const auto it = seen.find(key); it != seen.end()) {
        warning(QStringLiteral("route_duplicate"),
                route.id,
                QStringLiteral("%1 duplicates %2 (same ends, same kind)")
                    .arg(def.display_name(route.id), def.display_name(it->second)),
                it->second);
      } else {
        seen.emplace(key, route.id);
      }
      if (route.kind == RouteKind::SeaLane && (!a->has_port() || !b->has_port())) {
        error(QStringLiteral("sea_lane_without_port"),
              route.id,
              QStringLiteral("sea lane %1 must join two ports; %2 has none")
                  .arg(def.display_name(route.id), a->has_port() ? b->name : a->name));
      }
      check_distance(route);
      if (route.kind != RouteKind::SeaLane && ctx.geometry != nullptr) {
        check_route_over_sea(route);
      }
    }
  }

  void check_network() {
    for (const auto& site : def.sites) {
      if (def.routes_at(site.id).isEmpty()) {
        error(QStringLiteral("site_unconnected"),
              site.id,
              QStringLiteral(
                  "%1 has no route; every site must be on the road or sea network")
                  .arg(site.name));
      }
    }
    const StrategicGraph graph(def, def.initial_state);
    const auto parts = graph.components(TraversalRules::anything());
    for (int i = 1; i < parts.size(); ++i) {
      QStringList names;
      for (const auto& id : parts[i]) {
        names.append(def.display_name(id));
      }
      if (parts[i].size() == 1 && def.routes_at(parts[i].first()).isEmpty()) {
        continue;
      }
      error(QStringLiteral("network_disconnected"),
            parts[i].first(),
            QStringLiteral("%1 cannot be reached from the main network: %2")
                .arg(parts[i].size() == 1 ? QStringLiteral("a site")
                                          : QStringLiteral("a group of sites"),
                     names.join(QStringLiteral(", "))));
    }
    const auto land = graph.components(TraversalRules::land_only());
    for (const auto& part : land) {
      bool all_islands = true;
      for (const auto& id : part) {
        const Site* site = def.site(id);
        const Region* region = site != nullptr ? def.region(site->region) : nullptr;
        all_islands = all_islands && region != nullptr &&
                      region->tags.contains(QStringLiteral("island"));
      }
      if (part.size() > 1 && part.size() < 4 && !all_islands && land.size() > 1 &&
          part != land.first()) {
        info(QStringLiteral("land_pocket"),
             part.first(),
             QStringLiteral("%1 site(s) reachable overland only from each other: %2")
                 .arg(part.size())
                 .arg(part.join(QStringLiteral(", "))));
      }
    }
    const QStringList bridges = graph.bridge_routes(TraversalRules::anything());
    for (const auto& id : bridges) {
      const Route* route = def.route(id);
      if (route == nullptr || route->chokepoint || route->kind == RouteKind::SeaLane) {
        continue;
      }
      TraversalRules without = TraversalRules::anything();
      without.excluded_routes = {id};
      const auto split = graph.components(without);
      if (split.size() >= 2 && split[1].size() >= 3) {
        info(QStringLiteral("unmarked_chokepoint"),
             id,
             QStringLiteral(
                 "%1 is the only link to %2 sites but is not marked as a chokepoint")
                 .arg(def.display_name(id))
                 .arg(split[1].size()));
      }
    }
  }

};

} // namespace

void Validation::check_map(Checks checks) {
  MapChecks map{checks};
  map.check_regions();
  map.check_sites();
  map.check_routes();
  map.check_region_links();
  map.check_network();
}

} // namespace Game::Strategic
