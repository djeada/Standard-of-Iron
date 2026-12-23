#include "game/units/commander_epithet.h"

#include <QtGlobal>

#include <array>

namespace Game::Units {

namespace {

struct Epithet {
  std::string_view commander_id;
  const char* text;
};

constexpr std::array<Epithet, 15> k_epithets{{
    {"roman_legion_organizer", QT_TRANSLATE_NOOP("Commanders", "The Shield of Rome")},
    {"roman_veteran_consul", QT_TRANSLATE_NOOP("Commanders", "Hammer of Carthage")},
    {"roman_field_commander", QT_TRANSLATE_NOOP("Commanders", "The Sword of Rome")},
    {"carthage_spear_commander",
     QT_TRANSLATE_NOOP("Commanders", "Master of the Libyan Spears")},
    {"carthage_bow_commander",
     QT_TRANSLATE_NOOP("Commanders", "The Thunderbolt's Brother")},
    {"carthage_sword_commander", QT_TRANSLATE_NOOP("Commanders", "The Terror of Rome")},
    {"roman_sempronius_longus",
     QT_TRANSLATE_NOOP("Commanders", "The Consul Who Would Not Wait")},
    {"roman_gaius_flaminius", QT_TRANSLATE_NOOP("Commanders", "Consul of the People")},
    {"roman_terentius_varro",
     QT_TRANSLATE_NOOP("Commanders", "Consul of the Great Host")},
    {"roman_aemilius_paullus",
     QT_TRANSLATE_NOOP("Commanders", "The Consul Who Would Not Flee")},
    {"carthage_mago_barca",
     QT_TRANSLATE_NOOP("Commanders", "The Ambush at the Trebia")},
    {"carthage_maharbal",
     QT_TRANSLATE_NOOP("Commanders", "Lord of the Numidian Horse")},
    {"carthage_hanno_bomilcar",
     QT_TRANSLATE_NOOP("Commanders", "He Who Crossed the Rhone")},
    {"carthage_hasdrubal_cavalry",
     QT_TRANSLATE_NOOP("Commanders", "Breaker of the Roman Horse")},
    {"numidian_masinissa", QT_TRANSLATE_NOOP("Commanders", "King of the Riders")},
}};

} // namespace

auto commander_epithet(std::string_view commander_id) -> const char* {
  for (auto const& epithet : k_epithets) {
    if (epithet.commander_id == commander_id) {
      return epithet.text;
    }
  }
  return "";
}

} // namespace Game::Units
