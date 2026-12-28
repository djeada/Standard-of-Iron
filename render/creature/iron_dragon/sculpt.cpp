#include "sculpt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <numbers>
#include <utility>

namespace Render::GL::IronDragon {

void Pull::add(Bone bone, float weight) {
  m_share[static_cast<std::size_t>(bone)] += weight;
}

void Pull::add(const Pull& other, float weight) {
  for (std::size_t i = 0; i < m_share.size(); ++i) {
    m_share[i] += other.m_share[i] * weight;
  }
}

void Pull::apply(RiggedVertex& vertex) const {
  auto share = m_share;
  float total = 0.F;
  for (std::size_t slot = 0; slot < vertex.bone_weights.size(); ++slot) {
    auto const best = std::max_element(share.begin(), share.end());
    vertex.bone_indices[slot] = static_cast<std::uint8_t>(best - share.begin());
    vertex.bone_weights[slot] = *best;
    total += *best;
    *best = 0.F;
  }
  for (float& weight : vertex.bone_weights) {
    weight /= total;
  }
}

auto corner(V at, V normal, float u, float v, Role role) -> RiggedVertex {
  RiggedVertex vertex;
  vertex.position_bone_local = {at.x(), at.y(), at.z()};
  vertex.normal_bone_local = {normal.x(), normal.y(), normal.z()};
  vertex.tex_coord = {std::clamp(u, 0.F, .999F), v};
  vertex.color_role = static_cast<std::uint8_t>(role);
  return vertex;
}

auto Sculpt::fewer(int count, int least) const -> int {
  return std::max(least, static_cast<int>(static_cast<float>(count) / m_grain));
}

void Sculpt::grow(Creature::SkinRecipe recipe) {
  // What is thinner than the cells it is grown from would be lost. Make it stouter.
  recipe.cell *= m_grain;
  float const thinnest = .62F * recipe.cell;
  for (auto& piece : recipe.flesh) {
    piece.radius_a = std::max(piece.radius_a, piece.carve ? 0.F : thinnest);
    piece.radius_b = std::max(piece.radius_b, piece.carve ? 0.F : thinnest);
  }
  auto const skin = Creature::grow_surface(recipe);
  auto const first = static_cast<std::uint32_t>(m_vertices.size());
  for (auto const& grown : skin.vertices) {
    RiggedVertex vertex;
    vertex.position_bone_local = grown.position;
    vertex.normal_bone_local = grown.normal;
    vertex.tex_coord = grown.tex_coord;
    vertex.bone_indices = grown.bone_indices;
    vertex.bone_weights = grown.bone_weights;
    vertex.color_role = static_cast<std::uint8_t>(Role::Body);
    m_vertices.push_back(vertex);
  }
  for (auto const& face : skin.faces) {
    for (unsigned const index : face) {
      m_indices.push_back(first + index);
    }
  }
}

void Sculpt::stem(const Stem& stem) {
  auto const first = static_cast<std::uint32_t>(m_vertices.size());
  auto const sides = static_cast<std::uint32_t>(fewer(stem.sides, 3));
  auto const steps = static_cast<std::uint32_t>(fewer(stem.steps, 2));
  V side;
  for (std::uint32_t i = 0; i <= steps; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(steps);
    V const at = stem.path(t);
    V const along =
        (stem.path(std::min(t + .02F, 1.F)) - stem.path(std::max(t - .02F, 0.F)))
            .normalized();
    // Carry the side over from ring to ring, or a bent stem twists.
    V const hint =
        i == 0 ? (std::abs(along.y()) < .8F ? V{0, 1, 0} : V{1, 0, 0}) : side;
    side = (hint - along * V::dotProduct(hint, along)).normalized();
    V const other = V::crossProduct(along, side);
    float const radius = stem.radius(t);
    Pull const pull = stem.pull(t);
    for (std::uint32_t j = 0; j < sides; ++j) {
      float const angle = static_cast<float>(j) / static_cast<float>(sides) * 2.F *
                          std::numbers::pi_v<float>;
      V const out = side * std::cos(angle) + other * std::sin(angle);
      auto vertex =
          corner(at + out * radius, out, stem.tone < 0 ? t : stem.tone, 1.F, stem.role);
      pull.apply(vertex);
      m_vertices.push_back(vertex);
    }
  }
  auto const ring = [&](std::uint32_t row, std::uint32_t column) {
    return first + row * sides + column % sides;
  };
  for (std::uint32_t i = 0; i < steps; ++i) {
    for (std::uint32_t j = 0; j < sides; ++j) {
      m_indices.insert(m_indices.end(),
                       {ring(i, j),
                        ring(i, j + 1),
                        ring(i + 1, j + 1),
                        ring(i, j),
                        ring(i + 1, j + 1),
                        ring(i + 1, j)});
    }
  }
  for (std::uint32_t j = 1; j + 1 < sides; ++j) {
    m_indices.insert(m_indices.end(), {ring(0, 0), ring(0, j + 1), ring(0, j)});
    m_indices.insert(m_indices.end(),
                     {ring(steps, 0), ring(steps, j), ring(steps, j + 1)});
  }
}

void Sculpt::spike(
    Bone bone, Role role, V root, V bow, V tip, float radius, int sides) {
  stem({.path =
            [=](float t) {
              return root * ((1 - t) * (1 - t)) + bow * (2 * t * (1 - t)) +
                     tip * (t * t);
            },
        .radius = [=](float t) { return radius * (1.F - std::pow(t, 1.35F)) + .0015F; },
        .pull =
            [=](float) {
              Pull pull;
              pull.add(bone, 1.F);
              return pull;
            },
        .role = role,
        .steps = 5,
        .sides = sides});
}

void Sculpt::bead(Bone bone, Role role, V centre, float radius) {
  Pull pull;
  pull.add(bone, 1.F);
  stem({.path = [=](float t) { return centre + V{0, 0, radius * (2.F * t - 1.F)}; },
        .radius =
            [=](float t) {
              float const z = 2.F * t - 1.F;
              return radius * std::sqrt(std::max(1.F - z * z, .002F));
            },
        .pull = [=](float) { return pull; },
        .role = role,
        .steps = 6,
        .sides = 10,
        .tone = 0.F});
}

void Sculpt::sheet(int rows,
                   int columns,
                   const std::function<RiggedVertex(int, int)>& corner_at) {
  auto const first = static_cast<std::uint32_t>(m_vertices.size());
  auto const wide = static_cast<std::uint32_t>(columns + 1);
  // All of it is wound the same way, so that its normals agree from edge to edge.
  V facing;
  for (int row = 0; row <= rows; ++row) {
    for (int column = 0; column <= columns; ++column) {
      m_vertices.push_back(corner_at(row, column));
    }
  }
  auto const place = [&](std::uint32_t index) {
    auto const& p = m_vertices[index].position_bone_local;
    return V{p[0], p[1], p[2]};
  };
  for (std::uint32_t row = 0; row < static_cast<std::uint32_t>(rows); ++row) {
    for (std::uint32_t column = 0; column + 1 < wide; ++column) {
      std::uint32_t const a = first + row * wide + column;
      for (auto const& face : {std::array{a, a + 1, a + wide + 1},
                               std::array{a, a + wide + 1, a + wide}}) {
        V const normal = V::crossProduct(place(face[1]) - place(face[0]),
                                         place(face[2]) - place(face[0]));
        facing += normal;
        m_indices.insert(m_indices.end(), face.begin(), face.end());
        for (std::uint32_t const index : face) {
          auto& sum = m_vertices[index].normal_bone_local;
          sum = {sum[0] + normal.x(), sum[1] + normal.y(), sum[2] + normal.z()};
        }
      }
    }
  }
  float const up = facing.y() < 0.F ? -1.F : 1.F;
  for (std::size_t i = first; i < m_vertices.size(); ++i) {
    auto& n = m_vertices[i].normal_bone_local;
    V const normal = V{n[0], n[1], n[2]}.normalized() * up;
    n = {normal.x(), normal.y(), normal.z()};
  }
}

auto dragon_mesh() -> RiggedMesh& {
  static auto const mesh = [] {
    // Versions for closer and further away, each made from scratch out of larger cells.
    // How far their surface is off follows from the size of those.
    constexpr std::array<float, 4> k_grains{1.F, 1.7F, 3.F, 5.F};
    std::array<std::future<Sculpt>, k_grains.size()> versions;
    for (std::size_t i = 0; i < k_grains.size(); ++i) {
      versions[i] = std::async(std::launch::async, [grain = k_grains[i]] {
        Sculpt sculpt(grain);
        add_body(sculpt);
        add_skull(sculpt);
        add_wings(sculpt);
        return sculpt;
      });
    }
    std::vector<RiggedVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<DetailLevel> levels;
    for (std::size_t i = 0; i < k_grains.size(); ++i) {
      Sculpt const sculpt = versions[i].get();
      auto const first = static_cast<std::uint32_t>(vertices.size());
      levels.push_back(
          {.first_index = static_cast<std::uint32_t>(indices.size()),
           .index_count = static_cast<std::uint32_t>(sculpt.indices().size()),
           .error = i == 0 ? 0.F : .006F * k_grains[i]});
      vertices.insert(
          vertices.end(), sculpt.vertices().begin(), sculpt.vertices().end());
      for (std::uint32_t const index : sculpt.indices()) {
        indices.push_back(first + index);
      }
    }
    return std::make_unique<RiggedMesh>(
        std::move(vertices), std::move(indices), DetailLevels(levels));
  }();
  return *mesh;
}

} // namespace Render::GL::IronDragon
