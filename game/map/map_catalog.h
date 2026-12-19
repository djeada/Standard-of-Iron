#pragma once

#include <QObject>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>

namespace Game::Map {

class MapCatalog : public QObject {
  Q_OBJECT
public:
  explicit MapCatalog(QObject* parent = nullptr);

  static auto available_maps() -> QVariantList;
  // Keep local exports separate from the shared multiplayer map list.
  void load_player_maps_async(const QString& directory);
  static auto load_single_map(const QString& file_path,
                              bool player_map = false) -> QVariantMap;

  Q_INVOKABLE void load_maps_async();

  [[nodiscard]] auto isLoading() const -> bool { return m_loading; }
  [[nodiscard]] auto maps() const -> const QVariantList& { return m_maps; }

signals:
  void map_loaded(QVariantMap map_data);
  void all_maps_loaded();
  void loading_changed(bool loading);

private:
  void begin_loading(const QString& directory, bool player_maps);
  void load_next_map();
  void ensure_mission_map_paths_loaded();

  QString m_directory;
  bool m_player_maps = false;
  QStringList m_pending_files;
  QVariantList m_maps;
  QSet<QString> m_mission_map_paths;
  bool m_mission_map_paths_loaded = false;
  bool m_loading = false;
};

} // namespace Game::Map
