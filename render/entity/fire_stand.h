#pragma once

#include <QVector3D>

namespace Render::GL {
class Mesh;
}

// What the two nations burn their fires in, each cast in one piece. They are laid
// between their foot and the rim of their bowl, and their radius is that of the bowl.
namespace Render::GL::FireStand {

// Rome: a bowl on three bent legs that end in paws, held together by a hoop.
[[nodiscard]] auto tripod() -> Mesh*;

// Carthage: a slender stem with two collars of drooping leaves under a deep cup.
[[nodiscard]] auto thymiaterion() -> Mesh*;

// A shallow bowl on a low foot, for the head of a pillar or the cheek of a stair.
[[nodiscard]] auto bowl() -> Mesh*;

// The coals that lie in any of them.
[[nodiscard]] auto coals() -> Mesh*;

// A torch on a wall, in metres from the wall behind it: up is y and out is z. It leans
// out in two iron rings, and burns at its head.
[[nodiscard]] auto sconce() -> Mesh*;
[[nodiscard]] auto torch() -> Mesh*;
inline constexpr QVector3D k_torch_head{0.0F, 0.246F, 0.150F};

} // namespace Render::GL::FireStand
