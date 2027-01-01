#include <QDockWidget>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "ui/theme.h"
#include "world_document.h"

namespace MapEditor {

namespace S = Game::Strategic;

using CampaignUi::k_id_role;
using CampaignUi::title_case;

void CampaignWorkspace::build_problems() {
  auto* dock = new QDockWidget(QStringLiteral("Problems"), this);
  dock->setObjectName(QStringLiteral("campaign_problems"));
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  auto* body = new QWidget(dock);
  auto* layout = new QVBoxLayout(body);
  layout->setContentsMargins(6, 4, 6, 4);
  auto* row = new QHBoxLayout();
  m_issue_summary = new QLabel(body);
  row->addWidget(m_issue_summary, 1);
  const auto filter = [&](const QString& text) {
    auto* button = new QToolButton(body);
    button->setText(text);
    button->setCheckable(true);
    button->setChecked(true);
    button->setAutoRaise(true);
    connect(button, &QToolButton::toggled, this, [this]() { refresh_problems(); });
    row->addWidget(button);
    return button;
  };
  m_show_errors = filter(QStringLiteral("Errors"));
  m_show_warnings = filter(QStringLiteral("Warnings"));
  m_show_notes = filter(QStringLiteral("Notes"));
  layout->addLayout(row);
  m_issues = new QTreeWidget(body);
  m_issues->setColumnCount(3);
  m_issues->setHeaderLabels(
      {QStringLiteral("Check"), QStringLiteral("Where"), QStringLiteral("Problem")});
  m_issues->setRootIsDecorated(false);
  m_issues->setAlternatingRowColors(true);
  m_issues->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  const auto jump = [this](QTreeWidgetItem* item) {
    const QString id = item->data(0, k_id_role).toString();
    if (m_document->definition().kind_of(id) == S::EntityKind::Event) {
      set_timeline(id);
    } else if (!id.isEmpty()) {
      select_entity(id);
    }
  };
  connect(m_issues, &QTreeWidget::itemClicked, this, jump);
  connect(m_issues, &QTreeWidget::itemActivated, this, jump);
  layout->addWidget(m_issues, 1);
  dock->setWidget(body);
  addDockWidget(Qt::BottomDockWidgetArea, dock);
  tabifyDockWidget(findChild<QDockWidget*>(QStringLiteral("campaign_timeline")), dock);
  findChild<QDockWidget*>(QStringLiteral("campaign_timeline"))->raise();
}

void CampaignWorkspace::refresh_problems() {
  const auto& report = m_document->report();
  m_issues->clear();
  const auto colors = Theme::toolPalette();
  for (const auto& issue : report.issues) {
    const bool visible =
        (issue.severity == S::Severity::Error && m_show_errors->isChecked()) ||
        (issue.severity == S::Severity::Warning && m_show_warnings->isChecked()) ||
        (issue.severity == S::Severity::Info && m_show_notes->isChecked());
    if (!visible) {
      continue;
    }
    auto* item = new QTreeWidgetItem(m_issues);
    item->setText(0,
                  QStringLiteral("%1  %2").arg(
                      issue.severity == S::Severity::Error     ? QStringLiteral("✖")
                      : issue.severity == S::Severity::Warning ? QStringLiteral("⚠")
                                                               : QStringLiteral("ℹ"),
                      title_case(issue.code)));
    item->setText(1, m_document->definition().display_name(issue.entity));
    item->setText(2, issue.message);
    const QString help = S::validation_code_help(issue.code);
    item->setToolTip(2, help.isEmpty() ? issue.message : help);
    item->setForeground(0,
                        issue.severity == S::Severity::Error     ? colors.danger
                        : issue.severity == S::Severity::Warning ? colors.warning
                                                                 : colors.muted);
    item->setData(0, k_id_role, issue.entity);
  }
  m_issues->resizeColumnToContents(0);
  m_issues->resizeColumnToContents(1);
  int notes = 0;
  for (const auto& issue : report.issues) {
    notes += issue.severity == S::Severity::Info ? 1 : 0;
  }
  m_show_errors->setText(QStringLiteral("✖ %1").arg(report.errors()));
  m_show_warnings->setText(QStringLiteral("⚠ %1").arg(report.warnings()));
  m_show_notes->setText(QStringLiteral("ℹ %1").arg(notes));
  m_issue_summary->setText(
      report.errors() == 0 && report.warnings() == 0
          ? QStringLiteral("<span style='color:%1'>✔ Every check passes.</span>")
                .arg(colors.good.name())
          : QStringLiteral("Click a problem to find it on the map."));
  if (auto* dock = findChild<QDockWidget*>(QStringLiteral("campaign_problems"))) {
    dock->setWindowTitle(
        report.errors() + report.warnings() == 0
            ? QStringLiteral("Problems")
            : QStringLiteral("Problems (%1)").arg(report.errors() + report.warnings()));
  }
}

} // namespace MapEditor
