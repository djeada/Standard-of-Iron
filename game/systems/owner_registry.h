#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "../accessibility/team_identity.h"

namespace Game::Systems {

enum class OwnerType {
  Player,
  AI,
  Neutral
};

namespace Defaults {
inline constexpr std::array<float, 3> k_default_owner_color{0.8F, 0.9F, 1.0F};
}

struct OwnerInfo {
  int owner_id{};
  OwnerType type;
  std::string name;
  int team_id = 0;
  std::array<float, 3> color = Defaults::k_default_owner_color;

  bool color_is_default = true;
};

class OwnerRegistry {
public:
  OwnerRegistry() = default;
  ~OwnerRegistry() = default;
  OwnerRegistry(const OwnerRegistry&) = delete;
  OwnerRegistry(OwnerRegistry&&) = delete;
  auto operator=(const OwnerRegistry&) -> OwnerRegistry& = delete;
  auto operator=(OwnerRegistry&&) -> OwnerRegistry& = delete;

  static auto instance() -> OwnerRegistry&;

  void clear();

  auto register_owner(OwnerType type, const std::string& name = "") -> int;

  void
  register_owner_with_id(int owner_id, OwnerType type, const std::string& name = "");

  void set_local_player_id(int player_id);

  auto get_local_player_id() const -> int;

  auto is_player(int owner_id) const -> bool;

  auto is_ai(int owner_id) const -> bool;

  auto get_owner_type(int owner_id) const -> OwnerType;

  auto get_owner_name(int owner_id) const -> std::string;
  void set_owner_name(int owner_id, const std::string& name);

  auto get_all_owners() const -> const std::vector<OwnerInfo>&;

  auto get_player_owner_ids() const -> std::vector<int>;

  auto get_ai_owner_ids() const -> std::vector<int>;

  void set_owner_team(int owner_id, int team_id);
  auto get_owner_team(int owner_id) const -> int;
  auto are_allies(int owner_id1, int owner_id2) const -> bool;
  auto are_enemies(int owner_id1, int owner_id2) const -> bool;
  auto get_allies_of(int owner_id) const -> std::vector<int>;
  auto get_enemies_of(int owner_id) const -> std::vector<int>;

  void set_owner_color(int owner_id, float r, float g, float b);
  // Automatic dyes follow the live colour-vision setting. Explicit choices
  // keep their exact RGB across palette changes and saves.
  void set_default_owner_color(int owner_id, const Game::Accessibility::TeamColor& rgb);
  auto get_owner_color(int owner_id) const -> std::array<float, 3>;

  auto get_owner_pattern(int owner_id) const -> Game::Accessibility::TeamPattern;

  auto to_json() const -> QJsonObject;
  void from_json(const QJsonObject& json);

private:
  void rebuild_team_lookup();

  static constexpr int k_max_cached_owner_id = 64;

  int m_next_owner_id = 1;
  int m_local_player_id = 1;
  std::vector<OwnerInfo> m_owners;
  std::unordered_map<int, size_t> m_owner_id_to_index;

  std::array<int, k_max_cached_owner_id + 1> m_team_by_owner_id{};
};

// Of one side. Without a registry only the same owner is.
[[nodiscard]] inline auto
are_friends(const OwnerRegistry* owners, int one, int other) -> bool {
  return one == other || (owners != nullptr && owners->are_allies(one, other));
}

} // namespace Game::Systems
