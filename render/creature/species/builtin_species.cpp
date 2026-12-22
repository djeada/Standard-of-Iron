#include "render/creature/elephant/elephant_species.h"
#include "render/creature/horse/horse_species.h"
#include "render/creature/humanoid/humanoid_species.h"
#include "render/creature/pipeline/species_contract.h"
#include "render/creature/wildlife/wildlife_breed.h"

namespace Render::Creature::Pipeline {

void register_builtin_species() {
  register_species(Render::Humanoid::humanoid_species_contract());
  register_species(Render::Horse::horse_species_contract());
  register_species(Render::Elephant::elephant_species_contract());
  for (const auto& animal : Render::Wildlife::breed_assets()) {
    register_species(*animal.contract);
  }
}

} // namespace Render::Creature::Pipeline
