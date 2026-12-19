#include "owner_registry.h"

#include <QDebug>
#include <qjsonarray.h>
#include <qjsonobject.h>
#include <qjsonvalue.h>
#include <qnamespace.h>
#include <qstringliteral.h>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "../accessibility/team_identity.h"
#include "../core/ambient_session.h"
#include "game/core/ownership_constants.h"

namespace {

auto owner_type_to_string(Game::Systems::OwnerType type) -> QString {
  using Game::Systems::OwnerType;
  switch (type) {
  case OwnerType::Player:
    return QStringLiteral("player");
  case OwnerType::AI:
    return QStringLiteral("ai");
  case OwnerType::Neutral:
  default:
    return QStringLiteral("neutral");
  }
}

auto owner_type_from_string(const QString& value) -> Game::Systems::OwnerType {
  using Game::Systems::OwnerType;
  if (value.compare(QStringLiteral("player"), Qt::CaseInsensitive) == 0) {
    return OwnerType::Player;
  }
  if (value.compare(QStringLiteral("ai"), Qt::CaseInsensitive) == 0) {
    return OwnerType::AI;
  }
  return OwnerType::Neutral;
}

auto color_to_json(const std::array<float, 3>& color) -> QJsonArray {
  QJsonArray array;
  array.append(color[0]);
  array.append(color[1]);
  array.append(color[2]);
  return array;
}

auto color_from_json(const QJsonArray& array) -> std::array<float, 3> {
  std::array<float, 3> color{0.8F, 0.9F, 1.0F};
  if (array.size() >= 3) {
    color[0] = static_cast<float>(array.at(0).toDouble());
    color[1] = static_cast<float>(array.at(1).toDouble());
    color[2] = static_cast<float>(array.at(2).toDouble());
  }
  return color;
}

} // namespace

namespace Game::Systems {

auto OwnerRegistry::instance() -> OwnerRegistry& {
  return *Game::Session::ambient_services().owners;
}

void OwnerRegistry::clear() {
  m_owners.clear();
  m_owner_id_to_index.clear();
  m_next_owner_id = 1;
  m_local_player_id = 1;
  rebuild_team_lookup();
}

void OwnerRegistry::rebuild_team_lookup() {
  m_team_by_owner_id.fill(0);
  for (const auto& owner : m_owners) {
    if (owner.owner_id >= 0 && owner.owner_id <= k_max_cached_owner_id) {
      m_team_by_owner_id[static_cast<std::size_t>(owner.owner_id)] = owner.team_id;
    }
  }
}

auto OwnerRegistry::register_owner(OwnerType type, const std::string& name) -> int {
  int const owner_id = m_next_owner_id++;
  OwnerInfo info;
  info.owner_id = owner_id;
  info.type = type;
  info.name = name.empty() ? ("Owner" + std::to_string(owner_id)) : name;

  info.color = Game::Accessibility::TeamIdentity::color_for_slot(
      owner_id, Game::Accessibility::PaletteVariant::Standard);
  info.color_is_default = true;

  size_t const index = m_owners.size();
  m_owners.push_back(info);
  m_owner_id_to_index[owner_id] = index;
  rebuild_team_lookup();

  return owner_id;
}

void OwnerRegistry::register_owner_with_id(int owner_id,
                                           OwnerType type,
                                           const std::string& name) {
  if (m_owner_id_to_index.find(owner_id) != m_owner_id_to_index.end()) {
    return;
  }

  OwnerInfo info;
  info.owner_id = owner_id;
  info.type = type;
  info.name = name.empty() ? ("Owner" + std::to_string(owner_id)) : name;

  info.color = Game::Accessibility::TeamIdentity::color_for_slot(
      owner_id, Game::Accessibility::PaletteVariant::Standard);
  info.color_is_default = true;

  size_t const index = m_owners.size();
  m_owners.push_back(info);
  m_owner_id_to_index[owner_id] = index;
  rebuild_team_lookup();

  if (owner_id >= m_next_owner_id) {
    m_next_owner_id = owner_id + 1;
  }
}

void OwnerRegistry::set_local_player_id(int player_id) {
  m_local_player_id = player_id;
}

auto OwnerRegistry::get_local_player_id() const -> int {
  return m_local_player_id;
}

auto OwnerRegistry::is_player(int owner_id) const -> bool {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return false;
  }
  return m_owners[it->second].type == OwnerType::Player;
}

auto OwnerRegistry::is_ai(int owner_id) const -> bool {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return false;
  }
  return m_owners[it->second].type == OwnerType::AI;
}

auto OwnerRegistry::get_owner_type(int owner_id) const -> OwnerType {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return OwnerType::Neutral;
  }
  return m_owners[it->second].type;
}

auto OwnerRegistry::get_owner_name(int owner_id) const -> std::string {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return "Unknown";
  }
  return m_owners[it->second].name;
}

void OwnerRegistry::set_owner_name(int owner_id, const std::string& name) {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it != m_owner_id_to_index.end() && !name.empty()) {
    m_owners[it->second].name = name;
  }
}

auto OwnerRegistry::get_all_owners() const -> const std::vector<OwnerInfo>& {
  return m_owners;
}

auto OwnerRegistry::get_player_owner_ids() const -> std::vector<int> {
  std::vector<int> result;
  for (const auto& owner : m_owners) {
    if (owner.type == OwnerType::Player) {
      result.push_back(owner.owner_id);
    }
  }
  return result;
}

auto OwnerRegistry::get_ai_owner_ids() const -> std::vector<int> {
  std::vector<int> result;
  for (const auto& owner : m_owners) {
    if (owner.type == OwnerType::AI) {
      result.push_back(owner.owner_id);
    }
  }
  return result;
}

void OwnerRegistry::set_owner_team(int owner_id, int team_id) {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it != m_owner_id_to_index.end()) {
    m_owners[it->second].team_id = team_id;
    rebuild_team_lookup();
  }
}

auto OwnerRegistry::get_owner_team(int owner_id) const -> int {
  if (owner_id >= 0 && owner_id <= k_max_cached_owner_id) {
    return m_team_by_owner_id[static_cast<std::size_t>(owner_id)];
  }
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return 0;
  }
  return m_owners[it->second].team_id;
}

auto OwnerRegistry::are_allies(int owner_id1, int owner_id2) const -> bool {

  if (owner_id1 == owner_id2) {
    return true;
  }

  int const team1 = get_owner_team(owner_id1);
  int const team2 = get_owner_team(owner_id2);

  if (team1 == 0 || team2 == 0) {
    return false;
  }

  bool const result = (team1 == team2);

  return result;
}

auto OwnerRegistry::are_enemies(int owner_id1, int owner_id2) const -> bool {

  if (owner_id1 == owner_id2) {
    return false;
  }

  if (Game::Core::is_neutral_owner(owner_id1) ||
      Game::Core::is_neutral_owner(owner_id2)) {
    return false;
  }

  if (are_allies(owner_id1, owner_id2)) {
    return false;
  }

  return true;
}

auto OwnerRegistry::get_allies_of(int owner_id) const -> std::vector<int> {
  std::vector<int> result;
  int const my_team = get_owner_team(owner_id);

  if (my_team == 0) {
    return result;
  }

  for (const auto& owner : m_owners) {
    if (owner.owner_id != owner_id && owner.team_id == my_team) {
      result.push_back(owner.owner_id);
    }
  }
  return result;
}

auto OwnerRegistry::get_enemies_of(int owner_id) const -> std::vector<int> {
  std::vector<int> result;

  for (const auto& owner : m_owners) {
    if (are_enemies(owner_id, owner.owner_id)) {
      result.push_back(owner.owner_id);
    }
  }
  return result;
}

void OwnerRegistry::set_owner_color(int owner_id, float r, float g, float b) {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it != m_owner_id_to_index.end()) {
    m_owners[it->second].color = {r, g, b};
    m_owners[it->second].color_is_default = false;
  }
}

void OwnerRegistry::set_default_owner_color(int owner_id,
                                            const Game::Accessibility::TeamColor& rgb) {
  if (auto it = m_owner_id_to_index.find(owner_id); it != m_owner_id_to_index.end()) {
    auto& owner = m_owners[it->second];
    owner.color = rgb;
    owner.color_is_default = true;
  }
}

auto OwnerRegistry::get_owner_color(int owner_id) const -> std::array<float, 3> {
  auto it = m_owner_id_to_index.find(owner_id);
  if (it == m_owner_id_to_index.end()) {
    return Defaults::k_default_owner_color;
  }

  const auto& owner = m_owners[it->second];
  using namespace Game::Accessibility;
  if (owner.color_is_default &&
      TeamIdentity::palette_variant() != PaletteVariant::Standard) {
    return TeamIdentity::color_for_slot(owner_id);
  }
  return owner.color;
}

auto OwnerRegistry::get_owner_pattern(int owner_id) const
    -> Game::Accessibility::TeamPattern {
  return Game::Accessibility::TeamIdentity::pattern_for_slot(owner_id);
}

auto OwnerRegistry::to_json() const -> QJsonObject {
  QJsonObject root;
  root["next_owner_id"] = m_next_owner_id;
  root["local_player_id"] = m_local_player_id;

  QJsonArray owners_array;
  for (const auto& owner : m_owners) {
    QJsonObject owner_obj;
    owner_obj["owner_id"] = owner.owner_id;
    owner_obj["type"] = owner_type_to_string(owner.type);
    owner_obj["name"] = QString::fromStdString(owner.name);
    owner_obj["team_id"] = owner.team_id;
    owner_obj["color"] = color_to_json(owner.color);
    owner_obj["color_is_default"] = owner.color_is_default;
    owners_array.append(owner_obj);
  }

  root["owners"] = owners_array;
  return root;
}

void OwnerRegistry::from_json(const QJsonObject& json) {
  clear();

  if (json.contains("next_owner_id")) {
    m_next_owner_id = json["next_owner_id"].toInt(1);
  } else {
    m_next_owner_id = json["nextOwnerId"].toInt(1);
  }

  if (json.contains("local_player_id")) {
    m_local_player_id = json["local_player_id"].toInt(1);
  } else {
    m_local_player_id = json["localPlayerId"].toInt(1);
  }

  const auto owners_array = json["owners"].toArray();
  m_owners.reserve(owners_array.size());
  for (const auto value : owners_array) {
    const auto owner_obj = value.toObject();
    OwnerInfo info;
    info.owner_id = owner_obj["owner_id"].toInt();
    info.type = owner_type_from_string(owner_obj["type"].toString());
    info.name = owner_obj["name"].toString().toStdString();
    info.team_id = owner_obj["team_id"].toInt(0);
    info.color = Game::Accessibility::TeamIdentity::color_for_slot(
        info.owner_id, Game::Accessibility::PaletteVariant::Standard);
    if (owner_obj.contains("color")) {
      info.color = color_from_json(owner_obj["color"].toArray());

      info.color_is_default = owner_obj["color_is_default"].toBool(false);
    }

    const size_t index = m_owners.size();
    m_owners.push_back(info);
    m_owner_id_to_index[info.owner_id] = index;
  }

  for (const auto& owner : m_owners) {
    if (owner.owner_id >= m_next_owner_id) {
      m_next_owner_id = owner.owner_id + 1;
    }
  }

  rebuild_team_lookup();
}

} // namespace Game::Systems
