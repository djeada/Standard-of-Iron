#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace App::Core {
struct ClientContext;
class ClientHost;
} // namespace App::Core

namespace App::ViewModels {

class CameraViewModel;

class MissionViewModel : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool staged READ staged NOTIFY stages_changed)
  Q_PROPERTY(QVariantList stages READ stages NOTIFY stages_changed)
  Q_PROPERTY(int active_index READ active_index NOTIFY stages_changed)
  Q_PROPERTY(QString active_title READ active_title NOTIFY stages_changed)
  Q_PROPERTY(QString active_hint READ active_hint NOTIFY stages_changed)
  Q_PROPERTY(QString active_detail READ active_detail NOTIFY stages_changed)
  Q_PROPERTY(
      QString active_compact_detail READ active_compact_detail NOTIFY stages_changed)
  Q_PROPERTY(qreal active_fraction READ active_fraction NOTIFY stages_changed)
  Q_PROPERTY(QVariantList optional READ optional NOTIFY optional_changed)
  Q_PROPERTY(int active_progress READ active_progress NOTIFY stages_changed)
  Q_PROPERTY(int active_required READ active_required NOTIFY stages_changed)
  Q_PROPERTY(bool active_has_target READ active_has_target NOTIFY stages_changed)
  Q_PROPERTY(int completed_count READ completed_count NOTIFY stages_changed)
  Q_PROPERTY(QVariantList markers READ markers NOTIFY stages_changed)
  Q_PROPERTY(QVariantMap convoy READ convoy NOTIFY convoy_changed)
  Q_PROPERTY(QVariantList errands READ errands NOTIFY errands_changed)
  Q_PROPERTY(QVariantMap watch READ watch NOTIFY watch_changed)
  Q_PROPERTY(bool stages_mirror_victory_conditions READ stages_mirror_victory_conditions
                 NOTIFY stages_changed)
  Q_PROPERTY(
      qreal seconds_until_deadline READ seconds_until_deadline NOTIFY deadline_changed)
  Q_PROPERTY(int outposts_lost READ outposts_lost NOTIFY overrun_changed)
  Q_PROPERTY(int outposts_limit READ outposts_limit NOTIFY overrun_changed)

public:
  MissionViewModel(const App::Core::ClientContext& context,
                   App::Core::ClientHost& host,
                   CameraViewModel& camera,
                   QObject* parent = nullptr);

  void set_stages(const QVariantList& stages, bool mirrors_victory_conditions = false);
  void set_seconds_until_deadline(qreal seconds);
  void set_overrun(int lost, int limit);

  void set_optional(const QVariantList& optional);
  void set_convoy(const QVariantMap& convoy);
  void set_errands(const QVariantList& errands);
  void set_watch(const QVariantMap& watch);
  void clear();

  [[nodiscard]] auto staged() const -> bool { return !m_stages.isEmpty(); }
  [[nodiscard]] auto stages() const -> QVariantList { return m_stages; }
  [[nodiscard]] auto active_index() const -> int { return m_active_index; }
  [[nodiscard]] auto active_title() const -> QString;
  [[nodiscard]] auto active_hint() const -> QString;
  [[nodiscard]] auto active_detail() const -> QString;
  [[nodiscard]] auto active_compact_detail() const -> QString;
  [[nodiscard]] auto active_fraction() const -> qreal;
  [[nodiscard]] auto optional() const -> QVariantList { return m_optional; }
  [[nodiscard]] auto active_progress() const -> int;
  [[nodiscard]] auto active_required() const -> int;
  [[nodiscard]] auto active_has_target() const -> bool;
  [[nodiscard]] auto completed_count() const -> int;
  [[nodiscard]] auto markers() const -> QVariantList { return m_markers; }
  [[nodiscard]] auto convoy() const -> QVariantMap { return m_convoy; }
  [[nodiscard]] auto errands() const -> QVariantList { return m_errands; }
  [[nodiscard]] auto watch() const -> QVariantMap { return m_watch; }
  [[nodiscard]] auto stages_mirror_victory_conditions() const -> bool {
    return m_stages_mirror_victory_conditions;
  }

  [[nodiscard]] auto seconds_until_deadline() const -> qreal {
    return m_seconds_until_deadline;
  }

  [[nodiscard]] auto outposts_lost() const -> int { return m_outposts_lost; }
  [[nodiscard]] auto outposts_limit() const -> int { return m_outposts_limit; }

  Q_INVOKABLE void focus_active_stage();

signals:
  void stages_changed();
  void deadline_changed();
  void overrun_changed();
  void optional_changed();
  void convoy_changed();
  void errands_changed();
  void watch_changed();

private:
  [[nodiscard]] auto active_stage() const -> QVariantMap;

  const App::Core::ClientContext& m_context;
  App::Core::ClientHost& m_host;
  CameraViewModel& m_camera;

  QVariantList m_stages;
  QVariantList m_markers;
  QVariantList m_optional;
  QVariantMap m_convoy;
  QVariantList m_errands;
  QVariantMap m_watch;
  int m_active_index = -1;
  bool m_stages_mirror_victory_conditions = false;
  qreal m_seconds_until_deadline = -1.0;
  int m_outposts_lost = 0;
  int m_outposts_limit = 0;
};

} // namespace App::ViewModels
