#include "commander_market.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <ranges>
#include <string>

#include "../audio/cue_ids.h"
#include "../core/ambient_session.h"
#include "../core/component_gameplay.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "../units/commander_weapon_catalog.h"
#include "commander_loot_system.h"
#include "player_resource_registry.h"

namespace Game::Systems::CommanderMarket {
namespace {

// Includes the 5.5 m square marketplace's footprint and room for the street.
constexpr float k_reach = 6.0F;
constexpr std::array<Offer, 3> k_roman = {{
    {"gallic_longsword", 90},
    {"gallic_gaesum", 160},
    {"cretan_composite_bow", 220},
}};
constexpr std::array<Offer, 3> k_punic = {{
    {"numidian_javelin", 90},
    {"iberian_falcata", 160},
    {"scythian_recurve", 280},
}};

// One sale per side, even if the weapon has been equipped or left on the ground.
auto purchase_key(int owner, std::string_view item) -> std::string {
  return "market/" + std::to_string(owner) + "/" + std::string(item);
}

} // namespace

auto nearest(const Engine::Core::World& world,
             Engine::Core::EntityID commander_id) -> std::optional<Market> {
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(commander_id);
  const auto* origin = world.try_get<Engine::Core::TransformComponent>(commander_id);
  if (buyer == nullptr || buyer->owner_id <= 0 || origin == nullptr) {
    return std::nullopt;
  }

  std::optional<Market> result;
  float best = std::numeric_limits<float>::max();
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
    if (stall == nullptr) {
      continue;
    }
    const float dx = stall->position.x - origin->position.x;
    const float dz = stall->position.z - origin->position.z;
    const float squared = dx * dx + dz * dz;
    if (squared < best || (squared == best && result && id < result->id)) {
      best = squared;
      result = Market{.id = id,
                      .x = stall->position.x,
                      .z = stall->position.z,
                      .distance = std::sqrt(squared),
                      .in_reach = squared <= k_reach * k_reach,
                      .carthaginian = unit->nation_id == NationID::Carthage};
    }
  }
  return result;
}

auto gold(Engine::Core::World& world, int owner) -> int {
  return Game::Session::services_for(world).economy->get(owner, ResourceType::Gold);
}

auto offers(Engine::Core::World& world,
            Engine::Core::EntityID commander_id) -> std::vector<Offer> {
  const auto* loot = world.get_system<CommanderLootSystem>();
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(commander_id);
  if (buyer == nullptr || loot == nullptr) {
    return {};
  }
  const auto market = nearest(world, commander_id);
  if (!market || !market->in_reach) {
    return {};
  }
  const int owner = buyer->owner_id;
  const int funds = gold(world, owner);
  const bool full = loot->bag_is_full(owner);
  const auto* gear =
      world.try_get<Engine::Core::CommanderEquipmentComponent>(commander_id);
  const auto& catalog = Game::Units::CommanderWeaponCatalog::instance();
  const auto& goods = market->carthaginian ? k_punic : k_roman;
  std::vector<Offer> stock;
  stock.reserve(goods.size());
  for (auto offer : goods) {
    if (catalog.find(offer.item) == nullptr) {
      continue;
    }
    offer.owned = (gear != nullptr && (gear->melee.item == offer.item ||
                                       gear->ranged.item == offer.item)) ||
                  std::ranges::any_of(
                      loot->bag(owner),
                      [&](const auto& weapon) { return weapon.item == offer.item; }) ||
                  loot->holds_key(world, purchase_key(owner, offer.item));
    offer.available = !offer.owned && !full && funds >= offer.price;
    stock.push_back(offer);
  }
  return stock;
}

auto buy(Engine::Core::World& world,
         Engine::Core::Entity& commander,
         std::string_view item) -> bool {
  const auto id = commander.get_id();
  const auto* buyer = world.try_get<Engine::Core::UnitComponent>(id);
  const auto* control = world.try_get<Engine::Core::CommanderComponent>(id);
  if (buyer == nullptr || buyer->health <= 0 || control == nullptr ||
      !control->fpv_controlled ||
      world.has<Engine::Core::PendingRemovalComponent>(id)) {
    return false;
  }
  const int owner = buyer->owner_id;
  const auto stock = offers(world, id);
  const auto offer = std::ranges::find(stock, item, &Offer::item);
  if (offer == stock.end() || !offer->available) {
    return false;
  }
  auto* loot = world.get_system<CommanderLootSystem>();
  if (loot == nullptr || !loot->grant(world, owner, item, purchase_key(owner, item))) {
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
