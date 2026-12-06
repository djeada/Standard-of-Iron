#include "marketplace_system.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <ranges>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/util/checkpoint_values.h"
#include "nation_recruitment.h"
#include "systems/nation_registry.h"
#include "systems/player_feedback.h"
#include "systems/player_resource_registry.h"
#include "units/spawn_type.h"

namespace Game::Systems {

auto sell_price_with_nation(const Engine::Core::World& world,
                            int owner_id,
                            int base_price) -> int {
  const auto* nation = owner_nation(world, owner_id);
  if (nation == nullptr || nation->economy.trade_sell_multiplier == 1.0F) {
    return base_price;
  }
  return static_cast<int>(std::lround(static_cast<float>(base_price) *
                                      nation->economy.trade_sell_multiplier));
}

} // namespace Game::Systems

namespace Game::Systems {

auto MarketplaceSystem::instance() -> MarketplaceSystem& {
  return *Game::Session::ambient_services().marketplace;
}

auto MarketplaceSystem::get_rates() const -> const MarketplaceTradeRates& {
  return m_rates;
}

auto MarketplaceSystem::find_marketplace(const Engine::Core::World& world,
                                         int owner_id) -> Engine::Core::EntityID {
  std::vector<Engine::Core::Entity*> buildings;
  world.resolve_entities_into(world.entities_with<Engine::Core::BuildingComponent>(),
                              buildings);
  for (const auto* building : buildings) {
    const auto* unit = building->get_component<Engine::Core::UnitComponent>();
    if (unit != nullptr && unit->owner_id == owner_id &&
        unit->spawn_type == Game::Units::SpawnType::Marketplace && unit->health > 0 &&
        !building->has_component<Engine::Core::PendingRemovalComponent>() &&
        !building->has_component<Engine::Core::DismantleSiteComponent>()) {
      return building->get_id();
    }
  }
  return Engine::Core::NULL_ENTITY;
}

auto MarketplaceSystem::owner_has_marketplace(const Engine::Core::World& world,
                                              int owner_id) -> bool {
  return find_marketplace(world, owner_id) != Engine::Core::NULL_ENTITY;
}

auto MarketplaceSystem::owner_is_raising_marketplace(const Engine::Core::World& world,
                                                     int owner_id) -> bool {
  const auto marketplace_key =
      Game::Units::spawn_typeToString(Game::Units::SpawnType::Marketplace);
  for (auto [entity_id, preview] :
       world.view<Engine::Core::ConstructionPreviewComponent>()) {
    (void)entity_id;
    if (preview.site_ghost && preview.owner_id == owner_id &&
        preview.product_type == marketplace_key) {
      return true;
    }
  }
  return false;
}

auto MarketplaceSystem::can_buy(const Engine::Core::World& world,
                                int owner_id,
                                ResourceType resource) const -> bool {
  if (!owner_has_marketplace(world, owner_id)) {
    return false;
  }
  if (resource == ResourceType::Gold || resource == ResourceType::Count) {
    return false;
  }
  int price = 0;
  switch (resource) {
  case ResourceType::Food:
    price = m_rates.buy_price_food;
    break;
  case ResourceType::Wood:
    price = m_rates.buy_price_wood;
    break;
  case ResourceType::Stone:
    price = m_rates.buy_price_stone;
    break;
  case ResourceType::Iron:
    price = m_rates.buy_price_iron;
    break;
  default:
    return false;
  }
  return PlayerResourceRegistry::instance().get(owner_id, ResourceType::Gold) >= price;
}

auto MarketplaceSystem::can_sell(const Engine::Core::World& world,
                                 int owner_id,
                                 ResourceType resource) const -> bool {
  if (!owner_has_marketplace(world, owner_id)) {
    return false;
  }
  if (resource == ResourceType::Gold || resource == ResourceType::Count) {
    return false;
  }
  return PlayerResourceRegistry::instance().get(owner_id, resource) >=
         m_rates.trade_quantity;
}

auto MarketplaceSystem::buy_resource(const Engine::Core::World& world,
                                     int owner_id,
                                     ResourceType resource) -> bool {
  if (!can_buy(world, owner_id, resource)) {
    return false;
  }
  int price = 0;
  switch (resource) {
  case ResourceType::Food:
    price = m_rates.buy_price_food;
    break;
  case ResourceType::Wood:
    price = m_rates.buy_price_wood;
    break;
  case ResourceType::Stone:
    price = m_rates.buy_price_stone;
    break;
  case ResourceType::Iron:
    price = m_rates.buy_price_iron;
    break;
  default:
    return false;
  }
  trade_resources(owner_id,
                  find_marketplace(world, owner_id),
                  ResourceType::Gold,
                  price,
                  resource,
                  m_rates.trade_quantity);
  return true;
}

auto MarketplaceSystem::sell_resource(const Engine::Core::World& world,
                                      int owner_id,
                                      ResourceType resource) -> bool {
  if (!can_sell(world, owner_id, resource)) {
    return false;
  }
  int sell_price = 0;
  switch (resource) {
  case ResourceType::Food:
    sell_price = m_rates.sell_price_food;
    break;
  case ResourceType::Wood:
    sell_price = m_rates.sell_price_wood;
    break;
  case ResourceType::Stone:
    sell_price = m_rates.sell_price_stone;
    break;
  case ResourceType::Iron:
    sell_price = m_rates.sell_price_iron;
    break;
  default:
    return false;
  }

  sell_price = sell_price_with_nation(world, owner_id, sell_price);
  trade_resources(owner_id,
                  find_marketplace(world, owner_id),
                  resource,
                  m_rates.trade_quantity,
                  ResourceType::Gold,
                  sell_price);
  return true;
}

auto MarketplaceSystem::send_to_ally(const Engine::Core::World& world,
                                     int from_owner,
                                     int to_owner,
                                     ResourceType resource,
                                     int amount) -> int {
  if (from_owner <= 0 || to_owner <= 0 || from_owner == to_owner || amount <= 0) {
    return 0;
  }
  auto& economy = PlayerResourceRegistry::instance();
  const int moved = std::min(
      {amount, k_max_ally_tribute, std::max(0, economy.get(from_owner, resource))});
  if (moved <= 0) {
    return 0;
  }
  ResourceAmounts parcel{};
  parcel.set(resource, moved);
  spend_resources(from_owner, find_marketplace(world, from_owner), parcel);
  grant_resource(to_owner, find_marketplace(world, to_owner), resource, moved);
  return moved;
}

void MarketplaceSystem::queue_ally_request(const AllyTributeRequest& request) {
  constexpr std::size_t k_pending_cap = 32;
  if (m_ally_requests.size() < k_pending_cap) {
    m_ally_requests.push_back(request);
  }
}

auto MarketplaceSystem::ally_requests_for(int giver) const
    -> std::vector<AllyTributeRequest> {
  std::vector<AllyTributeRequest> requests;
  std::ranges::copy_if(m_ally_requests,
                       std::back_inserter(requests),
                       [giver](const auto& request) { return request.giver == giver; });
  return requests;
}

auto MarketplaceSystem::remove_ally_request(const AllyTributeAnswer& answer) -> bool {
  const auto request = std::ranges::find_if(m_ally_requests, [&](const auto& pending) {
    return pending.giver == answer.giver && pending.requester == answer.requester &&
           pending.resource == answer.resource && pending.amount == answer.requested;
  });
  if (request == m_ally_requests.end()) {
    return false;
  }
  m_ally_requests.erase(request);
  return true;
}

auto MarketplaceSystem::take_ally_requests_for(int giver)
    -> std::vector<AllyTributeRequest> {
  std::vector<AllyTributeRequest> taken;
  std::erase_if(m_ally_requests, [&](const AllyTributeRequest& request) {
    if (request.giver != giver) {
      return false;
    }
    taken.push_back(request);
    return true;
  });
  return taken;
}

void MarketplaceSystem::record_ally_answer(const AllyTributeAnswer& answer) {
  constexpr std::size_t k_answer_cap = 32;
  if (m_ally_answers.size() < k_answer_cap) {
    m_ally_answers.push_back(answer);
  }
}

auto MarketplaceSystem::take_ally_answers() -> std::vector<AllyTributeAnswer> {
  std::vector<AllyTributeAnswer> taken;
  taken.swap(m_ally_answers);
  return taken;
}

auto MarketplaceSystem::capture_checkpoint() const -> QJsonArray {
  using Game::CheckpointValues::write;
  QJsonArray requests;
  for (const auto& request : m_ally_requests) {
    requests.append(
        write(request.requester, request.giver, request.resource, request.amount));
  }
  return requests;
}

auto MarketplaceSystem::restore_checkpoint(const QJsonArray& state) -> bool {
  using Game::CheckpointValues::read;
  std::vector<AllyTributeRequest> requests;
  for (const auto row : state) {
    auto& request = requests.emplace_back();
    if (!read(
            row, request.requester, request.giver, request.resource, request.amount)) {
      return false;
    }
  }
  m_ally_requests.swap(requests);
  m_ally_answers.clear();
  return true;
}

void MarketplaceSystem::clear_ally_exchange() {
  m_ally_requests.clear();
  m_ally_answers.clear();
}

} // namespace Game::Systems
