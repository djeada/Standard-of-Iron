#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "map_data.h"
#include "recovery_store.h"

namespace {

using namespace MapEditor;
using Recovery::Document;
using Recovery::Kind;

// A recovery folder with a space and letters outside ASCII, as a user's
// profile path can have.
auto awkward_root(const QTemporaryDir& base) -> QString {
  return QDir(base.path()).filePath(QStringLiteral("Données de l'éditeur/recovery"));
}

auto map_bytes(const QString& name) -> QByteArray {
  MapData map;
  map.set_name(name);
  return map.to_json_bytes();
}

} // namespace

TEST(Recovery, ASessionWithNothingUnsavedLeavesNothingBehind) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  QString directory;
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.locked());
    directory = session.directory();
    EXPECT_TRUE(QDir(directory).exists());
    EXPECT_FALSE(session.has_snapshot());
  }
  EXPECT_FALSE(QDir(directory).exists());
  EXPECT_TRUE(Recovery::find_orphans(root).isEmpty());
}

TEST(Recovery, ARunningEditorsWorkIsNotOfferedToAnother) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  Recovery::Session running(root, QStringLiteral("1.0"));
  ASSERT_TRUE(running.save({{Kind::Map, {}, map_bytes(QStringLiteral("A")), {}}}));
  Recovery::Session second(root, QStringLiteral("1.0"));
  EXPECT_NE(second.directory(), running.directory());
  EXPECT_TRUE(Recovery::find_orphans(root).isEmpty())
      << "the first editor still holds its lock";
}

TEST(Recovery, WorkLeftByAnEditorThatDiedIsOfferedBackWithItsOrigin) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  const QString original = QDir(base.path()).filePath(QStringLiteral("my map.json"));
  const QByteArray map = map_bytes(QStringLiteral("Unsaved battle"));
  {
    // The editor dies: its lock goes with the process, the snapshot stays.
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.save({{Kind::Map, original, map, {}}}));
  }
  const auto orphans = Recovery::find_orphans(root);
  ASSERT_EQ(orphans.size(), 1);
  const Recovery::Snapshot& orphan = orphans.first();
  EXPECT_TRUE(orphan.intact()) << orphan.damage.toStdString();
  EXPECT_EQ(orphan.editor_version, QStringLiteral("1.0"));
  EXPECT_TRUE(orphan.saved_at.isValid());
  const Document* document = orphan.document(Kind::Map);
  ASSERT_NE(document, nullptr);
  EXPECT_EQ(document->original_path, original);
  EXPECT_EQ(document->bytes, map);
  EXPECT_FALSE(QFileInfo::exists(original))
      << "recovery never writes the document's own file";

  MapData restored;
  ASSERT_TRUE(restored.load_from_bytes(document->bytes));
  EXPECT_EQ(restored.name(), QStringLiteral("Unsaved battle"));

  Recovery::discard(orphan.directory);
  EXPECT_TRUE(Recovery::find_orphans(root).isEmpty());
}

TEST(Recovery, AMissionAndItsBattlefieldComeBackTogether) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(
        session.save({{Kind::Map,
                       QStringLiteral("/maps/field.json"),
                       map_bytes(QStringLiteral("F")),
                       {}},
                      {Kind::Mission,
                       QStringLiteral("/missions/raid.json"),
                       QByteArrayLiteral(R"({"id":"raid","map_path":"field.json"})"),
                       {}}}));
  }
  const auto orphans = Recovery::find_orphans(root);
  ASSERT_EQ(orphans.size(), 1);
  ASSERT_NE(orphans.first().document(Kind::Map), nullptr);
  ASSERT_NE(orphans.first().document(Kind::Mission), nullptr);
  EXPECT_EQ(orphans.first().document(Kind::Mission)->original_path,
            QStringLiteral("/missions/raid.json"));
  EXPECT_EQ(orphans.first().document(Kind::Campaign), nullptr);
}

TEST(Recovery, SavingTheWorkRetiresItsSnapshot) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.save({{Kind::Map, {}, map_bytes(QStringLiteral("A")), {}},
                              {Kind::Campaign, {}, QByteArrayLiteral("{}"), {}}}));
    // The map was saved; only the campaign is still dirty.
    ASSERT_TRUE(session.save({{Kind::Campaign, {}, QByteArrayLiteral("{}"), {}}}));
    EXPECT_FALSE(QFileInfo::exists(QDir(session.directory()).filePath("map.json")));
    session.clear();
    EXPECT_FALSE(session.has_snapshot());
  }
  EXPECT_TRUE(Recovery::find_orphans(root).isEmpty());
}

TEST(Recovery, ATruncatedSnapshotIsReportedDamagedNotRestored) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  QString directory;
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.save({{Kind::Map, {}, map_bytes(QStringLiteral("A")), {}}}));
    directory = session.directory();
  }
  QFile file(QDir(directory).filePath(QStringLiteral("map.json")));
  ASSERT_TRUE(file.open(QIODevice::ReadWrite));
  ASSERT_TRUE(file.resize(file.size() / 2));
  file.close();

  const auto orphans = Recovery::find_orphans(root);
  ASSERT_EQ(orphans.size(), 1);
  EXPECT_FALSE(orphans.first().intact());
  EXPECT_TRUE(orphans.first().damage.contains(QStringLiteral("map.json")))
      << orphans.first().damage.toStdString();
}

TEST(Recovery, AnUnreadableManifestIsDamaged) {
  QTemporaryDir base;
  const QString root = awkward_root(base);
  QString directory;
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.save({{Kind::Map, {}, map_bytes(QStringLiteral("A")), {}}}));
    directory = session.directory();
  }
  QFile manifest(QDir(directory).filePath(QStringLiteral("manifest.json")));
  ASSERT_TRUE(manifest.open(QIODevice::WriteOnly | QIODevice::Truncate));
  manifest.write("{\"schema\":");
  manifest.close();
  const auto orphans = Recovery::find_orphans(root);
  ASSERT_EQ(orphans.size(), 1);
  EXPECT_FALSE(orphans.first().intact());
}

TEST(Recovery, ARunawayDocumentIsNotSnapshotted) {
  QTemporaryDir base;
  Recovery::Session session(awkward_root(base), QStringLiteral("1.0"));
  QString error;
  EXPECT_FALSE(session.save(
      {{Kind::Map, {}, QByteArray(Recovery::k_max_snapshot_bytes + 1, 'x'), {}}},
      &error));
  EXPECT_FALSE(error.isEmpty());
  EXPECT_FALSE(session.has_snapshot());
}

TEST(Recovery, TheEnvironmentCanSwitchRecoveryOffAndMoveIt) {
  qputenv("SOI_EDITOR_NO_RECOVERY", "1");
  EXPECT_TRUE(Recovery::disabled_by_environment());
  qunsetenv("SOI_EDITOR_NO_RECOVERY");
  EXPECT_FALSE(Recovery::disabled_by_environment());

  qputenv("SOI_EDITOR_RECOVERY_DIR", "/somewhere/else");
  EXPECT_EQ(Recovery::recovery_root(), QStringLiteral("/somewhere/else"));
  qunsetenv("SOI_EDITOR_RECOVERY_DIR");
  EXPECT_TRUE(Recovery::recovery_root().endsWith(QStringLiteral("recovery")));
}

TEST(Recovery, ScanningAndDiscardLeaveUnrelatedFilesAlone) {
  QTemporaryDir base;
  ASSERT_TRUE(base.isValid());
  const QString root = awkward_root(base);
  const QString unrelated = QDir(root).filePath(QStringLiteral("session-notes"));
  ASSERT_TRUE(QDir().mkpath(unrelated));
  QString saved;
  {
    Recovery::Session session(root, QStringLiteral("1.0"));
    ASSERT_TRUE(session.save({{Kind::Map, {}, map_bytes(QStringLiteral("A")), {}}}));
    saved = session.directory();
  }
  QFile notes(QDir(saved).filePath(QStringLiteral("notes.txt")));
  ASSERT_TRUE(notes.open(QIODevice::WriteOnly));
  notes.close();
  ASSERT_EQ(Recovery::find_orphans(root).size(), 1);
  Recovery::discard(saved);
  EXPECT_TRUE(Recovery::find_orphans(root).isEmpty());
  EXPECT_TRUE(QDir(unrelated).exists());
  EXPECT_TRUE(notes.exists());
}
