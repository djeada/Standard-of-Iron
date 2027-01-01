#include <QAction>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QSplitter>
#include <QTextBrowser>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "game/strategic/strategic_events.h"
#include "ui/theme.h"
#include "world_document.h"

namespace MapEditor {

namespace S = Game::Strategic;

using CampaignUi::make_browser;

class ChronologyStrip : public QWidget {
public:
  explicit ChronologyStrip(WorldDocument* document, QWidget* parent = nullptr)
      : QWidget(parent)
      , m_document(document) {
    setMinimumHeight(Theme::scaled(68));
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto colors = Theme::toolPalette();
    painter.fillRect(rect(), colors.paper);
    const auto& events = m_document->definition().events;
    m_hits.clear();
    if (events.isEmpty()) {
      return;
    }
    QFont font = painter.font();
    font.setPixelSize(std::max(13, Theme::scaled(13)));
    painter.setFont(font);
    const int label_height = painter.fontMetrics().height();
    const int label_width =
        painter.fontMetrics().horizontalAdvance(QStringLiteral("0000 BC"));
    const double left = label_width * 0.5;
    const double right = std::max(left, width() - left);
    const double axis = height() - label_height - 9.0;
    const int slot_count = static_cast<int>(events.size()) + 1;
    const auto x_of = [&](int slot) {
      return left + ((right - left) * slot / (slot_count - 1.0));
    };
    painter.setPen(QPen(colors.muted, 2.0));
    painter.drawLine(QPointF(left, axis), QPointF(right, axis));
    const int current = m_document->timeline_index();
    painter.setPen(QPen(colors.pigment, 3.0));
    painter.drawLine(QPointF(left, axis), QPointF(x_of(current), axis));
    int last_year = 0;
    double last_label_x = -1e9;
    for (int slot = 0; slot < slot_count; ++slot) {
      const double x = x_of(slot);
      const auto* event = slot == 0 ? nullptr : &events[slot - 1];
      const int year = event != nullptr ? event->year : events.first().year;
      if (slot == 0 || year != last_year) {
        painter.setPen(QPen(colors.muted, 1.0));
        painter.drawLine(QPointF(x, axis + 3), QPointF(x, axis + 7));
        if (x - last_label_x >= label_width) {
          painter.setPen(colors.muted);
          painter.drawText(QRectF(x - left, axis + 7, label_width, label_height),
                           Qt::AlignCenter,
                           S::format_year(year));
          last_label_x = x;
        }
        last_year = year;
      }
      const bool mission = event != nullptr && !event->mission.isEmpty();
      const bool applied = slot <= current;
      const bool is_current = slot == current;
      const double r = is_current ? 7.0 : mission ? 5.5 : 3.8;
      const QColor fill =
          applied ? (mission ? colors.pigment : colors.ink) : colors.paper;
      if (is_current) {
        painter.setPen(QPen(colors.pigment, 2.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(x, axis), r + 3.5, r + 3.5);
      }
      painter.setPen(QPen(mission ? colors.rubric : colors.ink, 1.0));
      painter.setBrush(fill);
      painter.drawEllipse(QPointF(x, axis), r, r);
      m_hits.append(QRectF(x - 7, axis - 10, 14, 20));
    }
    const auto* event = m_document->current_event();
    font.setPixelSize(std::max(13, Theme::scaled(14)));
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(colors.ink);
    painter.drawText(
        QRectF(left, 2, right - left, painter.fontMetrics().height()),
        Qt::AlignLeft | Qt::AlignVCenter,
        event != nullptr
            ? QStringLiteral("%1  —  %2").arg(event->date_label(), event->name)
            : QStringLiteral("%1  —  opening situation")
                  .arg(m_document->definition().start_label));
  }

  void mousePressEvent(QMouseEvent* event) override {
    const int slot = slot_at(event->position());
    if (slot >= 0) {
      m_document->set_timeline_index(slot);
    }
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    const int slot = slot_at(event->position());
    const auto& events = m_document->definition().events;
    if (slot > 0 && slot <= events.size()) {
      const auto& e = events[slot - 1];
      QToolTip::showText(
          event->globalPosition().toPoint(),
          QStringLiteral("<b>%1</b><br>%2%3")
              .arg(e.name.toHtmlEscaped(),
                   e.date_label(),
                   e.mission.isEmpty()
                       ? QString()
                       : QStringLiteral("<br>mission: %1").arg(e.mission)),
          this);
    } else {
      QToolTip::hideText();
    }
  }

private:
  [[nodiscard]] auto slot_at(QPointF p) const -> int {
    int best = -1;
    double best_d = 1e9;
    for (int i = 0; i < m_hits.size(); ++i) {
      const double d = std::abs(m_hits[i].center().x() - p.x());
      if (d < best_d &&
          d <= std::max(7.0,
                        m_hits.size() > 1
                            ? (m_hits[1].center().x() - m_hits[0].center().x()) * 0.5
                            : 7.0)) {
        best_d = d;
        best = i;
      }
    }
    return best;
  }

  WorldDocument* m_document;
  QVector<QRectF> m_hits;
};

void CampaignWorkspace::build_timeline() {
  auto* dock = new QDockWidget(QStringLiteral("Timeline"), this);
  dock->setObjectName(QStringLiteral("campaign_timeline"));
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  auto* body = new QWidget(dock);
  auto* layout = new QVBoxLayout(body);
  layout->setContentsMargins(6, 4, 6, 4);
  layout->setSpacing(4);
  auto* row = new QHBoxLayout();
  const auto nav = [&](const QString& text,
                       const QString& tip,
                       const QString& key,
                       const std::function<void()>& step) {
    auto* button = new QToolButton(body);
    button->setText(text);
    button->setToolTip(QStringLiteral("%1 (%2)").arg(tip, key));
    button->setAutoRaise(true);
    if (!key.isEmpty()) {
      auto* action = new QAction(this);
      action->setShortcut(QKeySequence(key));
      action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
      connect(action, &QAction::triggered, this, step);
      addAction(action);
    }
    connect(button, &QToolButton::clicked, this, step);
    row->addWidget(button);
  };
  nav(QStringLiteral("⏮"),
      QStringLiteral("Opening situation"),
      QStringLiteral("Ctrl+["),
      [this]() { m_document->set_timeline_index(0); });
  nav(QStringLiteral("◀"),
      QStringLiteral("Previous event"),
      QStringLiteral("["),
      [this]() { m_document->set_timeline_index(m_document->timeline_index() - 1); });
  m_strip = new ChronologyStrip(m_document, body);
  row->addWidget(m_strip, 1);
  nav(QStringLiteral("▶"), QStringLiteral("Next event"), QStringLiteral("]"), [this]() {
    m_document->set_timeline_index(m_document->timeline_index() + 1);
  });
  nav(QStringLiteral("⏭"),
      QStringLiteral("End of the war"),
      QStringLiteral("Ctrl+]"),
      [this]() {
        m_document->set_timeline_index(
            static_cast<int>(m_document->definition().events.size()));
      });
  layout->addLayout(row);
  auto* split = new QSplitter(Qt::Horizontal, body);
  m_event_list = new QListWidget(split);
  m_event_list->setFrameShape(QFrame::NoFrame);
  m_event_detail = make_browser(split);
  connect(m_event_detail,
          &QTextBrowser::anchorClicked,
          this,
          &CampaignWorkspace::handle_link);
  split->addWidget(m_event_list);
  split->addWidget(m_event_detail);
  split->setStretchFactor(0, 2);
  split->setStretchFactor(1, 3);
  layout->addWidget(split, 1);
  body->setMinimumHeight(200);
  connect(m_event_list, &QListWidget::currentRowChanged, this, [this](int index) {
    if (!m_rebuilding && index >= 0) {
      m_document->set_timeline_index(index);
    }
  });
  dock->setWidget(body);
  addDockWidget(Qt::BottomDockWidgetArea, dock);
  resizeDocks({dock}, {210}, Qt::Vertical);
}

void CampaignWorkspace::refresh_timeline() {
  m_rebuilding = true;
  const auto& def = m_document->definition();
  if (m_event_list->count() != def.events.size() + 1) {
    m_event_list->clear();
    m_event_list->addItem(
        QStringLiteral("%1 — opening situation").arg(def.start_label));
    for (const auto& event : def.events) {
      auto* item = new QListWidgetItem(
          QStringLiteral("%1 — %2").arg(event.date_label(), event.name));
      if (!event.mission.isEmpty()) {
        item->setForeground(Theme::toolPalette().rubric);
        item->setToolTip(QStringLiteral("Mission %1").arg(event.mission));
      }
      m_event_list->addItem(item);
    }
  }
  m_event_list->setCurrentRow(m_document->timeline_index());
  m_event_list->scrollToItem(m_event_list->currentItem(),
                             QAbstractItemView::PositionAtCenter);
  m_rebuilding = false;
  m_strip->update();
  QString html;
  if (const auto* event = m_document->current_event()) {
    html += QStringLiteral("<h2>%1</h2><div class='dim'>%2%3</div><p>%4</p>")
                .arg(event->name.toHtmlEscaped(),
                     event->date_label(),
                     event->mission.isEmpty()
                         ? QString()
                         : QStringLiteral(" · mission <a href='open:%1'>%2</a>")
                               .arg(def.site_for_mission(event->mission) != nullptr
                                        ? def.site_for_mission(event->mission)->id
                                        : QString(),
                                    event->mission),
                     event->summary.toHtmlEscaped());
    const auto changes =
        S::diff_states(def, m_document->previous_state(), m_document->state());
    html += QStringLiteral("<h4>Changes</h4><table>");
    for (const auto& change : changes) {
      const bool entity = def.kind_of(change.entity) != S::EntityKind::None;
      html += QStringLiteral("<tr><td>%1</td><td class='dim'>%2</td><td "
                             "class='dim'>%3</td><td>→ <b>%4</b></td></tr>")
                  .arg(entity ? link(change.entity) : change.entity.toHtmlEscaped(),
                       change.field,
                       (change.before.isEmpty() ? QStringLiteral("–")
                                                : def.display_name(change.before))
                           .toHtmlEscaped(),
                       (change.after.isEmpty() ? QStringLiteral("–")
                                               : def.display_name(change.after))
                           .toHtmlEscaped());
    }
    html += QStringLiteral("</table>");
  } else {
    html = QStringLiteral(
               "<h2>%1</h2><p class='dim'>The opening situation. Step through the war "
               "with [ and ], or click the timeline. Each event is applied to the "
               "world deterministically; what it changes is listed here.</p>")
               .arg(def.start_label.toHtmlEscaped());
  }
  m_event_detail->setHtml(html);
}

} // namespace MapEditor
