// EditorWindow's Playtest (#1645): open the map being edited, unsaved changes
// and all, in a second window running the real game. The snapshot, the game
// lookup and the process bookkeeping live in playtest_launcher; this file only
// turns the editor's state into a request and reports what happened.

#include <QCoreApplication>
#include <QDir>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>

#include <algorithm>

#include "editor_window.h"
#include "playtest_launcher.h"

namespace MapEditor {

namespace {

// Snapshots a crash left behind are swept after a day; younger ones may
// belong to a game another editor window started.
constexpr qint64 k_stale_snapshot_seconds = qint64{24} * 60 * 60;

auto side_label(const QJsonObject& map, int player_id) -> QString {
  QStringList nations;
  int troops = 0;
  for (const char* collection : {"spawns", "structures"}) {
    for (const auto& value : map.value(QLatin1String(collection)).toArray()) {
      const QJsonObject entry = value.toObject();
      if (entry.value(QStringLiteral("player_id")).toInt(0) != player_id) {
        continue;
      }
      ++troops;
      const QString nation = entry.value(QStringLiteral("nation")).toString();
      if (!nation.isEmpty() && !nations.contains(nation)) {
        nations.append(nation);
      }
    }
  }
  return nations.isEmpty()
             ? QStringLiteral("Player %1 (%2 placed)").arg(player_id).arg(troops)
             : QStringLiteral("Player %1 - %2 (%3 placed)")
                   .arg(player_id)
                   .arg(nations.join(QStringLiteral(", ")))
                   .arg(troops);
}

} // namespace

void EditorWindow::setup_playtest() {
  m_playtest = new Playtest::Launcher(this);
  connect(m_playtest,
          &Playtest::Launcher::game_finished,
          this,
          [this](const QString&, int exit_code, bool crashed) {
            if (crashed || exit_code != 0) {
              show_action_feedback(
                  QStringLiteral("The playtest game closed with an error (exit code "
                                 "%1). Run it from a terminal to see the log.")
                      .arg(exit_code),
                  false);
            } else {
              show_action_feedback(QStringLiteral("Playtest closed."));
            }
          });
}

void EditorWindow::playtest() {
  start_playtest(false);
}

void EditorWindow::playtest_as() {
  start_playtest(true);
}

void EditorWindow::start_playtest(bool choose_side) {
  Playtest::Request request;
  request.map_json = m_map_data->to_json_bytes();
  if (m_mission_mode) {
    request.mission = m_mission_data->root();
  } else {
    const QJsonObject map = QJsonDocument::fromJson(request.map_json).object();
    const QList<int> seats = Playtest::player_slots(map);
    if (!seats.contains(m_playtest_player)) {
      m_playtest_player = 0;
    }
    if (choose_side && seats.size() >= 2) {
      QStringList labels;
      for (const int player_id : seats) {
        labels.append(side_label(map, player_id));
      }
      const auto current =
          static_cast<int>(std::max<qsizetype>(0, seats.indexOf(m_playtest_player)));
      bool chosen = false;
      const QString label = QInputDialog::getItem(this,
                                                  QStringLiteral("Playtest As"),
                                                  QStringLiteral("Command which side?"),
                                                  labels,
                                                  current,
                                                  false,
                                                  &chosen);
      if (!chosen) {
        return;
      }
      m_playtest_player = seats.at(static_cast<int>(labels.indexOf(label)));
    }
    request.player_id = m_playtest_player;
  }

  const QString game = Playtest::find_game_executable(
      QCoreApplication::applicationDirPath(), repository_root());
  if (game.isEmpty()) {
    show_action_feedback(QStringLiteral("The game is not built."), false);
    QMessageBox::warning(
        this,
        QStringLiteral("Playtest"),
        QStringLiteral("standard_of_iron was not found beside the editor or in the "
                       "repository's build folders. Build the game, then press "
                       "Playtest again."));
    return;
  }

  const QString root = Playtest::preview_root();
  Playtest::prune_snapshots(root, m_playtest->running_directories(),
                            k_stale_snapshot_seconds);
  const Playtest::Snapshot snapshot = Playtest::write_snapshot(request, root);
  if (!snapshot.ok()) {
    show_action_feedback(QStringLiteral("Playtest could not start."), false);
    QMessageBox::warning(this, QStringLiteral("Playtest"), snapshot.error);
    return;
  }

  QString error;
  if (!m_playtest->launch(snapshot,
                          game,
                          Playtest::game_working_directory(game, repository_root()),
                          &error)) {
    show_action_feedback(QStringLiteral("Playtest could not start."), false);
    QMessageBox::warning(this, QStringLiteral("Playtest"), error);
    return;
  }
  show_action_feedback(
      m_mission_mode
          ? QStringLiteral("Playtest: the mission is opening in a new game window.")
          : QStringLiteral("Playtest: the map is opening in a new game window as "
                           "player %1.")
                .arg(m_playtest_player != 0 ? m_playtest_player
                                            : Playtest::player_slots(
                                                  QJsonDocument::fromJson(
                                                      request.map_json)
                                                      .object())
                                                  .value(0)));
}

} // namespace MapEditor
