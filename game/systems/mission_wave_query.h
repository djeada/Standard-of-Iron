#pragma once

namespace Game::Systems {

class MissionWaveQuery {
public:
  virtual ~MissionWaveQuery() = default;

  [[nodiscard]] virtual auto endless() const -> bool { return false; }
  [[nodiscard]] virtual auto total_wave_count() const -> int = 0;
  [[nodiscard]] virtual auto cleared_wave_count() const -> int = 0;

  // Nothing more is coming.
  [[nodiscard]] auto all_broken() const -> bool {
    return !endless() && total_wave_count() > 0 &&
           cleared_wave_count() >= total_wave_count();
  }
};

} // namespace Game::Systems
