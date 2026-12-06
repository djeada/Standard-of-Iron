#include "commander_weapon_catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLoggingCategory>

#include <algorithm>
#include <array>
#include <mutex>
#include <utility>

#include "troop_catalog_loader.h"

namespace Game::Units {

namespace {

Q_LOGGING_CATEGORY(logger, "soi.units.weapons")

constexpr const char* k_catalog_path = "assets/data/commanders/weapons.json";

// Enough to arm a commander when the data file is missing, so a stripped test
// tree still fights.
constexpr const char* k_fallback_catalog = R"({
  "weapons": [
    {"id": "gladius_hispaniensis", "name": "Gladius Hispaniensis", "family": "sword",
     "tier": "ordinary", "visual": "sword_roman"},
    {"id": "hasta", "name": "Hasta", "family": "spear", "tier": "ordinary",
     "visual": "spear"},
    {"id": "auxiliary_bow", "name": "Auxiliary Bow", "family": "bow",
     "tier": "ordinary", "visual": "bow_roman"}
  ],
  "defaults": {"by_family": {"sword": "gladius_hispaniensis", "spear": "hasta",
                             "bow": "auxiliary_bow"}}
})";

struct Shared {
  std::mutex mutex;
  bool loaded = false;
  CommanderWeaponCatalog catalog;
};

auto shared() -> Shared& {
  static Shared value;
  return value;
}

auto mix(std::uint64_t value) -> std::uint64_t {
  value += 0x9E3779B97F4A7C15ULL;
  value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
  value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
  return value ^ (value >> 31U);
}

auto read_stat(const QJsonObject& stats, const char* key, float fallback) -> float {
  const auto value = stats.value(QLatin1String(key));
  return value.isDouble() ? static_cast<float>(value.toDouble()) : fallback;
}

auto read_stats(const QJsonObject& stats) -> WeaponStats {
  WeaponStats out{};
  out.damage = std::clamp(read_stat(stats, "damage", 1.0F), 0.25F, 3.0F);
  out.reach = std::clamp(read_stat(stats, "reach", 0.0F), -1.0F, 2.0F);
  out.range = std::clamp(read_stat(stats, "range", 0.0F), -6.0F, 12.0F);
  out.speed = std::clamp(read_stat(stats, "speed", 1.0F), 0.4F, 2.5F);
  out.stamina = std::clamp(read_stat(stats, "stamina", 1.0F), 0.25F, 3.0F);
  out.finisher = std::clamp(read_stat(stats, "finisher", 0.0F), 0.0F, 2.0F);
  out.posture = std::clamp(read_stat(stats, "posture", 1.0F), 0.25F, 3.0F);
  out.steadiness = std::clamp(read_stat(stats, "steadiness", 1.0F), 0.25F, 3.0F);
  return out;
}

auto read_tint(const QJsonValue& value) -> std::array<float, 3> {
  std::array<float, 3> tint{1.0F, 1.0F, 1.0F};
  const auto parts = value.toArray();
  for (qsizetype i = 0; i < 3 && i < parts.size(); ++i) {
    tint[static_cast<std::size_t>(i)] =
        std::clamp(static_cast<float>(parts[i].toDouble(1.0)), 0.0F, 1.0F);
  }
  return tint;
}

// The one kind of harm an enchantment does, read from whichever of its burn,
// chill or venom blocks is present.
void read_magic(const QJsonObject& row, WeaponStats& stats) {
  struct Kind {
    const char* block;
    const char* power;
    WeaponMagic magic;
  };
  constexpr std::array<Kind, 3> k_kinds{{{"burn", "share", WeaponMagic::Fire},
                                         {"chill", "slow", WeaponMagic::Ice},
                                         {"venom", "share", WeaponMagic::Poison}}};
  for (const auto& kind : k_kinds) {
    const auto block = row.value(QLatin1String(kind.block));
    if (!block.isObject()) {
      continue;
    }
    const auto values = block.toObject();
    stats.magic = kind.magic;
    stats.magic_duration = std::clamp(
        static_cast<float>(values.value(QLatin1String("duration")).toDouble(3.0)),
        0.1F,
        60.0F);
    stats.magic_tick = std::clamp(
        static_cast<float>(values.value(QLatin1String("tick")).toDouble(0.5)),
        0.1F,
        10.0F);
    stats.magic_power = std::clamp(
        static_cast<float>(values.value(QLatin1String(kind.power)).toDouble(0.0)),
        0.0F,
        kind.magic == WeaponMagic::Ice ? 0.9F : 2.0F);
    return;
  }
}

// A plain weapon under an enchantment: the multipliers multiply, reach and
// range add, and the magic rides on top.
auto enchant(const WeaponDefinition& base,
             const EnchantmentDefinition& magic) -> WeaponDefinition {
  WeaponDefinition out = base;
  out.id = enchanted_weapon_id(base.id, magic.id);
  out.base_id = base.id;
  out.enchantment = magic.id;
  out.name_pattern = magic.name_pattern;
  out.magic_description = magic.description;
  out.visual = enchanted_weapon_id(base.visual, magic.id);
  out.tint = magic.tint;
  out.stats.damage *= magic.stats.damage;
  out.stats.reach += magic.stats.reach;
  out.stats.range += magic.stats.range;
  out.stats.speed *= magic.stats.speed;
  out.stats.stamina *= magic.stats.stamina;
  out.stats.finisher += magic.stats.finisher;
  out.stats.posture *= magic.stats.posture;
  out.stats.steadiness *= magic.stats.steadiness;
  out.stats.magic = magic.stats.magic;
  out.stats.magic_duration = magic.stats.magic_duration;
  out.stats.magic_tick = magic.stats.magic_tick;
  out.stats.magic_power = magic.stats.magic_power;
  return out;
}

[[nodiscard]] auto is_excluded(const LootTable& table, std::string_view id) -> bool {
  return std::find(table.excluded.begin(), table.excluded.end(), id) !=
         table.excluded.end();
}

} // namespace

auto WeaponDefinition::full_name() const -> std::string {
  if (name_pattern.empty()) {
    return name;
  }
  std::string out = name_pattern;
  constexpr std::string_view k_slot = "{weapon}";
  if (const auto at = out.find(k_slot); at != std::string::npos) {
    out.replace(at, k_slot.size(), name);
  }
  return out;
}

auto split_weapon_id(std::string_view id)
    -> std::pair<std::string_view, std::string_view> {
  const auto plus = id.find('+');
  if (plus == std::string_view::npos) {
    return {id, {}};
  }
  return {id.substr(0, plus), id.substr(plus + 1)};
}

auto enchanted_weapon_id(std::string_view base,
                         std::string_view enchantment) -> std::string {
  std::string out(base);
  if (!enchantment.empty()) {
    out += '+';
    out += enchantment;
  }
  return out;
}

auto weapon_magic_key(WeaponMagic magic) -> std::string_view {
  switch (magic) {
  case WeaponMagic::None:
    return "";
  case WeaponMagic::Fire:
    return "fire";
  case WeaponMagic::Ice:
    return "ice";
  case WeaponMagic::Poison:
    return "poison";
  }
  return "";
}

auto LootTable::weight(WeaponTier tier) const -> int {
  switch (tier) {
  case WeaponTier::Ordinary:
    return ordinary_weight;
  case WeaponTier::Improved:
    return improved_weight;
  case WeaponTier::Rare:
    return rare_weight;
  }
  return 0;
}

auto weapon_family_key(WeaponFamily family) -> std::string_view {
  switch (family) {
  case WeaponFamily::Sword:
    return "sword";
  case WeaponFamily::Spear:
    return "spear";
  case WeaponFamily::Bow:
    return "bow";
  }
  return "sword";
}

auto weapon_tier_key(WeaponTier tier) -> std::string_view {
  switch (tier) {
  case WeaponTier::Ordinary:
    return "ordinary";
  case WeaponTier::Improved:
    return "improved";
  case WeaponTier::Rare:
    return "rare";
  }
  return "ordinary";
}

auto parse_weapon_family(std::string_view key) -> std::optional<WeaponFamily> {
  for (const auto family :
       {WeaponFamily::Sword, WeaponFamily::Spear, WeaponFamily::Bow}) {
    if (weapon_family_key(family) == key) {
      return family;
    }
  }
  return std::nullopt;
}

auto parse_weapon_tier(std::string_view key) -> std::optional<WeaponTier> {
  for (const auto tier :
       {WeaponTier::Ordinary, WeaponTier::Improved, WeaponTier::Rare}) {
    if (weapon_tier_key(tier) == key) {
      return tier;
    }
  }
  return std::nullopt;
}

auto parse_catalog(const QByteArray& json, CommanderWeaponCatalog& out) -> bool {
  QJsonParseError parse_error{};
  const auto document = QJsonDocument::fromJson(json, &parse_error);
  if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
    qCWarning(logger) << "weapon catalogue is not a JSON object:"
                      << parse_error.errorString();
    return false;
  }
  const auto root = document.object();

  CommanderWeaponCatalog catalog;
  for (const auto value : root.value(QLatin1String("weapons")).toArray()) {
    const auto row = value.toObject();
    WeaponDefinition weapon;
    weapon.id = row.value(QLatin1String("id")).toString().toStdString();
    weapon.name = row.value(QLatin1String("name")).toString().toStdString();
    weapon.description =
        row.value(QLatin1String("description")).toString().toStdString();
    weapon.visual = row.value(QLatin1String("visual")).toString().toStdString();
    const auto family = parse_weapon_family(
        row.value(QLatin1String("family")).toString().toStdString());
    const auto tier =
        parse_weapon_tier(row.value(QLatin1String("tier")).toString().toStdString());
    weapon.base_id = weapon.id;
    if (weapon.id.empty() || weapon.id.find('+') != std::string::npos ||
        weapon.name.empty() || weapon.visual.empty() || !family || !tier) {
      qCWarning(logger) << "weapon" << QString::fromStdString(weapon.id)
                        << "needs an id, name, visual, family and tier; skipped";
      continue;
    }
    if (catalog.find(weapon.id) != nullptr) {
      qCWarning(logger) << "weapon" << QString::fromStdString(weapon.id)
                        << "is listed twice; the second entry is skipped";
      continue;
    }
    weapon.family = *family;
    weapon.tier = *tier;
    weapon.stats = read_stats(row.value(QLatin1String("stats")).toObject());
    catalog.m_weapons.push_back(std::move(weapon));
  }
  if (catalog.m_weapons.empty()) {
    qCWarning(logger) << "weapon catalogue holds no usable weapon";
    return false;
  }

  for (const auto value : root.value(QLatin1String("enchantments")).toArray()) {
    const auto row = value.toObject();
    EnchantmentDefinition magic;
    magic.id = row.value(QLatin1String("id")).toString().toStdString();
    magic.name = row.value(QLatin1String("name")).toString().toStdString();
    magic.name_pattern =
        row.value(QLatin1String("name_pattern")).toString().toStdString();
    magic.description =
        row.value(QLatin1String("description")).toString().toStdString();
    magic.tint = read_tint(row.value(QLatin1String("tint")));
    magic.stats = read_stats(row.value(QLatin1String("stats")).toObject());
    read_magic(row, magic.stats);
    if (magic.id.empty() || magic.name_pattern.find("{weapon}") == std::string::npos ||
        magic.stats.magic == WeaponMagic::None ||
        catalog.find_enchantment(magic.id) != nullptr) {
      qCWarning(logger) << "enchantment" << QString::fromStdString(magic.id)
                        << "needs a unique id, a name_pattern holding {weapon} and a "
                           "burn, chill or venom block; skipped";
      continue;
    }
    catalog.m_enchantments.push_back(std::move(magic));
  }
  catalog.m_enchanted.reserve(catalog.m_weapons.size() * catalog.m_enchantments.size());
  for (const auto& weapon : catalog.m_weapons) {
    for (const auto& magic : catalog.m_enchantments) {
      catalog.m_enchanted.push_back(enchant(weapon, magic));
    }
  }

  const auto defaults = root.value(QLatin1String("defaults")).toObject();
  const auto by_family = defaults.value(QLatin1String("by_family")).toObject();
  const auto family_default = [&](WeaponFamily family) -> std::string {
    const auto key =
        QLatin1String(weapon_family_key(family).data(),
                      static_cast<qsizetype>(weapon_family_key(family).size()));
    const auto id = by_family.value(key).toString().toStdString();
    if (const auto* weapon = catalog.find(id);
        weapon != nullptr && weapon->family == family) {
      return id;
    }
    for (const auto& weapon : catalog.m_weapons) {
      if (weapon.family == family) {
        return weapon.id;
      }
    }
    return {};
  };
  catalog.m_default_sword = family_default(WeaponFamily::Sword);
  catalog.m_default_spear = family_default(WeaponFamily::Spear);
  catalog.m_default_bow = family_default(WeaponFamily::Bow);

  const auto by_commander = defaults.value(QLatin1String("by_commander")).toObject();
  for (auto it = by_commander.begin(); it != by_commander.end(); ++it) {
    const auto row = it.value().toObject();
    CommanderLoadoutIds ids;
    ids.melee = row.value(QLatin1String("melee")).toString().toStdString();
    ids.ranged = row.value(QLatin1String("ranged")).toString().toStdString();
    for (auto* id : {&ids.melee, &ids.ranged}) {
      if (!id->empty() && catalog.find(*id) == nullptr) {
        qCWarning(logger) << "commander" << it.key() << "starts with unknown weapon"
                          << QString::fromStdString(*id);
        id->clear();
      }
    }
    catalog.m_commander_defaults.emplace_back(it.key().toStdString(), std::move(ids));
  }

  const auto tables = root.value(QLatin1String("loot_tables")).toObject();
  for (auto it = tables.begin(); it != tables.end(); ++it) {
    const auto row = it.value().toObject();
    const auto weights = row.value(QLatin1String("tier_weights")).toObject();
    LootTable table;
    table.id = it.key().toStdString();
    table.ordinary_weight =
        std::max(0, weights.value(QLatin1String("ordinary")).toInt());
    table.improved_weight =
        std::max(0, weights.value(QLatin1String("improved")).toInt());
    table.rare_weight = std::max(0, weights.value(QLatin1String("rare")).toInt());
    table.enchant_chance = std::clamp(
        static_cast<float>(row.value(QLatin1String("enchant_chance")).toDouble(0.0)),
        0.0F,
        1.0F);
    const auto enchant_weights = row.value(QLatin1String("enchant_weights")).toObject();
    for (auto weight = enchant_weights.begin(); weight != enchant_weights.end();
         ++weight) {
      const int value = weight.value().toInt();
      if (value > 0 &&
          catalog.find_enchantment(weight.key().toStdString()) != nullptr) {
        table.enchant_weights.emplace_back(weight.key().toStdString(), value);
      }
    }
    for (const auto excluded : row.value(QLatin1String("exclude")).toArray()) {
      table.excluded.push_back(excluded.toString().toStdString());
    }
    if (table.total_weight() <= 0) {
      qCWarning(logger) << "loot table" << it.key() << "has no weight; skipped";
      continue;
    }
    catalog.m_loot_tables.push_back(std::move(table));
  }

  catalog.m_bag_capacity =
      std::clamp(root.value(QLatin1String("bag_capacity")).toInt(12), 1, 64);
  catalog.m_pickup_radius = std::clamp(
      static_cast<float>(root.value(QLatin1String("pickup_radius")).toDouble(2.2)),
      0.5F,
      8.0F);

  out = std::move(catalog);
  return true;
}

auto CommanderWeaponCatalog::instance() -> const CommanderWeaponCatalog& {
  auto& state = shared();
  const std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.loaded) {
    state.loaded = true;
    const QString path = TroopCatalogLoader::resolve_data_path(k_catalog_path);
    QFile file(path);
    bool parsed = false;
    if (!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
      parsed = parse_catalog(file.readAll(), state.catalog);
    }
    if (!parsed) {
      qCWarning(logger) << "no weapon catalogue at" << k_catalog_path
                        << "- commanders carry the plain issue weapons";
      (void)parse_catalog(QByteArray(k_fallback_catalog), state.catalog);
    }
  }
  return state.catalog;
}

auto CommanderWeaponCatalog::load_from_file(const QString& path) -> bool {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qCWarning(logger) << "cannot open weapon catalogue" << path;
    return false;
  }
  return load_from_json(file.readAll());
}

auto CommanderWeaponCatalog::load_from_json(const QByteArray& json) -> bool {
  CommanderWeaponCatalog parsed;
  if (!parse_catalog(json, parsed)) {
    return false;
  }
  auto& state = shared();
  const std::lock_guard<std::mutex> lock(state.mutex);
  state.catalog = std::move(parsed);
  state.loaded = true;
  return true;
}

void CommanderWeaponCatalog::reload_default() {
  auto& state = shared();
  {
    const std::lock_guard<std::mutex> lock(state.mutex);
    state.loaded = false;
    state.catalog = {};
  }
  (void)instance();
}

auto CommanderWeaponCatalog::find(std::string_view id) const
    -> const WeaponDefinition* {
  if (id.empty()) {
    return nullptr;
  }
  const bool enchanted = id.find('+') != std::string_view::npos;
  for (const auto& weapon : enchanted ? m_enchanted : m_weapons) {
    if (weapon.id == id) {
      return &weapon;
    }
  }
  return nullptr;
}

auto CommanderWeaponCatalog::find_enchantment(std::string_view id) const
    -> const EnchantmentDefinition* {
  for (const auto& magic : m_enchantments) {
    if (magic.id == id) {
      return &magic;
    }
  }
  return nullptr;
}

auto CommanderWeaponCatalog::all_weapons() const
    -> std::vector<const WeaponDefinition*> {
  std::vector<const WeaponDefinition*> out;
  out.reserve(m_weapons.size() + m_enchanted.size());
  for (const auto& weapon : m_weapons) {
    out.push_back(&weapon);
  }
  for (const auto& weapon : m_enchanted) {
    out.push_back(&weapon);
  }
  return out;
}

auto CommanderWeaponCatalog::weapons_of(WeaponFamily family) const
    -> std::vector<const WeaponDefinition*> {
  std::vector<const WeaponDefinition*> out;
  for (const auto& weapon : m_weapons) {
    if (weapon.family == family) {
      out.push_back(&weapon);
    }
  }
  return out;
}

auto CommanderWeaponCatalog::default_for_family(WeaponFamily family) const
    -> const WeaponDefinition* {
  switch (family) {
  case WeaponFamily::Sword:
    return find(m_default_sword);
  case WeaponFamily::Spear:
    return find(m_default_spear);
  case WeaponFamily::Bow:
    return find(m_default_bow);
  }
  return nullptr;
}

auto CommanderWeaponCatalog::default_loadout(std::string_view commander_id,
                                             WeaponFamily melee_family,
                                             bool carries_bow) const
    -> CommanderLoadoutIds {
  CommanderLoadoutIds ids;
  for (const auto& [id, authored] : m_commander_defaults) {
    if (id == commander_id) {
      ids = authored;
      break;
    }
  }
  // An authored weapon the body cannot use is not a loadout; fall back to the
  // family's plain issue rather than hand a spearman a sword.
  if (const auto* melee = find(ids.melee);
      melee == nullptr || melee->family != melee_family) {
    const auto* fallback = default_for_family(melee_family);
    ids.melee = fallback != nullptr ? fallback->id : std::string{};
  }
  if (!carries_bow) {
    ids.ranged.clear();
  } else if (const auto* ranged = find(ids.ranged);
             ranged == nullptr || ranged->family != WeaponFamily::Bow) {
    const auto* fallback = default_for_family(WeaponFamily::Bow);
    ids.ranged = fallback != nullptr ? fallback->id : std::string{};
  }
  return ids;
}

auto CommanderWeaponCatalog::loot_table(std::string_view id) const -> const LootTable* {
  for (const auto& table : m_loot_tables) {
    if (table.id == id) {
      return &table;
    }
  }
  return nullptr;
}

auto CommanderWeaponCatalog::roll_loot(
    std::string_view table_id, std::uint64_t seed) const -> const WeaponDefinition* {
  const auto* table = loot_table(table_id);
  if (table == nullptr) {
    return nullptr;
  }
  constexpr std::array<WeaponTier, 3> k_tiers{
      WeaponTier::Ordinary, WeaponTier::Improved, WeaponTier::Rare};
  std::array<std::vector<const WeaponDefinition*>, 3> pools;
  int total = 0;
  for (std::size_t i = 0; i < k_tiers.size(); ++i) {
    for (const auto& weapon : m_weapons) {
      if (weapon.tier == k_tiers[i] && !is_excluded(*table, weapon.id)) {
        pools[i].push_back(&weapon);
      }
    }
    if (!pools[i].empty()) {
      total += table->weight(k_tiers[i]);
    }
  }
  if (total <= 0) {
    return nullptr;
  }
  // Three independent draws from the one seed: which tier, which weapon of
  // that tier, and whether and how it is enchanted.
  const std::uint64_t tier_draw = mix(seed);
  const std::uint64_t item_draw = mix(tier_draw ^ 0xA5A5F00DBEEF1234ULL);
  const std::uint64_t magic_draw = mix(item_draw ^ 0x5EED0FF1CE5A17EDULL);
  const WeaponDefinition* plain = nullptr;
  auto pick = static_cast<int>(tier_draw % static_cast<std::uint64_t>(total));
  for (std::size_t i = 0; i < k_tiers.size() && plain == nullptr; ++i) {
    if (pools[i].empty()) {
      continue;
    }
    const int weight = table->weight(k_tiers[i]);
    if (pick < weight) {
      plain = pools[i][item_draw % pools[i].size()];
    }
    pick -= weight;
  }
  if (plain == nullptr) {
    return nullptr;
  }

  int magic_total = 0;
  for (const auto& [id, weight] : table->enchant_weights) {
    (void)id;
    magic_total += weight;
  }
  constexpr std::uint64_t k_chance_steps = 1000000ULL;
  const bool enchanted =
      magic_total > 0 && static_cast<float>(magic_draw % k_chance_steps) <
                             table->enchant_chance * static_cast<float>(k_chance_steps);
  if (!enchanted) {
    return plain;
  }
  auto magic_pick = static_cast<int>((magic_draw / k_chance_steps) %
                                     static_cast<std::uint64_t>(magic_total));
  for (const auto& [id, weight] : table->enchant_weights) {
    if (magic_pick < weight) {
      const auto* weapon = find(enchanted_weapon_id(plain->id, id));
      return weapon != nullptr ? weapon : plain;
    }
    magic_pick -= weight;
  }
  return plain;
}

auto CommanderWeaponCatalog::tier_chance(std::string_view table_id,
                                         WeaponTier tier) const -> float {
  const auto* table = loot_table(table_id);
  if (table == nullptr) {
    return 0.0F;
  }
  int total = 0;
  int wanted = 0;
  for (const auto candidate :
       {WeaponTier::Ordinary, WeaponTier::Improved, WeaponTier::Rare}) {
    const bool stocked = std::any_of(
        m_weapons.begin(), m_weapons.end(), [&](const WeaponDefinition& weapon) {
          return weapon.tier == candidate && !is_excluded(*table, weapon.id);
        });
    if (!stocked) {
      continue;
    }
    total += table->weight(candidate);
    if (candidate == tier) {
      wanted = table->weight(candidate);
    }
  }
  return total > 0 ? static_cast<float>(wanted) / static_cast<float>(total) : 0.0F;
}

auto CommanderWeaponCatalog::enchant_chance(std::string_view table_id) const -> float {
  const auto* table = loot_table(table_id);
  if (table == nullptr || table->enchant_weights.empty()) {
    return 0.0F;
  }
  return table->enchant_chance;
}

} // namespace Game::Units
