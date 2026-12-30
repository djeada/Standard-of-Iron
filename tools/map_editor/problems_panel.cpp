#include "problems_panel.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "ui/theme.h"

namespace MapEditor {

namespace {

constexpr int k_problem_role = Qt::UserRole + 1;

auto severity_colour(ProblemSeverity severity) -> QColor {
  const auto colors = Theme::toolPalette();
  switch (severity) {
  case ProblemSeverity::Error:
    return colors.danger;
  case ProblemSeverity::Info:
    return colors.muted;
  case ProblemSeverity::Warning:
    break;
  }
  return colors.warning;
}

auto location_text(const BattlefieldProblem& problem) -> QString {
  if (!problem.at.has_value()) {
    return QStringLiteral("—");
  }
  return QStringLiteral("%1, %2")
      .arg(problem.at->x(), 0, 'f', 1)
      .arg(problem.at->y(), 0, 'f', 1);
}

} // namespace

ProblemsPanel::ProblemsPanel(QWidget* parent)
    : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->setSpacing(4);

  auto* header = new QHBoxLayout;
  m_summary = new QLabel(QStringLiteral("Not checked yet."), this);
  m_summary->setObjectName(QStringLiteral("problemsSummary"));
  header->addWidget(m_summary, 1);
  m_recheck = new QPushButton(QStringLiteral("Recheck"), this);
  m_recheck->setToolTip(
      QStringLiteral("Run every check on the map as it is now, unsaved changes "
                     "included"));
  connect(m_recheck, &QPushButton::clicked, this, &ProblemsPanel::recheck_requested);
  header->addWidget(m_recheck);
  m_placement = new QPushButton(QStringLiteral("Check placement"), this);
  m_placement->setObjectName(QStringLiteral("problemsPlacement"));
  m_placement->setToolTip(QStringLiteral(
      "Run the placement audit on the map as it is now: overlaps, crowns through "
      "roofs, bodies in roads or water, broken ground and wet roads. Large maps take "
      "a while; the findings are cleared by the next edit."));
  connect(
      m_placement, &QPushButton::clicked, this, &ProblemsPanel::placement_requested);
  header->addWidget(m_placement);
  layout->addLayout(header);

  m_tree = new QTreeWidget(this);
  m_tree->setObjectName(QStringLiteral("problemsList"));
  m_tree->setRootIsDecorated(false);
  m_tree->setUniformRowHeights(true);
  m_tree->setAlternatingRowColors(true);
  m_tree->setHeaderLabels({QStringLiteral("Severity"),
                           QStringLiteral("Check"),
                           QStringLiteral("Where"),
                           QStringLiteral("Problem")});
  m_tree->header()->setStretchLastSection(true);
  m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  connect(m_tree, &QTreeWidget::itemActivated, this, &ProblemsPanel::on_item_activated);
  connect(m_tree, &QTreeWidget::itemClicked, this, &ProblemsPanel::on_item_activated);
  layout->addWidget(m_tree, 1);
}

void ProblemsPanel::set_problems(const QVector<BattlefieldProblem>& problems) {
  m_stale = false;
  if (problems == m_problems && m_tree->topLevelItemCount() == problems.size()) {
    m_summary->setText(summary());
    return;
  }
  m_problems = problems;
  // Keep the row the designer was on when the same problem is still there.
  const int previous_row = m_tree->currentIndex().row();
  m_tree->setUpdatesEnabled(false);
  m_tree->clear();
  QList<QTreeWidgetItem*> items;
  items.reserve(problems.size());
  for (qsizetype i = 0; i < problems.size(); ++i) {
    const BattlefieldProblem& problem = problems[i];
    auto* item = new QTreeWidgetItem({severity_name(problem.severity),
                                      problem.check_id,
                                      location_text(problem),
                                      problem.message});
    item->setForeground(0, severity_colour(problem.severity));
    item->setToolTip(3, problem.message);
    item->setData(0, k_problem_role, static_cast<int>(i));
    items.append(item);
  }
  m_tree->addTopLevelItems(items);
  if (previous_row >= 0 && previous_row < m_tree->topLevelItemCount()) {
    m_tree->setCurrentItem(m_tree->topLevelItem(previous_row));
  }
  m_tree->setUpdatesEnabled(true);
  m_summary->setText(summary());
}

void ProblemsPanel::set_placement_available(bool available) {
  m_placement->setVisible(available);
}

void ProblemsPanel::set_placement_running(bool running) {
  m_placement->setEnabled(!running);
  m_placement->setText(running ? QStringLiteral("Checking placement…")
                               : QStringLiteral("Check placement"));
}

void ProblemsPanel::set_stale(bool stale) {
  m_stale = stale;
  m_summary->setText(summary());
}

auto ProblemsPanel::summary() const -> QString {
  int errors = 0;
  int warnings = 0;
  int notes = 0;
  for (const auto& problem : m_problems) {
    switch (problem.severity) {
    case ProblemSeverity::Error:
      ++errors;
      break;
    case ProblemSeverity::Warning:
      ++warnings;
      break;
    case ProblemSeverity::Info:
      ++notes;
      break;
    }
  }
  QString text = m_problems.isEmpty()
                     ? QStringLiteral("No problems found.")
                     : QStringLiteral("%1 errors · %2 warnings · %3 notes")
                           .arg(errors)
                           .arg(warnings)
                           .arg(notes);
  if (m_stale) {
    text += QStringLiteral("  (rechecking…)");
  }
  return text;
}

void ProblemsPanel::on_item_activated(QTreeWidgetItem* item) {
  if (item == nullptr) {
    return;
  }
  const int index = item->data(0, k_problem_role).toInt();
  if (index >= 0 && index < m_problems.size()) {
    emit problem_activated(m_problems.at(index));
  }
}

} // namespace MapEditor
