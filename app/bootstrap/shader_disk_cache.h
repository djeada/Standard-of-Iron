#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace App::Bootstrap {

// Run before Qt opens the first GL context. The game and arena use the same
// shaders. A dedicated directory keeps unrelated programs from evicting them.
// Leave the cache policy and size to the driver and respect launcher overrides.
inline void prepare_shader_disk_cache() {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
  if (qEnvironmentVariableIsSet("__GL_SHADER_DISK_CACHE_PATH") ||
      qgetenv("__GL_SHADER_DISK_CACHE") == "0") {
    return;
  }
  const auto root =
      QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
  if (!QDir::isAbsolutePath(root)) {
    return;
  }
  const auto path = QDir(root).filePath(QStringLiteral("standard_of_iron"));
  if (!QDir().mkpath(path)) {
    return;
  }
  const QFileInfo directory(path);
  if (directory.isWritable() && directory.isExecutable()) {
    qputenv("__GL_SHADER_DISK_CACHE_PATH", QFile::encodeName(path));
  }
#endif
}

} // namespace App::Bootstrap
