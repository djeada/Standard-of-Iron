#include "render/gl/instance_buffer_table.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>

#include <algorithm>

#include "render/geom/instance_block.h"
#include "render/geom/packed_pose.h"
#include "render/gl/gl_resource_tracking.h"

namespace Render::GL {

InstanceBufferTable::InstanceBufferTable() = default;
InstanceBufferTable::~InstanceBufferTable() = default;

auto InstanceBufferTable::entry_for(const InstanceBlock& block) -> Entry& {
  if (m_last == nullptr || m_last_id != block.id()) {
    m_last = &m_entries[block.id()];
    m_last_id = block.id();
    m_last->lifetime = block.lifetime();
  }
  return *m_last;
}

auto InstanceBufferTable::is_current(const Entry& entry,
                                     const InstanceBlock& block) noexcept -> bool {
  return entry.uploaded && entry.uploaded_version == block.version();
}

auto InstanceBufferTable::bytes_of(const InstanceBlock& block) -> const std::byte* {
  if (block.data() != nullptr || block.empty()) {
    return block.data();
  }
  m_scratch.resize(block.size_bytes());
  block.write_to(m_scratch);
  return m_scratch.data();
}

auto InstanceBufferTable::resolve(const InstanceBlock* block) -> Buffer* {
  if (block == nullptr || (block->empty() && block->reserved_bytes() == 0)) {
    return nullptr;
  }
  Entry& entry = entry_for(*block);
  if (entry.buffer == nullptr) {
    entry.buffer = std::make_unique<Buffer>(Buffer::Type::Vertex);
  }
  if (!is_current(entry, *block)) {
    const std::byte* const bytes = bytes_of(*block);
    if (block->reserved_bytes() > 0) {

      entry.buffer->reserve(std::max(block->reserved_bytes(), block->size_bytes()));
      entry.buffer->update_sub_data(bytes, block->size_bytes());
    } else {
      entry.buffer->set_data(bytes,
                             block->size_bytes(),
                             block->usage() == InstanceBlock::Usage::Dynamic
                                 ? Buffer::Usage::Dynamic
                                 : Buffer::Usage::Static);
    }
    entry.uploaded_version = block->version();
    entry.uploaded = true;
  }
  return entry.buffer.get();
}

auto InstanceBufferTable::resolve_poses(const InstanceBlock& block) -> BorrowedGlName {
  auto* const gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(
      QOpenGLContext::currentContext());
  if (gl == nullptr || block.empty()) {
    return 0U;
  }
  Entry& entry = entry_for(block);
  if (!is_current(entry, block)) {
    // A picture, because a buffer that a shader reads may be too small for this on
    // some computers. Its last row is filled up.
    constexpr std::size_t k_width = k_baked_bones_per_row * k_bone_texels;
    constexpr std::size_t k_row_bytes = k_width * sizeof(PoseTexel);
    const std::size_t rows = (block.size_bytes() + k_row_bytes - 1U) / k_row_bytes;
    const std::byte* const bytes = bytes_of(block);
    if (bytes != m_scratch.data()) {
      m_scratch.assign(bytes, bytes + block.size_bytes());
    }
    m_scratch.resize(rows * k_row_bytes);
    if (!entry.poses) {
      entry.poses = TextureHandle::create();
    }
    gl->glBindTexture(GL_TEXTURE_2D, entry.poses.id());
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    gl->glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_RGBA16,
                     static_cast<GLsizei>(k_width),
                     static_cast<GLsizei>(rows),
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_SHORT,
                     m_scratch.data());
    note_texture_storage(m_scratch.size(), true);
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    entry.uploaded_version = block.version();
    entry.uploaded = true;
  }
  return entry.poses.id();
}

auto InstanceBufferTable::prewarm(const InstanceBlock& block) -> bool {
  if (QOpenGLContext::currentContext() == nullptr) {
    return false;
  }
  if (block.empty() && block.reserved_bytes() == 0) {
    return true;
  }
  if (block.target() == InstanceBlock::Target::Poses) {
    return resolve_poses(block) != 0U;
  }
  const Buffer* buffer = resolve(&block);
  return buffer != nullptr && buffer->id() != 0U;
}

void InstanceBufferTable::collect_retired() {
  m_last = nullptr;
  if (!m_retirements.sweep_due(GpuLifetimeKind::InstanceBlock)) {
    return;
  }
  for (auto it = m_entries.begin(); it != m_entries.end();) {
    if (it->second.lifetime.expired()) {
      it = m_entries.erase(it);
    } else {
      ++it;
    }
  }
}

} // namespace Render::GL
