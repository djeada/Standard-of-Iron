#pragma once

#include <QJsonObject>
#include <QString>

namespace App::Core {

// The optional client sections of a match save. The same key table reads
// older documents and writes new ones, leaving unrelated metadata alone.
struct SavedMatchState {
  QJsonObject waves;
  QJsonObject stages;
  QJsonObject messages;
  QJsonObject commander_view;
  QJsonObject tutorial;
  QJsonObject battle_stats;

  void write_to(QJsonObject& metadata) const {
    for (const auto& [key, member] : k_sections) {
      const auto& section = this->*member;
      if (!section.isEmpty()) {
        metadata.insert(QLatin1String(key), section);
      }
    }
  }

  [[nodiscard]] static auto read_from(const QJsonObject& metadata) -> SavedMatchState {
    SavedMatchState state;
    for (const auto& [key, member] : k_sections) {
      state.*member = metadata.value(QLatin1String(key)).toObject();
    }
    return state;
  }

private:
  struct Section {
    const char* key;
    QJsonObject SavedMatchState::*member;
  };

  static constexpr Section k_sections[] = {
      {"mission_waves", &SavedMatchState::waves},
      {"mission_stages", &SavedMatchState::stages},
      {"commander_messages", &SavedMatchState::messages},
      {"commander_view", &SavedMatchState::commander_view},
      {"tutorial", &SavedMatchState::tutorial},
      {"battle_stats", &SavedMatchState::battle_stats}};
};

} // namespace App::Core
