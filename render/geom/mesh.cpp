#include "render/geom/mesh.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <vector>

#include "render/geom/gpu_lifetime.h"

namespace Render::GL {

namespace {

auto next_mesh_id() -> std::uint64_t {
  static std::atomic<std::uint64_t> next{1};
  return next.fetch_add(1, std::memory_order_relaxed);
}

auto position_of(const Vertex& vertex) -> QVector3D {
  return {vertex.position[0], vertex.position[1], vertex.position[2]};
}

struct Box {
  static constexpr float k_far = std::numeric_limits<float>::max();
  QVector3D low{k_far, k_far, k_far};
  QVector3D high{-k_far, -k_far, -k_far};

  void include(const Vertex& vertex) {
    const QVector3D position = position_of(vertex);
    for (int axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], position[axis]);
      high[axis] = std::max(high[axis], position[axis]);
    }
  }
};

} // namespace

Mesh::Mesh(const std::vector<Vertex>& vertices,
           const std::vector<unsigned int>& indices)
    : m_vertices(vertices)
    , m_indices(indices)
    , m_id(next_mesh_id())
    , m_lifetime(make_gpu_lifetime(GpuLifetimeKind::Mesh)) {
  m_coarser.levels = DetailLevels(static_cast<std::uint32_t>(m_indices.size()));
  m_whole.index_count = static_cast<std::uint32_t>(m_indices.size());
  if (m_vertices.empty()) {
    return;
  }
  Box box;
  for (const Vertex& vertex : m_vertices) {
    box.include(vertex);
  }
  m_whole.low = box.low;
  m_whole.high = box.high;
  m_bounds_center = (box.low + box.high) * 0.5F;
  for (const Vertex& vertex : m_vertices) {
    m_bounds_radius =
        std::max(m_bounds_radius, (position_of(vertex) - m_bounds_center).length());
  }
}

void Mesh::cut_into_pieces(std::span<const std::uint32_t> index_counts) {
  m_pieces.clear();
  std::uint32_t first = 0;
  for (const std::uint32_t count : index_counts) {
    Box box;
    for (std::uint32_t i = first; i < first + count; ++i) {
      box.include(m_vertices[m_indices[i]]);
    }
    if (count != 0U) {
      m_pieces.push_back({box.low, box.high, first, count});
    }
    first += count;
  }
}

Mesh::~Mesh() = default;

auto join_as_pieces(std::span<const std::unique_ptr<Mesh>> parts)
    -> std::unique_ptr<Mesh> {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  std::vector<std::uint32_t> pieces;
  for (const std::unique_ptr<Mesh>& part : parts) {
    if (part == nullptr) {
      continue;
    }
    const auto first = static_cast<unsigned int>(vertices.size());
    vertices.insert(
        vertices.end(), part->get_vertices().begin(), part->get_vertices().end());
    for (const unsigned int index : part->get_indices()) {
      indices.push_back(first + index);
    }
    pieces.push_back(static_cast<std::uint32_t>(part->get_indices().size()));
  }
  if (indices.empty()) {
    return nullptr;
  }
  auto mesh = std::make_unique<Mesh>(vertices, indices);
  mesh->cut_into_pieces(pieces);
  return mesh;
}

auto create_quad_mesh() -> std::unique_ptr<Mesh> {
  std::vector<Vertex> const vertices = {

      {{-1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}},
      {{1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}},
      {{1.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 1.0F}},
      {{-1.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 1.0F}}};

  std::vector<unsigned int> const indices = {0, 1, 2, 2, 3, 0};

  return std::make_unique<Mesh>(vertices, indices);
}

auto create_cube_mesh() -> std::unique_ptr<Mesh> {

  struct Face {
    QVector3D normal;
    std::array<QVector3D, 4> corners;
  };
  const std::array<Face, 6> faces{{
      {{0.0F, 0.0F, 1.0F},
       {{{-1.0F, -1.0F, 1.0F},
         {1.0F, -1.0F, 1.0F},
         {1.0F, 1.0F, 1.0F},
         {-1.0F, 1.0F, 1.0F}}}},
      {{0.0F, 0.0F, -1.0F},
       {{{1.0F, -1.0F, -1.0F},
         {-1.0F, -1.0F, -1.0F},
         {-1.0F, 1.0F, -1.0F},
         {1.0F, 1.0F, -1.0F}}}},
      {{1.0F, 0.0F, 0.0F},
       {{{1.0F, -1.0F, 1.0F},
         {1.0F, -1.0F, -1.0F},
         {1.0F, 1.0F, -1.0F},
         {1.0F, 1.0F, 1.0F}}}},
      {{-1.0F, 0.0F, 0.0F},
       {{{-1.0F, -1.0F, -1.0F},
         {-1.0F, -1.0F, 1.0F},
         {-1.0F, 1.0F, 1.0F},
         {-1.0F, 1.0F, -1.0F}}}},
      {{0.0F, 1.0F, 0.0F},
       {{{-1.0F, 1.0F, 1.0F},
         {1.0F, 1.0F, 1.0F},
         {1.0F, 1.0F, -1.0F},
         {-1.0F, 1.0F, -1.0F}}}},
      {{0.0F, -1.0F, 0.0F},
       {{{-1.0F, -1.0F, -1.0F},
         {1.0F, -1.0F, -1.0F},
         {1.0F, -1.0F, 1.0F},
         {-1.0F, -1.0F, 1.0F}}}},
  }};
  constexpr std::array<std::array<float, 2>, 4> k_uv{
      {{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}}};

  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve(24);
  indices.reserve(36);
  for (const Face& face : faces) {
    auto const base = static_cast<unsigned int>(vertices.size());
    for (std::size_t corner = 0; corner < face.corners.size(); ++corner) {
      const QVector3D& p = face.corners[corner];
      vertices.push_back({{p.x(), p.y(), p.z()},
                          {face.normal.x(), face.normal.y(), face.normal.z()},
                          {k_uv[corner][0], k_uv[corner][1]}});
    }
    for (unsigned int const offset : {0U, 1U, 2U, 2U, 3U, 0U}) {
      indices.push_back(base + offset);
    }
  }

  return std::make_unique<Mesh>(vertices, indices);
}

auto create_plane_mesh(float width,
                       float height,
                       int subdivisions) -> std::unique_ptr<Mesh> {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;

  float const half_width = width * 0.5F;
  float const half_height = height * 0.5F;

  for (int z = 0; z <= subdivisions; ++z) {
    for (int x = 0; x <= subdivisions; ++x) {
      float x_pos = (x / static_cast<float>(subdivisions)) * width - half_width;
      float z_pos = (z / static_cast<float>(subdivisions)) * height - half_height;

      vertices.push_back({{x_pos, 0.0F, z_pos},
                          {0.0F, 1.0F, 0.0F},
                          {x / static_cast<float>(subdivisions),
                           z / static_cast<float>(subdivisions)}});
    }
  }

  for (int z = 0; z < subdivisions; ++z) {
    for (int x = 0; x < subdivisions; ++x) {
      int top_left = z * (subdivisions + 1) + x;
      int top_right = top_left + 1;
      int bottom_left = (z + 1) * (subdivisions + 1) + x;
      int bottom_right = bottom_left + 1;

      indices.push_back(top_left);
      indices.push_back(bottom_left);
      indices.push_back(top_right);

      indices.push_back(top_right);
      indices.push_back(bottom_left);
      indices.push_back(bottom_right);
    }
  }

  return std::make_unique<Mesh>(vertices, indices);
}

} // namespace Render::GL
