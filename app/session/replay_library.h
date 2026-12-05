#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>

namespace App::Session {

class ReplayLibrary : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList entries READ entries NOTIFY entries_changed)
  Q_PROPERTY(bool scanning READ scanning NOTIFY scanning_changed)

public:
  explicit ReplayLibrary(QObject* parent = nullptr);
  explicit ReplayLibrary(QString directory, QObject* parent = nullptr);

  [[nodiscard]] auto entries() const -> const QVariantList& { return m_entries; }
  [[nodiscard]] auto scanning() const -> bool { return m_scanning; }
  [[nodiscard]] auto new_recording_path() const -> QString;
  [[nodiscard]] auto contains(const QString& path) const -> bool;

  Q_INVOKABLE void refresh();
  Q_INVOKABLE QString import_replay(const QUrl& source);
  Q_INVOKABLE QString export_replay(const QString& path, const QUrl& destination) const;
  Q_INVOKABLE QString remove_replay(const QString& path);

private:
  [[nodiscard]] static auto scan(const QString& directory) -> QVariantList;

signals:
  void entries_changed();
  void scanning_changed();

private:
  QString m_directory;
  QVariantList m_entries;
  QFutureWatcher<QVariantList> m_scan;
  bool m_scanning = false;
  bool m_refresh_pending = false;
};

} // namespace App::Session
