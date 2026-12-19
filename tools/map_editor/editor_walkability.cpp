#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "editor_window.h"
#include "element_ops.h"
#include "map_json_keys.h"
#include "walkability_preview.h"

namespace MapEditor {

namespace {

// A camera or weather edit must not rebuild the world's collision data. Keep
// unknown fields since future map extensions can change navigation.
auto navigation_document(const MapData& map) -> QByteArray {
  using namespace MapJsonKeys;
  auto root = map.build_root_json();
  for (const char* key : {name,
                          description,
                          camera,
                          rain,
                          victory,
                          fog_zones,
                          time_of_day,
                          thumbnail,
                          wildlife}) {
    root.remove(QLatin1String(key));
  }
  return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

struct Preview {
  WalkabilityGrid grid;
  QImage light;
  QImage heavy;
};

} // namespace

// Both Test commands use this same panel. The window only owns the actions
// and resolves selection references. The canvas only owns pointer gestures.
class WalkabilityPanel : public QWidget {
public:
  WalkabilityPanel(MapData* map,
                   MapCanvas* canvas,
                   QAction* overlay,
                   QAction* inspect,
                   QWidget* parent)
      : QWidget(parent)
      , m_map(map)
      , m_canvas(canvas)
      , m_overlay(overlay)
      , m_inspect(inspect) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(4);
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto* button = new QToolButton(this);
    button->setDefaultAction(inspect);
    row->addWidget(button);
    m_class = new QComboBox(this);
    m_class->setObjectName(QStringLiteral("pathMovement"));
    m_class->setAccessibleName(QStringLiteral("Movement class"));
    m_class->addItem(QStringLiteral("Light · archers"));
    m_class->addItem(QStringLiteral("Heavy · cavalry"));
    m_class->setToolTip(QStringLiteral(
        "Light troops can enter forests. Line infantry, cavalry, elephants and siege "
        "engines use heavy routes. Both use the game's single-body clearance."));
    row->addWidget(m_class);
    auto* key = new QToolButton(this);
    key->setText(QStringLiteral("Legend"));
    const QString legend = QStringLiteral(
        "Green · open ground\nGold · bridge deck and approaches\n"
        "Mint · ford\nCyan · hill entrance\nBlue · impassable water\n"
        "Red · steep or blocked ground, including forests for heavy troops\n"
        "Purple · structure or gate\nPink · solid prop\nOrange · single lane\n"
        "White ring · spawn clearance for generated props\n"
        "Red slash · blocked spawn or fewer than two exits\n\n"
        "Static ground routes include initial gate positions. Formation width, "
        "traffic, wall walkers, moving gates and spawn relocation require a playtest.");
    key->setToolTip(legend);
    connect(key, &QToolButton::clicked, this, [this, legend]() {
      QMessageBox::information(this, QStringLiteral("Walkability"), legend);
    });
    row->addWidget(key);
    row->addStretch();
    auto* close = new QToolButton(this);
    close->setText(QStringLiteral("Close"));
    connect(close, &QToolButton::clicked, overlay, &QAction::toggle);
    row->addWidget(close);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("pathStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto* limits = new QLabel(QStringLiteral("Static ground routes only. Playtest "
                                             "traffic, formations and gate changes."),
                              this);
    limits->setObjectName(QStringLiteral("panelHint"));
    limits->setWordWrap(true);
    layout->addWidget(limits);
    hide();

    // The pathfinder caches search buffers per worker and grid. Reuse a
    // single worker across clicks and retire it after a short idle period.
    m_queries.setMaxThreadCount(1);
    m_queries.setExpiryTimeout(5000);
    m_delay.setSingleShot(true);
    m_delay.setInterval(450);
    connect(&m_delay, &QTimer::timeout, this, &WalkabilityPanel::refresh);
    connect(map, &MapData::data_changed, this, [this]() {
      if (!m_overlay->isChecked()) {
        return;
      }
      ++m_revision;
      m_stale = true;
      clear_canvas();
      m_status->setText(QStringLiteral("Map changed. Waiting to update paths…"));
      m_delay.start();
    });
    connect(overlay, &QAction::toggled, this, [this](bool on) {
      setVisible(on);
      if (on) {
        refresh();
      } else {
        ++m_revision;
        m_delay.stop();
        m_inspect->setChecked(false);
        clear_canvas();
        m_document.clear();
        m_preview = {};
        m_stale = true;
      }
    });
    connect(inspect, &QAction::toggled, this, [this](bool on) {
      if (on) {
        m_overlay->setChecked(true);
      }
      m_canvas->set_inspecting_path(on);
      m_canvas->setFocus();
      m_ends.clear();
      update_route();
    });
    connect(canvas, &MapCanvas::path_inspection_cancelled, this, [inspect]() {
      inspect->setChecked(false);
    });
    connect(canvas, &MapCanvas::path_point_requested, this, [this](QPointF at) {
      if (m_stale || !m_preview.grid.loaded) {
        return;
      }
      auto const cell = m_preview.grid.cell_of(at);
      if (!m_preview.grid.in_bounds(cell)) {
        m_status->setText(QStringLiteral("Choose a point inside the map."));
        return;
      }
      if (m_ends.size() == 2) {
        m_ends.clear();
      }
      m_ends.append(m_preview.grid.centre_of(cell));
      update_route();
    });
    connect(m_class,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            &WalkabilityPanel::show_preview);
  }

  void check_selection(QVector<QPointF> ends) {
    m_inspect->setChecked(false);
    m_overlay->setChecked(true);
    m_ends = std::move(ends);
    update_route();
  }

private:
  void cancel_route() {
    ++m_query;
    m_queries.clear();
  }

  void clear_canvas() {
    cancel_route();
    m_ends.clear();
    m_canvas->set_overlay_image({}, {});
    m_canvas->set_route_preview({}, false);
  }

  void refresh() {
    m_status->setText(QStringLiteral("Building the game's navigation grid…"));
    if (m_running) {
      return;
    }
    const auto document = navigation_document(*m_map);
    if (document == m_document) {
      m_stale = false;
      show_preview();
      return;
    }
    m_running = true;
    const auto revision = m_revision;
    const QPointer<WalkabilityPanel> guard(this);
    QThreadPool::globalInstance()->start([guard, document, revision]() {
      Preview preview;
      preview.grid = build_walkability(document);
      preview.light = walkability_image(preview.grid, MovementClass::Light);
      preview.heavy = walkability_image(preview.grid, MovementClass::Heavy);
      QMetaObject::invokeMethod(
          qApp,
          [guard, document, revision, preview = std::move(preview)]() mutable {
            if (!guard) {
              return;
            }
            guard->m_running = false;
            if (guard->m_revision == revision) {
              guard->m_document = document;
              guard->m_preview = std::move(preview);
              guard->m_stale = false;
              guard->show_preview();
            } else if (guard->m_overlay->isChecked() && !guard->m_delay.isActive()) {
              guard->refresh();
            }
          },
          Qt::QueuedConnection);
    });
  }

  auto movement() const -> MovementClass {
    return m_class->currentIndex() == 0 ? MovementClass::Light : MovementClass::Heavy;
  }

  void show_preview() {
    if (m_stale) {
      return;
    }
    const auto& grid = m_preview.grid;
    if (!grid.loaded) {
      m_status->setText(QStringLiteral("Preview unavailable. %1").arg(grid.error));
      return;
    }
    m_canvas->set_overlay_image(movement() == MovementClass::Light ? m_preview.light
                                                                   : m_preview.heavy,
                                grid.document_rect(),
                                grid.spawns);
    update_route();
  }

  void update_route() {
    cancel_route();
    const auto& grid = m_preview.grid;
    if (m_stale || !grid.loaded) {
      return;
    }
    if (m_ends.size() == 2) {
      m_canvas->set_route_preview({m_ends.first()}, true);
      m_status->setText(QStringLiteral("Checking the route…"));
      const QPointer<WalkabilityPanel> guard(this);
      m_queries.start(
          [guard, grid, query = m_query, ends = m_ends, mode = movement()]() {
            const auto route = check_route(grid, ends[0], ends[1], mode);
            QMetaObject::invokeMethod(
                qApp,
                [guard, query, route]() {
                  if (!guard || guard->m_query != query) {
                    return;
                  }
                  guard->m_canvas->set_route_preview(
                      route.reachable ? route.route : guard->m_ends, route.reachable);
                  guard->m_status->setText(route.explanation);
                },
                Qt::QueuedConnection);
          });
      return;
    }
    m_canvas->set_route_preview(m_ends, true);
    if (m_inspect->isChecked()) {
      m_status->setText(
          m_ends.isEmpty()
              ? QStringLiteral("Click the start. Esc exits inspection.")
              : QStringLiteral("Click the destination. Esc exits inspection."));
    } else {
      const auto risks =
          std::count_if(grid.spawns.begin(),
                        grid.spawns.end(),
                        [](const SpawnFootprint& spawn) { return spawn.at_risk(); });
      m_status->setText(
          QStringLiteral(
              "%1 of %2 ground spawns have limited exits or blocked footing.")
              .arg(risks)
              .arg(grid.spawns.size()));
    }
  }

  MapData* m_map;
  MapCanvas* m_canvas;
  QAction* m_overlay;
  QAction* m_inspect;
  QComboBox* m_class;
  QLabel* m_status;
  QTimer m_delay;
  quint64 m_revision = 0;
  bool m_running = false;
  bool m_stale = true;
  QByteArray m_document;
  Preview m_preview;
  QVector<QPointF> m_ends;
  quint64 m_query = 0;
  QThreadPool m_queries;
};

auto EditorWindow::build_walkability_panel(QWidget* parent) -> QWidget* {
  m_walkability_action = new QAction(QStringLiteral("&Walkability Overlay"), this);
  m_walkability_action->setCheckable(true);
  m_walkability_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+W")));
  m_walkability_action->setToolTip(
      QStringLiteral("Show crossings, blocked cells, single lanes and risky spawns"));
  m_inspect_path_action = new QAction(QStringLiteral("&Inspect Path"), this);
  m_inspect_path_action->setObjectName(QStringLiteral("inspectPath"));
  m_inspect_path_action->setCheckable(true);
  m_inspect_path_action->setToolTip(QStringLiteral(
      "Click two points to preview the game's route for light or heavy troops"));
  connect(m_walkability_action, &QAction::toggled, this, [this](bool on) {
    if (on && m_workspace == Workspace::Campaign) {
      set_workspace(m_mission_mode ? Workspace::Mission : Workspace::Battlefield);
    }
  });
  m_walkability_panel = new WalkabilityPanel(
      m_map_data, m_canvas, m_walkability_action, m_inspect_path_action, parent);
  return m_walkability_panel;
}

void EditorWindow::check_route_between_selection() {
  QVector<QPointF> ends;
  for (const ElementRef& ref : m_canvas->selection()) {
    if (const auto at = ElementOps::position(ElementOps::snapshot(*m_map_data, ref))) {
      ends.append(*at);
    }
    if (ends.size() == 2) {
      m_walkability_panel->check_selection(std::move(ends));
      return;
    }
  }
  QMessageBox::information(
      this,
      QStringLiteral("Check Route"),
      QStringLiteral("Select two elements with Shift+click or use Test → Inspect Path "
                     "to check any two cells."));
}

} // namespace MapEditor
