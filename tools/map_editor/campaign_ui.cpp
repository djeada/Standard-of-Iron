#include "campaign_ui.h"

#include <QComboBox>
#include <QCompleter>
#include <QTextBrowser>

#include "world_document.h"

namespace MapEditor::CampaignUi {

const char* const k_document_css =
    "body{color:#F4E7C8;} a{color:#E8C98B;text-decoration:none;}"
    "h2{margin:0 0 2px 0;font-size:15pt;font-weight:600;}"
    "h4{margin:10px 0 3px 0;color:#C7A66D;font-size:9pt;text-transform:uppercase;}"
    ".dim{color:#9C8158;} .bad{color:#ff8a7a;} .warn{color:#f5c060;} "
    ".good{color:#8fdc9f;}"
    "td{padding:1px 8px 1px 0;}";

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
  browser->document()->setDefaultStyleSheet(QString::fromLatin1(k_document_css));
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
