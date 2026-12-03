#include "objects_panel.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSet>
#include <QShowEvent>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cstdint>
#include <map>
#include <set>
#include <utility>

#include "map_data.h"

namespace MapEditor {

namespace {

constexpr int k_rebuild_delay_ms = 250;
constexpr int k_kind_role = Qt::UserRole + 1;
constexpr int k_index_role = Qt::UserRole + 2;
// Owner choice values: any owner, then neutral (0) and players.
constexpr int k_any_owner = -2;

enum ProvenanceChoice : std::uint8_t {
  AnyProvenance,
  GeneratedOnly,
  AuthoredOnly,
  WithProblems,
};

auto owner_text(int player_id) -> QString {
  if (player_id < 0) {
    return {};
  }
  return player_id == 0 ? QStringLiteral("neutral")
                        : QStringLiteral("Player %1").arg(player_id);
}

auto where_text(const std::optional<QPointF>& at) -> QString {
  return at.has_value()
             ? QStringLiteral("%1, %2").arg(at->x(), 0, 'f', 1).arg(at->y(), 0, 'f', 1)
             : QString();
}

} // namespace

ObjectsPanel::ObjectsPanel(MapData* map, QWidget* parent)
    : QWidget(parent)
    , m_map(map) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->setSpacing(4);

  m_search = new QLineEdit(this);
  m_search->setObjectName(QStringLiteral("objectsSearch"));
  m_search->setPlaceholderText(
      QStringLiteral("Search: type, name, id, nation, \"player 2\", \"generated\"…"));
  m_search->setClearButtonEnabled(true);
  layout->addWidget(m_search);

  auto* filters = new QGridLayout;
  filters->setHorizontalSpacing(4);
  m_kind = new QComboBox(this);
  m_kind->addItem(QStringLiteral("All categories"), -1);
  for (int kind = 0; kind < k_element_kind_count; ++kind) {
    m_kind->addItem(ElementOps::category_label(kind), kind);
  }
  m_owner = new QComboBox(this);
  m_nation = new QComboBox(this);
  m_provenance = new QComboBox(this);
  m_provenance->addItem(QStringLiteral("Generated and authored"), AnyProvenance);
  m_provenance->addItem(QStringLiteral("Generated only"), GeneratedOnly);
  m_provenance->addItem(QStringLiteral("Authored only"), AuthoredOnly);
  m_provenance->addItem(QStringLiteral("With problems"), WithProblems);
  filters->addWidget(m_kind, 0, 0);
  filters->addWidget(m_owner, 0, 1);
  filters->addWidget(m_nation, 1, 0);
  filters->addWidget(m_provenance, 1, 1);
  layout->addLayout(filters);

  m_count = new QLabel(this);
  m_count->setObjectName(QStringLiteral("objectsCount"));
  layout->addWidget(m_count);

  m_tree = new QTreeWidget(this);
  m_tree->setObjectName(QStringLiteral("objectsTree"));
  m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
  m_tree->setUniformRowHeights(true);
  m_tree->setHeaderLabels({QStringLiteral("Name"),
                           QStringLiteral("Type"),
                           QStringLiteral("Owner"),
                           QStringLiteral("Where"),
                           QStringLiteral("Stage")});
  m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  m_tree->header()->setStretchLastSection(true);
  layout->addWidget(m_tree, 1);

  m_rebuild_timer = new QTimer(this);
  m_rebuild_timer->setSingleShot(true);
  m_rebuild_timer->setInterval(k_rebuild_delay_ms);
  connect(m_rebuild_timer, &QTimer::timeout, this, &ObjectsPanel::rebuild);

  connect(m_search, &QLineEdit::textChanged, this, &ObjectsPanel::populate);
  for (QComboBox* box : {m_kind, m_owner, m_nation, m_provenance}) {
    connect(box, &QComboBox::currentIndexChanged, this, [this]() {
      if (!m_populating) {
        populate();
      }
    });
  }
  connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this]() {
    if (!m_populating) {
      emit_selection(false);
    }
  });
  connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem*, int) {
    emit_selection(true);
  });

  if (m_map != nullptr) {
    connect(m_map, &MapData::data_changed, this, &ObjectsPanel::schedule_rebuild);
  }
  refill_owner_choices();
}

void ObjectsPanel::set_problem_source(std::function<QSet<ElementRef>()> source) {
  m_problem_source = std::move(source);
}

void ObjectsPanel::set_layer_visibility(std::function<bool(int)> visible) {
  m_layer_visible = std::move(visible);
}

void ObjectsPanel::schedule_rebuild() {
  m_dirty = true;
  if (isVisible()) {
    m_rebuild_timer->start();
  }
}

void ObjectsPanel::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  if (m_dirty) {
    rebuild();
  }
}

void ObjectsPanel::focus_search() {
  m_search->setFocus();
  m_search->selectAll();
}

void ObjectsPanel::rebuild() {
  m_rebuild_timer->stop();
  m_dirty = false;
  m_entries = m_map != nullptr ? index_objects(*m_map) : QVector<ObjectEntry>{};
  refill_owner_choices();
  populate();
}

void ObjectsPanel::refill_owner_choices() {
  std::set<int> players;
  std::set<QString> nations;
  for (const ObjectEntry& entry : std::as_const(m_entries)) {
    if (entry.player_id >= 0) {
      players.insert(entry.player_id);
    }
    if (!entry.nation.isEmpty()) {
      nations.insert(entry.nation);
    }
  }
  const QVariant owner = m_owner->currentData();
  const QString nation = m_nation->currentData().toString();
  m_populating = true;
  m_owner->clear();
  m_owner->addItem(QStringLiteral("Any owner"), k_any_owner);
  for (const int player : players) {
    m_owner->addItem(owner_text(player), player);
  }
  m_owner->setCurrentIndex(std::max(0, m_owner->findData(owner)));
  m_nation->clear();
  m_nation->addItem(QStringLiteral("Any nation"), QString());
  for (const QString& name : nations) {
    m_nation->addItem(name, name);
  }
  m_nation->setCurrentIndex(std::max(0, m_nation->findData(nation)));
  m_populating = false;
}

auto ObjectsPanel::current_filter() const -> ObjectFilter {
  ObjectFilter filter;
  filter.text = m_search->text();
  filter.kind = m_kind->currentData().toInt();
  const int owner = m_owner->currentData().toInt();
  if (owner != k_any_owner) {
    filter.player = owner;
  }
  filter.nation = m_nation->currentData().toString();
  switch (m_provenance->currentData().toInt()) {
  case GeneratedOnly:
    filter.provenance = Provenance::Generated;
    break;
  case AuthoredOnly:
    filter.provenance = Provenance::Authored;
    break;
  case WithProblems:
    filter.only = m_problem_source ? m_problem_source() : QSet<ElementRef>{};
    break;
  default:
    break;
  }
  return filter;
}

void ObjectsPanel::populate() {
  if (m_dirty && isVisible()) {
    rebuild();
    return;
  }
  QSet<ElementRef> selected;
  for (const QTreeWidgetItem* item : m_tree->selectedItems()) {
    if (item->data(0, k_index_role).isValid()) {
      selected.insert({item->data(0, k_kind_role).toInt(), item->data(0, k_index_role).toInt()});
    }
  }

  const QVector<ObjectEntry> shown = filter_objects(m_entries, current_filter());
  m_shown = static_cast<int>(shown.size());
  m_populating = true;
  m_tree->setUpdatesEnabled(false);
  m_tree->clear();
  std::map<int, QTreeWidgetItem*> groups;
  std::map<int, int> group_counts;
  for (const ObjectEntry& entry : shown) {
    auto group = groups.find(entry.ref.kind);
    if (group == groups.end()) {
      auto* heading = new QTreeWidgetItem(m_tree, {entry.category});
      heading->setFlags(Qt::ItemIsEnabled);
      QFont font = heading->font(0);
      font.setBold(true);
      heading->setFont(0, font);
      group = groups.emplace(entry.ref.kind, heading).first;
    }
    ++group_counts[entry.ref.kind];
    const QString name = entry.id.isEmpty() || entry.id == entry.name
                             ? entry.name
                             : QStringLiteral("%1  (%2)").arg(entry.name, entry.id);
    auto* item = new QTreeWidgetItem(group->second,
                                     {name,
                                      entry.type,
                                      owner_text(entry.player_id) +
                                          (entry.nation.isEmpty()
                                               ? QString()
                                               : QStringLiteral(" · ") + entry.nation),
                                      where_text(entry.at),
                                      entry.stage});
    item->setData(0, k_kind_role, entry.ref.kind);
    item->setData(0, k_index_role, entry.ref.index);
    if (m_layer_visible && !m_layer_visible(entry.ref.kind)) {
      item->setDisabled(true);
      item->setToolTip(0, QStringLiteral("On a hidden layer; show it to select this."));
    }
    if (selected.contains(entry.ref)) {
      item->setSelected(true);
    }
  }
  for (auto& [kind, heading] : groups) {
    heading->setText(0, QStringLiteral("%1  (%2)").arg(heading->text(0)).arg(group_counts[kind]));
    // Small groups open; a thousand props stay folded until asked for.
    heading->setExpanded(group_counts[kind] <= 200 || groups.size() == 1);
  }
  m_tree->setUpdatesEnabled(true);
  m_populating = false;
  m_count->setText(m_shown == m_entries.size()
                       ? QStringLiteral("%1 objects").arg(m_shown)
                       : QStringLiteral("%1 of %2 objects").arg(m_shown).arg(m_entries.size()));
}

void ObjectsPanel::emit_selection(bool frame) {
  QVector<ElementRef> refs;
  for (const QTreeWidgetItem* item : m_tree->selectedItems()) {
    if (item->data(0, k_index_role).isValid()) {
      refs.append({item->data(0, k_kind_role).toInt(), item->data(0, k_index_role).toInt()});
    }
  }
  if (!refs.isEmpty()) {
    emit selection_requested(refs, frame || refs.size() == 1);
  }
}

} // namespace MapEditor
