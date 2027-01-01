#include "../core/component.h"
#include "component_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

void wall_replacement(FieldWriter field, const WallConstructionSiteComponent& site) {
  field.json["product_type"] = Game::Units::spawn_typeToQString(site.product_type);
  if (site.replaced_walls.empty()) {
    return;
  }
  QJsonArray walls;
  for (const auto id : site.replaced_walls) {
    walls.append(static_cast<qint64>(id));
  }
  field.json["replaced_walls"] = walls;
  QJsonObject paid;
  for (const auto type : Game::Systems::k_all_resource_types) {
    paid[Game::Systems::resource_type_key(type)] = site.paid.get(type);
  }
  field.json["paid"] = paid;
}

void wall_replacement(FieldReader field, WallConstructionSiteComponent& site) {
  for (const auto id : field.json.value("replaced_walls").toArray()) {
    site.replaced_walls.push_back(id.toVariant().toULongLong());
  }
  const auto paid = field.json.value("paid").toObject();
  for (const auto type : Game::Systems::k_all_resource_types) {
    site.paid.set(type, paid[Game::Systems::resource_type_key(type)].toInt());
  }
  const auto key = field.json.value("product_type").toString("wall_segment");
  if (auto product = Game::Units::spawn_typeFromString(key.toStdString())) {
    site.product_type = *product;
  }
}

void wall_path(FieldWriter field, const WallWalkerComponent& walker) {
  QJsonArray way;
  for (const auto& spot : walker.way.spots()) {
    way.append(QJsonArray{spot.x, spot.y, spot.z, spot.look.x, spot.look.z});
  }
  field.json["way"] = way;
}

void wall_path(FieldReader field, WallWalkerComponent& walker) {
  for (const auto row : field.json.value("way").toArray()) {
    const auto spot = row.toArray();
    const auto at = [&spot](int column) {
      return static_cast<float>(spot[column].toDouble());
    };
    walker.way.add(
        {.x = at(0), .y = at(1), .z = at(2), .look = {.x = at(3), .z = at(4)}});
  }
}

template <typename Archive>
void structures_fields(Archive archive) {
  component<BuildingComponent>(archive, "building", [](auto field, auto& building) {
    if constexpr (decltype(field)::reading) {
      Game::Systems::NationID nation{};
      const auto saved = field.json.value("original_nation_id");
      if (!saved.isUndefined() &&
          Game::Systems::try_parse_nation_id(saved.toString(), nation)) {
        building.original_nation_id = nation;
      }
    } else {
      field.json["original_nation_id"] =
          Game::Systems::nation_id_to_qstring(building.original_nation_id);
    }
    if (field.reading || building.defence_cooldown > 0.0F) {
      field("defence_cooldown", building.defence_cooldown, 0.0F);
    }
    if (field.reading || building.mission_stake) {
      field("mission_stake", building.mission_stake, false);
    }
    if (field.reading || !building.visual_style.empty()) {
      field.text("visual_style", building.visual_style);
    }
  });

  component<CaptureComponent>(archive, "capture", [](auto field, auto& capture) {
    field("capturing_player_id", capture.capturing_player_id, -1);
    field("capture_progress", capture.capture_progress, 0.0F);
    field("required_time", capture.required_time, Defaults::k_capture_required_time);
    field("is_being_captured", capture.is_being_captured, false);
    field("capture_objective", capture.capture_objective, false);
  });

  component<AssaultWaveComponent>(
      archive, "assault_wave", [](auto field, auto& assault_wave) {
        field("active", assault_wave.active, true);
        field("wave_phase", assault_wave.wave_phase, 0);
        field("has_march_target", assault_wave.has_march_target, false);
        field("march_target_x", assault_wave.march_target_x, 0.0F);
        field("march_target_z", assault_wave.march_target_z, 0.0F);
      });

  component<StructureFireComponent>(
      archive, "structure_fire", [](auto field, auto& structure_fire) {
        field("ignition_progress", structure_fire.ignition_progress);
        field("ignition_threshold", structure_fire.ignition_threshold);
        field("duration", structure_fire.duration);
        field("remaining_duration", structure_fire.remaining_duration);
        field("ignition_elapsed", structure_fire.ignition_elapsed);
        field("tick_interval", structure_fire.tick_interval);
        field("tick_accumulator", structure_fire.tick_accumulator);
        field("damage_per_tick", structure_fire.damage_per_tick);
        field.legacy_id("attacker_id", structure_fire.attacker_id);
      });

  // The wall network reconstructs connections from the presence of the marker.
  component<WallSegmentComponent>(archive, "wall_segment", [](auto, auto&) {});

  component<WallConstructionSiteComponent>(
      archive, "wall_construction_site", [](auto field, auto& site) {
        field("owner_id", site.owner_id, 0);
        field("nation_id", site.nation_id, Game::Systems::NationID::RomanRepublic);
        field("build_time", site.build_time, 0.0F);
        field("progress", site.progress, 0.0F);
        wall_replacement(field, site);
      });

  component<DismantleSiteComponent>(
      archive, "dismantle_site", [](auto field, auto& site) {
        field("duration", site.duration, 1.0F);
        field("progress", site.progress, 0.0F);
      });

  component<GateComponent>(archive, "gate", [](auto field, auto& gate) {
    field("state", gate.state, GateComponent::State::Closed);
    field("manual_mode", gate.manual_mode, GateComponent::ManualMode::Automatic);
    field("open_amount", gate.open_amount, 0.0F);
    field("open_speed", gate.open_speed, 1.6F);
    field("trigger_radius", gate.trigger_radius, 4.0F);
    field("hold_open_seconds", gate.hold_open_seconds, 1.25F);
    field("hold_timer", gate.hold_timer, 0.0F);
    field("bar_timer", gate.bar_timer, 0.0F);
  });

  component<SiegeTowerComponent>(archive, "siege_tower", [](auto field, auto& tower) {
    field("state", tower.state, SiegeTowerComponent::State::Rolling);
    field.integer_id("docked_wall_id", tower.docked_wall_id);
    field("ramp", tower.ramp, 0.0F);
    field("dock_x", tower.dock_x, 0.0F);
    field("dock_z", tower.dock_z, 0.0F);
    field("dock_yaw", tower.dock_yaw, 0.0F);
    field("approach_seconds", tower.approach_seconds, 0.0F);
  });

  component<WallWalkerComponent>(archive, "wall_walker", [](auto field, auto& walker) {
    field("elevation", walker.elevation, 0.0F);
    wall_path(field, walker);
  });
}

} // namespace

void write_structures(const Entity* entity, QJsonObject& entity_obj) {
  structures_fields(ComponentWriter{*entity, entity_obj});
}

void read_structures(Entity* entity, const QJsonObject& json) {
  structures_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
