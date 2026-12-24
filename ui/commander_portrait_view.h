#pragma once

#include <QBasicTimer>
#include <QQmlEngine>
#include <QQuickFramebufferObject>
#include <QString>

// The commander message portrait: the unit the game fields for the speaking
// commander, drawn live as a talking bust (see UI::CommanderPortraitStage).
//
//   speaking  the message is on screen; nothing is drawn or simulated without it
//   talking   his line is being spoken, so his mouth and hands are busy
//   live      a frame of him has been drawn; until then QML shows painted art
class CommanderPortraitView : public QQuickFramebufferObject {
  Q_OBJECT
  QML_ELEMENT

  Q_PROPERTY(
      QString troopType READ troop_type WRITE set_troop_type NOTIFY troop_type_changed)
  Q_PROPERTY(QString nation READ nation WRITE set_nation NOTIFY nation_changed)
  Q_PROPERTY(QString pose READ pose WRITE set_pose NOTIFY pose_changed)
  Q_PROPERTY(bool speaking READ speaking WRITE set_speaking NOTIFY speaking_changed)
  Q_PROPERTY(bool talking READ talking WRITE set_talking NOTIFY talking_changed)
  Q_PROPERTY(bool live READ live NOTIFY live_changed)

public:
  CommanderPortraitView();
  ~CommanderPortraitView() override;

  [[nodiscard]] auto createRenderer() const -> Renderer* override;

  [[nodiscard]] auto troop_type() const -> QString { return m_troop_type; }
  void set_troop_type(const QString& value);

  [[nodiscard]] auto nation() const -> QString { return m_nation; }
  void set_nation(const QString& value);

  [[nodiscard]] auto pose() const -> QString { return m_pose; }
  void set_pose(const QString& value);

  [[nodiscard]] auto speaking() const -> bool { return m_speaking; }
  void set_speaking(bool value);

  [[nodiscard]] auto talking() const -> bool { return m_talking; }
  void set_talking(bool value);

  [[nodiscard]] auto live() const -> bool { return m_live; }
  // Called from the render thread through a queued connection.
  Q_INVOKABLE void report_live(bool value);

signals:
  void troop_type_changed();
  void nation_changed();
  void pose_changed();
  void speaking_changed();
  void talking_changed();
  void live_changed();

protected:
  void timerEvent(QTimerEvent* event) override;

private:
  class PortraitRenderer;

  // A face the size of a stamp moves as smoothly at thirty pictures a second as
  // at a hundred, and the battle behind it gets the rest of the frame.
  void pace_redraws();

  QString m_troop_type;
  QString m_nation;
  QString m_pose;
  bool m_speaking = false;
  bool m_talking = false;
  bool m_live = false;
  QBasicTimer m_redraw;
};
