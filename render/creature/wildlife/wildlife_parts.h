#pragma once

#include <QVector3D>

#include <iterator>
#include <string_view>
#include <vector>

#include "render/creature/schema/mesh_graph.h"
#include "render/creature/wildlife/wildlife_rig.h"

// Small hard features that sit on a grown skin: eyes, noses, teeth, hooves.
namespace Render::Wildlife {

using MeshNodes = std::vector<Render::Creature::Quadruped::MeshNode>;

[[nodiscard]] inline auto make_part(std::string_view name,
                                    Bone bone,
                                    std::uint8_t role,
                                    Render::Creature::Quadruped::MeshNodeData data)
    -> Render::Creature::Quadruped::MeshNode {
  Render::Creature::Quadruped::MeshNode node;
  node.debug_name = name;
  node.anchor_bone = bone_index(bone);
  node.color_role = role;
  node.smooth_shading = true;
  node.data = std::move(data);
  return node;
}

[[nodiscard]] inline auto
bead(std::string_view name,
     Bone bone,
     std::uint8_t role,
     const QVector3D& centre,
     const QVector3D& radii) -> Render::Creature::Quadruped::MeshNode {
  return make_part(name,
                   bone,
                   role,
                   Render::Creature::Quadruped::EllipsoidNode{centre, radii, 6U, 8U});
}

inline void append(MeshNodes& nodes, MeshNodes more) {
  nodes.insert(nodes.end(),
               std::make_move_iterator(more.begin()),
               std::make_move_iterator(more.end()));
}

} // namespace Render::Wildlife
