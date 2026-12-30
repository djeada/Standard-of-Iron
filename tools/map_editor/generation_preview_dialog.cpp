#include "generation_preview_dialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonValue>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <array>
#include <utility>

#include "map_canvas.h"
#include "map_data.h"
#include "ui/theme.h"

namespace MapEditor {

namespace {

constexpr int k_object_role = Qt::UserRole + 1;

auto status_glyph(Generator::CheckStatus status) -> QString {
  switch (status) {
  case Generator::CheckStatus::Pass:
    return QStringLiteral("✓");
  case Generator::CheckStatus::Warn:
    return QStringLiteral("⚠");
  case Generator::CheckStatus::Fail:
    return QStringLiteral("✗");
  }
  return {};
}

auto status_color(Generator::CheckStatus status) -> QColor {
  const auto colors = Theme::toolPalette();
  switch (status) {
  case Generator::CheckStatus::Pass:
    return colors.good;
  case Generator::CheckStatus::Warn:
    return colors.warning;
  case Generator::CheckStatus::Fail:
    return colors.danger;
  }
  return {};
}

auto metric_text(const QJsonValue& value) -> QString {
  if (value.isDouble()) {
    const double number = value.toDouble();
    return number == static_cast<double>(static_cast<qint64>(number))
               ? QString::number(static_cast<qint64>(number))
               : QString::number(number, 'f', 2);
  }
  if (value.isBool()) {
    return value.toBool() ? QStringLiteral("yes") : QStringLiteral("no");
  }
  return value.toVariant().toString();
}

auto change_colour(ChangeKind kind) -> QColor {
  switch (kind) {
  case ChangeKind::Added:
    return {110, 200, 120};
  case ChangeKind::Removed:
    return {235, 95, 85};
  case ChangeKind::Moved:
    return {232, 168, 56};
  case ChangeKind::Changed:
    return {96, 150, 220};
  }
  return {};
}

auto make_tree(const QStringList& headers, QWidget* parent) -> QTreeWidget* {
  auto* tree = new QTreeWidget(parent);
  tree->setHeaderLabels(headers);
  tree->setRootIsDecorated(true);
  tree->setAlternatingRowColors(true);
  tree->header()->setStretchLastSection(true);
  return tree;
}

} // namespace

GenerationPreviewDialog::GenerationPreviewDialog(const QByteArray& candidate,
                                                 const Generator::Report& report,
                                                 const QString& title,
                                                 QWidget* parent,
                                                 const QByteArray& base,
                                                 const QStringList& locked_stages)
    : QDialog(parent)
    , m_report(report) {
  setWindowTitle(title);
  resize(1280, 780);

  m_candidate = new MapData(this);
  QString load_error;
  m_candidate_loaded = m_candidate->load_from_bytes(candidate, &load_error);

  auto* layout = new QVBoxLayout(this);
  auto* splitter = new QSplitter(Qt::Horizontal, this);

  if (!base.isEmpty()) {
    m_base = new MapData(this);
    if (!m_base->load_from_bytes(base) || !m_candidate_loaded) {
      delete m_base;
      m_base = nullptr;
    } else {
      m_diff = diff_maps(*m_base, *m_candidate, locked_stages);
    }
  }

  auto* view_column = new QWidget(splitter);
  auto* view_layout = new QVBoxLayout(view_column);
  view_layout->setContentsMargins(0, 0, 0, 0);
  view_layout->setSpacing(4);
  if (m_base != nullptr) {
    auto* switcher = new QHBoxLayout;
    m_view_buttons = new QButtonGroup(this);
    const std::array<std::pair<View, QString>, 3> views = {
        std::pair{View::After, QStringLiteral("After")},
        std::pair{View::Before, QStringLiteral("Before")},
        std::pair{View::Changes, QStringLiteral("Highlight changes")}};
    for (const auto& [mode, text] : views) {
      auto* button = new QToolButton(view_column);
      button->setText(text);
      button->setCheckable(true);
      button->setChecked(mode == View::After);
      m_view_buttons->addButton(button, static_cast<int>(mode));
      switcher->addWidget(button);
    }
    const auto swatch = [](ChangeKind kind) {
      return QStringLiteral("<span style='background:%1;color:%2'> ● </span>")
          .arg(Theme::backgroundDeep().name(), change_colour(kind).name());
    };
    const auto legend_text = tr("%1 added  %2 removed  %3 moved  %4 changed");
    const auto labels = legend_text.arg(swatch(ChangeKind::Added),
                                        swatch(ChangeKind::Removed),
                                        swatch(ChangeKind::Moved),
                                        swatch(ChangeKind::Changed));
    auto* legend = new QLabel(labels, view_column);
    switcher->addWidget(legend);
    switcher->addStretch(1);
    view_layout->addLayout(switcher);
    connect(m_view_buttons, &QButtonGroup::idClicked, this, [this](int id) {
      set_view(static_cast<View>(id));
    });
  }
  m_canvas = new MapCanvas(view_column);
  m_canvas->set_read_only(true);
  m_canvas->set_map_data(m_candidate);
  view_layout->addWidget(m_canvas, 1);
  splitter->addWidget(view_column);

  auto* side = new QWidget(splitter);
  auto* side_layout = new QVBoxLayout(side);
  side_layout->setContentsMargins(6, 0, 0, 0);

  m_summary = new QLabel(side);
  m_summary->setWordWrap(true);
  m_summary->setObjectName(QStringLiteral("panelIntro"));
  side_layout->addWidget(m_summary);

  auto* tabs = new QTabWidget(side);
  m_checks = make_tree({QStringLiteral(""), QStringLiteral("Check")}, tabs);
  m_checks->setColumnWidth(0, 44);
  m_stages = make_tree({QStringLiteral("Stage"),
                        QStringLiteral("Status"),
                        QStringLiteral("Time"),
                        QStringLiteral("Forced by")},
                       tabs);
  m_metrics = make_tree({QStringLiteral("Metric"), QStringLiteral("Value")}, tabs);
  m_metrics->setRootIsDecorated(false);
  tabs->addTab(m_checks, QStringLiteral("Validation"));
  tabs->addTab(m_stages, QStringLiteral("Stages"));
  tabs->addTab(m_metrics, QStringLiteral("Metrics"));
  if (m_base != nullptr) {
    m_changes = make_tree({QStringLiteral("Change"),
                           QStringLiteral("Category"),
                           QStringLiteral("Element"),
                           QStringLiteral("Stage"),
                           QStringLiteral("Where")},
                          tabs);
    tabs->insertTab(1, m_changes, QStringLiteral("Changes"));
    connect(m_changes,
            &QTreeWidget::itemActivated,
            this,
            [this](QTreeWidgetItem* item, int) {
              const QVariant at = item->data(0, k_object_role);
              if (at.isValid()) {
                m_canvas->center_on(at.toPointF());
              }
            });
  }
  side_layout->addWidget(tabs, 1);

  m_override = new QCheckBox(QStringLiteral("Developer override: accept a map that "
                                            "failed validation"),
                             side);
  m_override->setVisible(!m_report.ok);
  connect(m_override, &QCheckBox::toggled, this, [this]() { refresh_accept(); });
  side_layout->addWidget(m_override);

  splitter->addWidget(side);
  splitter->setStretchFactor(0, 3);
  splitter->setStretchFactor(1, 2);
  layout->addWidget(splitter, 1);

  auto* buttons = new QDialogButtonBox(this);
  m_accept_button =
      buttons->addButton(QStringLiteral("Accept"), QDialogButtonBox::AcceptRole);
  m_accept_button->setProperty("primary", true);
  m_accept_button->setToolTip(
      QStringLiteral("Replace the open document with this map. One undo step."));
  auto* reroll =
      buttons->addButton(QStringLiteral("Reroll"), QDialogButtonBox::ActionRole);
  reroll->setToolTip(QStringLiteral("Same settings, next seed."));
  auto* adjust =
      buttons->addButton(QStringLiteral("Adjust…"), QDialogButtonBox::ActionRole);
  adjust->setToolTip(QStringLiteral("Close the preview and change the parameters."));
  auto* cancel = buttons->addButton(QDialogButtonBox::Cancel);
  connect(m_accept_button, &QPushButton::clicked, this, [this]() {
    choose(Choice::Accept);
  });
  connect(reroll, &QPushButton::clicked, this, [this]() { choose(Choice::Reroll); });
  connect(adjust, &QPushButton::clicked, this, [this]() { choose(Choice::Adjust); });
  connect(cancel, &QPushButton::clicked, this, [this]() { choose(Choice::Cancel); });
  layout->addWidget(buttons);

  connect(m_checks,
          &QTreeWidget::itemActivated,
          this,
          [this](QTreeWidgetItem* item, int) { on_check_activated(item); });
  connect(m_checks,
          &QTreeWidget::itemClicked,
          this,
          [this](QTreeWidgetItem* item, int) { on_check_activated(item); });

  const int fails = m_report.count(Generator::CheckStatus::Fail);
  const int warns = m_report.count(Generator::CheckStatus::Warn);
  QString summary;
  if (!m_candidate_loaded) {
    summary = QStringLiteral("The candidate could not be loaded: %1").arg(load_error);
  } else if (m_report.ok) {
    summary = QStringLiteral("Generation complete. %1 check(s) passed, %2 warning(s).")
                  .arg(m_report.count(Generator::CheckStatus::Pass))
                  .arg(warns);
  } else {
    summary = QStringLiteral("Validation failed: %1 hard failure(s), %2 warning(s). "
                             "Fix the parameters or reroll.")
                  .arg(fails)
                  .arg(warns);
  }
  m_summary->setText(summary);

  populate_checks();
  populate_stages();
  populate_metrics();
  populate_changes();
  refresh_accept();
}

void GenerationPreviewDialog::set_view(View view) {
  if (m_base == nullptr) {
    return;
  }
  m_view = view;
  if (m_view_buttons != nullptr &&
      m_view_buttons->button(static_cast<int>(view)) != nullptr) {
    m_view_buttons->button(static_cast<int>(view))->setChecked(true);
  }
  // Keep the view where it is when swapping documents, so the two line up.
  const MapCanvas::ViewState kept = m_canvas->view_state();
  m_canvas->set_map_data(view == View::Before ? m_base : m_candidate);
  m_canvas->set_view_state(kept);
  QVector<MapCanvas::ProblemMarker> markers;
  if (view == View::Changes) {
    for (const ElementChange& change : m_diff.changes) {
      const auto& at =
          change.kind == ChangeKind::Removed ? change.before_at : change.after_at;
      if (at.has_value()) {
        markers.append({*at, 1, change_colour(change.kind)});
      }
    }
  }
  m_canvas->set_problem_markers(markers);
}

void GenerationPreviewDialog::populate_changes() {
  if (m_changes == nullptr) {
    return;
  }
  m_changes->clear();
  if (!m_diff.warnings.isEmpty()) {
    auto* warnings = new QTreeWidgetItem(
        m_changes,
        {QStringLiteral("⚠ %1 warning(s)").arg(m_diff.warnings.size()),
         QStringLiteral("Authored or locked content would change")});
    warnings->setForeground(0, Theme::toolPalette().danger);
    for (const QString& warning : m_diff.warnings) {
      auto* item = new QTreeWidgetItem(warnings, {QString(), warning});
      item->setForeground(1, Theme::toolPalette().danger);
      item->setFirstColumnSpanned(false);
    }
    warnings->setExpanded(true);
  }
  for (const CategoryCounts& counts : m_diff.categories) {
    if (counts.added + counts.removed + counts.moved + counts.changed == 0) {
      continue;
    }
    auto* heading = new QTreeWidgetItem(
        m_changes,
        {ElementOps::category_label(counts.category),
         QStringLiteral("%1 → %2").arg(counts.before).arg(counts.after),
         QStringLiteral("+%1  −%2  moved %3  changed %4")
             .arg(counts.added)
             .arg(counts.removed)
             .arg(counts.moved)
             .arg(counts.changed)});
    for (const ElementChange& change : m_diff.changes) {
      if (change.category != counts.category) {
        continue;
      }
      const auto& at =
          change.kind == ChangeKind::Removed ? change.before_at : change.after_at;
      auto* item = new QTreeWidgetItem(
          heading,
          {change_kind_name(change.kind),
           ElementOps::category_label(change.category),
           change.label,
           change.authored ? QStringLiteral("authored") : change.stage,
           at.has_value() ? QStringLiteral("%1, %2")
                                .arg(at->x(), 0, 'f', 1)
                                .arg(at->y(), 0, 'f', 1)
                          : QString()});
      item->setForeground(0, change_colour(change.kind));
      item->setBackground(0, Theme::backgroundDeep());
      if (at.has_value()) {
        item->setData(0, k_object_role, *at);
      }
    }
    heading->setExpanded(heading->childCount() <= 50);
  }
  if (m_diff.unchanged()) {
    new QTreeWidgetItem(m_changes,
                        {QStringLiteral("No changes"),
                         QStringLiteral("The candidate is the open document.")});
  }
  for (const QString& limitation : m_diff.limitations) {
    new QTreeWidgetItem(m_changes, {QStringLiteral("Note"), limitation});
  }
  m_summary->setText(
      m_summary->text() +
      QStringLiteral("\nAgainst the open document: %1 added, %2 removed, "
                     "%3 moved, %4 changed%5.")
          .arg(m_diff.count(ChangeKind::Added))
          .arg(m_diff.count(ChangeKind::Removed))
          .arg(m_diff.count(ChangeKind::Moved))
          .arg(m_diff.count(ChangeKind::Changed))
          .arg(m_diff.warnings.isEmpty()
                   ? QString()
                   : QStringLiteral(" — %1 warning(s), see Changes")
                         .arg(m_diff.warnings.size())));
}

auto GenerationPreviewDialog::accept_enabled() const -> bool {
  return m_accept_button->isEnabled();
}

void GenerationPreviewDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  if (!m_fitted) {
    m_fitted = true;
    QTimer::singleShot(0, m_canvas, [canvas = m_canvas]() { canvas->zoom_to_fit(); });
  }
}

void GenerationPreviewDialog::choose(Choice choice) {
  m_choice = choice;
  if (choice == Choice::Accept) {
    accept();
  } else {
    reject();
  }
}

void GenerationPreviewDialog::populate_checks() {
  for (const Generator::ReportCheck& check : m_report.checks) {
    auto* item = new QTreeWidgetItem(m_checks);
    item->setText(0, status_glyph(check.status));
    item->setForeground(0, status_color(check.status));
    item->setText(1, check.message);
    item->setToolTip(1, check.id);
    for (const Generator::ReportObject& object : check.objects) {
      auto* child = new QTreeWidgetItem(item);
      QString text = object.kind;
      if (object.index >= 0) {
        text += QStringLiteral(" #%1").arg(object.index);
      }
      if (object.has_position) {
        text += QStringLiteral(" at (%1, %2)")
                    .arg(object.x, 0, 'f', 0)
                    .arg(object.z, 0, 'f', 0);
        child->setData(1, k_object_role, QPointF(object.x, object.z));
      }
      child->setText(1, text);
    }
    if (!check.objects.isEmpty()) {
      if (const QTreeWidgetItem* first = item->child(0);
          first->data(1, k_object_role).isValid()) {
        item->setData(1, k_object_role, first->data(1, k_object_role));
      }
      item->setToolTip(1, check.id + QStringLiteral(" — click to frame it on the map"));
    }
    if (check.status != Generator::CheckStatus::Pass) {
      item->setExpanded(true);
    }
  }
  m_checks->resizeColumnToContents(0);
}

void GenerationPreviewDialog::populate_stages() {
  for (const Generator::ReportStage& stage : m_report.stages) {
    auto* item = new QTreeWidgetItem(m_stages);
    item->setText(0, stage.id);
    item->setText(1, stage.status);
    item->setText(2, QStringLiteral("%1 s").arg(stage.seconds, 0, 'f', 1));
    item->setText(3, stage.forced_by);
    if (stage.status == QLatin1String("failed")) {
      item->setForeground(1, status_color(Generator::CheckStatus::Fail));
    }
    for (const QString& note : stage.notes) {
      auto* child = new QTreeWidgetItem(item);
      child->setText(0, note);
      child->setFirstColumnSpanned(true);
    }
  }
  m_stages->resizeColumnToContents(0);
}

void GenerationPreviewDialog::populate_metrics() {
  QStringList keys = m_report.metrics.keys();
  keys.sort();
  for (const QString& key : keys) {
    auto* item = new QTreeWidgetItem(m_metrics);
    QString label = key;
    label.replace(QLatin1Char('_'), QLatin1Char(' '));
    item->setText(0, label);
    item->setText(1, metric_text(m_report.metrics.value(key)));
  }
  m_metrics->resizeColumnToContents(0);
}

void GenerationPreviewDialog::on_check_activated(QTreeWidgetItem* item) {
  if (item == nullptr) {
    return;
  }
  const QVariant position = item->data(1, k_object_role);
  if (position.isValid()) {
    m_canvas->center_on(position.toPointF());
  }
}

void GenerationPreviewDialog::refresh_accept() {
  const bool allowed = m_candidate_loaded && (m_report.ok || m_override->isChecked());
  m_accept_button->setEnabled(allowed);
}

} // namespace MapEditor
