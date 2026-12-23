#include "app/commander/commander_equipment_status.h"

#include <QColor>
#include <QCoreApplication>
#include <QString>
#include <QVariantList>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>

#include "game/core/commander_flight.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/systems/commander_equipment.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/commander_market.h"
#include "game/units/commander_weapon_catalog.h"
#include "game/util/asset_text.h"
#include "render/equipment/weapons/commander_weapon_looks.h"

namespace App::Core {
namespace {

using Engine::Core::EquippedWeaponEffect;
using Game::Units::WeaponDefinition;
using Game::Units::WeaponFamily;
using Game::Units::WeaponTier;
namespace Equipment = Game::Systems::CommanderEquipment;

// Gives the panel's words their own translation context; a free tr() here
// would file them under the namespace instead.
struct EquipmentText {
  Q_DECLARE_TR_FUNCTIONS(CommanderEquipment)
};

auto hex(const QVector3D& color) -> QString {
  return QColor::fromRgbF(std::clamp(color.x(), 0.0F, 1.0F),
                          std::clamp(color.y(), 0.0F, 1.0F),
                          std::clamp(color.z(), 0.0F, 1.0F))
      .name(QColor::HexRgb);
}

auto family_label(WeaponFamily family) -> QString {
  switch (family) {
  case WeaponFamily::Spear:
    return EquipmentText::tr("Spear");
  case WeaponFamily::Bow:
    return EquipmentText::tr("Bow");
  case WeaponFamily::Sword:
    break;
  }
  return EquipmentText::tr("Sword");
}

auto tier_label(WeaponTier tier) -> QString {
  switch (tier) {
  case WeaponTier::Improved:
    return EquipmentText::tr("Improved");
  case WeaponTier::Rare:
    return EquipmentText::tr("Rare");
  case WeaponTier::Ordinary:
    break;
  }
  return EquipmentText::tr("Ordinary");
}

auto magic_label(Engine::Core::WeaponMagic magic) -> QString {
  switch (magic) {
  case Engine::Core::WeaponMagic::Fire:
    return EquipmentText::tr("Fire");
  case Engine::Core::WeaponMagic::Ice:
    return EquipmentText::tr("Frost");
  case Engine::Core::WeaponMagic::Poison:
    return EquipmentText::tr("Venom");
  case Engine::Core::WeaponMagic::None:
    break;
  }
  return {};
}

auto refusal_for(WeaponFamily family) -> QString {
  switch (family) {
  case WeaponFamily::Spear:
    return EquipmentText::tr("Only a spear commander can fight with this.");
  case WeaponFamily::Bow:
    return EquipmentText::tr("Only a commander who carries a bow can draw this.");
  case WeaponFamily::Sword:
    break;
  }
  return EquipmentText::tr("Only a sword commander can fight with this.");
}

auto mastery_text(Game::Units::SpawnType spawn_type, WeaponFamily family) -> QString {
  const auto bonus =
      QString::number(std::lround(Equipment::k_favoured_weapon_bonus * 100.0F));
  if (Equipment::favoured_family(spawn_type) == family) {
    return EquipmentText::tr("Favoured weapon: includes the %1% mastery bonus.")
        .arg(bonus);
  }
  if (Equipment::is_trained_with(spawn_type, family)) {
    return EquipmentText::tr("Trained with this: full damage.");
  }
  return EquipmentText::tr("Not their favoured weapon: no %1% mastery bonus.")
      .arg(bonus);
}

// What the magic does, in numbers the player can weigh.
auto magic_effect_text(const EquippedWeaponEffect& stats) -> QString {
  const auto seconds =
      QString::number(static_cast<double>(stats.magic_duration), 'f', 0);
  const auto share = QString::number(std::lround(stats.magic_power * 100.0F));
  switch (stats.magic) {
  case Engine::Core::WeaponMagic::Fire:
    return EquipmentText::tr(
               "Sets the struck alight for %1 s, burning %2% of the blow every %3 s.")
        .arg(seconds,
             share,
             QString::number(static_cast<double>(stats.magic_tick), 'f', 1));
  case Engine::Core::WeaponMagic::Ice:
    return EquipmentText::tr("Chills the struck for %1 s, slowing them by %2%.")
        .arg(seconds, share);
  case Engine::Core::WeaponMagic::Poison:
    return EquipmentText::tr(
               "Poisons the struck for %1 s, taking %2% of the blow each second.")
        .arg(seconds, share);
  case Engine::Core::WeaponMagic::None:
    break;
  }
  return {};
}

// A weapon's look, drawn flat by the panel from the numbers its model is made
// from.
auto icon_of(const WeaponDefinition& weapon) -> QVariantMap {
  QVariantMap icon;
  const auto shape = Render::GL::commander_weapon_shape(weapon.visual);
  if (!shape.has_value()) {
    icon["kind"] = QString::fromUtf8(Game::Units::weapon_family_key(weapon.family));
    icon["valid"] = false;
    return icon;
  }
  using Kind = Render::GL::CommanderWeaponShape::Kind;
  icon["valid"] = true;
  icon["kind"] = shape->kind == Kind::Spear ? QStringLiteral("spear")
                 : shape->kind == Kind::Bow ? QStringLiteral("bow")
                                            : QStringLiteral("sword");
  icon["length"] = static_cast<double>(shape->length);
  icon["width"] = static_cast<double>(shape->width);
  icon["guard"] = static_cast<double>(shape->guard_half_width);
  icon["curve"] = static_cast<double>(shape->curve);
  icon["mid"] = static_cast<double>(shape->mid_width_scale);
  icon["tip"] = static_cast<double>(shape->tip_width_scale);
  icon["taper"] = static_cast<double>(shape->taper_bias);
  icon["pommel"] = static_cast<double>(shape->pommel_radius);
  icon["head"] = static_cast<double>(shape->head_length);
  icon["recurve"] = static_cast<double>(shape->recurve);
  icon["hooked"] = shape->hooked_pommel;
  icon["spikes"] = shape->guard_spikes;
  icon["primary"] = hex(shape->primary);
  icon["secondary"] = hex(shape->secondary);
  icon["glow"] =
      shape->glow == Render::GL::WeaponGlow::None ? QString() : hex(shape->glow_tint);
  return icon;
}

// One line of numbers. `bar` places the weapon among all weapons (0 worst,
// 1 best); `trend` says whether it beats the weapon in hand.
struct Stat {
  QString key;
  QString label;
  QString value;
  QString delta;
  double bar = 0.5;
  int trend = 0;
};

auto to_map(const Stat& stat) -> QVariantMap {
  return {{"key", stat.key},
          {"label", stat.label},
          {"value", stat.value},
          {"delta", stat.delta},
          {"bar", stat.bar},
          {"trend", stat.trend}};
}

auto bar_between(float value, float worst, float best) -> double {
  if (std::abs(best - worst) < 1.0e-5F) {
    return 0.5;
  }
  return std::clamp(static_cast<double>((value - worst) / (best - worst)), 0.04, 1.0);
}

auto percent(float ratio) -> QString {
  return QStringLiteral("%1%").arg(std::lround(ratio * 100.0F));
}

auto signed_text(double value, int decimals, const QString& suffix) -> QString {
  const double rounded =
      std::round(value * std::pow(10.0, decimals)) / std::pow(10.0, decimals);
  if (std::abs(rounded) < 1.0e-9) {
    return {};
  }
  return (rounded > 0 ? QStringLiteral("+") : QStringLiteral("−")) +
         QString::number(std::abs(rounded), 'f', decimals) + suffix;
}

// Compares a number with the one in hand. `higher_is_better` decides which way
// is an improvement.
void compare(Stat& stat,
             double value,
             std::optional<double> held,
             bool higher_is_better,
             int decimals,
             const QString& suffix) {
  if (!held.has_value()) {
    return;
  }
  const double difference = value - *held;
  stat.delta = signed_text(difference, decimals, suffix);
  if (stat.delta.isEmpty()) {
    return;
  }
  stat.trend = (difference > 0) == higher_is_better ? 1 : -1;
}

struct Context {
  const Game::Commander::Progression* training = nullptr;
  const Engine::Core::UnitComponent* unit = nullptr;
  const Engine::Core::CommanderEquipmentComponent* equipment = nullptr;
  std::string_view commander_id;
  std::uint32_t seen_serial = 0;
};

struct Numbers {
  int damage = 0;
  float range = 0.0F;
  float cooldown = 0.0F;
  EquippedWeaponEffect effect;
  bool absolute = false;
};

// The numbers a weapon would give this body, in the hand its family uses.
auto numbers_for(const Context& context,
                 const WeaponDefinition& weapon,
                 bool wieldable) -> Numbers {
  Numbers numbers;
  const auto* unit = context.unit;
  const auto* equipment = context.equipment;
  if (unit == nullptr || !wieldable) {
    numbers.effect = Equipment::relative_effect(weapon.stats, nullptr);
    return numbers;
  }
  numbers.effect =
      Equipment::effect_for(context.commander_id, unit->spawn_type, weapon);
  numbers.absolute = true;
  const bool ranged = weapon.family == WeaponFamily::Bow;
  const EquippedWeaponEffect* melee = nullptr;
  const EquippedWeaponEffect* bow = nullptr;
  if (equipment != nullptr) {
    melee = equipment->melee.filled() ? &equipment->melee.effect : nullptr;
    bow = equipment->ranged.filled() ? &equipment->ranged.effect : nullptr;
  }
  if (ranged) {
    bow = &numbers.effect;
  } else {
    melee = &numbers.effect;
  }
  const auto attack = Equipment::attack_numbers(*unit, melee, bow);
  numbers.damage = ranged ? attack.ranged_damage : attack.melee_damage;
  // Base swing or aimed arrow, before situational modifiers such as combos.
  if (const auto* training = context.training) {
    const float multiplier =
        ranged ? training->archery_multiplier() : training->melee_multiplier();
    numbers.damage =
        static_cast<int>(std::lround(static_cast<float>(numbers.damage) * multiplier));
    if (ranged) {
      numbers.effect.steadiness = training->bow_spread(numbers.effect.steadiness);
    }
  }
  numbers.range = ranged ? attack.ranged_range : attack.melee_range;
  numbers.cooldown = ranged ? attack.ranged_cooldown : attack.melee_cooldown;
  return numbers;
}

auto stats_of(const WeaponDefinition& weapon,
              const Numbers& mine,
              const std::optional<Numbers>& held) -> QVariantList {
  const bool bow = weapon.family == WeaponFamily::Bow;
  const auto& raw = weapon.stats;
  const auto& fx = mine.effect;
  const bool compare_held = held.has_value() && held->absolute && mine.absolute;
  auto held_value = [&](auto pick) -> std::optional<double> {
    if (!compare_held) {
      return std::nullopt;
    }
    return pick(*held);
  };

  QVariantList out;
  {
    Stat stat{.key = "damage", .label = EquipmentText::tr("Damage")};
    stat.bar = bar_between(raw.damage, 0.75F, 1.3F);
    if (mine.absolute) {
      stat.value = QString::number(mine.damage);
      compare(
          stat,
          mine.damage,
          held_value([](const Numbers& n) { return static_cast<double>(n.damage); }),
          true,
          0,
          QString());
    } else {
      stat.value = percent(raw.damage);
    }
    out.push_back(to_map(stat));
  }
  {
    Stat stat{.key = bow ? "range" : "reach",
              .label = bow ? EquipmentText::tr("Range") : EquipmentText::tr("Reach")};
    const float extra = bow ? raw.range : raw.reach;
    stat.bar = bow ? bar_between(extra, -3.0F, 6.0F) : bar_between(extra, -0.3F, 0.6F);
    const QString metres = EquipmentText::tr(" m");
    if (mine.absolute) {
      stat.value = QString::number(static_cast<double>(mine.range), 'f', 1) + metres;
      compare(stat,
              mine.range,
              held_value([](const Numbers& n) { return static_cast<double>(n.range); }),
              true,
              1,
              metres);
    } else {
      stat.value =
          extra == 0.0F ? QStringLiteral("±0") + metres : signed_text(extra, 1, metres);
    }
    out.push_back(to_map(stat));
  }
  {
    Stat stat{.key = "speed",
              .label = bow ? EquipmentText::tr("Draw time")
                           : EquipmentText::tr("Swing time")};
    stat.bar = bar_between(raw.speed, 0.8F, 1.25F);
    const QString seconds = EquipmentText::tr(" s");
    if (mine.absolute && mine.cooldown > 0.0F) {
      stat.value =
          QString::number(static_cast<double>(mine.cooldown), 'f', 2) + seconds;
      compare(
          stat,
          mine.cooldown,
          held_value([](const Numbers& n) { return static_cast<double>(n.cooldown); }),
          false,
          2,
          seconds);
    } else {
      stat.value = percent(raw.speed);
    }
    out.push_back(to_map(stat));
  }
  {
    Stat stat{.key = "stamina",
              .label = bow ? EquipmentText::tr("Stamina per shot")
                           : EquipmentText::tr("Stamina per blow")};
    stat.bar = bar_between(raw.stamina, 1.3F, 0.75F);
    stat.value = percent(fx.stamina);
    compare(stat,
            fx.stamina * 100.0,
            held_value([](const Numbers& n) { return n.effect.stamina * 100.0; }),
            false,
            0,
            QStringLiteral("%"));
    out.push_back(to_map(stat));
  }
  if (bow) {
    Stat stat{.key = "steadiness", .label = EquipmentText::tr("Aim spread")};
    stat.bar = bar_between(raw.steadiness, 1.3F, 0.7F);
    stat.value = percent(fx.steadiness);
    compare(stat,
            fx.steadiness * 100.0,
            held_value([](const Numbers& n) { return n.effect.steadiness * 100.0; }),
            false,
            0,
            QStringLiteral("%"));
    out.push_back(to_map(stat));
  } else {
    Stat guard{.key = "posture", .label = EquipmentText::tr("Guard break")};
    guard.bar = bar_between(raw.posture, 0.75F, 1.35F);
    guard.value = percent(fx.posture);
    compare(guard,
            fx.posture * 100.0,
            held_value([](const Numbers& n) { return n.effect.posture * 100.0; }),
            true,
            0,
            QStringLiteral("%"));
    out.push_back(to_map(guard));

    Stat finisher{.key = "finisher", .label = EquipmentText::tr("Finishing blow")};
    finisher.bar = bar_between(raw.finisher, -0.2F, 0.4F);
    finisher.value = fx.finisher == 0.0F
                         ? QStringLiteral("±0%")
                         : signed_text(fx.finisher * 100.0, 0, QStringLiteral("%"));
    compare(finisher,
            fx.finisher * 100.0,
            held_value([](const Numbers& n) { return n.effect.finisher * 100.0; }),
            true,
            0,
            QStringLiteral("%"));
    out.push_back(to_map(finisher));
  }
  return out;
}

auto held_numbers(const Context& context,
                  WeaponFamily family) -> std::optional<Numbers> {
  if (context.equipment == nullptr || context.unit == nullptr) {
    return std::nullopt;
  }
  const auto& slot = family == WeaponFamily::Bow ? context.equipment->ranged
                                                 : context.equipment->melee;
  if (!slot.filled()) {
    return std::nullopt;
  }
  const auto* weapon = Game::Units::CommanderWeaponCatalog::instance().find(slot.item);
  if (weapon == nullptr || !Equipment::can_wield(context.unit->spawn_type, *weapon)) {
    return std::nullopt;
  }
  return numbers_for(context, *weapon, true);
}

auto describe(const Context& context,
              const WeaponDefinition& weapon,
              const QString& key,
              bool equipped,
              std::uint32_t serial) -> QVariantMap {
  const bool wieldable =
      context.unit != nullptr && Equipment::can_wield(context.unit->spawn_type, weapon);
  const auto mine = numbers_for(context, weapon, wieldable);
  const auto held =
      equipped ? std::optional<Numbers>{} : held_numbers(context, weapon.family);

  QVariantMap item;
  item["key"] = key;
  item["id"] = QString::fromStdString(weapon.id);
  item["name"] = Equipment::display_name(weapon);
  item["family"] = QString::fromUtf8(Game::Units::weapon_family_key(weapon.family));
  item["family_label"] = family_label(weapon.family);
  item["slot"] = weapon.family == WeaponFamily::Bow ? QStringLiteral("ranged")
                                                    : QStringLiteral("melee");
  item["tier"] = QString::fromUtf8(Game::Units::weapon_tier_key(weapon.tier));
  item["tier_label"] = tier_label(weapon.tier);
  item["tier_rank"] = static_cast<int>(weapon.tier);
  item["magic"] = QString::fromUtf8(Game::Units::weapon_magic_key(weapon.stats.magic));
  item["magic_label"] = magic_label(weapon.stats.magic);
  item["magic_text"] = magic_effect_text(weapon.stats);
  item["magic_color"] =
      weapon.enchanted()
          ? hex(QVector3D(weapon.tint[0], weapon.tint[1], weapon.tint[2]))
          : QString();
  item["description"] =
      weapon.description.empty()
          ? QString()
          : Game::Util::tr_asset(Game::Util::k_weapons_context, weapon.description);
  item["equipped"] = equipped;
  item["can_wield"] = wieldable;
  const bool commander_body =
      context.unit != nullptr &&
      Equipment::favoured_family(context.unit->spawn_type).has_value();
  item["favoured"] = commander_body && Equipment::favoured_family(
                                           context.unit->spawn_type) == weapon.family;
  item["mastery"] = commander_body
                        ? mastery_text(context.unit->spawn_type, weapon.family)
                        : QString();
  item["refusal"] = wieldable ? QString() : refusal_for(weapon.family);
  item["is_new"] = !equipped && serial > context.seen_serial;
  item["serial"] = static_cast<qint64>(serial);
  item["compared"] = held.has_value() && wieldable;
  item["stats"] = stats_of(weapon, mine, held);
  item["icon"] = icon_of(weapon);
  return item;
}

using Game::Commander::Skill;

auto technique_name(Skill skill) -> QString {
  switch (skill) {
  case Skill::Blade:
    return EquipmentText::tr("Close combat");
  case Skill::Guard:
    return EquipmentText::tr("Shield drill");
  case Skill::Archery:
    return EquipmentText::tr("Archery");
  case Skill::Riposte:
    return EquipmentText::tr("Riposte");
  case Skill::Endurance:
    return EquipmentText::tr("Endurance");
  case Skill::Precision:
    return EquipmentText::tr("Steady aim");
  }
  return {};
}

auto technique_description(Skill skill) -> QString {
  switch (skill) {
  case Skill::Blade:
    return EquipmentText::tr("Melee strikes deal 10% more damage.");
  case Skill::Guard:
    return EquipmentText::tr("Blocking adds 20% less posture.");
  case Skill::Archery:
    return EquipmentText::tr("Aimed arrows deal 10% more damage.");
  case Skill::Riposte:
    return EquipmentText::tr("After a perfect guard, gain 0.5 s to counter.");
  case Skill::Endurance:
    return EquipmentText::tr("Second Wind restores 20 extra stamina.");
  case Skill::Precision:
    return EquipmentText::tr("Reduce arrow spread by 35%.");
  }
  return {};
}

auto progress_status(const Game::Commander::Progression& progress,
                     bool panel_open) -> QVariantMap {
  QVariantList skills;
  if (panel_open) {
    for (const auto& technique : Game::Commander::k_techniques) {
      skills.push_back(QVariantMap{
          {"id", QString::fromUtf8(technique.id)},
          {"name", technique_name(technique.skill)},
          {"description", technique_description(technique.skill)},
          {"learned", progress.knows(technique.skill)},
          {"available", progress.can_learn(technique)},
          {"requires",
           progress.unlocked(technique) ? QString()
                                        : technique_name(technique.prerequisite)}});
    }
  }
  return {{"level", progress.level()},
          {"xp", progress.level_xp()},
          {"total_xp", progress.experience()},
          {"next_xp", progress.level_cost()},
          {"points", progress.points()},
          {"skills", skills}};
}

auto describe(const Game::Systems::CommanderMarket::Offer& offer) -> QVariantMap {
  using Game::Systems::CommanderMarket::Ware;
  const auto card =
      [&offer](const char* ware, const QString& name, const QString& use) {
        return QVariantMap{{"id", QString::fromUtf8(offer.item)},
                           {"ware", QString::fromLatin1(ware)},
                           {"name", name},
                           {"description", use}};
      };
  switch (offer.ware) {
  case Ware::Dressing:
    return card("dressing",
                EquipmentText::tr("Field dressing"),
                EquipmentText::tr("Clean linen, honey and vinegar. Heals half your "
                                  "health on the spot."));
  case Ware::ShieldRim:
    return card("shield",
                EquipmentText::tr("Bronze shield rim"),
                EquipmentText::tr("Hammered onto your shield while you wait. Your "
                                  "guard holds a quarter longer before it breaks."));
  case Ware::Cloak:
    return card("cloak",
                EquipmentText::tr("Light campaign cloak"),
                EquipmentText::tr("Half the weight of the parade one. A quarter more "
                                  "stamina."));
  case Ware::Weapon:
    break;
  }
  return {};
}

auto market_status(const CommanderEquipmentStatusInput& input,
                   const Context& context) -> QVariantMap {
  namespace Market = Game::Systems::CommanderMarket;
  auto& world = *input.world;
  const auto market = Market::nearest(world,
                                      input.commander_id,
                                      input.panel_open ? Market::Detail::Trade
                                                       : Market::Detail::Bearing);
  if (!market) {
    return {};
  }
  QVariantList stock;
  if (input.panel_open && market->in_reach) {
    const auto& catalog = Game::Units::CommanderWeaponCatalog::instance();
    for (const auto& offer : market->offers) {
      const auto* weapon = catalog.find(offer.item);
      auto item = weapon != nullptr ? describe(context, *weapon, {}, false, 0)
                                    : describe(offer);
      item["needed"] = offer.needed;
      item["price"] = offer.price;
      item["owned"] = offer.owned;
      item["available"] = offer.available;
      stock.push_back(item);
    }
  }
  // A Punic street has a different face behind every counter.
  struct Keeper {
    QString name;
    QString greeting;
  };
  const std::array<Keeper, 5> punic = {{
      {EquipmentText::tr("Hanno the outfitter"),
       EquipmentText::tr("The last ship from Iberia brought these blades. Feel "
                         "the weight at the tip.")},
      {EquipmentText::tr("Sapanibal the bowyer"),
       EquipmentText::tr("Horn, sinew and a year of patience. Draw it before you "
                         "haggle.")},
      {EquipmentText::tr("Gisco the cutler"),
       EquipmentText::tr("Ground this morning, general. Mind your thumb.")},
      {EquipmentText::tr("Arishat the spear-seller"),
       EquipmentText::tr("Straight ash and Iberian iron. Throw one and you will "
                         "buy three.")},
      {EquipmentText::tr("Bomilcar the trader"),
       EquipmentText::tr("Everything the harbour lands crosses my table first.")},
  }};
  const Keeper keeper =
      market->carthaginian
          ? punic[market->keeper % punic.size()]
          : Keeper{EquipmentText::tr("Lucius the armourer"),
                   EquipmentText::tr("Try the balance, commander. The Gauls put "
                                     "their reach to good use.")};
  return {{"name", keeper.name},
          {"greeting", keeper.greeting},
          {"x", market->x},
          {"z", market->z},
          {"dist", market->distance},
          {"in_reach", market->in_reach},
          {"gold", market->gold},
          {"offers", stock}};
}

auto empty_slot(const QString& slot, const QString& label, bool usable) -> QVariantMap {
  return {{"slot", slot},
          {"slot_label", label},
          {"usable", usable},
          {"filled", false},
          {"item", QVariantMap{}}};
}

auto hand_slots(const Context& context) -> QVariantList {
  const auto& catalog = Game::Units::CommanderWeaponCatalog::instance();
  const auto body = Equipment::body_weapons(context.unit->spawn_type);
  QVariantList hands;
  auto add_slot = [&](const Engine::Core::CommanderEquipmentComponent::Slot* slot,
                      const QString& name,
                      const QString& label,
                      bool usable) {
    const auto* weapon =
        slot != nullptr && slot->filled() ? catalog.find(slot->item) : nullptr;
    if (weapon == nullptr) {
      hands.push_back(empty_slot(name, label, usable));
      return;
    }
    QVariantMap entry = empty_slot(name, label, usable);
    entry["filled"] = true;
    entry["item"] =
        describe(context, *weapon, QString::fromStdString(slot->key), true, 0);
    hands.push_back(entry);
  };
  const auto* melee =
      context.equipment != nullptr ? &context.equipment->melee : nullptr;
  const auto* ranged =
      context.equipment != nullptr ? &context.equipment->ranged : nullptr;
  const auto* in_hand =
      melee != nullptr && melee->filled() ? catalog.find(melee->item) : nullptr;
  add_slot(melee,
           QStringLiteral("melee"),
           in_hand != nullptr ? family_label(in_hand->family)
           : body.has_value() ? family_label(body->melee)
                              : EquipmentText::tr("Close weapon"),
           true);
  add_slot(
      ranged, QStringLiteral("ranged"), EquipmentText::tr("Bow"), body.has_value());
  return hands;
}

} // namespace

auto build_commander_equipment_status(const CommanderEquipmentStatusInput& input)
    -> QVariantMap {
  QVariantMap result;
  result["available"] = false;
  result["capacity"] = 0;
  result["count"] = 0;
  result["full"] = false;
  result["slots"] = QVariantList{};
  result["bag"] = QVariantList{};
  result["unseen"] = 0;
  result["newest_serial"] = 0;
  result["nearby"] = QVariantMap{};
  result["progress"] = QVariantMap{};
  result["market"] = QVariantMap{};

  if (input.world == nullptr || input.commander_id == 0) {
    return result;
  }
  auto& world = *input.world;
  Context context;
  context.unit = world.try_get<Engine::Core::UnitComponent>(input.commander_id);
  context.equipment =
      world.try_get<Engine::Core::CommanderEquipmentComponent>(input.commander_id);
  const auto* data =
      world.try_get<Engine::Core::CommanderComponent>(input.commander_id);
  if (context.unit == nullptr || data == nullptr) {
    return result;
  }
  context.commander_id = data->commander_id;
  context.training = &data->progression;
  context.seen_serial = input.seen_serial;
  const auto& catalog = Game::Units::CommanderWeaponCatalog::instance();
  const int owner = context.unit->owner_id;
  result["progress"] = progress_status(data->progression, input.panel_open);

  if (input.panel_open) {
    result["slots"] = hand_slots(context);
  }
  result["available"] = true;

  auto* loot = world.get_system<Game::Systems::CommanderLootSystem>();
  if (loot == nullptr) {
    return result;
  }
  result["market"] = market_status(input, context);
  const auto& pack = loot->bag(owner);
  QVariantList bag;
  int unseen = 0;
  for (const auto& carried : pack) {
    if (carried.serial > context.seen_serial) {
      ++unseen;
    }
    if (!input.panel_open) {
      continue;
    }
    if (const auto* weapon = catalog.find(carried.item)) {
      bag.push_back(describe(context,
                             *weapon,
                             QString::fromStdString(carried.key),
                             false,
                             carried.serial));
    }
  }
  result["bag"] = bag;
  result["capacity"] = catalog.bag_capacity();
  result["count"] = static_cast<int>(pack.size());
  result["full"] = loot->bag_is_full(owner);
  result["unseen"] = unseen;
  result["newest_serial"] = static_cast<qint64>(loot->latest_serial(owner));

  if (const auto* transform =
          world.try_get<Engine::Core::TransformComponent>(input.commander_id)) {
    const QVector3D here(
        transform->position.x,
        Game::Commander::feet_height(
            world.try_get<Engine::Core::CommanderComponent>(input.commander_id),
            *transform),
        transform->position.z);
    if (const auto* drop =
            loot->nearest_drop(here, catalog.pickup_radius() * 3.0F, owner)) {
      if (const auto* weapon = catalog.find(drop->item)) {
        QVariantMap nearby;
        nearby["name"] = Equipment::display_name(*weapon);
        nearby["tier"] = QString::fromUtf8(Game::Units::weapon_tier_key(weapon->tier));
        nearby["tier_label"] = tier_label(weapon->tier);
        nearby["magic_label"] = magic_label(weapon->stats.magic);
        nearby["magic_color"] =
            weapon->enchanted()
                ? hex(QVector3D(weapon->tint[0], weapon->tint[1], weapon->tint[2]))
                : QString();
        nearby["family_label"] = family_label(weapon->family);
        const QVector3D offset = drop->position - here;
        const float distance = std::hypot(offset.x(), offset.z());
        nearby["distance"] = static_cast<double>(distance);
        nearby["x"] = static_cast<double>(drop->position.x());
        nearby["z"] = static_cast<double>(drop->position.z());
        nearby["in_reach"] = distance <= catalog.pickup_radius();
        nearby["reserved"] = drop->reserved_for_other(owner);
        nearby["icon"] = icon_of(*weapon);
        result["nearby"] = nearby;
      }
    }
  }
  return result;
}

} // namespace App::Core
