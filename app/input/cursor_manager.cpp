#include "app/input/cursor_manager.h"

#include <QCursor>
#include <QMetaObject>
#include <QPoint>
#include <QQuickWindow>
#include <QThread>

namespace {
auto window_local_cursor_pos(QQuickWindow* window) -> QPoint {
  if (window == nullptr) {
    return {};
  }

  if (QThread::currentThread() == window->thread()) {
    return window->mapFromGlobal(QCursor::pos());
  }

  QPoint local_pos;
  const bool invoked = QMetaObject::invokeMethod(
      window,
      [window, &local_pos]() { local_pos = window->mapFromGlobal(QCursor::pos()); },
      Qt::BlockingQueuedConnection);
  if (!invoked) {
    return {};
  }
  return local_pos;
}
} // namespace

CursorManager::CursorManager(QObject* parent)
    : QObject(parent) {
}

void CursorManager::set_mode(CursorMode mode) {
  if (m_cursor_mode == mode) {
    return;
  }

  m_cursor_mode = mode;

  emit mode_changed();
  emit global_cursor_changed();
}

void CursorManager::set_mode(const QString& mode) {
  set_mode(CursorModeUtils::fromString(mode));
}

auto CursorManager::global_cursor_x(QQuickWindow* window) -> qreal {
  QPoint const local_pos = window_local_cursor_pos(window);
  return local_pos.x();
}

auto CursorManager::global_cursor_y(QQuickWindow* window) -> qreal {
  QPoint const local_pos = window_local_cursor_pos(window);
  return local_pos.y();
}

void CursorManager::sample_position(QQuickWindow* window) {
  const auto current = window_local_cursor_pos(window);
  if (m_position.exchange(current, std::memory_order_relaxed) != current) {
    emit global_cursor_changed();
  }
}
