#pragma once

#include <QByteArray>
#include <QDialog>

#include "generator_client.h"
#include "map_diff.h"

class QButtonGroup;
class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace MapEditor {

class MapCanvas;
class MapData;

class GenerationPreviewDialog : public QDialog {
  Q_OBJECT

public:
  enum class Choice {
    Cancel,
    Accept,
    Reroll,
    Adjust
  };

  // `base` is the open document the candidate would replace; with it the
  // preview shows what changes (#1648). `locked_stages` are the stages the
  // run was asked to keep.
  GenerationPreviewDialog(const QByteArray& candidate,
                          const Generator::Report& report,
                          const QString& title,
                          QWidget* parent = nullptr,
                          const QByteArray& base = {},
                          const QStringList& locked_stages = {});

  enum class View {
    After,
    Before,
    Changes,
  };
  void set_view(View view);
  [[nodiscard]] auto view() const -> View { return m_view; }
  [[nodiscard]] auto diff() const -> const MapDiff& { return m_diff; }

  [[nodiscard]] auto choice() const -> Choice { return m_choice; }
  [[nodiscard]] auto candidate_loaded() const -> bool { return m_candidate_loaded; }
  [[nodiscard]] auto accept_enabled() const -> bool;
  [[nodiscard]] auto map_data() const -> const MapData* { return m_candidate; }

protected:
  void showEvent(QShowEvent* event) override;

private:
  void choose(Choice choice);
  void populate_checks();
  void populate_stages();
  void populate_metrics();
  void populate_changes();
  void on_check_activated(QTreeWidgetItem* item);
  void refresh_accept();

  Generator::Report m_report;
  MapData* m_candidate = nullptr;
  MapData* m_base = nullptr;
  MapDiff m_diff;
  View m_view = View::After;
  QButtonGroup* m_view_buttons = nullptr;
  QTreeWidget* m_changes = nullptr;
  MapCanvas* m_canvas = nullptr;
  QLabel* m_summary = nullptr;
  QTreeWidget* m_checks = nullptr;
  QTreeWidget* m_stages = nullptr;
  QTreeWidget* m_metrics = nullptr;
  QCheckBox* m_override = nullptr;
  QPushButton* m_accept_button = nullptr;
  Choice m_choice = Choice::Cancel;
  bool m_candidate_loaded = false;
  bool m_fitted = false;
};

} // namespace MapEditor
