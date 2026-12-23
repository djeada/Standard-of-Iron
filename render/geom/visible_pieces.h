#pragma once

#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "render/geom/mesh.h"
#include "render/geom/view_volume.h"

namespace Render::GL {

// The stretches of its index list a mesh is drawn from in one view: those of the pieces
// that can be seen. Pieces that follow each other in the list make one stretch.
class VisiblePieces {
public:
  // In the order of the list, which is what see-through meshes need.
  template <typename Shows>
  void find(const Mesh& mesh, const Shows& shows) {
    clear();
    for (const MeshPiece& piece : mesh.pieces()) {
      if (shows(piece)) {
        add(piece);
      }
    }
  }

  // Roughly from near to far, so that what is near hides what is behind it before that
  // is painted.
  void find_near_first(const Mesh& mesh, const ViewVolume& view) {
    clear();
    m_seen.clear();
    std::uint32_t furthest = 0;
    for (const MeshPiece& piece : mesh.pieces()) {
      if (view.shows(piece.low, piece.high)) {
        const std::uint32_t ring = ring_of(piece, view.eye());
        m_seen.emplace_back(ring, &piece);
        furthest = std::max(furthest, ring);
      }
    }
    for (std::uint32_t ring = 0; ring <= furthest; ++ring) {
      for (const auto& [at, piece] : m_seen) {
        if (at == ring) {
          add(*piece);
        }
      }
    }
  }

  [[nodiscard]] auto empty() const noexcept -> bool { return m_counts.empty(); }
  [[nodiscard]] auto stretches() const noexcept -> std::size_t {
    return m_counts.size();
  }
  [[nodiscard]] auto index_count() const noexcept -> std::size_t { return m_indices; }

  // How many indices each stretch has, and with which one it starts.
  [[nodiscard]] auto counts() const noexcept -> const std::vector<std::int32_t>& {
    return m_counts;
  }
  [[nodiscard]] auto firsts() const noexcept -> const std::vector<std::uint32_t>& {
    return m_firsts;
  }

private:
  void clear() {
    m_counts.clear();
    m_firsts.clear();
    m_indices = 0;
    m_end = 0;
  }

  void add(const MeshPiece& piece) {
    if (piece.index_count == 0U) {
      return;
    }
    if (!m_counts.empty() && piece.first_index == m_end) {
      m_counts.back() += static_cast<std::int32_t>(piece.index_count);
    } else {
      m_counts.push_back(static_cast<std::int32_t>(piece.index_count));
      m_firsts.push_back(piece.first_index);
    }
    m_end = piece.first_index + piece.index_count;
    m_indices += piece.index_count;
  }

  // Each ring around the eye is as wide as everything within it.
  [[nodiscard]] static auto ring_of(const MeshPiece& piece,
                                    const QVector3D& eye) -> std::uint32_t {
    constexpr float k_first_ring = 24.0F;
    const QVector3D nearest(std::clamp(eye.x(), piece.low.x(), piece.high.x()),
                            std::clamp(eye.y(), piece.low.y(), piece.high.y()),
                            std::clamp(eye.z(), piece.low.z(), piece.high.z()));
    float reach = (nearest - eye).length() / k_first_ring;
    std::uint32_t ring = 0;
    for (; reach > 1.0F; reach *= 0.5F) {
      ++ring;
    }
    return ring;
  }

  std::vector<std::int32_t> m_counts;
  std::vector<std::uint32_t> m_firsts;
  std::vector<std::pair<std::uint32_t, const MeshPiece*>> m_seen;
  std::size_t m_indices{0};
  std::uint32_t m_end{0};
};

} // namespace Render::GL
