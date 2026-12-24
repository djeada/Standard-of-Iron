#include "render/geom/sculpt/workshop.h"

#include "render/geom/sculpt/fallen_tree.h"
#include "render/geom/sculpt/figures.h"
#include "render/geom/sculpt/graveyard.h"
#include "render/geom/sculpt/homestead.h"
#include "render/geom/sculpt/ruins.h"
#include "render/geom/sculpt/statue.h"

namespace Render::GL::Sculpt {

auto sculpt(SculptedProp prop) -> Mesh {
  switch (prop) {
  case SculptedProp::StatueOrator:
    return build_statue(orator_figure());
  case SculptedProp::StatueMinerva:
    return build_statue(minerva_figure());
  case SculptedProp::StatueVictory:
    return build_statue(victory_figure());
  case SculptedProp::StatueLion:
    return build_statue(lion_figure());
  case SculptedProp::StatueElephant:
    return build_statue(elephant_figure());
  case SculptedProp::StatueGuardian:
    return build_statue(guardian_figure());
  case SculptedProp::StatueColossus:
    return build_statue(colossus_figure());
  case SculptedProp::StatueWolf:
    return build_statue(wolf_figure());
  case SculptedProp::StatueBaal:
    return build_statue(baal_figure());
  case SculptedProp::StatueTanit:
    return build_statue(tanit_figure());
  case SculptedProp::StatuePriest:
    return build_statue(priest_figure());
  case SculptedProp::VotiveStela:
    return build_statue(stela_figure());
  case SculptedProp::RuinedTemple:
    return build_ruined_temple();
  case SculptedProp::AbandonedHome:
    return build_abandoned_home();
  case SculptedProp::Graves:
    return build_graves();
  case SculptedProp::Mausoleum:
    return build_mausoleum();
  case SculptedProp::FallenTree:
    return build_fallen_tree();
  }
  return {};
}

} // namespace Render::GL::Sculpt
