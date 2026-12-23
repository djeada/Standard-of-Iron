#pragma once

#include <array>
#include <cstddef>

#include "render/gl/gl_handle.h"

namespace Render::GL {

// Keeps the processor from running ahead of the graphics card.
//
// A driver accepts several frames before it makes anybody wait. When the card is the
// slower of the two, that queue fills up and the game is let in by fits and starts: one
// frame is held back for as long as three take, and the next two rush through. What the
// player sees then moves unevenly and answers late, however many frames are counted.
// With one frame being drawn and one being prepared the card never runs dry, and both
// keep the same pace.
class FramesInFlight {
public:
  // Returns once no more than one frame is still being drawn. Call it before a frame
  // reads the world or the mouse, so that it shows them as they are after the wait.
  void wait_for_room();

  // Call it when all of a frame's commands have been issued.
  void frame_submitted();

  void reset() noexcept;

private:
  // The last two frames. The older one is next to be waited for and replaced.
  std::array<FenceHandle, 2> m_drawing;
  std::size_t m_oldest{0};
};

} // namespace Render::GL
