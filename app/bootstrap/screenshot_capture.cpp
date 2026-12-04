#include "app/bootstrap/screenshot_capture.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QQuickWindow>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <memory>

namespace App::Bootstrap {

void capture_screenshot_and_exit(QQuickWindow* window,
                                 const QString& path,
                                 const QString& view,
                                 int delay_ms,
                                 QSize size) {

  window->setWindowState(Qt::WindowNoState);
  window->setWidth(size.width());
  window->setHeight(size.height());

  auto finished = std::make_shared<bool>(false);
  auto grab_and_exit = [window, path, finished]() {
    if (*finished) {
      return;
    }
    *finished = true;
    const QImage frame = window->grabWindow();
    if (frame.isNull()) {
      qCritical() << "SOI_SCREENSHOT: FAIL - the window produced no frame";
      QGuiApplication::exit(11);
      return;
    }
    if (!frame.save(path)) {
      qCritical() << "SOI_SCREENSHOT: FAIL - could not write" << path;
      QGuiApplication::exit(12);
      return;
    }
    qInfo() << "SOI_SCREENSHOT: PASS -" << path << frame.width() << "x"
            << frame.height();
    QGuiApplication::exit(0);
  };

  if (view.isEmpty()) {
    QTimer::singleShot(delay_ms, window, grab_and_exit);
    return;
  }

  auto elapsed = std::make_shared<QElapsedTimer>();
  elapsed->start();

  auto* settle = new QTimer(window);
  settle->setInterval(100);
  auto poll_view = [window, view, settle, delay_ms, elapsed, grab_and_exit]() {
    QMetaObject::invokeMethod(window, "show_view", Q_ARG(QVariant, QVariant(view)));
    if (window->property("capture_view_ready").toBool()) {
      settle->stop();
      const int remaining_ms =
          std::max(0, delay_ms - static_cast<int>(elapsed->elapsed()));
      const int settle_ms =
          std::min(750, std::max(150, std::min(delay_ms - 120, remaining_ms - 80)));
      QTimer::singleShot(settle_ms, window, grab_and_exit);
    }
  };
  QObject::connect(settle, &QTimer::timeout, window, poll_view);
  QTimer::singleShot(0, window, poll_view);
  settle->start();

  QTimer::singleShot(delay_ms,
                     window,
                     [window, path, view, delay_ms, settle, finished, grab_and_exit]() {
                       if (*finished) {
                         return;
                       }
                       settle->stop();
                       if (window->property("capture_view_ready").toBool()) {
                         grab_and_exit();
                         return;
                       }
                       *finished = true;
                       if (const QImage frame = window->grabWindow(); !frame.isNull()) {
                         (void)frame.save(path);
                       }
                       qCritical() << "SOI_SCREENSHOT: FAIL - view" << view
                                   << "was not ready within" << delay_ms << "ms";
                       QGuiApplication::exit(13);
                     });
}

} // namespace App::Bootstrap
