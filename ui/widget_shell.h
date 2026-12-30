#ifndef SOI_UI_WIDGET_SHELL_H
#define SOI_UI_WIDGET_SHELL_H

class QApplication;
class QBrush;
class QLabel;
class QMainWindow;
class QPainter;
class QPoint;
class QRect;
class QString;
class QWidget;

namespace UiShell {

void apply(QApplication& app);

[[nodiscard]] auto parchment_brush() -> QBrush;
void set_status(QLabel& label, const QString& text, const QString& status);
void draw_selection_box(QPainter& painter, const QRect& box);
void draw_field_label(QPainter& painter,
                      const QRect& viewport,
                      const QPoint& center,
                      const QString& text);

void prepare_tool_window(QMainWindow& window);

void capture_and_exit(QWidget& window, const QString& path, int delay_ms);

} // namespace UiShell

#endif
