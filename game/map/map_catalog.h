#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace Game::Map {

// The battlefields a player can pick for a skirmish: the shipped ones, and those of
// their own folder.
class MapCatalog : public QObject {
  Q_OBJECT
public:
  explicit MapCatalog(QObject* parent = nullptr);

  // The shipped battlefields, as assets/data/skirmish_maps.json names and orders them.
  // The maps folder does not decide: it holds the missions' maps too, and beside a
  // development build whatever somebody tried out there last.
  static auto available_maps() -> QVariantList;
  static auto load_single_map(const QString& file_path) -> QVariantMap;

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
