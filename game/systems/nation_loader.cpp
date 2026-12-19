#include "nation_loader.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

#include "../units/building_type.h"
#include "../units/troop_catalog.h"
#include "../units/troop_catalog_loader.h"
#include "../units/troop_type.h"
#include "nation_id.h"
#include "nation_registry.h"

namespace {

using Game::Formation::FormationDoctrineId;
using Game::Systems::Nation;
using Game::Systems::NationLoader;
using Game::Systems::NationTroopVariant;
using Game::Systems::TroopType;
using Game::Units::TroopCatalog;
using Game::Units::TroopClass;

[[nodiscard]] auto ensure_object(const QJsonValue& value) -> QJsonObject {
  if (value.isObject()) {
    return value.toObject();
  }
  return {};
}

[[nodiscard]] auto ensure_array(const QJsonValue& value) -> QJsonArray {
  if (value.isArray()) {
    return value.toArray();
  }
  return {};
}

[[nodiscard]] auto read_string(const QJsonObject& obj,
                               const char* key,
                               const QString& fallback) -> QString {
  const auto value = obj.value(key);
  if (value.isString()) {
    return value.toString();
  }
  return fallback;
}

[[nodiscard]] auto read_float_opt(const QJsonObject& obj,
                                  const char* key) -> std::optional<float> {
  if (!obj.contains(key)) {
    return std::nullopt;
  }
  const auto value = obj.value(key);
  return static_cast<float>(value.toDouble());
}

[[nodiscard]] auto read_int_opt(const QJsonObject& obj,
                                const char* key) -> std::optional<int> {
  if (!obj.contains(key)) {
    return std::nullopt;
  }
  const auto value = obj.value(key);
  if (value.isDouble()) {
    return value.toInt();
  }
  if (value.isString()) {
    bool ok = false;
    const auto str = value.toString();
    const int parsed = str.toInt(&ok);
    if (ok) {
      return parsed;
    }
  }
  return std::nullopt;
}

[[nodiscard]] auto
read_bool(const QJsonObject& obj, const char* key, bool fallback) -> bool {
  if (!obj.contains(key)) {
    return fallback;
  }
  return obj.value(key).toBool(fallback);
}

[[nodiscard]] auto read_bool_opt(const QJsonObject& obj,
                                 const char* key) -> std::optional<bool> {
  if (!obj.contains(key)) {
    return std::nullopt;
  }
  return obj.value(key).toBool();
}

[[nodiscard]] auto read_string_array(const QJsonObject& obj,
                                     const char* key) -> std::vector<std::string> {
  std::vector<std::string> values;
  const QJsonArray array = ensure_array(obj.value(key));
  values.reserve(array.size());
  for (const auto entry : array) {
    if (entry.isString()) {
      values.push_back(entry.toString().toStdString());
    }
  }
  return values;
}

[[nodiscard]] auto read_resource_amounts(const QJsonObject& obj,
                                         const char* key,
                                         Game::Systems::ResourceAmounts fallback)
    -> Game::Systems::ResourceAmounts {
  if (!obj.contains(key)) {
    return fallback;
  }

  const QJsonObject resource_costs = ensure_object(obj.value(key));
  for (Game::Systems::ResourceType const type : Game::Systems::k_all_resource_types) {
    const char* const resource_key = Game::Systems::resource_type_key(type);
    fallback.set(
        type, read_int_opt(resource_costs, resource_key).value_or(fallback.get(type)));
  }
  return fallback;
}

[[nodiscard]] auto
parse_doctrine_id(const QJsonObject& obj) -> std::optional<FormationDoctrineId> {
  const QString explicit_doctrine = obj.value("doctrine").toString().trimmed();
  if (!explicit_doctrine.isEmpty()) {
    return explicit_doctrine.toLower().toStdString();
  }

  const QString legacy = obj.value("formation_type").toString().trimmed().toLower();
  if (legacy == QStringLiteral("roman")) {
    return FormationDoctrineId{"rome"};
  }
  if (legacy == QStringLiteral("carthage")) {
    return FormationDoctrineId{"carthage"};
  }
  if (legacy == QStringLiteral("barbarian")) {
    return FormationDoctrineId{"neutral"};
  }
  return std::nullopt;
}

[[nodiscard]] auto parse_defensive_unit_layout(const QJsonObject& obj)
    -> std::optional<Game::Systems::DefensiveUnitLayoutProfile> {
  if (obj.isEmpty()) {
    return std::nullopt;
  }

  Game::Systems::DefensiveUnitLayoutProfile profile{};
  profile.id = read_string(obj, "id", QStringLiteral("shield_wall")).toStdString();
  profile.display_name =
      read_string(obj, "display_name", QString::fromStdString(profile.id))
          .toStdString();

  for (const auto troop : ensure_array(obj.value("eligible_troops"))) {
    const auto parsed =
        Game::Units::try_parse_troop_type(troop.toString().toStdString());
    if (parsed.has_value()) {
      profile.eligible_troops.push_back(*parsed);
    }
  }
  if (profile.eligible_troops.empty()) {
    return std::nullopt;
  }

  profile.form_seconds =
      read_float_opt(obj, "form_seconds").value_or(profile.form_seconds);
  profile.break_seconds =
      read_float_opt(obj, "break_seconds").value_or(profile.break_seconds);
  profile.move_speed_multiplier = read_float_opt(obj, "move_speed_multiplier")
                                      .value_or(profile.move_speed_multiplier);
  profile.turn_speed_multiplier = read_float_opt(obj, "turn_speed_multiplier")
                                      .value_or(profile.turn_speed_multiplier);
  profile.allows_charge =
      read_bool_opt(obj, "allows_charge").value_or(profile.allows_charge);

  const QJsonObject damage = ensure_object(obj.value("damage_multipliers"));
  profile.frontal_missile_multiplier =
      read_float_opt(damage, "frontal_missile")
          .value_or(profile.frontal_missile_multiplier);
  profile.roof_missile_multiplier = read_float_opt(damage, "roof_missile");
  profile.frontal_melee_multiplier = read_float_opt(damage, "frontal_melee")
                                         .value_or(profile.frontal_melee_multiplier);
  profile.flank_multiplier =
      read_float_opt(damage, "flank").value_or(profile.flank_multiplier);
  profile.rear_multiplier =
      read_float_opt(damage, "rear").value_or(profile.rear_multiplier);
  profile.cavalry_impact_multiplier = read_float_opt(damage, "cavalry_impact")
                                          .value_or(profile.cavalry_impact_multiplier);

  profile.attack_output_multiplier = read_float_opt(obj, "attack_output_multiplier")
                                         .value_or(profile.attack_output_multiplier);
  profile.frontal_arc_degrees =
      read_float_opt(obj, "frontal_arc_degrees").value_or(profile.frontal_arc_degrees);
  return profile;
}

[[nodiscard]] auto logger() -> QLoggingCategory& {
  static QLoggingCategory category("NationLoader");
  return category;
}

constexpr const char* k_nation_troops_key = "troops";

auto nation_loader_logger() -> QLoggingCategory& {
  return logger();
}

[[nodiscard]] auto build_troop_entry(const QJsonObject& obj, Nation& nation) -> bool {
  const QString troop_id = obj.value("id").toString();
  if (troop_id.isEmpty()) {
    qCWarning(logger()) << "Encountered troop without id in nation"
                        << nation_id_to_qstring(nation.id);
    return false;
  }

  const auto type_opt = Game::Units::try_parse_troop_type(troop_id.toStdString());
  if (!type_opt.has_value()) {
    qCWarning(logger()) << "Unknown troop type" << troop_id << "for nation"
                        << nation_id_to_qstring(nation.id);
    return false;
  }

  const Game::Units::TroopType troop_type = *type_opt;
  const TroopClass& base_class =
      TroopCatalog::instance().get_class_or_fallback(troop_type);

  TroopType entry{};
  entry.unit_type = troop_type;
  entry.display_name =
      read_string(obj, "display_name", QString::fromStdString(base_class.display_name))
          .toStdString();
  entry.is_melee = read_bool(ensure_object(obj.value("production")),
                             "is_melee",
                             base_class.production.is_melee);
  const QJsonObject production = ensure_object(obj.value("production"));
  entry.cost = production.value("cost").toInt(base_class.production.cost);
  entry.resource_costs = read_resource_amounts(
      production, "resource_costs", base_class.production.resource_costs);
  entry.build_time = static_cast<float>(
      production.value("build_time").toDouble(base_class.production.build_time));
  entry.priority = production.value("priority").toInt(base_class.production.priority);
  entry.recruitable = read_bool(production, "recruitable", entry.recruitable);
  if (const QString at = read_string(production, "recruited_at", {}); !at.isEmpty()) {
    entry.recruited_at = Game::Units::spawn_typeFromString(at.trimmed().toStdString());
  }
  entry.max_squads = read_int_opt(production, "max_squads").value_or(0);
  if (const QString needs = read_string(production, "requires_building", {});
      !needs.isEmpty()) {
    entry.requires_building =
        Game::Units::spawn_typeFromString(needs.trimmed().toStdString());
  }
  entry.fabrica_discount = read_bool(production, "fabrica_discount", false);

  nation.available_troops.push_back(entry);

  NationTroopVariant variant{};
  variant.unit_type = troop_type;
  bool has_variant = false;

  const QJsonObject combat = ensure_object(obj.value("combat"));
  if (auto value = read_int_opt(combat, "health")) {
    variant.health = value;
    has_variant = true;
  }
  if (auto value = read_int_opt(combat, "max_health")) {
    variant.max_health = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "speed")) {
    variant.speed = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "vision_range")) {
    variant.vision_range = value;
    has_variant = true;
  }
  if (auto value = read_int_opt(combat, "ranged_damage")) {
    variant.attack_damage = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "ranged_range")) {
    variant.attack_range = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "ranged_cooldown")) {
    variant.attack_cooldown = value;
    has_variant = true;
  }
  if (auto value = read_int_opt(combat, "melee_damage")) {
    variant.melee_damage = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "melee_range")) {
    variant.melee_range = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "melee_cooldown")) {
    variant.melee_cooldown = value;
    has_variant = true;
  }
  if (auto value = read_bool_opt(combat, "can_ranged")) {
    variant.can_ranged = value;
    has_variant = true;
  }
  if (auto value = read_bool_opt(combat, "can_melee")) {
    variant.can_melee = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "max_stamina")) {
    variant.max_stamina = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "stamina_regen_rate")) {
    variant.stamina_regen_rate = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(combat, "stamina_depletion_rate")) {
    variant.stamina_depletion_rate = value;
    has_variant = true;
  }

  const QJsonObject visuals = ensure_object(obj.value("visuals"));
  if (auto value = read_float_opt(visuals, "selection_ring_size")) {
    variant.selection_ring_size = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(visuals, "selection_ring_ground_offset")) {
    variant.selection_ring_ground_offset = value;
    has_variant = true;
  }
  if (auto value = read_float_opt(visuals, "formation_spacing")) {
    variant.formation_spacing = value;
    has_variant = true;
  }
  if (visuals.contains("renderer_id")) {
    variant.renderer_id = visuals.value("renderer_id").toString().toStdString();
    has_variant = true;
  }
  if (auto value = read_float_opt(visuals, "render_scale")) {
    variant.render_scale = value;
    has_variant = true;
  }

  const QJsonObject formation = ensure_object(obj.value("formation"));
  if (auto value = read_int_opt(formation, "individuals_per_unit")) {
    variant.individuals_per_unit = value;
    has_variant = true;
  }
  if (auto value = read_int_opt(formation, "max_units_per_row")) {
    variant.max_units_per_row = value;
    has_variant = true;
  }

  if (auto doctrine_override = parse_doctrine_id(obj)) {
    variant.doctrine = doctrine_override;
    has_variant = true;
  }
  variant.abilities = read_string_array(obj, "abilities");
  if (!variant.abilities.empty()) {
    has_variant = true;
  }

  const QJsonObject lore = obj.value("lore").toObject();
  if (const auto history = lore.value("history"); history.isString()) {
    variant.lore_history = history.toString().toStdString();
    has_variant = true;
  }

  if (has_variant) {
    nation.troop_variants[troop_type] = std::move(variant);
  }

  return true;
}

void parse_economy_traits(const QJsonObject& obj,
                          Game::Systems::NationEconomyTraits& traits) {
  const auto read_float = [&obj](const char* key, float fallback) {
    return read_float_opt(obj, key).value_or(fallback);
  };
  const auto read_int = [&obj](const char* key, int fallback) {
    return read_int_opt(obj, key).value_or(fallback);
  };
  traits.civilian_reserve_grant =
      read_int("civilian_reserve_grant", traits.civilian_reserve_grant);
  const QJsonObject levy = ensure_object(obj.value("levy"));
  traits.levy_interval_seconds =
      read_float_opt(levy, "interval_seconds").value_or(traits.levy_interval_seconds);
  traits.levy_men_per_home =
      read_int_opt(levy, "men_per_home").value_or(traits.levy_men_per_home);
  traits.levy_radius = read_float_opt(levy, "radius").value_or(traits.levy_radius);
  traits.loss_refund_share = read_float("loss_refund_share", traits.loss_refund_share);
  const QJsonObject trade = ensure_object(obj.value("trade_income"));
  traits.trade_income_per_minute =
      read_int_opt(trade, "per_minute").value_or(traits.trade_income_per_minute);
  traits.trade_income_per_farm =
      read_int_opt(trade, "per_farm").value_or(traits.trade_income_per_farm);
  traits.trade_income_radius =
      read_float_opt(trade, "radius").value_or(traits.trade_income_radius);
  traits.trade_income_max_buildings =
      read_int_opt(trade, "max_buildings").value_or(traits.trade_income_max_buildings);
  traits.trade_sell_multiplier =
      read_float_opt(trade, "sell_multiplier").value_or(traits.trade_sell_multiplier);
  traits.fabrica_iron_multiplier =
      read_float("fabrica_iron_multiplier", traits.fabrica_iron_multiplier);
  const QJsonObject camp = ensure_object(obj.value("camp"));
  traits.camp_heal_per_second =
      read_float_opt(camp, "heal_per_second").value_or(traits.camp_heal_per_second);
  traits.camp_heal_radius =
      read_float_opt(camp, "heal_radius").value_or(traits.camp_heal_radius);
  const QJsonObject veterancy = ensure_object(obj.value("veterancy"));
  traits.veteran_troop = Game::Units::try_parse_troop_type(
      read_string(veterancy, "troop", {}).toStdString());
  traits.battles_for_first_rank = read_int_opt(veterancy, "first_rank_battles")
                                      .value_or(traits.battles_for_first_rank);
  traits.battles_for_second_rank = read_int_opt(veterancy, "second_rank_battles")
                                       .value_or(traits.battles_for_second_rank);
}

auto parse_mercenary_band(const QJsonObject& obj)
    -> std::optional<Game::Systems::MercenaryBand> {
  Game::Systems::MercenaryBand band;
  band.id = read_string(obj, "id", {}).toStdString();
  const auto troop =
      Game::Units::try_parse_troop_type(read_string(obj, "troop", {}).toStdString());
  const auto nation = Game::Systems::nation_id_from_string(
      read_string(obj, "nation", {}).toStdString());
  if (band.id.empty() || !troop.has_value() || !nation.has_value()) {
    return std::nullopt;
  }
  band.unit_type = *troop;
  band.nation = *nation;
  band.display_name =
      read_string(obj, "display_name", QString::fromStdString(band.id)).toStdString();
  band.gold = read_int_opt(obj, "gold").value_or(band.gold);
  band.contract_seconds =
      read_float_opt(obj, "contract_seconds").value_or(band.contract_seconds);
  band.upkeep_per_minute =
      read_int_opt(obj, "upkeep_per_minute").value_or(band.upkeep_per_minute);
  return band;
}

} // namespace

namespace Game::Systems {

auto NationLoader::resolve_data_path(const QString& relative) -> QString {
  const QString direct = QDir::current().filePath(relative);
  if (QFile::exists(direct)) {
    return direct;
  }

  const QString app_dir = QCoreApplication::applicationDirPath();
  if (!app_dir.isEmpty()) {
    const QString from_app = QDir(app_dir).filePath(relative);
    if (QFile::exists(from_app)) {
      return from_app;
    }

    const QString parent = QDir(app_dir).filePath("../" + relative);
    if (QFile::exists(parent)) {
      return QDir(parent).canonicalPath();
    }
  }

  const QString resource_path = QStringLiteral(":/") + relative;
  if (QFile::exists(resource_path)) {
    return resource_path;
  }

  return {};
}

auto NationLoader::load_default_nations() -> std::vector<Nation> {
  if (!Game::Units::TroopCatalogLoader::load_default_catalog()) {
    qCWarning(nation_loader_logger())
        << "Failed to load troop catalog for nation defaults";
    return {};
  }
  const QString dir = resolve_data_path("assets/data/nations");
  if (dir.isEmpty()) {
    qCWarning(nation_loader_logger())
        << "Failed to locate assets/data/nations directory";
    return {};
  }
  return load_from_directory(dir);
}

auto NationLoader::load_from_directory(const QString& directory)
    -> std::vector<Nation> {
  std::vector<Nation> nations;

  QDir const dir(directory);
  if (!dir.exists()) {
    qCWarning(nation_loader_logger()) << "Nation directory does not exist" << directory;
    return nations;
  }

  QDirIterator it(
      directory, QStringList{QStringLiteral("*.json")}, QDir::Files | QDir::Readable);
  while (it.hasNext()) {
    const QString file_path = it.next();
    if (auto nation = load_from_file(file_path)) {
      nations.push_back(std::move(*nation));
    }
  }

  return nations;
}

auto NationLoader::load_from_file(const QString& path) -> std::optional<Nation> {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qCWarning(nation_loader_logger())
        << "Unable to open nation definition" << path << ":" << file.errorString();
    return std::nullopt;
  }

  const QByteArray data = file.readAll();
  QJsonParseError parse_error;
  const QJsonDocument doc = QJsonDocument::fromJson(data, &parse_error);
  if (parse_error.error != QJsonParseError::NoError) {
    qCWarning(nation_loader_logger())
        << "Failed to parse nation" << path << ":" << parse_error.errorString();
    return std::nullopt;
  }

  const QJsonObject root = doc.object();
  Nation nation{};
  const QString id_str = root.value("id").toString();
  if (id_str.isEmpty()) {
    qCWarning(nation_loader_logger()) << "Nation file" << path << "is missing 'id'";
    return std::nullopt;
  }

  auto parsed_id = Game::Systems::nation_id_from_string(id_str.toStdString());
  if (!parsed_id) {
    qCWarning(nation_loader_logger())
        << "Nation file" << path << "has unknown nation id:" << id_str;
    return std::nullopt;
  }
  nation.id = *parsed_id;

  nation.display_name = root.value("display_name").toString(id_str).toStdString();

  const QString building_str =
      root.value("primary_building").toString(QStringLiteral("barracks"));
  if (building_str.trimmed().compare(QStringLiteral("none"), Qt::CaseInsensitive) ==
      0) {
    nation.primary_building = std::nullopt;
  } else {
    auto parsed_building =
        Game::Units::building_type_from_string(building_str.toStdString());
    nation.primary_building =
        parsed_building.value_or(Game::Units::BuildingType::Barracks);
  }
  if (auto doctrine = parse_doctrine_id(root)) {
    nation.doctrine = *doctrine;
  }
  nation.defensive_unit_layout =
      parse_defensive_unit_layout(ensure_object(root.value("defensive_unit_layout")));
  nation.playable = read_bool(root, "playable", nation.playable);
  nation.has_economy = read_bool(root, "has_economy", nation.has_economy);
  nation.ai_profile =
      read_string(root, "ai_profile", QStringLiteral("standard")).toStdString();
  nation.selectable_in_skirmish =
      read_bool(root, "selectable_in_skirmish", nation.selectable_in_skirmish);

  parse_economy_traits(ensure_object(root.value("economy")), nation.economy);
  nation.unique_buildings = read_string_array(root, "unique_buildings");
  for (const auto value : ensure_array(root.value("mercenary_bands"))) {
    if (auto band = parse_mercenary_band(ensure_object(value))) {
      nation.mercenary_bands.push_back(std::move(*band));
    } else {
      qCWarning(nation_loader_logger()) << "Skipped a mercenary band in" << path;
    }
  }

  const QJsonArray troops = ensure_array(root.value(k_nation_troops_key));
  for (const auto value : troops) {
    const QJsonObject troop_obj = ensure_object(value);
    if (!build_troop_entry(troop_obj, nation)) {
      qCWarning(nation_loader_logger())
          << "Failed to load troop entry in nation" << path;
    }
  }

  return nation;
}

} // namespace Game::Systems
