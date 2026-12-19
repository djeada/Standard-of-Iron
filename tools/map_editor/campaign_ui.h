#pragma once

#include <QString>

class QComboBox;
class QTextBrowser;
class QWidget;

namespace MapEditor {

class WorldDocument;

namespace CampaignUi {

// All campaign docks store an entity or layer ID under the same item role.
inline constexpr int k_id_role = Qt::UserRole + 1;

[[nodiscard]] auto title_case(QString text) -> QString;
[[nodiscard]] auto
plural(int count, const QString& one, const QString& many) -> QString;
[[nodiscard]] auto make_browser(QWidget* parent) -> QTextBrowser*;
[[nodiscard]] auto no_insert_combo(QWidget* parent) -> QComboBox*;
[[nodiscard]] auto entity_link(const WorldDocument& document,
                               const QString& id) -> QString;
[[nodiscard]] auto inspector_html(const WorldDocument& document,
                                  const QString& id) -> QString;

} // namespace CampaignUi
} // namespace MapEditor
