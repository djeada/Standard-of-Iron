#include "render/geom/rigged_detail.h"

#include <array>
#include <cmath>
#include <cstring>

#include "render/geom/detail_build.h"

namespace Render::GL {

namespace {

// A corner while the versions are made.
struct Loose {
  RiggedVertex vertex;
  // The whole number in front of the first texture coordinate, which picks a pattern.
  std::int32_t pattern{0};
};
static_assert(sizeof(Loose) % sizeof(std::uint32_t) == 0U);

constexpr auto word(std::size_t byte) -> std::size_t {
  return byte / sizeof(std::uint32_t);
}

constexpr std::size_t k_words = word(sizeof(Loose));
constexpr std::array<std::size_t, 2> k_color_and_pattern{
    word(offsetof(RiggedVertex, color_role)), word(offsetof(Loose, pattern))};

} // namespace

auto add_coarser_versions(std::vector<RiggedVertex>& vertices,
                          std::vector<std::uint32_t>& indices,
                          std::span<const QMatrix4x4> poses,
                          std::size_t bone_count) -> DetailLevels {
  std::vector<std::uint32_t> rows(vertices.size() * k_words);
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    const Loose loose{
        .vertex = vertices[i],
        .pattern = static_cast<std::int32_t>(std::floor(vertices[i].tex_coord[0]))};
    std::memcpy(&rows[i * k_words], &loose, sizeof(loose));
  }
  const MovingCorners moving{.bones = word(offsetof(RiggedVertex, bone_indices)),
                             .weights = word(offsetof(RiggedVertex, bone_weights)),
                             .tex_coord = word(offsetof(RiggedVertex, tex_coord)),
                             .poses = poses,
                             .bone_count = bone_count};
  const DetailLevels levels = add_coarser_versions(
      {.words = k_words,
       .position = word(offsetof(RiggedVertex, position_bone_local)),
       .normal = word(offsetof(RiggedVertex, normal_bone_local)),
       .kind = k_color_and_pattern,
       .may_turn = true,
       .moving = &moving},
      rows,
      indices);
  // All of them, because the first ones have changed places as well.
  vertices.resize(rows.size() / k_words);
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    std::memcpy(&vertices[i], &rows[i * k_words], sizeof(RiggedVertex));
  }
  return levels;
}

} // namespace Render::GL
