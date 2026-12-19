#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

#include "campaign_ui.h"
#include "campaign_workspace.h"
#include "game/strategic/strategic_encounter.h"
#include "world_document.h"

namespace MapEditor {

namespace S = Game::Strategic;

using CampaignUi::make_browser;
using CampaignUi::no_insert_combo;
using CampaignUi::title_case;

namespace {

auto tool_button(const QString& text,
                 const QString& tip,
                 QWidget* parent) -> QToolButton* {
  auto* button = new QToolButton(parent);
  button->setText(text);
  button->setToolTip(tip);
  button->setToolButtonStyle(Qt::ToolButtonTextOnly);
  button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  return button;
}

} // namespace

void CampaignWorkspace::build_inspector() {
  auto* dock = new QDockWidget(QStringLiteral("Inspector"), this);
  dock->setObjectName(QStringLiteral("campaign_inspector"));
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  auto* split = new QSplitter(Qt::Vertical, dock);
  auto* top = new QWidget(split);
  auto* top_layout = new QVBoxLayout(top);
  top_layout->setContentsMargins(8, 6, 8, 4);
  m_inspector = make_browser(top);
  connect(
      m_inspector, &QTextBrowser::anchorClicked, this, &CampaignWorkspace::handle_link);
  top_layout->addWidget(m_inspector, 1);
  auto* actions = new QHBoxLayout();
  m_open_button =
      tool_button(QStringLiteral("Open Battlefield"),
                  QStringLiteral("Edit this site's battlefield map (and its mission) — "
                                 "or double-click the site"),
                  top);
  m_generate_button = tool_button(
      QStringLiteral("Generate Battlefield"),
      QStringLiteral("Prefill the map generator from this strategic situation"),
      top);
  m_supply_button = tool_button(QStringLiteral("Show Supply"),
                                QStringLiteral("Draw the supply line on the map"),
                                top);
  actions->addWidget(m_open_button);
  actions->addWidget(m_generate_button);
  actions->addWidget(m_supply_button);
  top_layout->addLayout(actions);
  connect(m_open_button, &QToolButton::clicked, this, [this]() {
    open_battlefield_for(m_document->selection());
  });
  connect(m_generate_button, &QToolButton::clicked, this, [this]() {
    generate_battlefield_for(m_document->selection());
  });
  connect(m_supply_button, &QToolButton::clicked, this, [this]() {
    show_supply_for(m_document->selection());
  });
  m_properties = new QWidget();
  m_properties_form = new QFormLayout(m_properties);
  m_properties_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  m_properties_form->setContentsMargins(10, 6, 10, 6);
  auto* scroll = new QScrollArea(split);
  scroll->setWidget(m_properties);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  split->addWidget(top);
  split->addWidget(scroll);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 2);
  dock->setWidget(split);
  dock->setMinimumWidth(340);
  addDockWidget(Qt::RightDockWidgetArea, dock);
  resizeDocks({dock}, {380}, Qt::Horizontal);
}

void CampaignWorkspace::refresh_inspector() {
  const QString id = m_document->selection();
  const int scroll = m_inspector->verticalScrollBar() != nullptr
                         ? m_inspector->verticalScrollBar()->value()
                         : 0;
  m_inspector->setHtml(CampaignUi::inspector_html(*m_document, id));
  if (m_inspector->verticalScrollBar() != nullptr) {
    m_inspector->verticalScrollBar()->setValue(scroll);
  }
  const auto* site = m_document->definition().site(id);
  m_open_button->setEnabled(site != nullptr && !site->battlefield.empty());
  m_generate_button->setEnabled(site != nullptr);
  m_supply_button->setEnabled(m_document->state().army(id) != nullptr ||
                              site != nullptr);
}

void CampaignWorkspace::refresh_properties() {
  m_properties_refresh.stop();
  m_rebuilding = true;
  while (m_properties_form->rowCount() > 0) {
    m_properties_form->removeRow(0);
  }
  const QString id = m_document->selection();
  const auto& def = m_document->definition();
  if (def.site(id) != nullptr) {
    add_site_form(m_properties_form, id);
  } else if (def.route(id) != nullptr) {
    add_route_form(m_properties_form, id);
  } else if (def.region(id) != nullptr) {
    add_region_form(m_properties_form, id);
  } else if (m_document->state().army(id) != nullptr) {
    add_army_form(m_properties_form, id);
  } else {
    m_properties_form->addRow(
        new QLabel(QStringLiteral("<span style='color:#9C8158'>Select a site, "
                                  "route, region or army to edit it.</span>")));
  }
  m_rebuilding = false;
}

void CampaignWorkspace::add_site_form(QFormLayout* form, const QString& id) {
  const auto& def = m_document->definition();
  const S::Site site = *def.site(id);
  auto apply = [this, id](const std::function<void(S::Site&)>& change) {
    if (m_rebuilding) {
      return;
    }
    const auto* current = m_document->definition().site(id);
    if (current == nullptr) {
      return;
    }
    S::Site copy = *current;
    change(copy);
    m_document->update_site(copy);
  };
  form->addRow(new QLabel(
      QStringLiteral("<b>Properties</b> <span style='color:#9C8158'>%1</span>")
          .arg(id)));
  const auto text_field =
      [&](const QString& label,
          const QString& value,
          const std::function<void(S::Site&, const QString&)>& setter,
          const QString& placeholder = {}) {
        auto* edit = new QLineEdit(value);
        edit->setPlaceholderText(placeholder);
        connect(edit, &QLineEdit::editingFinished, this, [apply, edit, setter]() {
          apply([&](S::Site& s) { setter(s, edit->text().trimmed()); });
        });
        form->addRow(label, edit);
      };
  const auto choice = [&](const QString& label,
                          const QVector<std::pair<QString, QString>>& items,
                          const QString& current,
                          const std::function<void(S::Site&, const QString&)>& setter) {
    auto* box = new QComboBox();
    for (const auto& [value, text] : items) {
      box->addItem(text, value);
    }
    box->setCurrentIndex(std::max(0, box->findData(current)));
    connect(box, &QComboBox::currentIndexChanged, this, [apply, box, setter]() {
      apply([&](S::Site& s) { setter(s, box->currentData().toString()); });
    });
    form->addRow(label, box);
  };
  const auto names = [](const QStringList& values) {
    QVector<std::pair<QString, QString>> out;
    for (const auto& value : values) {
      out.append({value, title_case(value)});
    }
    return out;
  };
  text_field(QStringLiteral("Name"), site.name, [](S::Site& s, const QString& v) {
    s.name = v;
  });
  text_field(QStringLiteral("Latin"),
             site.latin_name,
             [](S::Site& s, const QString& v) { s.latin_name = v; });
  choice(QStringLiteral("Kind"),
         names(S::all_site_kind_names()),
         S::to_string(site.kind),
         [](S::Site& s, const QString& v) { s.kind = *S::site_kind_from_string(v); });
  QVector<std::pair<QString, QString>> regions;
  for (const auto& region : def.regions) {
    regions.append({region.id, region.name});
  }
  choice(
      QStringLiteral("Region"), regions, site.region, [](S::Site& s, const QString& v) {
        s.region = v;
        s.district.clear();
      });
  QVector<std::pair<QString, QString>> districts{{QString(), QStringLiteral("—")}};
  if (const auto* region = def.region(site.region)) {
    for (const auto& district : region->districts) {
      districts.append({district.id, district.name});
    }
  }
  choice(QStringLiteral("District"),
         districts,
         site.district,
         [](S::Site& s, const QString& v) { s.district = v; });
  choice(QStringLiteral("Population"),
         names({QStringLiteral("none"),
                QStringLiteral("hamlet"),
                QStringLiteral("small"),
                QStringLiteral("medium"),
                QStringLiteral("large"),
                QStringLiteral("metropolis")}),
         S::to_string(site.population),
         [](S::Site& s, const QString& v) {
           s.population = *S::population_from_string(v);
         });
  choice(
      QStringLiteral("Port"),
      names({QStringLiteral("none"), QStringLiteral("minor"), QStringLiteral("major")}),
      S::to_string(site.port),
      [](S::Site& s, const QString& v) { s.port = *S::port_class_from_string(v); });
  choice(QStringLiteral("Terrain"),
         names(S::all_terrain_names()),
         S::to_string(site.terrain),
         [](S::Site& s, const QString& v) { s.terrain = *S::terrain_from_string(v); });
  const auto spin = [&](const QString& label,
                        int value,
                        int max,
                        const std::function<void(S::Site&, int)>& setter) {
    auto* box = new QSpinBox();
    box->setRange(0, max);
    box->setValue(value);
    connect(box, &QSpinBox::valueChanged, this, [apply, setter](int v) {
      apply([&](S::Site& s) { setter(s, v); });
    });
    form->addRow(label, box);
  };
  spin(QStringLiteral("Walls"),
       site.fortification,
       S::k_fortification_max,
       [](S::Site& s, int v) { s.fortification = v; });
  for (const S::Resource resource : S::k_all_resources) {
    spin(title_case(S::to_string(resource)),
         site.resources.get(resource),
         S::k_resource_max,
         [resource](S::Site& s, int v) { s.resources.set(resource, v); });
  }
  text_field(
      QStringLiteral("Battlefield map"),
      site.battlefield.map,
      [](S::Site& s, const QString& v) { s.battlefield.map = v; },
      QStringLiteral("assets/maps/…json"));
  text_field(
      QStringLiteral("Mission"),
      site.battlefield.mission,
      [](S::Site& s, const QString& v) { s.battlefield.mission = v; },
      QStringLiteral("mission id"));
  QVector<std::pair<QString, QString>> presets{
      {QString(), QStringLiteral("Automatic")}};
  for (const auto& preset : S::known_generator_presets()) {
    presets.append({preset, title_case(preset)});
  }
  choice(QStringLiteral("Generator preset"),
         presets,
         site.battlefield.preset,
         [](S::Site& s, const QString& v) { s.battlefield.preset = v; });
  text_field(QStringLiteral("Tags"),
             site.tags.join(QStringLiteral(", ")),
             [](S::Site& s, const QString& v) {
               s.tags.clear();
               for (const auto& part : v.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                 s.tags.append(part.trimmed());
               }
             });
  if (m_document->at_start()) {
    auto* owner = new QComboBox();
    owner->addItem(QStringLiteral("Region's controller"), QString());
    owner->addItem(QStringLiteral("Neutral"),
                   QString::fromLatin1(S::k_neutral_faction));
    for (const auto& faction : def.factions) {
      owner->addItem(faction.name, faction.id);
    }
    const auto it = def.initial_state.sites.find(id);
    owner->setCurrentIndex(std::max(0,
                                    owner->findData(it != def.initial_state.sites.end()
                                                        ? it->second.controller
                                                        : QString())));
    connect(owner, &QComboBox::currentIndexChanged, this, [this, id, owner]() {
      if (!m_rebuilding) {
        m_document->set_initial_controller(id, owner->currentData().toString());
      }
    });
    form->addRow(QStringLiteral("Held in %1 by")
                     .arg(def.start_label.section(QLatin1Char(','), 0, 0)),
                 owner);
  } else {
    form->addRow(new QLabel(
        QStringLiteral("<span style='color:#9C8158'>Ownership changes come from "
                       "events. Rewind the timeline (Ctrl+[) to edit the "
                       "opening situation.</span>")));
  }
}

void CampaignWorkspace::add_route_form(QFormLayout* form, const QString& id) {
  const S::Route route = *m_document->definition().route(id);
  auto apply = [this, id](const std::function<void(S::Route&)>& change) {
    if (m_rebuilding) {
      return;
    }
    const auto* current = m_document->definition().route(id);
    if (current == nullptr) {
      return;
    }
    S::Route copy = *current;
    change(copy);
    m_document->update_route(copy);
  };
  form->addRow(new QLabel(
      QStringLiteral("<b>Properties</b> <span style='color:#9C8158'>%1</span>")
          .arg(id)));
  auto* name = new QLineEdit(route.name);
  name->setPlaceholderText(QStringLiteral("e.g. Via Appia"));
  connect(name, &QLineEdit::editingFinished, this, [apply, name]() {
    apply([&](S::Route& r) { r.name = name->text().trimmed(); });
  });
  form->addRow(QStringLiteral("Name"), name);
  auto* kind = new QComboBox();
  for (const auto& n : S::all_route_kind_names()) {
    kind->addItem(title_case(n), n);
  }
  kind->setCurrentIndex(std::max(0, kind->findData(S::to_string(route.kind))));
  connect(kind, &QComboBox::currentIndexChanged, this, [apply, kind]() {
    apply([&](S::Route& r) {
      r.kind = *S::route_kind_from_string(kind->currentData().toString());
    });
  });
  form->addRow(QStringLiteral("Kind"), kind);
  auto* throughput = new QSpinBox();
  throughput->setRange(1, S::k_throughput_max);
  throughput->setValue(route.throughput);
  throughput->setToolTip(QStringLiteral("How much supply the route carries (1–5)"));
  connect(throughput, &QSpinBox::valueChanged, this, [apply](int v) {
    apply([&](S::Route& r) { r.throughput = v; });
  });
  form->addRow(QStringLiteral("Throughput"), throughput);
  auto* length = new QDoubleSpinBox();
  length->setRange(0.0, 5000.0);
  length->setDecimals(0);
  length->setSpecialValueText(QStringLiteral("Measured"));
  length->setSuffix(QStringLiteral(" km"));
  length->setValue(route.length_km);
  connect(length, &QDoubleSpinBox::editingFinished, this, [apply, length]() {
    apply([&](S::Route& r) { r.length_km = length->value(); });
  });
  form->addRow(QStringLiteral("Length"), length);
  auto* choke = new QCheckBox(QStringLiteral("Chokepoint"));
  choke->setChecked(route.chokepoint);
  connect(choke, &QCheckBox::toggled, this, [apply](bool on) {
    apply([&](S::Route& r) { r.chokepoint = on; });
  });
  form->addRow(QString(), choke);
  if (m_document->at_start()) {
    auto* status = new QComboBox();
    for (const auto& s : {QStringLiteral("open"),
                          QStringLiteral("contested"),
                          QStringLiteral("blocked")}) {
      status->addItem(title_case(s), s);
    }
    status->setCurrentIndex(
        std::max(0,
                 status->findData(S::to_string(
                     S::route_status(m_document->definition().initial_state, id)))));
    connect(status, &QComboBox::currentIndexChanged, this, [this, id, status]() {
      if (!m_rebuilding) {
        m_document->set_initial_route_status(
            id, *S::route_status_from_string(status->currentData().toString()));
      }
    });
    form->addRow(QStringLiteral("Opening status"), status);
  }
  auto* straighten = new QPushButton(QStringLiteral("Straighten"));
  straighten->setEnabled(!route.waypoints.isEmpty());
  connect(straighten, &QPushButton::clicked, this, [this, id]() {
    m_document->clear_waypoints(id);
  });
  form->addRow(QString(), straighten);
}

void CampaignWorkspace::add_region_form(QFormLayout* form, const QString& id) {
  const auto& def = m_document->definition();
  form->addRow(new QLabel(
      QStringLiteral("<b>Properties</b> <span style='color:#9C8158'>%1</span>")
          .arg(id)));
  auto* importance = new QSpinBox();
  importance->setRange(1, S::k_importance_max);
  importance->setValue(def.region(id)->importance);
  connect(importance, &QSpinBox::valueChanged, this, [this, id](int v) {
    if (m_rebuilding) {
      return;
    }
    S::Region copy = *m_document->definition().region(id);
    copy.importance = v;
    m_document->update_region(copy);
  });
  form->addRow(QStringLiteral("Importance"), importance);
  if (!m_document->at_start()) {
    return;
  }
  auto* owner = new QComboBox();
  owner->addItem(QStringLiteral("Neutral"), QString::fromLatin1(S::k_neutral_faction));
  for (const auto& faction : def.factions) {
    owner->addItem(faction.name, faction.id);
  }
  owner->setCurrentIndex(
      std::max(0, owner->findData(S::region_controller(def, def.initial_state, id))));
  connect(owner, &QComboBox::currentIndexChanged, this, [this, id, owner]() {
    if (!m_rebuilding) {
      m_document->set_initial_controller(id, owner->currentData().toString());
    }
  });
  form->addRow(QStringLiteral("Held at the start by"), owner);
}

void CampaignWorkspace::add_army_form(QFormLayout* form, const QString& id) {
  const auto& def = m_document->definition();
  form->addRow(new QLabel(
      QStringLiteral("<b>Properties</b> <span style='color:#9C8158'>%1</span>")
          .arg(id)));
  if (!m_document->at_start() || def.initial_state.army(id) == nullptr) {
    form->addRow(new QLabel(
        QStringLiteral("<span style='color:#9C8158'>Armies are moved by events. "
                       "Rewind the timeline (Ctrl+[) to change the opening "
                       "deployment.</span>")));
    return;
  }
  auto* location = no_insert_combo(nullptr);
  for (const auto& site : def.sites) {
    location->addItem(site.name, site.id);
  }
  location->setCurrentIndex(
      std::max(0, location->findData(def.initial_state.army(id)->location)));
  connect(location, &QComboBox::currentIndexChanged, this, [this, id, location]() {
    if (!m_rebuilding) {
      m_document->set_initial_army_location(id, location->currentData().toString());
    }
  });
  form->addRow(QStringLiteral("Starts at"), location);
}

} // namespace MapEditor
