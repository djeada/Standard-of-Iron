#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "app/bootstrap/shader_disk_cache.h"

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
namespace {

constexpr char k_path[] = "__GL_SHADER_DISK_CACHE_PATH";
constexpr char k_enabled[] = "__GL_SHADER_DISK_CACHE";

class ShaderDiskCache : public testing::Test {
protected:
  QTemporaryDir root;

  void SetUp() override {
    ASSERT_TRUE(root.isValid());
    qputenv("XDG_CACHE_HOME", QFile::encodeName(root.path()));
    qunsetenv(k_path);
    qunsetenv(k_enabled);
  }

  void TearDown() override {
    restore("XDG_CACHE_HOME", m_home);
    restore(k_path, m_path);
    restore(k_enabled, m_enabled);
  }

private:
  static void restore(const char* key, const QByteArray& original) {
    if (original.isNull()) {
      qunsetenv(key);
    } else {
      qputenv(key, original);
    }
  }

  const QByteArray m_home = qgetenv("XDG_CACHE_HOME");
  const QByteArray m_path = qgetenv(k_path);
  const QByteArray m_enabled = qgetenv(k_enabled);
};

TEST_F(ShaderDiskCache, CreatesOneReusableDirectoryAndLeavesPolicyAlone) {
  App::Bootstrap::prepare_shader_disk_cache();
  const auto path = qgetenv(k_path);
  EXPECT_EQ(path, QFile::encodeName(root.filePath("standard_of_iron")));
  EXPECT_TRUE(QDir(QFile::decodeName(path)).exists());
  EXPECT_FALSE(qEnvironmentVariableIsSet(k_enabled));

  qunsetenv(k_path);
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_EQ(qgetenv(k_path), path);
}

TEST_F(ShaderDiskCache, PreservesExplicitSettingsAndHonoursOptOut) {
  qputenv(k_path, "launcher-cache");
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_EQ(qgetenv(k_path), "launcher-cache");
  qunsetenv(k_path);
  qputenv(k_enabled, "0");
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_FALSE(qEnvironmentVariableIsSet(k_path));
  EXPECT_FALSE(QDir(root.filePath("standard_of_iron")).exists());
}

TEST_F(ShaderDiskCache, HonoursEvenAnEmptyExplicitPath) {
  qputenv(k_path, "");
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_TRUE(qEnvironmentVariableIsSet(k_path));
  EXPECT_TRUE(qgetenv(k_path).isEmpty());
  EXPECT_FALSE(QDir(root.filePath("standard_of_iron")).exists());
}

TEST_F(ShaderDiskCache, ReusesExistingDirectoryAndKeepsOtherData) {
  const auto path = root.filePath("standard_of_iron");
  ASSERT_TRUE(QDir().mkpath(path));
  QFile marker(QDir(path).filePath("existing"));
  ASSERT_TRUE(marker.open(QIODevice::WriteOnly));
  ASSERT_EQ(marker.write("test"), 4);
  marker.close();

  qputenv(k_enabled, "1");
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_EQ(qgetenv(k_path), QFile::encodeName(path));
  EXPECT_EQ(qgetenv(k_enabled), "1");
  ASSERT_TRUE(marker.open(QIODevice::ReadOnly));
  EXPECT_EQ(marker.readAll(), "test");
}

TEST_F(ShaderDiskCache, FallsBackWhenTheDirectoryCannotBeCreated) {
  QFile in_the_way(root.filePath("standard_of_iron"));
  ASSERT_TRUE(in_the_way.open(QIODevice::WriteOnly));
  App::Bootstrap::prepare_shader_disk_cache();
  EXPECT_FALSE(qEnvironmentVariableIsSet(k_path));
  EXPECT_TRUE(in_the_way.exists());
}
} // namespace
#endif
