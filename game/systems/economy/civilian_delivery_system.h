#pragma once

#include "core/entity_id.h"
#include "core/system.h"
#include "systems/recruitment_rules.h"

namespace Game::Systems {

class CivilianDeliverySystem : public Engine::Core::System {
public:
  static void dispatch_caravan(Engine::Core::World& world,
                               int owner_id,
                               Engine::Core::EntityID source,
                               Engine::Core::EntityID target);

  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
