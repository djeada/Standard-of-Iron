#include "render/equipment/slung_equipment.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <ranges>
#include <span>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"

namespace Render::GL {
namespace {

using Render::Creature::AttachmentGrip;
using Render::Creature::StaticAttachmentSpec;
using Render::Humanoid::HumanoidBone;

auto gripped_by(HumanoidBone hand, const StaticAttachmentSpec& piece) -> bool {
  return piece.socket_bone_index == static_cast<std::uint16_t>(hand) &&
         piece.grip != AttachmentGrip::None;
}

// Every point of the weapon in his right hand, in the bind pose.
auto weapon_points(std::span<const StaticAttachmentSpec> pieces)
    -> std::vector<QVector3D> {
  std::vector<QVector3D> points;
  for (auto const& piece : pieces) {
    if (!gripped_by(HumanoidBone::HandR, piece)) {
      continue;
    }
    for (auto const& draw : piece.archetype->lods.front().draws) {
      QMatrix4x4 const place = piece.local_offset * draw.local_model;
      for (auto const& vertex : draw.mesh->get_vertices()) {
        auto const& at = vertex.position;
        points.push_back(place.map(QVector3D(at[0], at[1], at[2])));
      }
    }
  }
  return points;
}

// Slantwise across the back with its flat side to it, the grip over the shoulder of
// the hand that draws it. Every weapon tells by its shape which way it lies.
auto slung_weapon(const std::vector<QVector3D>& points) -> QMatrix4x4 {
  constexpr float k_lean_degrees = 26.0F;
  constexpr float k_out_from_back = 0.12F;
  if (points.empty()) {
    return {};
  }
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  auto const furthest = [&](auto&& distance) {
    return *std::ranges::max_element(points, {}, distance);
  };
  QVector3D const tip = furthest([&](const QVector3D& point) {
    return point.distanceToPoint(frames.grip_r.origin);
  });
  QVector3D const butt =
      furthest([&](const QVector3D& point) { return point.distanceToPoint(tip); });
  QVector3D const up = (butt - tip).normalized();
  QVector3D const edge =
      furthest([&](const QVector3D& point) { return point.distanceToLine(tip, up); });
  QVector3D const face = QVector3D::crossProduct(edge - tip, up).normalized();

  QMatrix4x4 weapon;
  weapon.setColumn(0, QVector4D(QVector3D::crossProduct(up, face), 0.0F));
  weapon.setColumn(1, QVector4D(up, 0.0F));
  weapon.setColumn(2, QVector4D(face, 0.0F));
  weapon.setColumn(3, QVector4D((tip + butt) * 0.5F, 1.0F));

  QMatrix4x4 on_back;
  on_back.translate(frames.back.origin + (frames.back.forward * k_out_from_back));
  on_back.rotate(-k_lean_degrees, 0.0F, 0.0F, 1.0F);
  return on_back * weapon.inverted();
}

// Flat against the back with its face to whoever follows him.
auto slung_shield() -> QMatrix4x4 {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 move;
  move.translate(frames.back.origin + QVector3D(0.0F, -0.12F, -0.12F));
  move.rotate(180.0F, 0.0F, 1.0F, 0.0F);
  move.translate(-frames.grip_l.origin);
  return move;
}

} // namespace

auto sling_hand_equipment(std::string_view debug_name,
                          Render::Creature::ArchetypeId armed)
    -> Render::Creature::ArchetypeId {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const* source = registry.get(armed);
  if (source == nullptr) {
    return armed;
  }
  auto const pieces = source->attachments_view();
  auto const weapon_to_back = slung_weapon(weapon_points(pieces));
  auto const shield_to_back = slung_shield();

  auto slung = *source;
  slung.debug_name = debug_name;
  slung.bake_attachment_count = 0;
  for (auto piece : pieces) {
    auto const bone = static_cast<HumanoidBone>(piece.socket_bone_index);
    if (bone == HumanoidBone::HandR || bone == HumanoidBone::HandL) {
      // The arrow on a bow string, which no hand grips, goes back to its quiver.
      if (piece.grip == AttachmentGrip::None) {
        continue;
      }
      piece.local_offset =
          (bone == HumanoidBone::HandR ? weapon_to_back : shield_to_back) *
          piece.local_offset;
      piece.socket_bone_index = static_cast<std::uint16_t>(HumanoidBone::Chest);
    }
    slung.bake_attachments[slung.bake_attachment_count++] = piece;
  }
  auto const id = registry.register_archetype(slung);
  return id != Render::Creature::k_invalid_archetype ? id : armed;
}

} // namespace Render::GL
