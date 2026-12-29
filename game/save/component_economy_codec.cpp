#include "../core/component.h"
#include "component_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

void production_queue(FieldWriter field, const ProductionComponent& production) {
  field.json["product_type"] =
      Game::Units::troop_typeToQString(production.product_type);
  QJsonArray queue;
  for (const auto& queued : production.production_queue) {
    queue.append(Game::Units::troop_typeToQString(queued));
  }
  field.json["queue"] = queue;
  if (production.repeat_active) {
    field.json["repeat_product"] =
        Game::Units::troop_typeToQString(production.repeat_product);
  }
  if (production.has_product_nation) {
    field.json["product_nation"] =
        Game::Systems::nation_id_to_qstring(production.product_nation);
  }
}

void production_queue(FieldReader field, ProductionComponent& production) {
  const auto product_type = [](const QJsonValue& value) {
    return Game::Units::troop_typeFromString(value.toString().toStdString());
  };
  production.product_type = product_type(field.json.value("product_type"));
  const auto queue = field.json.value("queue").toArray();
  production.production_queue.clear();
  production.production_queue.reserve(queue.size());
  for (const auto value : queue) {
    production.production_queue.push_back(product_type(value));
  }
  const auto repeat = field.json.value("repeat_product");
  if (!repeat.isUndefined()) {
    production.repeat_active = true;
    production.repeat_product = product_type(repeat);
  }
  const auto nation = field.json.value("product_nation").toString();
  if (const auto id = Game::Systems::nation_id_from_string(nation.toStdString())) {
    production.has_product_nation = true;
    production.product_nation = *id;
  }
}

void construction_queue(auto field, auto& builder) {
  constexpr auto key = "queued_construction_site_ids";
  if constexpr (decltype(field)::reading) {
    const auto sites = field.json.value(key).toArray();
    builder.queued_construction_site_ids.reserve(sites.size());
    for (const auto site : sites) {
      builder.queued_construction_site_ids.push_back(
          static_cast<EntityID>(site.toVariant().toULongLong()));
    }
  } else {
    QJsonArray sites;
    for (const auto id : builder.queued_construction_site_ids) {
      sites.append(static_cast<qint64>(id));
    }
    field.json[key] = sites;
  }

  field.rows("queued_structure_sites",
             builder.queued_structure_sites,
             [](auto row, auto& site) {
               row.text("type", site.construction_type);
               row("x", site.x, 0.0F);
               row("z", site.z, 0.0F);
               row("rotation_y", site.rotation_y, 0.0F);
             });
}

void gather_work(auto field, auto& builder) {
  if (field.reading || builder.idle_seconds > 0.0F) {
    field("idle_seconds", builder.idle_seconds, 0.0F);
  }
  field.rows(
      "skipped_gather_nodes", builder.skipped_gather_nodes, [](auto row, auto& node) {
        row.legacy_id("node_id", node.node_id);
        row("seconds_remaining", node.seconds_remaining, 0.0F);
      });
  const bool has_resume =
      field.reading ? field.json.contains("resume_work") : builder.has_work_to_resume();
  if (!has_resume) {
    return;
  }
  field.object("resume_work", [&](auto resume) {
    resume("gather_order", builder.resume_gather_order, false);
    resume.text("gather_product_type", builder.resume_gather_product_type);
    resume("gather_anchor_x", builder.resume_gather_anchor_x, 0.0F);
    resume("gather_anchor_z", builder.resume_gather_anchor_z, 0.0F);
    resume("auto_gather", builder.resume_auto_gather, false);
    resume.text("auto_gather_priority", builder.resume_auto_gather_priority);
  });
}

template <typename Archive>
void economy_fields(Archive archive) {
  component<ProductionComponent>(
      archive, "production", [](auto field, auto& production) {
        field("in_progress", production.in_progress, false);
        field("build_time", production.build_time, 0.0F);
        field("time_remaining", production.time_remaining, 0.0F);
        field("produced_count", production.produced_count, 0);
        field("max_units", production.max_units, 0);
        field("manpower_ceiling", production.manpower_ceiling, 0);
        field("rally_x", production.rally_x, 0.0F);
        field("rally_z", production.rally_z, 0.0F);
        field("rally_set", production.rally_set, false);
        field("rally_default", production.rally_default, false);
        field("villager_cost", production.villager_cost, 1);
        field("manpower_available", production.manpower_available, 0);
        production_queue(field, production);
      });

  component<BuilderProductionComponent>(
      archive, "builder_production", [](auto field, auto& builder) {
        field("in_progress", builder.in_progress, false);
        field("build_time", builder.build_time, 10.0F);
        field("time_remaining", builder.time_remaining, 0.0F);
        field.text("product_type", builder.product_type);
        field("construction_complete", builder.construction_complete, false);
        field("has_construction_site", builder.has_construction_site, false);
        field("construction_site_x", builder.construction_site_x, 0.0F);
        field("construction_site_z", builder.construction_site_z, 0.0F);
        field(
            "construction_site_rotation_y", builder.construction_site_rotation_y, 0.0F);
        field("has_task_target", builder.has_task_target, false);
        field.legacy_id("task_target_id", builder.task_target_id);
        field("task_target_x", builder.task_target_x, 0.0F);
        field("task_target_z", builder.task_target_z, 0.0F);
        field("task_target_reserved", builder.task_target_reserved, false);
        field("at_construction_site", builder.at_construction_site, false);
        field.legacy_id("construction_site_entity_id",
                        builder.construction_site_entity_id);
        field.legacy_id("structure_task_entity_id", builder.structure_task_entity_id);
        field("bypass_movement_active", builder.bypass_movement_active, false);
        field("bypass_target_x", builder.bypass_target_x, 0.0F);
        field("bypass_target_z", builder.bypass_target_z, 0.0F);
        field("has_gather_order", builder.has_gather_order, false);
        field.text("gather_product_type", builder.gather_product_type);
        field("gather_anchor_x", builder.gather_anchor_x, 0.0F);
        field("gather_anchor_z", builder.gather_anchor_z, 0.0F);
        field("auto_gather", builder.auto_gather, false);
        field.text("auto_gather_priority", builder.auto_gather_priority);
        construction_queue(field, builder);
        gather_work(field, builder);
      });

  component<HomeComponent>(archive, "home", [](auto field, auto& home) {
    field("population_contribution", home.population_contribution, 50);
    field.legacy_id("nearest_barracks_id", home.nearest_barracks_id);
    field("update_cooldown", home.update_cooldown, 0.0F);
    field("family_generation_cooldown", home.family_generation_cooldown, 0.0F);
    field("family_generation_interval", home.family_generation_interval, 12.0F);
    field("family_manpower_value", home.family_manpower_value, 8);
    field("reports_to_barracks", home.reports_to_barracks, true);
  });

  component<MercenaryContractComponent>(
      archive, "mercenary_contract", [](auto field, auto& contract) {
        field("upkeep_per_minute", contract.upkeep_per_minute, 0);
        field("unpaid", contract.unpaid, false);
      });

  component<StockpileComponent>(archive, "stockpile", [](auto field, auto& stores) {
    field("wood_fill", stores.wood_fill, 0.0F);
    field("stone_fill", stores.stone_fill, 0.0F);
    field("iron_fill", stores.iron_fill, 0.0F);
    field("food_fill", stores.food_fill, 0.0F);
  });

  component<FarmComponent>(archive, "farm", [](auto field, auto& farm) {
    field("growth", farm.growth, 0.0F);
    field("cycle_seconds", farm.cycle_seconds, 60.0F);
    field("harvests", farm.harvests, 0);
  });

  component<CivilianDeliveryComponent>(
      archive, "civilian_delivery", [](auto field, auto& delivery) {
        field.legacy_id("target_barracks_id", delivery.target_barracks_id);
        // Only a wagon has cargo. Ordinary deliveries keep their original save shape.
        if (field.reading || delivery.reserve_cargo > 0) {
          field.legacy_id("return_barracks_id", delivery.return_barracks_id);
          field("reserve_cargo", delivery.reserve_cargo, 0);
          field("stalled_seconds", delivery.stalled_seconds, 0.0F);
        }
      });

  component<ResourceCarryComponent>(
      archive, "resource_carry", [](auto field, auto& carry) {
        field.legacy_id("depot_entity_id", carry.depot_entity_id);
        field("has_depot", carry.has_depot, false);
        field.object("amounts", [&](auto amounts) {
          for (const auto type : Game::Systems::k_all_resource_types) {
            auto count = carry.amounts.get(type);
            if (field.reading || count > 0) {
              amounts(Game::Systems::resource_type_key(type), count, 0);
            }
            if constexpr (decltype(field)::reading) {
              carry.amounts.set(type, count);
            }
          }
        });
        int form = static_cast<int>(carry.food_form);
        field("food_form", form, 0);
        if constexpr (decltype(field)::reading) {
          carry.food_form = form == 1 ? CarriedFoodForm::Meat : CarriedFoodForm::Grain;
        }
      });

  component<SettlementResidentComponent>(
      archive, "settlement_resident", [](auto field, auto& resident) {
        field("hearth_x", resident.hearth_x, 0.0F);
        field("hearth_z", resident.hearth_z, 0.0F);
        field("roam_radius", resident.roam_radius, 16.0F);
        field("hearth_assigned", resident.hearth_assigned, false);
        field("released", resident.released, false);
        if (field.reading || resident.evacuating) {
          field("evacuating", resident.evacuating, false);
        }
        field("errand", resident.errand, 0);
        field("role", resident.role, 0);
        field.legacy_id("focus_id", resident.focus_id);
        field("errand_x", resident.errand_x, 0.0F);
        field("errand_z", resident.errand_z, 0.0F);
        field("focus_x", resident.focus_x, 0.0F);
        field("focus_z", resident.focus_z, 0.0F);
        field("work_elapsed", resident.work_elapsed, 0.0F);
        field("errand_remaining", resident.errand_remaining, 0.0F);
        field("planned_dwell", resident.planned_dwell, 3.0F);
        field("think_cooldown", resident.think_cooldown, 0.0F);
        field.legacy_id("rng_state", resident.rng_state);
      });
}

} // namespace

void write_economy(const Entity* entity, QJsonObject& entity_obj) {
  economy_fields(ComponentWriter{*entity, entity_obj});
}

void read_economy(Entity* entity, const QJsonObject& json) {
  economy_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
