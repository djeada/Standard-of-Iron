#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>

class QProcess;

// Playtest: open the map being edited, unsaved changes and all, in a second
// window running the real game (#1645).
//
// The editor never hands the game its own files. Each launch serialises the
// in-memory documents into a fresh directory under preview_root() - the map,
// and for a linked mission a copy of the mission pointing at that map - and
// starts `standard_of_iron` on the copy. The authored files, the modified
// flags and the undo history are not touched. A snapshot directory is
// removed when the game that read it exits; anything a crash left behind is
// pruned on the next launch.
namespace MapEditor::Playtest {

// The player slots the game will seat on a standalone map: every positive
// `player_id` on a troop spawn or a structure, in ascending order. This is
// the rule `--play-skirmish` uses (match_setup_view_model's
// map_slot_player_ids); the first slot is the human.
[[nodiscard]] auto player_slots(const QJsonObject& map) -> QList<int>;

// Returns `map` with `player_id` swapped for the first slot's, so the game
// seats the human on the side the author chose. Spawns and structures of the
// two players trade ids and nothing else changes.
[[nodiscard]] auto seat_player_first(const QJsonObject& map,
                                     int player_id) -> QJsonObject;

struct Request {
  // The map document as MapData::to_json_bytes() writes it.
  QByteArray map_json;
  // The linked mission's root, when the editor is in Mission mode. Its
  // map_path is rewritten to the snapshot's map.
  std::optional<QJsonObject> mission;
  // Standalone maps only: the side to play, 0 for the first slot.
  int player_id = 0;
};

struct Snapshot {
  QString directory;
  QString map_path;
  QString mission_path;
  QStringList arguments;
  // Why nothing could be launched, in words an author can act on.
  QString error;

  [[nodiscard]] auto ok() const -> bool { return error.isEmpty(); }
};

// Where snapshots go: the per-user application data directory, never the
// map's own folder or the install tree. SOI_EDITOR_PLAYTEST_DIR overrides it
// (tests).
[[nodiscard]] auto preview_root() -> QString;

// Writes the request into a new directory under `root` and works out the
// game's arguments. Checks what the game would reject - a map that does not
// parse, fewer than two player slots, an unknown chosen side - and reports
// it in Snapshot::error instead of writing anything.
[[nodiscard]] auto write_snapshot(const Request& request,
                                  const QString& root) -> Snapshot;

// Removes snapshot directories under `root` older than `max_age_seconds`,
// except those named in `keep` (the ones a running game still reads).
void prune_snapshots(const QString& root,
                     const QStringList& keep,
                     qint64 max_age_seconds);

// The game executable: beside the editor (and, on macOS, in the bundle
// beside the editor's), then in the developer build directories of the
// repository the editor runs from. Empty when there is none.
[[nodiscard]] auto find_game_executable(const QString& application_dir,
                                        const QString& repository_root) -> QString;

// The directory to start the game in: the repository root for a developer
// build inside it (so it reads assets/ as edited), otherwise the game's own
// directory, as a packaged install expects.
[[nodiscard]] auto game_working_directory(const QString& game_executable,
                                          const QString& repository_root) -> QString;

// Owns the running playtest games. Each launch is independent: pressing
// Playtest again opens another window on the latest edits. A game's snapshot
// is removed once that game exits. Games still running when the launcher is
// destroyed (the editor closing) are closed with it.
class Launcher : public QObject {
  Q_OBJECT

public:
  explicit Launcher(QObject* parent = nullptr);
  ~Launcher() override;

  auto launch(const Snapshot& snapshot,
              const QString& game_executable,
              const QString& working_directory,
              QString* out_error = nullptr) -> bool;

  [[nodiscard]] auto running_count() const -> int;
  [[nodiscard]] auto running_directories() const -> QStringList;

signals:
  void game_started(const QString& snapshot_directory);
  void game_finished(const QString& snapshot_directory, int exit_code, bool crashed);

private:
  struct Running {
    QProcess* process = nullptr;
    QString directory;
  };
  QList<Running> m_running;
};

} // namespace MapEditor::Playtest
