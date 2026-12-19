#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "playtest_launcher.h"

namespace {

using namespace MapEditor;

auto entry(int player_id, const QString& type) -> QJsonObject {
  return {{QStringLiteral("player_id"), player_id},
          {QStringLiteral("type"), type},
          {QStringLiteral("x"), 10},
          {QStringLiteral("z"), 10}};
}

auto two_sided_map() -> QJsonObject {
  return {
      {QStringLiteral("name"), QStringLiteral("Unsaved")},
      {QStringLiteral("spawns"),
       QJsonArray{entry(2, QStringLiteral("archer")),
                  entry(1, QStringLiteral("spearman")),
                  entry(2, QStringLiteral("spearman")),
                  entry(0, QStringLiteral("wolf"))}},
      {QStringLiteral("structures"), QJsonArray{entry(3, QStringLiteral("barracks"))}}};
}

auto bytes(const QJsonObject& object) -> QByteArray {
  return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

auto read_object(const QString& path) -> QJsonObject {
  QFile file(path);
  EXPECT_TRUE(file.open(QIODevice::ReadOnly)) << path.toStdString();
  return QJsonDocument::fromJson(file.readAll()).object();
}

// Where the snapshots go in these tests: a folder with a space and letters
// outside ASCII, as a user's profile path can have.
auto awkward_root(const QTemporaryDir& base) -> QString {
  return QDir(base.path()).filePath(QStringLiteral("Mes cartes ü/playtest"));
}

} // namespace

TEST(Playtest, TheSidesAreEveryPlayerWhoOwnsSomething) {
  EXPECT_EQ(Playtest::player_slots(two_sided_map()), (QList<int>{1, 2, 3}))
      << "player 0 (wildlife, neutral) is not a side; the order is ascending";
}

TEST(Playtest, PlayingAsAnotherSideTradesItsIdsWithTheFirstSeat) {
  const QJsonObject seated = Playtest::seat_player_first(two_sided_map(), 2);
  const QJsonArray spawns = seated.value(QStringLiteral("spawns")).toArray();
  EXPECT_EQ(spawns[0].toObject().value(QStringLiteral("player_id")).toInt(), 1);
  EXPECT_EQ(spawns[1].toObject().value(QStringLiteral("player_id")).toInt(), 2);
  EXPECT_EQ(spawns[2].toObject().value(QStringLiteral("player_id")).toInt(), 1);
  EXPECT_EQ(spawns[3].toObject().value(QStringLiteral("player_id")).toInt(), 0);
  EXPECT_EQ(seated.value(QStringLiteral("structures"))
                .toArray()[0]
                .toObject()
                .value(QStringLiteral("player_id"))
                .toInt(),
            3)
      << "a third side keeps its id";
  EXPECT_EQ(Playtest::seat_player_first(two_sided_map(), 1), two_sided_map());
}

TEST(Playtest, AnUnsavedMapIsWrittenToItsOwnFolderAndPlayedAsASkirmish) {
  QTemporaryDir base;
  ASSERT_TRUE(base.isValid());
  const QString root = awkward_root(base);

  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  const Playtest::Snapshot first = Playtest::write_snapshot(request, root);
  ASSERT_TRUE(first.ok()) << first.error.toStdString();
  EXPECT_TRUE(first.directory.startsWith(root));
  EXPECT_EQ(first.arguments,
            (QStringList{QStringLiteral("--play-skirmish"), first.map_path}));
  EXPECT_EQ(read_object(first.map_path), two_sided_map());
  EXPECT_TRUE(first.mission_path.isEmpty());

  const Playtest::Snapshot second = Playtest::write_snapshot(request, root);
  ASSERT_TRUE(second.ok());
  EXPECT_NE(second.directory, first.directory)
      << "a second Playtest must not overwrite the map the first game is reading";
}

TEST(Playtest, TheChosenSideIsSeatedFirst) {
  QTemporaryDir base;
  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  request.player_id = 2;
  const Playtest::Snapshot snapshot =
      Playtest::write_snapshot(request, awkward_root(base));
  ASSERT_TRUE(snapshot.ok()) << snapshot.error.toStdString();
  EXPECT_EQ(read_object(snapshot.map_path),
            Playtest::seat_player_first(two_sided_map(), 2));

  request.player_id = 7;
  EXPECT_FALSE(Playtest::write_snapshot(request, awkward_root(base)).ok())
      << "a side with nothing on the map cannot be played";
}

TEST(Playtest, AMapWithOneSideSaysWhatIsMissingAndWritesNothing) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  Playtest::Request request;
  request.map_json = bytes(QJsonObject{
      {QStringLiteral("spawns"), QJsonArray{entry(1, QStringLiteral("archer"))}}});
  const Playtest::Snapshot snapshot = Playtest::write_snapshot(request, root);
  EXPECT_FALSE(snapshot.ok());
  EXPECT_TRUE(snapshot.error.contains(QStringLiteral("two players")))
      << snapshot.error.toStdString();
  EXPECT_FALSE(QDir(root).exists() && !QDir(root).isEmpty());

  request.map_json = QByteArrayLiteral("{ not json");
  EXPECT_FALSE(Playtest::write_snapshot(request, root).ok());
}

TEST(Playtest, ALinkedMissionIsCopiedAndPointedAtTheSnapshotMap) {
  QTemporaryDir base;
  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  request.mission = QJsonObject{
      {QStringLiteral("id"), QStringLiteral("test_mission")},
      {QStringLiteral("map_path"), QStringLiteral(":/assets/maps/map_rome.json")}};
  const Playtest::Snapshot snapshot =
      Playtest::write_snapshot(request, awkward_root(base));
  ASSERT_TRUE(snapshot.ok()) << snapshot.error.toStdString();
  EXPECT_EQ(snapshot.arguments,
            (QStringList{QStringLiteral("--mission-file"), snapshot.mission_path}));
  const QJsonObject mission = read_object(snapshot.mission_path);
  EXPECT_EQ(mission.value(QStringLiteral("id")).toString(),
            QStringLiteral("test_mission"));
  EXPECT_EQ(mission.value(QStringLiteral("map_path")).toString(),
            QStringLiteral("map.json"));
  EXPECT_EQ(QFileInfo(snapshot.mission_path).dir().filePath(QStringLiteral("map.json")),
            snapshot.map_path);
}

TEST(Playtest, PruningSparesTheFoldersARunningGameReads) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  const auto running = Playtest::write_snapshot(request, root);
  const auto finished = Playtest::write_snapshot(request, root);
  ASSERT_TRUE(running.ok() && finished.ok());

  Playtest::prune_snapshots(root, {running.directory}, 3600);
  EXPECT_TRUE(QDir(finished.directory).exists()) << "a young snapshot may be another "
                                                    "editor's running game";
  Playtest::prune_snapshots(root, {running.directory}, 0);
  EXPECT_TRUE(QDir(running.directory).exists());
  EXPECT_FALSE(QDir(finished.directory).exists());
}

TEST(Playtest, PruningPreservesUnrelatedFoldersAndPlayerFiles) {
  QTemporaryDir base;
  ASSERT_TRUE(base.isValid());
  const QString root = awkward_root(base);
  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  const auto snapshot = Playtest::write_snapshot(request, root);
  ASSERT_TRUE(snapshot.ok());
  ASSERT_TRUE(QDir(root).mkdir(QStringLiteral("drafts")));
  const QString draft = QDir(snapshot.directory).filePath(QStringLiteral("notes.txt"));
  QFile note(draft);
  ASSERT_TRUE(note.open(QIODevice::WriteOnly));
  note.close();
#ifndef Q_OS_WIN
  const QString linked = QDir(root).filePath(QStringLiteral("20000101-000000-000-1-2"));
  const QString personal = QDir(root).filePath(QStringLiteral("drafts/map.json"));
  QFile map(personal);
  ASSERT_TRUE(map.open(QIODevice::WriteOnly));
  map.close();
  ASSERT_TRUE(QFile::link(QDir(root).filePath(QStringLiteral("drafts")), linked));
#endif
  Playtest::prune_snapshots(root, {}, 0);
  EXPECT_TRUE(QDir(root).exists(QStringLiteral("drafts")));
  EXPECT_TRUE(QFileInfo::exists(draft));
  EXPECT_FALSE(QFileInfo::exists(snapshot.map_path));
#ifndef Q_OS_WIN
  EXPECT_TRUE(QFileInfo::exists(personal));
#endif
}

TEST(Playtest, AGameThatCannotStartIsReportedAndItsSnapshotRemoved) {
  QTemporaryDir base;
  Playtest::Request request;
  request.map_json = bytes(two_sided_map());
  const auto snapshot = Playtest::write_snapshot(request, awkward_root(base));
  ASSERT_TRUE(snapshot.ok());

  Playtest::Launcher launcher;
  QString error;
  EXPECT_FALSE(
      launcher.launch(snapshot,
                      QDir(base.path()).filePath(QStringLiteral("no_such_game")),
                      base.path(),
                      &error));
  EXPECT_FALSE(error.isEmpty());
  EXPECT_EQ(launcher.running_count(), 0);
  EXPECT_FALSE(QDir(snapshot.directory).exists());
}

TEST(Playtest, TheGameIsFoundBesideTheEditorOrInTheRepositoryBuild) {
  QTemporaryDir base;
  const QDir repo(QDir(base.path()).filePath(QStringLiteral("repo with space")));
  ASSERT_TRUE(QDir().mkpath(repo.filePath(QStringLiteral("build/bin"))));
  ASSERT_TRUE(QDir().mkpath(repo.filePath(QStringLiteral("editor"))));
#ifdef Q_OS_WIN
  const QString name = QStringLiteral("standard_of_iron.exe");
#else
  const QString name = QStringLiteral("standard_of_iron");
#endif
  auto make_executable = [](const QString& path) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n");
    file.close();
    file.setPermissions(file.permissions() | QFileDevice::ExeOwner |
                        QFileDevice::ExeUser);
  };

  const QString editor_dir = repo.filePath(QStringLiteral("editor"));
  EXPECT_TRUE(
      Playtest::find_game_executable(editor_dir, repo.absolutePath()).isEmpty());

  const QString built = repo.filePath(QStringLiteral("build/bin/") + name);
  make_executable(built);
  const QString found = Playtest::find_game_executable(editor_dir, repo.absolutePath());
  EXPECT_EQ(QFileInfo(found).absoluteFilePath(), QFileInfo(built).absoluteFilePath());
  EXPECT_EQ(Playtest::game_working_directory(found, repo.absolutePath()),
            repo.absolutePath())
      << "a developer build runs from the repository root, where assets/ is";

  const QString beside = QDir(editor_dir).filePath(name);
  make_executable(beside);
  EXPECT_EQ(QFileInfo(Playtest::find_game_executable(editor_dir, repo.absolutePath()))
                .absoluteFilePath(),
            QFileInfo(beside).absoluteFilePath())
      << "the game shipped beside the editor wins";
  EXPECT_EQ(Playtest::game_working_directory(beside, QString()),
            QFileInfo(beside).absolutePath())
      << "an installed game runs from its own folder";
}
