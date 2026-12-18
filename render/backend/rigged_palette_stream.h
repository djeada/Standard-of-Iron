#pragma once

#include <QMatrix4x4>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace Render::GL::BackendPipelines {

// A draw queue owns immutable palettes for its entire playback. The same
// matrices can therefore be referenced by bodies, equipment and shadow passes
// until either the queue changes or the GL stream is replaced.
class RiggedPaletteStream {
public:
  void reset() {
    m_offsets.clear();
    m_pending.clear();
  }

  void begin_batch(std::size_t first_matrix, std::size_t bones) {
    m_first_matrix = first_matrix;
    m_bones = bones;
    m_pending.clear();
  }

  [[nodiscard]] auto reference(const QMatrix4x4* matrices) -> std::uint32_t {
    const auto offset = m_first_matrix + m_pending.size() * m_bones;
    const auto [it, inserted] = m_offsets.try_emplace(
        Key{matrices, m_bones}, static_cast<std::uint32_t>(offset));
    if (inserted) {
      m_pending.push_back(matrices);
    }
    return it->second;
  }

  [[nodiscard]] auto pending() const noexcept -> const std::vector<const QMatrix4x4*>& {
    return m_pending;
  }

private:
  struct Key {
    const QMatrix4x4* matrices;
    std::size_t bones;
    auto operator==(const Key&) const -> bool = default;
  };
  struct Hash {
    auto operator()(Key key) const noexcept -> std::size_t {
      return std::hash<const QMatrix4x4*>{}(key.matrices) ^ (key.bones * 0x9E3779B9U);
    }
  };
  std::size_t m_first_matrix{0};
  std::size_t m_bones{0};
  std::unordered_map<Key, std::uint32_t, Hash> m_offsets;
  std::vector<const QMatrix4x4*> m_pending;
};

} // namespace Render::GL::BackendPipelines
