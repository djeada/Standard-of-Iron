#pragma once

#include <QString>

#include <vector>

#include "mission_definition.h"

namespace Game::Mission {

struct WaveArchetype {
  QString id;
  QString label;
  std::vector<WaveComposition> composition;
};

class WaveArchetypeCatalog {
public:
  static auto instance() -> WaveArchetypeCatalog&;

  void reload();

  [[nodiscard]] auto find(const QString& id) const -> const WaveArchetype*;
  [[nodiscard]] auto ids() const -> std::vector<QString>;

private:
  WaveArchetypeCatalog();

  void load_built_ins();
  void apply_overlay();

  std::vector<WaveArchetype> m_archetypes;
};

// The wave is scaled as a whole: what one role gains by rounding, the next gives back.
[[nodiscard]] auto
scale_wave_composition(const std::vector<WaveComposition>& source,
                       float multiplier) -> std::vector<WaveComposition>;

} // namespace Game::Mission
