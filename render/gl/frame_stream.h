#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "render/gl/gl_handle.h"

namespace Render::GL {

// Carries what the graphics card has to be told anew in every frame: where buildings
// stand, how people move, where arrows fly.
//
// The memory is asked for once and then used in turns, one part for each frame. So a
// frame never overwrites what the card is still reading, and the game never asks for
// memory while it runs. A card that is asked for some stops drawing until it has found
// and cleared it: a buffer of 16 MB that was replaced each time it was full used to
// hold up one frame in sixty by 25 ms.
class FrameStream : protected QOpenGLFunctions_3_3_Core {
public:
  // One frame is being prepared while the card may still have two to draw.
  static constexpr std::size_t k_turns = 3;

  struct Place {
    BorrowedGlName buffer{0};
    std::size_t offset{0};

    [[nodiscard]] explicit operator bool() const noexcept { return buffer != 0U; }
    [[nodiscard]] auto after(std::size_t bytes) const noexcept -> Place {
      return {.buffer = buffer, .offset = offset + bytes};
    }
  };

  // Two views of the same memory for shaders: texels of four floats, and texels of four
  // 16-bit numbers that stand for 0 to 1.
  struct Texels {
    BorrowedGlName floats{0};
    BorrowedGlName shares{0};

    [[nodiscard]] explicit operator bool() const noexcept { return floats != 0U; }
  };

  // Needs the context the frames are drawn in. Asks for enough memory for a big battle.
  auto initialize() -> bool;
  void shutdown();

  // Moves on to the memory that was written longest ago, once the card is done with it.
  void begin_frame();
  // Counts them.
  [[nodiscard]] auto frame() const noexcept -> std::uint64_t { return m_frame; }
  // To be called when all that reads this frame's memory has been drawn.
  void end_frame();

  // Both copy the data to where the card can read it until the end of the frame, and
  // texels also in the one after that. They return nothing valid when there is nothing
  // to copy. write() may be called at any time; write_texels() is meant for large
  // pieces, before the first draw.
  [[nodiscard]] auto write(const void* data, std::size_t bytes) -> Place;
  [[nodiscard]] auto write_texels(const void* data, std::size_t bytes) -> Texels;

  // How much a shader can see of one write_texels() on this computer.
  [[nodiscard]] auto max_texel_bytes() const noexcept -> std::size_t {
    return m_max_texel_bytes;
  }

private:
  struct Block {
    BufferHandle buffer;
    std::size_t capacity{0};
    std::size_t used{0};
  };
  struct TexelBlock {
    BufferHandle buffer;
    TextureHandle floats;
    TextureHandle shares;
    std::size_t capacity{0};
    // Where the data waits for the card to fetch it.
    BufferHandle waiting;
  };
  struct Turn {
    std::vector<Block> blocks;
    std::vector<TexelBlock> texel_blocks;
    // The first block that may have room left, and the texel blocks in use.
    std::size_t open_block{0};
    std::size_t used_texel_blocks{0};
    FenceHandle drawn;
  };

  void add_block(Turn& turn, std::size_t bytes);
  void add_texel_block(Turn& turn);
  void reserve_texels(TexelBlock& block, std::size_t bytes);
  // Into the buffer that is bound to `target`, at a place that nothing reads yet.
  void fill(GLenum target, std::size_t offset, const void* data, std::size_t bytes);

  std::array<Turn, k_turns> m_turns;
  std::size_t m_turn{0};
  std::uint64_t m_frame{0};
  std::size_t m_max_texel_bytes{0};
  bool m_initialized{false};
};

} // namespace Render::GL
