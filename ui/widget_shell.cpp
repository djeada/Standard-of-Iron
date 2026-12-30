#include "widget_shell.h"

#include <QApplication>
#include <QBrush>
#include <QDebug>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QWidget>

#include <algorithm>

#include "brand_fonts.h"
#include "preferences.h"
#include "theme.h"
#include "utils/resource_utils.h"

namespace UiShell {

auto parchment_brush() -> QBrush {
  const auto colors = Theme::toolPalette();
  if (colors.high_contrast) {
    return QBrush(colors.paper);
  }

  // Match IronParchment's grain. The tools can also run without loose assets.
  static const QBrush paper = []() {
    const QImage grain(Utils::Resources::resolve_resource_path(
        QStringLiteral(":/assets/visuals/ui/parchment.png")));
    if (grain.isNull()) {
      return QBrush(Theme::parchment());
    }
    QImage tile(grain.size(), QImage::Format_RGB32);
    tile.fill(Theme::parchment());
    QPainter painter(&tile);
    painter.setOpacity(0.38);
    painter.drawImage(0, 0, grain);
    painter.end();
    return QBrush(tile);
  }();
  return paper;
}

void set_status(QLabel& label, const QString& text, const QString& status) {
  label.setText(text);
  label.setToolTip(text);
  if (label.property("status").toString() != status) {
    label.setProperty("status", status);
    label.style()->unpolish(&label);
    label.style()->polish(&label);
    label.update();
  }
}

void draw_selection_box(QPainter& painter, const QRect& box) {
  painter.save();
  auto tint = Theme::toolPalette().pigment;
  tint.setAlpha(46);
  painter.fillRect(box, tint);
  painter.setBrush(Qt::NoBrush);
  painter.setPen(QPen(Theme::limewashEdge(), 3));
  painter.drawRect(box);
  painter.setPen(QPen(Theme::limewash(), 1, Qt::DashLine));
  painter.drawRect(box);
  painter.restore();
}

void draw_field_label(QPainter& painter,
                      const QRect& viewport,
                      const QPoint& center,
                      const QString& text) {
  painter.save();
  QFont font(Theme::textFamily());
  font.setPixelSize(std::max(13, Theme::scaled(14)));
  font.setBold(true);
  painter.setFont(font);
  const QFontMetrics metrics(font);
  const int pad = Theme::spacingSmall();
  const int available = std::max(0, viewport.width() - 2 * pad);
  const QString label = metrics.elidedText(text, Qt::ElideRight, available);
  QRect box(0, 0, metrics.horizontalAdvance(label) + 2 * pad, metrics.height() + pad);
  box.moveCenter(center);
  box.moveLeft(std::max(viewport.left(),
                        std::min(box.left(), viewport.right() - box.width() + 1)));
  box.moveTop(std::max(viewport.top(),
                       std::min(box.top(), viewport.bottom() - box.height() + 1)));
  painter.fillRect(box, UiPreferences::instance()->high_contrast()
                            ? Theme::ink()
                            : Theme::limewashEdge());
  painter.setPen(Theme::limewash());
  painter.drawText(box, Qt::AlignCenter, label);
  painter.restore();
}

void apply(QApplication& app) {

  Ui::BrandFonts::register_bundled();

  app.setFont(QFont(Theme::textFamily()));

  auto* prefs = UiPreferences::instance();
  const auto restyle = [&app]() {
    // Native controls, links and custom painters also consult the palette.
    const auto colors = Theme::toolPalette();
    QPalette palette(colors.paper);
    palette.setBrush(QPalette::Window, parchment_brush());
    palette.setColor(QPalette::Base, colors.paper);
    palette.setColor(QPalette::Text, colors.ink);
    palette.setColor(QPalette::WindowText, colors.ink);
    palette.setColor(QPalette::ButtonText, colors.ink);
    palette.setColor(QPalette::PlaceholderText, colors.muted);
    palette.setColor(QPalette::Link, colors.rubric);
    palette.setColor(QPalette::LinkVisited, colors.pigment);
    palette.setColor(QPalette::Highlight, colors.pigment);
    palette.setColor(QPalette::HighlightedText, Theme::limewash());
    app.setPalette(palette);
    app.setStyleSheet(Theme::widgetStyleSheet());
  };

  restyle();
  QObject::connect(prefs, &UiPreferences::ui_scale_changed, &app, restyle);
  QObject::connect(prefs, &UiPreferences::high_contrast_changed, &app, restyle);
  QObject::connect(prefs, &UiPreferences::color_vision_mode_changed, &app, restyle);
}

void prepare_tool_window(QMainWindow& window) {

  window.menuBar();
  window.statusBar();
  window.setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);

  if (UiPreferences::instance()->reduced_motion()) {
    window.setDockOptions(window.dockOptions() & ~QMainWindow::AnimatedDocks);
  }
}

void capture_and_exit(QWidget& window, const QString& path, int delay_ms) {
  QWidget* target = &window;
  QTimer::singleShot(delay_ms, target, [target, path]() {
    const QPixmap frame = target->grab();
    if (frame.isNull() || !frame.save(path)) {
      qCritical() << "SOI_SCREENSHOT: FAIL -" << path;
      QCoreApplication::exit(11);
      return;
    }
    qInfo() << "SOI_SCREENSHOT: PASS -" << path << frame.width() << "x"
            << frame.height();
    QCoreApplication::exit(0);
  });
}

} // namespace UiShell
