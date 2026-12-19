#pragma once

#include <set>

#include "../systems/nation_registry.h"
#include "../systems/owner_registry.h"
#include "skirmish_colors.h"

namespace Game::Visuals {

// Choose unique automatic colors only after the roster is known. A scenario
// may give the first player either army, or put two Roman armies on the field.
inline void assign_faction_colors(Game::Systems::OwnerRegistry& owners,
                                  const Game::Systems::NationRegistry& nations) {
  std::set<int> used;
  for (auto const& owner : owners.get_all_owners()) {
    if (owner.color_is_default || owner.type == Game::Systems::OwnerType::Neutral) {
      continue;
    }
    auto const swatch =
        std::ranges::find(k_skirmish_colors, owner.color, [](auto const& color) {
          return rgb_channels(color.rgb);
        });
    if (swatch != k_skirmish_colors.end()) {
      used.insert(static_cast<int>(swatch - k_skirmish_colors.begin()));
    }
  }
  for (auto const& owner : owners.get_all_owners()) {
    if (!owner.color_is_default || owner.type == Game::Systems::OwnerType::Neutral) {
      continue;
    }
    auto const* nation = nations.get_nation_for_player(owner.owner_id);
    if (!nation) {
      continue;
    }
    int const index = preferred_player_color_index(nation->id, used);
    used.insert(index);
    owners.set_default_owner_color(owner.owner_id, rgb_channels(skirmish_color(index)));
  }
}

} // namespace Game::Visuals
