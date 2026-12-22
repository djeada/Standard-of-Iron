#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

#include "render/creature/schema/mesh_graph.h"
#include "render/creature/wildlife/wildlife_rig.h"

namespace Render::Wildlife {

// One rounded piece of an animal: a cone with a ball at each end, owned by a bone.
// Equal ends make an ellipsoid. `squash` scales the piece about `a`.
struct Flesh {
  QVector3D a{};
  QVector3D b{};
  float radius_a{0.05F};
  float radius_b{0.05F};
  Bone bone{Bone::Body};
  std::uint8_t role{1U};
  float blend{0.035F};
  QVector3D squash{1.0F, 1.0F, 1.0F};
  float fluff{0.0F};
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

  // Colour role of a face, given its centre, its normal and the nearest piece's role.
  std::function<std::uint8_t(const QVector3D&, const QVector3D&, std::uint8_t)> paint{};
};

// One node per colour role; together they form the closed surface.
[[nodiscard]] auto grow_skin(const SkinRecipe& recipe)
    -> std::vector<Render::Creature::Quadruped::MeshNode>;

struct Leaf {
  std::string_view name{};
  Bone bone{Bone::EarL};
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
[[nodiscard]] auto
grow_leaf(const Leaf& leaf) -> std::vector<Render::Creature::Quadruped::MeshNode>;

// Smooth value noise in [0, 1], and rounded cells in [0, 1] that peak at each centre.
[[nodiscard]] auto coat_noise(const QVector3D& point) noexcept -> float;
[[nodiscard]] auto coat_curls(const QVector3D& point) noexcept -> float;

} // namespace Render::Wildlife
