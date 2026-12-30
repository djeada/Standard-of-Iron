#include "render/gl/frame_stream.h"

#include <QDebug>
#include <QOpenGLContext>

#include <algorithm>
#include <bit>
#include <cstring>

#include "render/gl/gl_resource_tracking.h"

namespace Render::GL {

namespace {

// A big battle writes about 1.5 MB in a frame, most of it for its creatures.
constexpr std::size_t k_block_bytes = std::size_t{1} << 20U;
constexpr std::size_t k_texel_block_bytes = std::size_t{1} << 21U;
// No vertex attribute and no shader needs data to be aligned to more than this.
constexpr std::size_t k_alignment = 16U;
constexpr std::size_t k_share_texel_bytes = 4U * sizeof(std::uint16_t);

} // namespace

auto FrameStream::initialize() -> bool {
  if (m_initialized) {
    return true;
  }
  if (QOpenGLContext::currentContext() == nullptr) {
    qWarning() << "FrameStream::initialize called without a GL context";
    return false;
  }
  initializeOpenGLFunctions();

  // More than a float can count exactly is of no use.
  constexpr GLint k_smallest_allowed = 65536;
  constexpr GLint k_exact_in_a_float = 1 << 24;
  GLint visible = 0;
  glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &visible);
  m_max_texel_bytes = static_cast<std::size_t>(
                          std::clamp(visible, k_smallest_allowed, k_exact_in_a_float)) *
                      k_share_texel_bytes;
  for (Turn& turn : m_turns) {
    add_block(turn, k_block_bytes);
    add_texel_block(turn);
  }
  m_initialized = true;
  return true;
}

void FrameStream::shutdown() {
  m_turns = {};
  m_turn = 0;
  m_initialized = false;
}

void FrameStream::begin_frame() {
  if (!m_initialized) {
    return;
  }
  ++m_frame;
  m_turn = (m_turn + 1U) % k_turns;
  Turn& turn = m_turns[m_turn];
  if (turn.drawn) {
    // The card is two frames behind at most, so this returns at once. Long enough for
    // any frame worth waiting for: a card that has stopped answering must not take the
    // game down with it.
    constexpr GLuint64 k_longest_wait_ns = 250'000'000ULL;
    (void)glClientWaitSync(static_cast<GLsync>(turn.drawn.get()),
                           GL_SYNC_FLUSH_COMMANDS_BIT,
                           k_longest_wait_ns);
    turn.drawn.reset();
  }
  for (Block& block : turn.blocks) {
    block.used = 0;
  }
  turn.open_block = 0;
  turn.used_texel_blocks = 0;
}

void FrameStream::end_frame() {
  if (m_initialized) {
    m_turns[m_turn].drawn = FenceHandle::insert();
  }
}

auto FrameStream::write(const void* data, std::size_t bytes) -> Place {
  if (!m_initialized || data == nullptr || bytes == 0U) {
    return {};
  }
  Turn& turn = m_turns[m_turn];
  const auto has_room = [&] {
    const Block& block = turn.blocks[turn.open_block];
    return block.capacity - block.used >= bytes;
  };
  while (turn.open_block < turn.blocks.size() && !has_room()) {
    ++turn.open_block;
  }
  if (turn.open_block == turn.blocks.size()) {
    add_block(turn, bytes);
  }
  Block& block = turn.blocks[turn.open_block];
  const Place place{.buffer = block.buffer.id(), .offset = block.used};
  glBindBuffer(GL_ARRAY_BUFFER, place.buffer);
  fill(GL_ARRAY_BUFFER, place.offset, data, bytes);
  block.used = std::min(
      block.capacity, (place.offset + bytes + k_alignment - 1U) & ~(k_alignment - 1U));
  return place;
}

void FrameStream::fill(GLenum target,
                       std::size_t offset,
                       const void* data,
                       std::size_t bytes) {
  const auto start = static_cast<GLintptr>(offset);
  const auto size = static_cast<GLsizeiptr>(bytes);
  // The driver need not wait for anything or keep the old contents. Any other way of
  // writing between two draws makes the card finish the first before it may start the
  // second.
  void* const room = glMapBufferRange(target,
                                      start,
                                      size,
                                      GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT |
                                          GL_MAP_UNSYNCHRONIZED_BIT);
  note_mapped_buffer_range(room != nullptr ? bytes : 0U);
  if (room != nullptr) {
    std::memcpy(room, data, bytes);
  }
  // False when the memory was lost meanwhile, for instance to a change of resolution.
  if (room == nullptr || glUnmapBuffer(target) != GL_TRUE) {
    glBufferSubData(target, start, size, data);
  }
  note_buffer_transfer(bytes);
}

auto FrameStream::write_texels(const void* data, std::size_t bytes) -> Texels {
  if (!m_initialized || data == nullptr || bytes == 0U || bytes > m_max_texel_bytes) {
    return {};
  }
  Turn& turn = m_turns[m_turn];
  if (turn.used_texel_blocks == turn.texel_blocks.size()) {
    add_texel_block(turn);
  }
  TexelBlock& block = turn.texel_blocks[turn.used_texel_blocks++];
  if (block.capacity < bytes) {
    reserve_texels(block, bytes);
  }
  // Unlike in write(), the data goes to the card's own memory, because every vertex of
  // every pass reads it again. Letting the card fetch it takes a third less of its time
  // than handing it over.
  glBindBuffer(GL_COPY_READ_BUFFER, block.waiting.id());
  glBindBuffer(GL_COPY_WRITE_BUFFER, block.buffer.id());
  fill(GL_COPY_READ_BUFFER, 0U, data, bytes);
  glCopyBufferSubData(
      GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, 0, static_cast<GLsizeiptr>(bytes));
  glBindBuffer(GL_COPY_READ_BUFFER, 0);
  glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
  return {.floats = block.floats.id(), .shares = block.shares.id()};
}

void FrameStream::add_block(Turn& turn, std::size_t bytes) {
  Block& block = turn.blocks.emplace_back();
  block.buffer = BufferHandle::create();
  block.capacity = std::max(k_block_bytes, std::bit_ceil(bytes));
  glBindBuffer(GL_ARRAY_BUFFER, block.buffer.id());
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(block.capacity),
               nullptr,
               GL_STREAM_DRAW);
  note_buffer_storage(block.capacity, false);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void FrameStream::add_texel_block(Turn& turn) {
  TexelBlock& block = turn.texel_blocks.emplace_back();
  block.waiting = BufferHandle::create();
  block.buffer = BufferHandle::create();
  block.floats = TextureHandle::create();
  block.shares = TextureHandle::create();
  reserve_texels(block, std::min(k_texel_block_bytes, m_max_texel_bytes));
}

void FrameStream::reserve_texels(TexelBlock& block, std::size_t bytes) {
  block.capacity = std::bit_ceil(bytes);
  const auto size = static_cast<GLsizeiptr>(block.capacity);
  // The first lies in the computer's memory, the second in the card's.
  glBindBuffer(GL_COPY_READ_BUFFER, block.waiting.id());
  glBufferData(GL_COPY_READ_BUFFER, size, nullptr, GL_STREAM_READ);
  glBindBuffer(GL_COPY_READ_BUFFER, 0);
  glBindBuffer(GL_TEXTURE_BUFFER, block.buffer.id());
  glBufferData(GL_TEXTURE_BUFFER, size, nullptr, GL_STATIC_COPY);
  note_buffer_storage(2U * block.capacity, false);
  glBindTexture(GL_TEXTURE_BUFFER, block.floats.id());
  glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, block.buffer.id());
  glBindTexture(GL_TEXTURE_BUFFER, block.shares.id());
  glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA16, block.buffer.id());
  glBindTexture(GL_TEXTURE_BUFFER, 0);
  glBindBuffer(GL_TEXTURE_BUFFER, 0);
}

} // namespace Render::GL
