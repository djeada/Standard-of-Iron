#pragma once

#include <QString>

#include <map>

namespace Game::Map {

// A side a map hands a whole authored city (Rome's insulae, Carthage's
// harbour quarter) keeps that city's nation in skirmish: picking another
// nation for it would raise the player's new homes and temples in a foreign
// style among the authored streets. A side holds a city once the map gives it
// this many dwellings, temples or markets of one explicit nation; a lone
// authored barracks or camp does not count.
inline constexpr int k_authored_city_min_buildings = 4;

[[nodiscard]] inline auto is_authored_city_building(const QString& type) -> bool {
  return type == QStringLiteral("home") || type == QStringLiteral("temple") ||
         type == QStringLiteral("marketplace");
}

// Counts authored city buildings per side and nation, then names the nation
// of every side that holds a city in exactly one nation's style.
class AuthoredCityTally {
public:
  void add(int player_id, const QString& type, const QString& nation) {
    if (player_id <= 0 || !is_authored_city_building(type)) {
      return;
    }
    QString const trimmed = nation.trimmed().toLower();
    if (trimmed.isEmpty()) {
      return;
    }
    ++m_counts[player_id][trimmed];
  }

  [[nodiscard]] auto city_nations() const -> std::map<int, QString> {
    std::map<int, QString> out;
    for (const auto& [player_id, by_nation] : m_counts) {
      if (by_nation.size() != 1) {
        continue;
      }
      const auto& [nation, count] = *by_nation.begin();
      if (count >= k_authored_city_min_buildings) {
        out[player_id] = nation;
      }
    }
    return out;
  }

private:
  std::map<int, std::map<QString, int>> m_counts;
};

} // namespace Game::Map
