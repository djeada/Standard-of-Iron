#pragma once

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace Game::Map {

// The JSON object a file holds, or an empty one when there is none to read.
[[nodiscard]] inline auto read_json_object(const QString& path) -> QJsonObject {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return QJsonDocument::fromJson(file.readAll()).object();
}

} // namespace Game::Map
