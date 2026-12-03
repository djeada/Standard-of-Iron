// EditorWindow's walkability preview (#1652): the overlay toggle, its
// debounced recompute and the route check between two selected elements. The
// cells come from the game's own TerrainService (walkability_preview).

#include <QAction>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QTimer>

#include "editor_window.h"
#include "element_ops.h"
#include "walkability_preview.h"

namespace MapEditor {

namespace {

// Rebuilding the game terrain for a large map takes a while; wait for the
// edits to settle.
constexpr int k_walkability_delay_ms = 1200;

} // namespace

void EditorWindow::setup_walkability() {
  m_walkability_action = new QAction(QStringLiteral("&Walkability Overlay"), this);
  m_walkability_action->setCheckable(true);
  m_walkability_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+W")));
  m_walkability_action->setToolTip(QStringLiteral(
      "Colour every cell as the game sees it: open ground, bridge or ford "
      "crossings, hill entrances, water and blocked ground"));
  connect(m_walkability_action, &QAction::toggled, this, [this](bool on) {
    if (on) {
      refresh_walkability();
    } else {
      m_walkability_timer->stop();
      m_canvas->set_overlay_image({}, {});
      m_canvas->set_route_preview({}, false);
    }
  });
  m_walkability_timer = new QTimer(this);
  m_walkability_timer->setSingleShot(true);
  m_walkability_timer->setInterval(k_walkability_delay_ms);
  connect(
      m_walkability_timer, &QTimer::timeout, this, &EditorWindow::refresh_walkability);
  connect(m_map_data, &MapData::data_changed, this, [this]() {
    m_walkability_stale = true;
    if (m_walkability_action->isChecked()) {
      m_walkability_timer->start();
    }
  });
}

void EditorWindow::refresh_walkability() {
  m_walkability_timer->stop();
  QElapsedTimer clock;
  clock.start();
  show_action_feedback(QStringLiteral("Walkability: rebuilding the game terrain…"));
  m_walkability = std::make_unique<WalkabilityGrid>(build_walkability(*m_map_data));
  m_walkability_stale = false;
  if (!m_walkability->loaded) {
    m_canvas->set_overlay_image({}, {});
    show_action_feedback(
        QStringLiteral("Walkability: the game would refuse this map: %1")
            .arg(m_walkability->error),
        false);
    return;
  }
  if (m_walkability_action->isChecked()) {
    m_canvas->set_overlay_image(walkability_image(*m_walkability),
                                m_walkability->document_rect());
  }
  show_action_feedback(
      QStringLiteral("Walkability updated in %1 ms: green open, yellow crossings, cyan "
                     "hill entrances, blue water, red blocked. Buildings and runtime "
                     "props are not included.")
          .arg(clock.elapsed()));
}

void EditorWindow::check_route_between_selection() {
  const QVector<ElementRef> selected = m_canvas->selection();
  QVector<QPointF> ends;
  for (const ElementRef& ref : selected) {
    if (const auto at = ElementOps::position(ElementOps::snapshot(*m_map_data, ref))) {
      ends.append(*at);
    }
    if (ends.size() == 2) {
      break;
    }
  }
  if (ends.size() < 2) {
    QMessageBox::information(
        this,
        QStringLiteral("Check Route"),
        QStringLiteral("Select two elements first, for example a spawn and an "
                       "objective (Ctrl+click adds to the selection). The route is "
                       "checked from the first to the second."));
    return;
  }
  if (!m_walkability || m_walkability_stale) {
    refresh_walkability();
  }
  const RouteCheck route = check_route(*m_walkability, ends[0], ends[1]);
  m_canvas->set_route_preview(route.reachable ? route.route
                                              : QVector<QPointF>{ends[0], ends[1]},
                              route.reachable);
  show_action_feedback(route.explanation, route.reachable);
  if (!route.reachable) {
    QMessageBox::warning(this, QStringLiteral("Check Route"), route.explanation);
  }
}

} // namespace MapEditor
