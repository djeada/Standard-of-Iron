#include "commander_portrait_view.h"

#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QPointer>
#include <QQuickWindow>
#include <QTimerEvent>

#include <algorithm>
#include <chrono>

#include "commander_portrait_stage.h"
#include "render/creature/runtime_bake_guard.h"

namespace {

constexpr int k_redraw_interval_ms = 33;
constexpr float k_max_frame_seconds = 0.05F;

constexpr int k_portrait_supersample = 2;
constexpr int k_portrait_max_target_edge = 1024;

} // namespace

class CommanderPortraitView::PortraitRenderer
    : public QQuickFramebufferObject::Renderer {
public:
  auto
  createFramebufferObject(const QSize& size) -> QOpenGLFramebufferObject* override {
    QSize target = size * k_portrait_supersample;
    target.setWidth(std::clamp(target.width(), 1, k_portrait_max_target_edge));
    target.setHeight(std::clamp(target.height(), 1, k_portrait_max_target_edge));
    m_size = target;

    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::Depth);
    return new QOpenGLFramebufferObject(target, format);
  }

  void synchronize(QQuickFramebufferObject* item) override {
    auto* view = dynamic_cast<CommanderPortraitView*>(item);
    if (view == nullptr) {
      return;
    }
    m_view = view;
    m_troop_type = view->troop_type();
    m_pose = view->pose();
    m_nation = view->nation();

    m_speaking = view->speaking() && view->isVisible();
    m_talking = view->talking();

    qreal ratio = 1.0;
    if (auto* window = view->window()) {
      ratio = window->effectiveDevicePixelRatio();
    }
    QSize item_size(std::max<int>(1, static_cast<int>(view->width())),
                    std::max<int>(1, static_cast<int>(view->height())));
    item_size *= ratio;
    if (item_size != m_item_size) {
      const bool had_size = m_item_size.isValid();
      m_item_size = item_size;
      if (had_size) {
        invalidateFramebufferObject();
      }
    }
  }

  void render() override {
    const auto now = std::chrono::steady_clock::now();
    float delta = 0.0F;
    if (m_last_frame.time_since_epoch().count() != 0) {
      delta = std::clamp(std::chrono::duration<float>(now - m_last_frame).count(),
                         0.0F,
                         k_max_frame_seconds);
    }
    m_last_frame = now;

    // A hidden portrait costs nothing: no scene, no draw, no next frame. The last
    // picture of him stays while the panel fades out.
    if (!m_speaking) {
      m_stage.rest();
      return;
    }

    // The portrait unit is not part of the match the loading screen prewarmed,
    // so its body is baked here, on the render thread, the first time it shows.
    Render::Creature::RuntimeBakeAllowScope const allow_bakes;
    if (!m_stage.render({.troop_type = m_troop_type,
                         .nation = m_nation,
                         .pose = m_pose,
                         .target = m_size,
                         .delta = delta,
                         .talking = m_talking})) {
      report_live(false);
      return;
    }
    report_live(true);
  }

private:
  void report_live(bool live) {
    if (live == m_live) {
      return;
    }
    m_live = live;
    if (m_view != nullptr) {
      QMetaObject::invokeMethod(
          m_view, "report_live", Qt::QueuedConnection, Q_ARG(bool, live));
    }
  }

  UI::CommanderPortraitStage m_stage;
  QPointer<CommanderPortraitView> m_view;
  bool m_live = false;
  QSize m_size;
  QSize m_item_size;
  QString m_troop_type;
  QString m_nation;
  QString m_pose;
  bool m_speaking = false;
  bool m_talking = false;
  std::chrono::steady_clock::time_point m_last_frame{};
};

CommanderPortraitView::CommanderPortraitView() {
  setMirrorVertically(true);
  setTextureFollowsItemSize(false);
  connect(this, &QQuickItem::visibleChanged, this, [this]() {
    pace_redraws();
    update();
  });
}

CommanderPortraitView::~CommanderPortraitView() = default;

auto CommanderPortraitView::createRenderer() const
    -> QQuickFramebufferObject::Renderer* {
  return new PortraitRenderer();
}

void CommanderPortraitView::pace_redraws() {
  if (!m_speaking || !isVisible()) {
    m_redraw.stop();
  } else if (!m_redraw.isActive()) {
    m_redraw.start(k_redraw_interval_ms, this);
  }
}

void CommanderPortraitView::timerEvent(QTimerEvent* event) {
  if (event->timerId() == m_redraw.timerId()) {
    update();
    return;
  }
  QQuickFramebufferObject::timerEvent(event);
}

void CommanderPortraitView::report_live(bool value) {
  if (m_live == value) {
    return;
  }
  m_live = value;
  emit live_changed();
}

void CommanderPortraitView::set_troop_type(const QString& value) {
  if (m_troop_type == value) {
    return;
  }
  m_troop_type = value;
  emit troop_type_changed();
  update();
}

void CommanderPortraitView::set_nation(const QString& value) {
  if (m_nation == value) {
    return;
  }
  m_nation = value;
  emit nation_changed();
  update();
}

void CommanderPortraitView::set_pose(const QString& value) {
  if (m_pose == value) {
    return;
  }
  m_pose = value;
  emit pose_changed();
  update();
}

void CommanderPortraitView::set_speaking(bool value) {
  if (m_speaking == value) {
    return;
  }
  m_speaking = value;
  pace_redraws();
  emit speaking_changed();
  update();
}

void CommanderPortraitView::set_talking(bool value) {
  if (m_talking == value) {
    return;
  }
  m_talking = value;
  emit talking_changed();
  update();
}
