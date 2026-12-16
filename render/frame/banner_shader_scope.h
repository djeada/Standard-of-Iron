#pragma once

#include "render/frame/frame_submitter.h"
#include "render/frame/submitter.h"

namespace Render::GL {

struct BannerShaderScope {
  explicit BannerShaderScope(ISubmitter& submitter, Shader* shader) {
    if (shader == nullptr) {
      return;
    }

    ISubmitter* sink = submitter.unwrap_submitter();
    if (sink == nullptr) {
      sink = &submitter;
    }

    if (auto* queue = dynamic_cast<QueueSubmitter*>(sink)) {
      m_queue = queue;
      m_previous_queue_shader = queue->shader();
      queue->set_shader(shader);
      return;
    }

    m_renderer = dynamic_cast<FrameSubmitter*>(sink);
    if (m_renderer != nullptr) {
      m_previous_renderer_shader = m_renderer->get_current_shader();
      m_renderer->set_current_shader(shader);
    }
  }

  ~BannerShaderScope() {
    if (m_queue != nullptr) {
      m_queue->set_shader(m_previous_queue_shader);
    }
    if (m_renderer != nullptr) {
      m_renderer->set_current_shader(m_previous_renderer_shader);
    }
  }

private:
  QueueSubmitter* m_queue = nullptr;
  Shader* m_previous_queue_shader = nullptr;
  FrameSubmitter* m_renderer = nullptr;
  Shader* m_previous_renderer_shader = nullptr;
};

} // namespace Render::GL
