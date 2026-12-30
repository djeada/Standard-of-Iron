#include "theme.h"

#include <QCoreApplication>
#include <QString>
#include <qglobal.h>
#include <qjsengine.h>
#include <qjsonarray.h>
#include <qobject.h>
#include <qqmlengine.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include "game/visuals/skirmish_colors.h"
#include "game/visuals/tactical_palette.h"
#include "preferences.h"

Theme* Theme::m_instance = nullptr;

Theme::Theme(QObject* parent)
    : QObject(parent) {
  connect(UiPreferences::instance(),
          &UiPreferences::ui_scale_changed,
          this,
          &Theme::metrics_changed);
}

auto Theme::scaled(int base) -> int {
  const double scale = UiPreferences::instance()->ui_scale();
  return std::max(1, static_cast<int>(std::lround(base * scale)));
}

auto Theme::instance() -> Theme* {
  if (m_instance == nullptr) {
    m_instance = new Theme();
  }
  return m_instance;
}

auto Theme::create(QQmlEngine* engine, QJSEngine* scriptEngine) -> Theme* {
  Q_UNUSED(engine)
  Q_UNUSED(scriptEngine)
  auto* theme = instance();

  QQmlEngine::setObjectOwnership(theme, QQmlEngine::CppOwnership);
  return theme;
}

QVariantList Theme::playerColors() {
  auto const& swatches = Game::Visuals::k_skirmish_colors;
  QVariantList colors;
  for (std::size_t index = 0; index < swatches.size(); ++index) {
    colors.append(QVariantMap{
        {"name", QCoreApplication::translate("Theme", swatches[index].name)},
        {"hex", QColor::fromRgb(Game::Visuals::skirmish_color(index)).name()}});
  }
  return colors;
}

auto Theme::playerColorHex(int index) const -> QString {
  return QColor::fromRgb(Game::Visuals::skirmish_color(std::max(0, index))).name();
}

auto Theme::preferredPlayerColor(const QString& nation,
                                 const QVariantList& used) const -> int {
  std::set<int> indices;
  for (auto const& color : used) {
    indices.insert(color.toInt());
  }
  return Game::Visuals::preferred_player_color_index(nation, indices);
}

QVariantList Theme::teamIcons() {
  QVariantList icons;
  icons << "⚪" << "①" << "②" << "③" << "④" << "⑤" << "⑥" << "⑦" << "⑧";
  return icons;
}

auto Theme::backgroundDeep() -> QColor {
  return QColor::fromRgb(Game::Visuals::k_charcoal);
}

auto Theme::accent() -> QColor {
  return QColor::fromRgb(Game::Visuals::k_command_gold);
}

auto Theme::accentBright() -> QColor {
  return QColor::fromRgb(Game::Visuals::k_parchment_light);
}

auto Theme::factionAccent(const QString& nation) const -> QColor {
  Game::Systems::NationID id{};
  if (!Game::Systems::try_parse_nation_id(nation, id)) {
    return rubric();
  }
  return QColor::fromRgb(Game::Visuals::faction_accent(id).deep);
}

QVariantMap Theme::nationEmblems() {
  QVariantMap emblems;
  constexpr auto k_resource_prefix = "qrc:/assets/visuals/emblems/";
  emblems["roman_republic"] = QString::fromLatin1(k_resource_prefix) + "rome.png";
  emblems["carthage"] = QString::fromLatin1(k_resource_prefix) + "cartaghe.png";
  return emblems;
}

auto Theme::toolPalette() -> ToolPalette {
  const auto* prefs = UiPreferences::instance();
  if (prefs->high_contrast()) {
    return {QColor("#fff3cf"),
            Qt::black,
            QColor("#1a1a1a"),
            QColor("#5a0000"),
            QColor("#5a0000"),
            QColor("#003a10"),
            QColor("#5a2d00"),
            QColor("#5a0000"),
            true};
  }

  // Match the accessibility variants in design/Theme.qml.
  const QString mode = prefs->color_vision_mode();
  const bool red_green = mode == QStringLiteral("protanopia") ||
                         mode == QStringLiteral("deuteranopia");
  const bool blue_yellow = mode == QStringLiteral("tritanopia");
  return {parchment(),
          ink(),
          inkMuted(),
          rubric(),
          blue_yellow ? QColor("#6b2f86") : selection(),
          red_green ? QColor("#0c4166") : QColor("#23400f"),
          blue_yellow ? QColor("#6d1d46") : QColor("#5c3005"),
          red_green ? QColor("#6a2c00") : rubric(),
          false};
}

QString Theme::widgetStyleSheet() {
  const auto colors = toolPalette();
  const auto wash = [&colors](QColor color, int alpha) {
    if (colors.high_contrast) {
      return colors.paper.name();
    }
    color.setAlpha(alpha);
    return color.name(QColor::HexArgb);
  };
  const auto px = [](int base) {
    return QString::number(scaled(base)) + QStringLiteral("px");
  };

  return QStringLiteral(R"(
QWidget {
  color: %2;
  font-size: %14;
  selection-background-color: %5;
  selection-color: %6;
}
QMainWindow::separator { background: %9; }
QDialog, QMenu, QToolTip, QComboBox QAbstractItemView {
  background-color: %1;
}
QMenuBar, QToolBar, QStatusBar, QHeaderView::section,
QFrame#battlefieldView, QFrame#battlefieldNavigation, QFrame#battlefieldInspector {
  background: %7;
  border: none;
  border-bottom: 1px solid %9;
}
QStatusBar, QFrame#battlefieldInspector, QFrame#placementOwner {
  border-top: 1px solid %9;
}
QStatusBar::item, QScrollArea, QTabWidget::pane { border: none; }
QMenu, QToolTip, QDialog#command_palette { border: 1px solid %2; }
QMenuBar::item, QMenu::item, QToolTip, QHeaderView::section { padding: %15 %16; }
QMenuBar::item:selected, QMenu::item:selected { background: %8; }
QMenu::separator { height: 1px; background: %9; margin: %15 0; }
QToolBar { spacing: %15; padding: %15 %16; }
QToolBar::separator { background: %9; width: 1px; margin: %15; }
QToolBar#workspace_row { padding: 0; spacing: 0; }
QToolButton, QPushButton {
  background: %7;
  border: 2px solid transparent;
  padding: %15 %16;
  min-height: %17;
}
QToolButton[workspace="true"], QPushButton, QGroupBox, QDockWidget,
QLabel#panelTitle, QLabel#selectionTitle, QLabel#toolSection {
  font-family: "Alegreya", serif;
  font-weight: bold;
}
QToolButton[workspace="true"] { padding: %15 %18; background: transparent; }
QToolButton:hover, QPushButton:hover { background: %8; color: %4; }
QPushButton[destructive="true"] { color: %12; }
QToolButton:checked, QPushButton:checked, QPushButton[primary="true"],
QToolButton:pressed, QPushButton:pressed {
  background: %5;
  color: %6;
}
QToolButton:checked:hover, QPushButton:checked:hover,
QPushButton[primary="true"]:hover { background: %4; color: %6; }
QPushButton[destructive="true"]:hover { background: %12; color: %6; }
QToolButton:disabled, QPushButton:disabled, QPushButton[primary="true"]:disabled,
QPushButton[destructive="true"]:disabled {
  background: transparent;
  color: %3;
  border-color: %9;
}
QGroupBox {
  border: none;
  border-top: 1px solid %9;
  margin-top: %16;
  padding-top: %16;
}
QGroupBox::title {
  color: %4;
  background: %1;
  subcontrol-origin: margin;
  left: %15;
  padding: 0 %15;
}
QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit, QPlainTextEdit, QTextEdit {
  background: %1;
  border: 2px solid transparent;
  border-bottom-color: %9;
  padding: 2px %15;
  min-height: %17;
}
QAbstractSpinBox QLineEdit, QComboBox QLineEdit {
  border: none;
  padding: 0;
  min-height: 0;
}
QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover, QLineEdit:hover,
QPlainTextEdit:hover, QTextEdit:hover { border-bottom-color: %4; }
QCheckBox, QRadioButton { spacing: %15; border: 2px solid transparent; }
QCheckBox::indicator, QRadioButton::indicator {
  width: %18;
  height: %18;
  border: 1px solid %2;
  background: %1;
}
QRadioButton::indicator { border-radius: %16; }
QCheckBox::indicator:checked, QRadioButton::indicator:checked {
  background: %5;
  border-color: %5;
}
QCheckBox:disabled, QRadioButton:disabled, QComboBox:disabled, QLineEdit:disabled,
QSpinBox:disabled, QDoubleSpinBox:disabled, QMenu::item:disabled { color: %3; }
QListWidget, QListView, QTreeWidget, QTreeView, QTableWidget, QTableView {
  background: %1;
  alternate-background-color: %7;
  border: 2px solid transparent;
  selection-background-color: %10;
  selection-color: %2;
}
QListView::item, QTreeView::item { padding: %15; }
QListView::item:hover, QTreeView::item:hover, QTableView::item:hover {
  background: %8;
}
QListView::item:selected, QTreeView::item:selected, QTableView::item:selected {
  background: %10;
  color: %2;
  border-left: 2px solid %5;
}
QHeaderView::section, QDockWidget::title { color: %4; }
QDockWidget::title { padding: %15; border-bottom: 1px solid %9; }
QTabBar::tab {
  background: transparent;
  color: %3;
  border-bottom: 2px solid %9;
  padding: %15 %16;
}
QTabBar::tab:hover { background: %8; color: %2; }
QTabBar::tab:selected {
  background: %10;
  color: %4;
  border-bottom-color: %5;
}
QSlider { border: 2px solid transparent; }
QSlider::groove:horizontal { height: 4px; background: %9; }
QSlider::sub-page:horizontal { background: %5; }
QSlider::handle:horizontal {
  width: %18;
  margin: -6px 0;
  background: %5;
  border: 1px solid %2;
}
QProgressBar { background: %7; border: none; text-align: center; color: %2; }
QProgressBar::chunk { background: %10; border-bottom: 2px solid %5; }
QSplitter::handle { background: %9; }
QSplitter::handle:hover { background: %5; }
QScrollBar:vertical, QScrollBar:horizontal { background: %1; }
QScrollBar::handle:vertical, QScrollBar::handle:horizontal {
  background: %9;
  min-height: 20px;
  min-width: 20px;
}
QScrollBar::handle:hover { background: %5; }
QLabel { background: transparent; }
QLabel#panelTitle, QLabel#selectionTitle, QLabel#toolSection {
  color: %4;
  font-size: %19;
}
QLabel#panelIntro, QLabel#panelHint, QLabel#selectionHint, QLabel[status="muted"],
QDialog#command_palette QLabel { color: %3; }
QDialog#command_palette QLineEdit { font-size: %19; }
QDialog#command_palette QLabel, QLabel#toolSummary { padding: %15 %16; }
QLabel#toolSummary { border-left: 3px solid %5; }
QLabel[status="success"] { color: %11; }
QLabel[status="warning"] { color: %13; }
QLabel[status="error"] { color: %12; }
QToolButton:focus, QPushButton:focus, QComboBox:focus, QLineEdit:focus,
QPlainTextEdit:focus, QTextEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus,
QCheckBox:focus, QRadioButton:focus, QListView:focus, QTreeView:focus,
QTableView:focus, QSlider:focus { border: 2px solid %2; }
QTabBar::tab:selected:focus { border-bottom-color: %2; }
)")
      .arg(colors.paper.name(),
           colors.ink.name(),
           colors.muted.name(),
           colors.rubric.name(),
           colors.pigment.name(),
           limewash().name(),
           wash(colors.ink, 20),
           wash(colors.ink, 41),
           colors.high_contrast ? colors.ink.name() : wash(colors.ink, 107),
           colors.high_contrast ? QStringLiteral("#ffd27a") : wash(colors.pigment, 46),
           colors.good.name(),
           colors.danger.name(),
           colors.warning.name())
      .arg(QString::number(std::max(13, scaled(14))) + QStringLiteral("px"),
           px(4),
           px(8),
           px(22),
           px(16),
           px(17));
}
