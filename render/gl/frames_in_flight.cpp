#include "render/gl/frames_in_flight.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

namespace Render::GL {

void FramesInFlight::wait_for_room() {
  FenceHandle& oldest = m_drawing[m_oldest];
  auto* const context = QOpenGLContext::currentContext();
  if (!oldest || context == nullptr) {
    return;
  }
  // Long enough for any frame worth waiting for. A card that has stopped answering must
  // not take the game down with it.
  constexpr GLuint64 k_longest_wait_ns = 250'000'000ULL;
  (void)context->extraFunctions()->glClientWaitSync(
      static_cast<GLsync>(oldest.get()), GL_SYNC_FLUSH_COMMANDS_BIT, k_longest_wait_ns);
  oldest.reset();
}

void FramesInFlight::frame_submitted() {
  m_drawing[m_oldest] = FenceHandle::insert();
  m_oldest = (m_oldest + 1U) % m_drawing.size();
}

void FramesInFlight::reset() noexcept {
  for (FenceHandle& fence : m_drawing) {
    fence.reset();
  }
  m_oldest = 0;
}

} // namespace Render::GL
