#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class ModManager final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString directory READ directory CONSTANT)
  Q_PROPERTY(bool has_active_mods READ has_active_mods NOTIFY changed)
  Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(bool selection_valid READ selection_valid NOTIFY changed)
  Q_PROPERTY(int active_count READ active_count NOTIFY changed)
  Q_PROPERTY(int selected_count READ selected_count NOTIFY changed)
  Q_PROPERTY(bool needs_restart READ needs_restart NOTIFY changed)

public:
  explicit ModManager(QObject* parent = nullptr);

  [[nodiscard]] auto directory() const -> QString;
  [[nodiscard]] auto has_active_mods() const -> bool;
  [[nodiscard]] auto entries() const -> QVariantList;
  [[nodiscard]] auto error() const -> QString;
  [[nodiscard]] auto selection_valid() const -> bool;
  [[nodiscard]] auto active_count() const -> int;
  [[nodiscard]] auto selected_count() const -> int;
  [[nodiscard]] auto needs_restart() const -> bool;

  Q_INVOKABLE void refresh(bool reload_translations);
  Q_INVOKABLE void set_enabled(const QString& id, bool enabled);
  Q_INVOKABLE void disable_all();
  Q_INVOKABLE bool open_folder() const;

signals:
  void changed();
  void translations_reloaded();

private:
  void update_entries();

  QVariantList m_entries;
};
