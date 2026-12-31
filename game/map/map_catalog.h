#pragma once

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace Game::Map {

// Skirmish battlefields from the game, active mods and the player's own folder.
class MapCatalog : public QObject {
  Q_OBJECT
public:
  explicit MapCatalog(QObject* parent = nullptr);

  // Shipped battlefields in skirmish_maps.json order, then explicitly listed
  // skirmish maps in mod load order. Mission terrain stays out of this list.
  static auto available_maps() -> QVariantList;
  static auto load_single_map(const QString& file_path) -> QVariantMap;

  static auto save_generated_map(QJsonObject map,
                                 const QString& directory) -> QVariantMap;

  // The player's own battlefields. There can be many, so they are read one at a time.
  void load_player_maps_async(const QString& directory);
  [[nodiscard]] auto isLoading() const -> bool { return !m_pending_files.isEmpty(); }
  [[nodiscard]] auto maps() const -> const QVariantList& { return m_maps; }

signals:
  void loading_changed();

private:
  void load_next_map();

  QStringList m_pending_files;
  QVariantList m_maps;
};

} // namespace Game::Map
