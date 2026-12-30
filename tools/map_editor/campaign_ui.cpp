#include "campaign_ui.h"

#include <QComboBox>
#include <QCompleter>
#include <QTextBrowser>

#include "ui/theme.h"
#include "world_document.h"

namespace MapEditor::CampaignUi {

auto title_case(QString text) -> QString {
  text.replace(QLatin1Char('_'), QLatin1Char(' '));
  if (!text.isEmpty()) {
    text[0] = text[0].toUpper();
  }
  return text;
}

auto plural(int count, const QString& one, const QString& many) -> QString {
  return QStringLiteral("%1 %2").arg(count).arg(count == 1 ? one : many);
}

auto make_browser(QWidget* parent) -> QTextBrowser* {
  auto* browser = new QTextBrowser(parent);
  browser->setOpenLinks(false);
  const auto colors = Theme::toolPalette();
  browser->document()->setDefaultStyleSheet(
      QStringLiteral("a, h2, h4{color:%1;}"
                     "h2{margin:0 0 2px 0;font-size:%2px;font-weight:600;}"
                     "h4{margin:10px 0 3px 0;text-transform:uppercase;}"
                     ".dim{color:%3;} .bad{color:%4;} .warn{color:%5;} .good{color:%6;}"
                     "td{padding:1px 8px 1px 0;}")
          .arg(colors.rubric.name(),
               QString::number(Theme::scaled(19)),
               colors.muted.name(),
               colors.danger.name(),
               colors.warning.name(),
               colors.good.name()));
  browser->setFrameShape(QFrame::NoFrame);
  return browser;
}

auto no_insert_combo(QWidget* parent) -> QComboBox* {
  auto* box = new QComboBox(parent);
  box->setEditable(true);
  box->setInsertPolicy(QComboBox::NoInsert);
  box->completer()->setCompletionMode(QCompleter::PopupCompletion);
  box->completer()->setFilterMode(Qt::MatchContains);
  box->completer()->setCaseSensitivity(Qt::CaseInsensitive);
  return box;
}

auto entity_link(const WorldDocument& document, const QString& id) -> QString {
  return QStringLiteral("<a href='sel:%1'>%2</a>")
      .arg(id, document.definition().display_name(id).toHtmlEscaped());
}

} // namespace MapEditor::CampaignUi
