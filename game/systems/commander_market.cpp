#include "commander_market.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>
#include <string>
#include <tuple>

#include "../audio/cue_ids.h"
#include "../core/ambient_session.h"
#include "../core/commander_flight.h"
#include "../core/component_gameplay.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "../units/commander_weapon_catalog.h"
#include "../util/planar_math.h"
#include "../visuals/town_layout.h"
#include "commander_loot_system.h"
#include "player_resource_registry.h"

namespace Game::Systems::CommanderMarket {
namespace {

// An open market serves all round: its own 5.5 m square and the street beside
// it. A shop serves those who stand before its front.
constexpr float k_square_reach = 6.0F;
constexpr float k_shop_reach = 4.0F;
// The keeper serves the street and the shop floor, not whoever is on the roof.
constexpr float k_counter_rise = 1.2F;
// The last weapon on each list is the city's rarity, and priced like one.
constexpr std::array<Offer, 6> k_roman = {{
    {"gallic_longsword", 90},
    {"cretan_composite_bow", 220},
    {"macedonian_sarissa", 420},
    {"field_dressing", 40, Ware::Dressing},
    {"shield_rim", 140, Ware::ShieldRim},
    {"wool_cloak", 120, Ware::Cloak},
}};
constexpr std::array<Offer, 6> k_punic = {{
    {"numidian_javelin", 90},
    {"iberian_falcata", 160},
    {"scythian_recurve", 420},
    {"field_dressing", 40, Ware::Dressing},
    {"shield_rim", 140, Ware::ShieldRim},
    {"wool_cloak", 120, Ware::Cloak},
}};
constexpr float k_dressing_share = 0.5F;
constexpr float k_shield_rim_posture = 1.25F;
constexpr float k_cloak_stamina = 1.25F;

// Civic buildings can occupy market lots too. Only shops have a counter.
auto keeps_shop(std::string_view style) -> bool {
  return style.empty() || style == "stalls" || style == "portico" ||
         style == "basilica";
}

// Where the trade is done, how far off that is, and whether he is served there.
struct Counter {
  float x = 0.0F;
  float z = 0.0F;
  float distance = 0.0F;
  bool in_reach = false;
};

auto counter_of(const Engine::Core::TransformComponent& lot,
                std::string_view style,
                const QVector3D& buyer) -> Counter {
  namespace Shop = Game::Visuals::Town::MarketLot;
  const bool shop = style == "portico" || style == "basilica";
  const auto front = direction_from_yaw_degrees(lot.rotation.y);
  const float aside = shop ? Shop::k_keeper_x * lot.scale.x : 0.0F;
  const float ahead = shop ? Shop::k_keeper_z * lot.scale.z : 0.0F;
  Counter counter{.x = lot.position.x + (front.z * aside) + (front.x * ahead),
                  .z = lot.position.z - (front.x * aside) + (front.z * ahead)};
  const float dx = buyer.x() - counter.x;
  const float dz = buyer.z() - counter.z;
  counter.distance = std::hypot(dx, dz);
  // Nothing is sold through the shop's own wall.
  const bool walled_off =
      shop && (dx * front.x) + (dz * front.z) <
                  (Shop::k_shop_front - Shop::k_keeper_z) * lot.scale.z;
  counter.in_reach = !walled_off && buyer.y() - lot.position.y <= k_counter_rise &&
                     counter.distance <= (shop ? k_shop_reach : k_square_reach);
  return counter;
}

auto keeper_of(float x, float z) -> std::uint32_t {
  auto const cell = [](float v) {
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(v)));
  };
  std::uint32_t mixed = (cell(x) * 0x9E3779B1U) ^ (cell(z) * 0x85EBCA77U);
  mixed ^= mixed >> 15U;
  mixed *= 0x2C1B3C6DU;
  mixed ^= mixed >> 12U;
  return mixed;
}

// One sale per side, even if the weapon has been equipped or left on the ground.
auto purchase_key(int owner, std::string_view item) -> std::string {
  return "market/" + std::to_string(owner) + "/" + std::string(item);
}

void fill_stock(const Engine::Core::World& world,
                Engine::Core::EntityID commander_id,
                int owner,
                Market& market) {
  market.gold =
      Game::Session::services_for(world).economy->get(owner, ResourceType::Gold);
  const auto* loot = world.get_system<CommanderLootSystem>();
  if (!market.in_reach || loot == nullptr) {
    return;
  }
  const bool full = loot->bag_is_full(owner);
  const auto* gear =
      world.try_get<Engine::Core::CommanderEquipmentComponent>(commander_id);
  const auto& catalog = Game::Units::CommanderWeaponCatalog::instance();
  const auto& goods = market.carthaginian ? k_punic : k_roman;
  market.offers.reserve(goods.size());
  const auto carries = [&](std::string_view item) {
    return (gear != nullptr &&
            (gear->melee.item == item || gear->ranged.item == item)) ||
           std::ranges::any_of(loot->bag(owner),
                               [&](const auto& weapon) { return weapon.item == item; });
  };
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(commander_id);
  for (auto offer : goods) {
    const bool weapon = offer.ware == Ware::Weapon;
    if (weapon && catalog.find(offer.item) == nullptr) {
      continue;
    }
    offer.owned =
        carries(offer.item) || loot->was_issued(purchase_key(owner, offer.item));
    offer.needed = offer.ware != Ware::Dressing || buyer->health < buyer->max_health;
    offer.available =
        !offer.owned && offer.needed && !(weapon && full) && market.gold >= offer.price;
    market.offers.push_back(offer);
  }
}

// Hands the ware over. False means it could not be, and nothing is paid.
auto deliver(Engine::Core::World& world,
             Engine::Core::EntityID buyer_id,
             int owner,
             const Offer& offer) -> bool {
  auto* loot = world.get_system<CommanderLootSystem>();
  if (loot == nullptr) {
    return false;
  }
  switch (offer.ware) {
  case Ware::Weapon:
    return loot->grant(world, owner, offer.item, purchase_key(owner, offer.item));
  case Ware::Dressing: {
    auto* unit = world.try_get<Engine::Core::UnitComponent>(buyer_id);
    const auto mended = static_cast<int>(
        std::lround(static_cast<float>(unit->max_health) * k_dressing_share));
    unit->health = std::min(unit->max_health, unit->health + mended);
    return true;
  }
  case Ware::ShieldRim: {
    auto* commander = world.try_get<Engine::Core::CommanderComponent>(buyer_id);
    if (!loot->claim(purchase_key(owner, offer.item))) {
      return false;
    }
    commander->posture_max *= k_shield_rim_posture;
    return true;
  }
  case Ware::Cloak: {
    auto* stamina = world.try_get<Engine::Core::StaminaComponent>(buyer_id);
    if (stamina == nullptr || !loot->claim(purchase_key(owner, offer.item))) {
      return false;
    }
    stamina->max_stamina *= k_cloak_stamina;
    stamina->stamina = stamina->max_stamina;
    return true;
  }
  }
  return false;
}

} // namespace

auto nearest(const Engine::Core::World& world,
             Engine::Core::EntityID commander_id,
             Detail detail) -> std::optional<Market> {
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(commander_id);
  const auto* origin = world.try_get<Engine::Core::TransformComponent>(commander_id);
  if (buyer == nullptr || buyer->owner_id <= 0 || buyer->health <= 0 ||
      origin == nullptr ||
      world.has<Engine::Core::PendingRemovalComponent>(commander_id)) {
    return std::nullopt;
  }

  const QVector3D standing(
      origin->position.x,
      Game::Commander::feet_height(
          world.try_get<Engine::Core::CommanderComponent>(commander_id), *origin),
      origin->position.z);
  // One that serves him where he stands comes before a nearer one that cannot.
  const auto rank = [](const Market& market) {
    return std::tuple(!market.in_reach, market.distance, market.id);
  };
  std::optional<Market> result;
  for (const auto id : world.entities_with<Engine::Core::BuildingComponent>()) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->owner_id != buyer->owner_id ||
        unit->spawn_type != Game::Units::SpawnType::Marketplace || unit->health <= 0 ||
        world.has<Engine::Core::PendingRemovalComponent>(id) ||
        world.has<Engine::Core::DismantleSiteComponent>(id) ||
        world.has<Engine::Core::ConstructionPreviewComponent>(id)) {
      continue;
    }
    const auto* stall = world.try_get<Engine::Core::TransformComponent>(id);
    const auto* lot = world.try_get<Engine::Core::BuildingComponent>(id);
    if (stall == nullptr || lot == nullptr || !keeps_shop(lot->visual_style)) {
      continue;
    }
    const auto counter = counter_of(*stall, lot->visual_style, standing);
    const Market found{.id = id,
                       .x = counter.x,
                       .z = counter.z,
                       .distance = counter.distance,
                       .in_reach = counter.in_reach,
                       .carthaginian = unit->nation_id == NationID::Carthage,
                       .keeper = keeper_of(stall->position.x, stall->position.z)};
    if (!result || rank(found) < rank(*result)) {
      result = found;
    }
  }
  if (result && detail == Detail::Trade) {
    fill_stock(world, commander_id, buyer->owner_id, *result);
  }
  return result;
}

auto buy(Engine::Core::World& world,
         Engine::Core::Entity& commander,
         std::string_view item) -> bool {
  const auto id = commander.get_id();
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(id);
  const auto* control = world.try_get<Engine::Core::CommanderComponent>(id);
  if (buyer == nullptr || control == nullptr || !control->fpv_controlled) {
    return false;
  }
  const int owner = buyer->owner_id;
  const auto market = nearest(world, id, Detail::Trade);
  if (!market || !market->in_reach) {
    return false;
  }
  const auto& stock = market->offers;
  const auto offer = std::ranges::find(stock, item, &Offer::item);
  if (offer == stock.end() || !offer->available) {
    return false;
  }
  if (!deliver(world, id, owner, *offer)) {
    return false;
  }
  const auto& services = Game::Session::services_for(world);
  services.economy->add(owner, ResourceType::Gold, -offer->price);
  services.events->publish(Engine::Core::WorldFeedbackEvent::make_resource(
      owner, id, ResourceType::Gold, -offer->price));
  services.events->publish(Engine::Core::AudioCueEvent::for_owner(
      owner, Game::Audio::Cue::k_loot_weapon_taken));
  return true;
}

} // namespace Game::Systems::CommanderMarket
