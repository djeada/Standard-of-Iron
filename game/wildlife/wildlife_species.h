#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Game::Wildlife {

enum class Species : std::uint8_t {
  Sheep = 0,
  Wolf = 1,
  Bird = 2,
  Monkey = 3,
};

inline constexpr std::size_t k_species_count = 4U;

inline constexpr float k_hostility_duration = 9.0F;

enum class Behavior : std::uint8_t {
  Graze = 0,
  Roam = 1,
  Flee = 2,
  Stalk = 3,
  Cruise = 4,
  Scatter = 5,
  Rest = 6,
  Call = 7,
};

[[nodiscard]] constexpr auto species_index(Species species) noexcept -> std::size_t {
  return static_cast<std::size_t>(species);
}

inline constexpr std::array<Species, k_species_count> k_all_species{
    Species::Sheep, Species::Wolf, Species::Bird, Species::Monkey};

namespace Detail {

struct SpeciesNames {
  Species species;
  std::string_view name;
  // The key a map file keeps the species' settings under.
  std::string_view map_key;
};

// In `species_index` order.
inline constexpr std::array<SpeciesNames, k_species_count> k_species_names{{
    {Species::Sheep, "sheep", "sheep"},
    {Species::Wolf, "wolf", "wolves"},
    {Species::Bird, "bird", "birds"},
    {Species::Monkey, "monkey", "monkeys"},
}};

inline constexpr std::array<std::string_view, 8> k_behavior_names{
    "graze", "roam", "flee", "stalk", "cruise", "scatter", "rest", "call"};

} // namespace Detail

[[nodiscard]] constexpr auto
species_name(Species species) noexcept -> std::string_view {
  return Detail::k_species_names[species_index(species)].name;
}

[[nodiscard]] constexpr auto
species_map_key(Species species) noexcept -> std::string_view {
  return Detail::k_species_names[species_index(species)].map_key;
}

[[nodiscard]] constexpr auto try_parse_species(std::string_view name,
                                               Species& out) noexcept -> bool {
  for (auto const& names : Detail::k_species_names) {
    if (name == names.name || name == names.map_key) {
      out = names.species;
      return true;
    }
  }
  return false;
}

[[nodiscard]] constexpr auto
behavior_name(Behavior behavior) noexcept -> std::string_view {
  return Detail::k_behavior_names[static_cast<std::size_t>(behavior)];
}

[[nodiscard]] constexpr auto try_parse_behavior(std::string_view name,
                                                Behavior& out) noexcept -> bool {
  for (std::size_t i = 0; i < Detail::k_behavior_names.size(); ++i) {
    if (name == Detail::k_behavior_names[i]) {
      out = static_cast<Behavior>(i);
      return true;
    }
  }
  return false;
}

// Standing about on purpose, as opposed to being stuck.
[[nodiscard]] constexpr auto is_settled(Behavior behavior) noexcept -> bool {
  return behavior == Behavior::Graze || behavior == Behavior::Rest ||
         behavior == Behavior::Call;
}

[[nodiscard]] constexpr auto is_ground_species(Species species) noexcept -> bool {
  return species != Species::Bird;
}

} // namespace Game::Wildlife
