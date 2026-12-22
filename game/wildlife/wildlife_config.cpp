#include "wildlife_config.h"

#include <algorithm>

namespace Game::Wildlife {

namespace {

constexpr int k_max_group_count = 64;
constexpr int k_max_group_size = 64;
constexpr float k_min_roam_radius = 2.0F;
constexpr float k_max_roam_radius = 220.0F;
constexpr float k_max_speed = 24.0F;
constexpr float k_max_alert_radius = 120.0F;
constexpr float k_max_respawn_delay = 3600.0F;
constexpr float k_max_flyover_interval = 1800.0F;
constexpr float k_min_simulation_radius = 12.0F;

constexpr auto
config_member(Species species) noexcept -> SpeciesConfig WildlifeSettings::* {
  switch (species) {
  case Species::Sheep:
    return &WildlifeSettings::sheep;
  case Species::Wolf:
    return &WildlifeSettings::wolves;
  case Species::Bird:
    return &WildlifeSettings::birds;
  case Species::Monkey:
    return &WildlifeSettings::monkeys;
  }
  return &WildlifeSettings::sheep;
}

void sanitize_species(SpeciesConfig& config) noexcept {
  config.group_count = std::clamp(config.group_count, 0, k_max_group_count);
  config.group_size_min = std::clamp(config.group_size_min, 1, k_max_group_size);
  config.group_size_max =
      std::clamp(config.group_size_max, config.group_size_min, k_max_group_size);
  config.roam_radius =
      std::clamp(config.roam_radius, k_min_roam_radius, k_max_roam_radius);
  config.move_speed = std::clamp(config.move_speed, 0.05F, k_max_speed);
  config.flee_speed = std::clamp(config.flee_speed, config.move_speed, k_max_speed);
  config.alert_radius = std::clamp(config.alert_radius, 0.0F, k_max_alert_radius);
  config.aggression = std::clamp(config.aggression, 0.0F, 1.0F);
  config.respawn_delay = std::clamp(config.respawn_delay, 0.0F, k_max_respawn_delay);
  config.flight_height = std::clamp(config.flight_height, 0.0F, 60.0F);
  config.flyover_interval_min =
      std::clamp(config.flyover_interval_min, 0.0F, k_max_flyover_interval);
  config.flyover_interval_max = std::clamp(
      config.flyover_interval_max, config.flyover_interval_min, k_max_flyover_interval);
  for (auto& area : config.spawn_areas) {
    area.radius = std::clamp(area.radius, 1.0F, k_max_roam_radius);
  }
  for (auto& wave : config.waves) {
    wave.timing = std::max(0.0F, wave.timing);
    wave.pack_size = std::clamp(wave.pack_size, 1, k_max_group_size);
    wave.area.radius = std::clamp(wave.area.radius, 1.0F, k_max_roam_radius);
  }
  std::stable_sort(config.waves.begin(),
                   config.waves.end(),
                   [](const WildlifeWave& lhs, const WildlifeWave& rhs) {
                     return lhs.timing < rhs.timing;
                   });
}

} // namespace

auto SpeciesConfig::clamped_group_size(std::uint32_t roll) const noexcept -> int {
  int const low = std::max(1, group_size_min);
  int const high = std::max(low, group_size_max);
  int const span = (high - low) + 1;
  return low + static_cast<int>(roll % static_cast<std::uint32_t>(span));
}

auto WildlifeSettings::for_species(Species species) const noexcept
    -> const SpeciesConfig& {
  return this->*config_member(species);
}

auto WildlifeSettings::for_species(Species species) noexcept -> SpeciesConfig& {
  return this->*config_member(species);
}

auto WildlifeSettings::any_species_enabled() const noexcept -> bool {
  return std::any_of(
      k_all_species.begin(), k_all_species.end(), [this](Species species) {
        const SpeciesConfig& config = for_species(species);
        return config.enabled && config.group_count > 0;
      });
}

namespace {

auto default_sheep_config() noexcept -> SpeciesConfig {
  SpeciesConfig config;
  config.enabled = true;
  config.group_count = 2;
  config.group_size_min = 5;
  config.group_size_max = 9;
  config.roam_radius = 13.0F;
  config.move_speed = 0.85F;
  config.flee_speed = 3.4F;
  config.alert_radius = 11.0F;
  config.aggression = 0.0F;
  config.respawn = true;
  config.respawn_delay = 60.0F;
  config.flight_height = 0.0F;
  return config;
}

auto default_wolf_config() noexcept -> SpeciesConfig {
  SpeciesConfig config;
  config.enabled = true;
  config.group_count = 1;
  config.group_size_min = 3;
  config.group_size_max = 5;
  config.roam_radius = 26.0F;
  config.move_speed = 1.6F;
  config.flee_speed = 4.6F;
  config.alert_radius = 20.0F;
  config.aggression = 0.45F;
  config.respawn = true;
  config.respawn_delay = 90.0F;
  config.flight_height = 0.0F;
  return config;
}

auto default_bird_config() noexcept -> SpeciesConfig {
  SpeciesConfig config;
  config.enabled = true;

  config.group_count = 1;
  config.group_size_min = 3;
  config.group_size_max = 6;
  config.roam_radius = 30.0F;
  config.move_speed = 5.6F;
  config.flee_speed = 9.5F;
  config.alert_radius = 12.0F;
  config.aggression = 0.0F;
  config.respawn = true;
  config.respawn_delay = 25.0F;
  config.flight_height = 9.5F;

  config.flyover_interval_min = 105.0F;
  config.flyover_interval_max = 255.0F;
  return config;
}

// Barbary macaques are native to few of the game's lands, so a map has to ask for them.
auto default_monkey_config() noexcept -> SpeciesConfig {
  SpeciesConfig config;
  config.enabled = false;
  config.group_count = 1;
  config.group_size_min = 6;
  config.group_size_max = 9;
  config.roam_radius = 15.0F;
  config.move_speed = 1.25F;
  config.flee_speed = 4.2F;
  config.alert_radius = 8.0F;
  config.aggression = 0.0F;
  config.respawn = true;
  config.respawn_delay = 75.0F;
  return config;
}

} // namespace

auto default_species_config(Species species) noexcept -> SpeciesConfig {
  switch (species) {
  case Species::Sheep:
    return default_sheep_config();
  case Species::Wolf:
    return default_wolf_config();
  case Species::Bird:
    return default_bird_config();
  case Species::Monkey:
    return default_monkey_config();
  }
  return {};
}

auto default_settings() noexcept -> WildlifeSettings {
  WildlifeSettings settings;
  for (Species const species : k_all_species) {
    settings.for_species(species) = default_species_config(species);
  }
  return settings;
}

void sanitize(WildlifeSettings& settings) noexcept {
  for (Species const species : k_all_species) {
    sanitize_species(settings.for_species(species));
  }
  settings.near_simulation_radius =
      std::max(k_min_simulation_radius, settings.near_simulation_radius);
  settings.far_simulation_radius =
      std::max(settings.near_simulation_radius + k_min_simulation_radius,
               settings.far_simulation_radius);
}

} // namespace Game::Wildlife
