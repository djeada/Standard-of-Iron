#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <vector>

#include "render/creature/iron_dragon/anatomy.h"
#include "render/creature/organic_skin.h"
#include "render/geom/rigged_mesh.h"

namespace Render::GL::IronDragon {

// How strongly bones pull at a spot. Only the four strongest count in the end.
class Pull {
public:
  void add(Bone bone, float weight);
  void add(const Pull& other, float weight);
  void apply(RiggedVertex& vertex) const;

private:
  std::array<float, k_bones> m_share{};
};

// A horn, a claw, a finger: round, bent, and closed at both ends.
struct Stem {
  std::function<V(float)> path;       // from its root at 0 to its tip at 1
  std::function<float(float)> radius; // along the same way
  std::function<Pull(float)> pull;
  Role role{Role::Horn};
  int steps{8};
  int sides{8};
  // The first texture coordinate. Horns get darker or paler along the way instead.
  float tone{-1.F};
};

// Gathers everything the dragon is made of into one mesh on one skeleton. `grain` is
// how coarse to work: 1 for close by, more for a version that is only seen from afar.
class Sculpt {
public:
  explicit Sculpt(float grain)
      : m_grain(grain) {}

  void grow(Creature::SkinRecipe recipe);
  void stem(const Stem& stem);
  // A straight-rooted spike that bends towards `bow` on its way.
  void spike(Bone bone, Role role, V root, V bow, V tip, float radius, int sides = 7);
  void bead(Bone bone, Role role, V centre, float radius);
  // `corner(row, column)` for a sheet that is seen from both sides.
  void
  sheet(int rows, int columns, const std::function<RiggedVertex(int, int)>& corner);

  // Fewer of something the coarser the grain, but never less than `least`.
  [[nodiscard]] auto fewer(int count, int least) const -> int;

  [[nodiscard]] auto vertices() const -> const std::vector<RiggedVertex>& {
    return m_vertices;
  }
  [[nodiscard]] auto indices() const -> const std::vector<std::uint32_t>& {
    return m_indices;
  }

private:
  float m_grain;
  std::vector<RiggedVertex> m_vertices;
  std::vector<std::uint32_t> m_indices;
};

[[nodiscard]] auto corner(V at, V normal, float u, float v, Role role) -> RiggedVertex;

void add_body(Sculpt& out);
void add_skull(Sculpt& out);
void add_wings(Sculpt& out);

// All of it, made once.
[[nodiscard]] auto dragon_mesh() -> RiggedMesh&;

} // namespace Render::GL::IronDragon
