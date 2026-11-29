#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/entity_id.h"

namespace Engine::Core {
class World;
class BuilderProductionComponent;
enum class BuilderTaskFault : std::uint8_t;
} // namespace Engine::Core

namespace Game::Systems::ProductionTasks {

[[nodiscard]] auto
raises_shared_site(const Engine::Core::BuilderProductionComponent& builder) -> bool;

[[nodiscard]] auto
site_progress(const Engine::Core::BuilderProductionComponent& builder) -> float;

[[nodiscard]] auto crew_gather_pace(const Engine::Core::World& world,
                                    Engine::Core::EntityID id) -> float;

[[nodiscard]] auto siege_crew_required(const std::string& product_type) -> int;

[[nodiscard]] auto available_siege_builders(const Engine::Core::World& world,
                                            Engine::Core::EntityID id,
                                            int owner_id) -> int;

[[nodiscard]] auto available_siege_builders(const Engine::Core::World& world,
                                            std::span<const Engine::Core::EntityID> ids,
                                            int owner_id) -> int;

struct FinishedSite {
  Engine::Core::EntityID lead;
  std::vector<Engine::Core::EntityID> crews;
  std::vector<Engine::Core::EntityID> operators_from;
};

using FinishedSites = std::vector<FinishedSite>;

auto refund_abandoned_site(Engine::Core::World& world,
                           Engine::Core::EntityID crew) -> bool;

void refund_queued_sites(Engine::Core::World& world, Engine::Core::EntityID crew);

void abandon_paid_site(Engine::Core::World& world,
                       Engine::Core::EntityID crew,
                       int owner_id,
                       Engine::Core::BuilderTaskFault fault);

[[nodiscard]] auto advance_shared_sites(Engine::Core::World& world,
                                        float delta_time) -> FinishedSites;

} // namespace Game::Systems::ProductionTasks
