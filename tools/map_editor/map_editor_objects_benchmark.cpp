#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QTextStream>

#include <algorithm>
#include <cstdio>

#include "map_data.h"
#include "objects_panel.h"

// Isolate the synchronous search work on a populated Objects dock. The canvas
// benchmark measures rendering separately. The audit source counts invocations
// so map validation time cannot obscure the cost of filtering and updating rows.
auto main(int argc, char** argv) -> int {
  QApplication application(argc, argv);
  MapEditor::MapData map;
  constexpr int k_prop_count = 8000;
  for (int i = 0; i < k_prop_count; ++i) {
    MapEditor::WorldPropElement element;
    element.type = i % 2 == 0 ? QStringLiteral("rock") : QStringLiteral("tree");
    element.x = static_cast<float>(i / 100);
    element.z = static_cast<float>(i % 100);
    map.add_world_prop(element);
  }

  MapEditor::ObjectsPanel panel(&map);
  int audits = 0;
  panel.set_problem_source([&audits]() {
    ++audits;
    return QSet<MapEditor::ElementRef>{};
  });
  panel.show();
  auto* search = panel.findChild<QLineEdit*>(QStringLiteral("objectsSearch"));
  if (search == nullptr) {
    return 1;
  }
  QVector<qint64> times;
  int matches = 0;
  for (int i = 0; i < 10; ++i) {
    for (const auto* query :
         {"t", "tr", "tre", "tree", "", "r", "ro", "roc", "rock", ""}) {
      QElapsedTimer timer;
      timer.start();
      search->setText(QString::fromLatin1(query));
      times.append(timer.nsecsElapsed());
      matches += panel.shown_count();
    }
  }
  std::sort(times.begin(), times.end());
  for (auto* box : panel.findChildren<QComboBox*>()) {
    const int filter = box->findText(QStringLiteral("With problems"));
    if (filter >= 0) {
      box->setCurrentIndex(filter);
    }
  }
  for (const auto* query : {"t", "tr", "tre", "tree", ""}) {
    search->setText(QString::fromLatin1(query));
  }
  QTextStream out(stdout);
  out << "objects,queries,p50_us,p95_us,matches,audits\n"
      << k_prop_count << ',' << times.size() << ',' << times[49] / 1000.0 << ','
      << times[94] / 1000.0 << ',' << matches << ',' << audits << '\n';
  return audits == 0 ? 1 : 0;
}
