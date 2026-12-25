#pragma once

#include <QObject>
#include <QString>

#include "app/input/cursor_mode.h"

class QQuickWindow;

class CursorManager : public QObject {
  Q_OBJECT
public:
  explicit CursorManager(QObject* parent = nullptr);

  [[nodiscard]] auto mode() const -> CursorMode { return m_cursor_mode; }
  void set_mode(CursorMode mode);
  void set_mode(const QString& mode);
  [[nodiscard]] auto mode_string() const -> QString {
    return CursorModeUtils::toString(m_cursor_mode);
  }

  static auto global_cursor_x(QQuickWindow* window) -> qreal;
  static auto global_cursor_y(QQuickWindow* window) -> qreal;

signals:
  void mode_changed();
  void global_cursor_changed();

private:
  CursorMode m_cursor_mode{CursorMode::Normal};
};
