#include <QApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QRandomGenerator>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#ifdef Q_OS_UNIX
#include <sys/resource.h>
#endif

#include "map_canvas.h"
#include "move_handle.h"

namespace {

using namespace MapEditor;

auto peak_kib() -> qint64 {
#ifdef Q_OS_UNIX
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage) == 0) {
#ifdef Q_OS_MACOS
    return usage.ru_maxrss / 1024;
#else
    return usage.ru_maxrss;
#endif
  }
#endif
  return -1;
}

void pointer(MapCanvas& canvas, QEvent::Type type, QPoint at, bool dragging = false) {
  const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
  const auto buttons =
      (type == QEvent::MouseButtonPress || dragging) ? Qt::LeftButton : Qt::NoButton;
  QMouseEvent event(type, at, canvas.mapToGlobal(at), button, buttons, Qt::NoModifier);
  QApplication::sendEvent(&canvas, &event);
}

template <typename Operation>
void measure(QTextStream& out, int samples, Operation operation) {
  QVector<qint64> times;
  times.reserve(samples);
  QElapsedTimer timer;
  for (int i = 0; i < samples; ++i) {
    timer.start();
    operation(i);
    times.append(timer.nsecsElapsed());
  }
  std::sort(times.begin(), times.end());
  out << ',' << times[(samples - 1) / 2] / 1000.0 << ','
      << times[(samples * 95 - 1) / 100] / 1000.0;
}

// Keep the original map size and geometry. Translate repeated copies a little
// so generated roads and objects overlap without being exactly coincident.
auto densify(MapData& data, int copies) -> int {
  int total = 0;
  for (int kind = 0; kind < k_element_kind_count; ++kind) {
    const int count = ElementOps::count(data, kind);
    for (int copy = 1; copy < copies; ++copy) {
      const QPointF delta((copy * 17) % 31 - 15, (copy * 7) % 29 - 14);
      for (int i = 0; i < count; ++i) {
        const auto snap = ElementOps::snapshot(data, kind, i);
        ElementOps::make_add(data, ElementOps::translated(snap, delta))->execute();
      }
    }
    total += ElementOps::count(data, kind);
  }
  return total;
}

} // namespace

int main(int argc, char** argv) {
  QApplication application(argc, argv);
  const auto args = application.arguments();
  const int copies = args.value(2, QStringLiteral("1")).toInt();
  if (args.size() < 2 || args.size() > 3 || copies < 1 || copies > 64) {
    qCritical("Usage: map_editor_benchmark map.json [copies 1..64]");
    return 2;
  }
  MapData data;
  QString error;
  if (!data.load_from_json(args.at(1), &error)) {
    qCritical("%s", qPrintable(error));
    return 2;
  }
  const int total = densify(data, copies);
  MapCanvas canvas;
  canvas.set_world_view(false);
  canvas.resize(960, 540);
  canvas.set_map_data(&data);
  canvas.show();
  canvas.set_zoom(1.0F);
  const QPointF center =
      data.uses_world_coordinates()
          ? QPointF()
          : QPointF(data.grid().width * 0.5, data.grid().height * 0.5);
  canvas.center_on(center);
  QImage image(canvas.size(), QImage::Format_ARGB32_Premultiplied);
  QElapsedTimer cold;
  cold.start();
  canvas.render(&image);
  const double first_us = cold.nsecsElapsed() / 1000.0;

  QTextStream out(stdout);
  out << "elements,copies,first_us,hover_p50_us,hover_p95_us,select_p50_us,"
         "select_p95_us,pan_p50_us,pan_p95_us,zoom_p50_us,zoom_p95_us,"
         "drag_count,drag_p50_us,drag_p95_us,peak_kib,hit_checksum,frames_sha256\n";
  out << total << ',' << copies << ',' << first_us;
  QRandomGenerator random(7);
  QVector<QPoint> probes;
  for (int i = 0; i < 500; ++i) {
    const int x = random.bounded(canvas.width());
    probes.append(QPoint(x, random.bounded(canvas.height())));
  }
  measure(out, probes.size(), [&](int i) {
    pointer(canvas, QEvent::MouseMove, probes[i]);
  });
  quint32 checksum = 0;
  measure(out, probes.size(), [&](int i) {
    pointer(canvas, QEvent::MouseButtonPress, probes[i]);
    pointer(canvas, QEvent::MouseButtonRelease, probes[i]);
    checksum = checksum * 31U + static_cast<quint32>(canvas.selected_element_type());
    checksum = checksum * 31U + static_cast<quint32>(canvas.selected_element_index());
  });
  canvas.clear_selection();
  measure(out, 32, [&](int i) {
    canvas.center_on(center + QPointF(i, i * 0.5));
    canvas.render(&image);
  });
  measure(out, 32, [&](int i) {
    canvas.set_zoom(0.7F + i * 0.025F);
    canvas.render(&image);
  });
  QCryptographicHash frames(QCryptographicHash::Sha256);
  const auto record_frame = [&] {
    frames.addData(QByteArrayView(reinterpret_cast<const char*>(image.constBits()),
                                  image.sizeInBytes()));
  };
  record_frame();
  // Move a mixed group through the viewport without committing the edit.
  QVector<ElementRef> group;
  const double unit = data.uses_world_coordinates() ? data.grid().tile_size : 1.0;
  for (int kind : {MapCanvas::LayerLinear, MapCanvas::LayerWorldProp}) {
    const int count = ElementOps::count(data, kind);
    for (int i = 0; i < count; ++i) {
      const auto at = ElementOps::position(ElementOps::snapshot(data, kind, i));
      if (at && std::abs(at->x() - center.x()) < data.grid().width * unit * 0.5 - 16 &&
          std::abs(at->y() - center.y()) < data.grid().height * unit * 0.5 - 16) {
        group.append({kind, i});
      }
    }
  }
  out << ',' << canvas.select_elements(group, true);
  if (!group.isEmpty()) {
    const QPoint handle =
        move_handle_rect(QPointF(canvas.width() / 2, canvas.height() / 2),
                         canvas.rect())
            .center()
            .toPoint();
    pointer(canvas, QEvent::MouseButtonPress, handle);
    measure(out, 32, [&](int i) {
      pointer(canvas, QEvent::MouseMove, handle + QPoint(24 + i * 4, i * 2), true);
      canvas.render(&image);
    });
    record_frame();
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&canvas, &escape);
  } else {
    out << ",-1,-1";
  }
  out << ',' << peak_kib() << ',' << checksum << ',' << frames.result().toHex() << '\n';
  return 0;
}
