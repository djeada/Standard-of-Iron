#pragma once

#include <QVector3D>

#include <array>
#include <cstdint>
#include <functional>
#include <string_view>
#include <type_traits>
#include <vector>

#include "render/creature/schema/mesh_graph.h"

namespace Render::Creature {

// A bone of whichever skeleton the animal has.
struct FleshBone {
  std::uint8_t index{0};

  constexpr FleshBone() = default;
  template <typename Rig>
    requires std::is_enum_v<Rig>
  constexpr FleshBone(Rig bone) noexcept
      : index(static_cast<std::uint8_t>(bone)) {}
};

// One rounded piece of an animal: a cone with a ball at each end, owned by a bone.
// Equal ends make an ellipsoid. `squash` scales the piece about `a`.
struct Flesh {
  QVector3D a{};
  QVector3D b{};
  float radius_a{0.05F};
  float radius_b{0.05F};
  FleshBone bone{};
  std::uint8_t role{1U};
  float blend{0.035F};
  QVector3D squash{1.0F, 1.0F, 1.0F};
  float fluff{0.0F};
  // Runs smoothly from piece to piece, for a shader that paints more than one stuff on
  // the same surface: 0 up to, not including, 1.
  float tone{0.0F};
  // Takes away from what the pieces before it made: an eye socket, a nostril.
  bool carve{false};
};

// Every piece melts into its neighbours and the result is polygonised as one closed
// surface, so a leg grows out of a flank instead of being pushed into it. Bone weights
// fall off with distance to each piece, which is what makes the joints bend softly.
struct SkinRecipe {
  std::string_view name{};
  std::vector<Flesh> flesh{};
  float cell{0.02F};
  float weight_softness{0.018F};

  // Outward displacement in metres, scaled by the local `fluff`.
  std::function<float(const QVector3D&)> coat{};

  // Where a lock of hair rooted at a spot with this normal and tone ends, seen from its
  // root. Shorter than a millimetre is no lock at all.
  std::function<QVector3D(const QVector3D&, const QVector3D&, float)> lock{};

  // Colour role of a face, given its centre, its normal and the nearest piece's role.
  std::function<std::uint8_t(const QVector3D&, const QVector3D&, std::uint8_t)> paint{};
};

// The closed surface itself. The first texture coordinate of a vertex is the tone of
// the flesh there, the second how open the spot is: 0 deep in a crease, 1 in the open.
struct GrownSkin {
  std::vector<Render::GL::Vertex> vertices{};
  std::vector<std::array<unsigned int, 3>> faces{};
};
[[nodiscard]] auto grow_surface(const SkinRecipe& recipe) -> GrownSkin;

// One node per colour role; together they form the closed surface.
[[nodiscard]] auto
grow_skin(const SkinRecipe& recipe) -> std::vector<Quadruped::MeshNode>;

struct Leaf {
  std::string_view name{};
  FleshBone bone{};
  std::uint8_t outer_role{1U};
  std::uint8_t inner_role{1U};
  QVector3D base{};
  QVector3D tip{};
  QVector3D opening{0.0F, 0.0F, 1.0F};
  float half_width{0.04F};
  float cup{0.35F};
  float fullness{0.40F};
};

// A cupped ear: `opening` is the way the hollow faces.
[[nodiscard]] auto grow_leaf(const Leaf& leaf) -> std::vector<Quadruped::MeshNode>;

// Smooth value noise in [0, 1], and rounded cells in [0, 1] that peak at each centre.
[[nodiscard]] auto coat_noise(const QVector3D& point) noexcept -> float;
[[nodiscard]] auto coat_curls(const QVector3D& point) noexcept -> float;

} // namespace Render::Creature
