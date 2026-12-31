#include "render/creature/humanoid/asset/humanoid_hand_mesh.h"

#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/gpu/rigged_mesh_bake.h"
#include "render/creature/humanoid/runtime/spear_pose_utils.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/spec.h"
#include "render/geom/mesh.h"

namespace Render::Humanoid {
namespace {

constexpr float k_hand_unit = 0.05F;
using Grip = Creature::AttachmentGrip;
constexpr auto k_left = static_cast<Creature::BoneIndex>(HumanoidBone::HandL);
constexpr auto k_right = static_cast<Creature::BoneIndex>(HumanoidBone::HandR);

auto is_hand(const Creature::PrimitiveInstance& part) -> bool {
  auto const bone = part.params.anchor_bone;
  return (bone == k_left || bone == k_right) &&
         part.shape == Creature::PrimitiveShape::Mesh && part.custom_mesh != nullptr;
}

struct Section {
  QVector3D centre;
  float width;
  float depth;
};

class HandBuilder {
public:
  HandBuilder(bool left, bool skeletal)
      : m_side(left ? -1.0F : 1.0F)
      , m_skeletal(skeletal) {}

  // Keep the shaft clear along +Y. The index knuckle sits just below
  // the sword guard and the thumb crosses the first two fingers.
  auto grip() -> std::unique_ptr<GL::Mesh> {
    if (m_skeletal) {
      return skeletal_grip();
    }
    sweep<8, 6>({{{{1, -44, -29}, 18, 11},
                  {{2, -38, -30}, 31, 16},
                  {{6, -15, -34}, 41, 18},
                  {{9, 8, -33}, 39, 18},
                  {{9, 15, -28}, 31, 14},
                  {{8, 19, -26}, 13, 9}}},
                {1, 0, 0});
    // Leave room for the guard above the index finger. The shorter fingers
    // turn in earlier, with their tips tucked back into the palm.
    constexpr std::array<float, 4> centres{17, -2, -21, -38};
    constexpr std::array<float, 4> radii{9.4F, 10, 9.5F, 8.4F};
    constexpr std::array<float, 4> reaches{0.94F, 1, 0.95F, 0.77F};
    for (unsigned int i = 0; i < centres.size(); ++i) {
      float const y = centres[i];
      float const r = radii[i];
      float const reach = reaches[i];
      float const tip_z = 6 + 17 * (1 - reach);
      sweep<6, 6>({{{{25, y, -22}, r, r * 1.4F},
                    {{31, y, 3}, r, r * 1.28F},
                    {{21 + 4 * reach, y, 21}, r, r * 1.14F},
                    {{2, y - 2, 20 + 10 * reach}, r * 0.94F, r},
                    {{-24 * reach, y - 4, 17}, r * 0.86F, r},
                    {{-22 * reach, y - 5, tip_z}, r * 0.62F, r * 0.74F}}},
                  {0, 1, 0});
    }
    sweep<7, 8>({{{{-12, -11, -29}, 20, 17},
                  {{-26, 0, -18}, 19, 16},
                  {{-32, 10, -6}, 16, 15},
                  {{-34, 17, 12}, 13, 14},
                  {{-32, 15, 28}, 12, 13},
                  {{-26, 10, 37}, 12, 12},
                  {{-14, 3, 41}, 10, 11},
                  {{-4, -3, 40}, 7, 7}}},
                {0, 1, 0});
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

  // The drawing hand points down the forearm (+Z). Mirror this shape for
  // the left wrist, with one finger above the nock and two below. The hook
  // bears against the string 44 mm inwards and 60 mm in front of the wrist.
  auto string_hand() -> std::unique_ptr<GL::Mesh> {
    sweep<8, 5>({{{{0, 0, -20}, 26, 22},
                  {{0, 0, 2}, 30, 21},
                  {{-4, -2, 24}, 38, 19},
                  {{-9, -5, 43}, 39, 18},
                  {{-13, -7, 54}, 32, 13}}},
                {0, 1, 0});
    constexpr std::array<float, 4> centres{17, -10, -29, -45};
    constexpr std::array<float, 4> radii{10, 10, 9, 7};
    for (unsigned int i = 0; i < centres.size(); ++i) {
      float const y = centres[i];
      float const r = radii[i];
      float const reach = i == 3 ? 0.72F : 1.0F;
      sweep<6, 6>({{{{-8, y, 35}, r, r * 1.35F},
                    {{-13, y, 57 * reach}, r, r * 1.24F},
                    {{-25, y, 70 * reach}, r, r * 1.08F},
                    {{-42, y, 72 * reach}, r, r},
                    {{-54, y, 64 * reach}, r * 0.92F, r * 0.95F},
                    {{-56, y + 1, 51 * reach}, r * 0.65F, r * 0.70F}}},
                  {0, 1, 0});
    }
    sweep<7, 5>({{{{-8, 8, 5}, 18, 16},
                  {{-21, 21, 14}, 16, 15},
                  {{-32, 29, 26}, 13, 14},
                  {{-35, 32, 42}, 11, 12},
                  {{-32, 31, 54}, 8, 9}}},
                {0, 1, 0});
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

  auto skeletal_grip() -> std::unique_ptr<GL::Mesh> {
    constexpr float palm = 0.62F;
    sweep<9>({{{{0.06F, -0.75F, -0.22F}, 0.42F, 0.46F * palm},
               {{0.09F, -0.42F, -0.24F}, 0.72F, 0.61F * palm},
               {{0.16F, 0.21F, -0.18F}, 0.73F, 0.59F * palm},
               {{0.19F, 0.56F, -0.12F}, 0.64F, 0.47F * palm},
               {{0.16F, 0.71F, -0.09F}, 0.43F, 0.33F * palm}}},
             {1.0F, 0.0F, 0.0F});

    // The middle finger reaches furthest. The little finger starts lower
    // on the palm, and the fingertips curl back under the thumb.
    constexpr std::array<float, 4> lengths{0.94F, 1.0F, 0.95F, 0.78F};
    constexpr float bone = 0.68F;
    for (unsigned int i = 0; i < lengths.size(); ++i) {
      float const y = 0.53F - 0.36F * static_cast<float>(i);
      float const reach = lengths[i];
      float const r = (0.15F + reach * 0.044F) * bone;
      sweep<6>({{{{0.56F, y, -0.15F}, r, r * 1.38F},
                 {{0.64F, y, 0.31F}, r * 1.08F, r * 1.42F},
                 {{0.24F, y - 0.025F, 0.65F * reach}, r, r * 1.19F},
                 {{-0.28F * reach, y - 0.035F, 0.66F * reach}, r, r * 1.15F},
                 {{-0.55F * reach, y - 0.05F, 0.31F}, r * 0.83F, r}}},
               {0.0F, 1.0F, 0.0F});
    }
    float const r = 0.23F * bone;
    sweep<7>({{{{-0.25F, 0.04F, -0.47F}, r * 1.45F, r * 1.36F},
               {{-0.56F, 0.35F, -0.31F}, r * 1.31F, r * 1.24F},
               {{-0.70F, 0.53F, 0.11F}, r * 1.08F, r},
               {{-0.63F, 0.40F, 0.58F}, r, r},
               {{-0.38F, 0.21F, 0.75F}, r * 0.81F, r * 0.89F}}},
             {0.0F, 1.0F, 0.0F});
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

  // In millimetres, with +Y along the forearm and +Z into the palm.
  // The heel overlaps the cuff. The knuckle line falls towards the pinky.
  auto relaxed() -> std::unique_ptr<GL::Mesh> {
    struct Finger {
      float x;
      float knuckle;
      float length;
      float radius;
      float spread;
      float curl;
    };
    constexpr std::array<Finger, 4> fingers{{
        {-30, 42, 79, 10.6F, -14, 17},
        {-9, 47, 86, 11, -3, 24},
        {12, 43, 79, 10, 7, 31},
        {31, 33, 65, 8.6F, 15, 33},
    }};
    std::array<unsigned int, 4> roots{};
    for (std::size_t i = 0; i < fingers.size(); ++i) {
      auto const& f = fingers[i];
      roots[i] = static_cast<unsigned int>(m_vertices.size());
      auto joint = [&](float t, float radius) -> Section {
        float const bend = std::max(t, 0.0F);
        float const reach = f.length - 0.24F * f.curl;
        return {
            {f.x + t * f.spread, f.knuckle + t * reach, 1.0F + f.curl * bend * bend},
            f.radius * radius,
            f.radius * radius * 1.06F};
      };
      sweep<6>({{joint(0.09F, 0.98F),
                 joint(0.42F, 0.95F),
                 joint(0.73F, 0.83F),
                 joint(0.93F, 0.77F),
                 joint(1.0F, 0.48F)}},
               {1, 0, 0},
               false);
    }
    palm(roots);

    // The thumb starts on the heel, in opposition to the other four fingers.
    sweep<7, 7>({{{{-11, -9, 7}, 17, 15},
                  {{-25, 4, 12}, 19, 17},
                  {{-38, 19, 16}, 16, 15},
                  {{-50, 34, 22}, 12, 13},
                  {{-58, 49, 29}, 11.6F, 12},
                  {{-61, 63, 34}, 10, 10},
                  {{-61, 69, 36}, 6, 6}}},
                {0, 0, 1});
    return std::make_unique<GL::Mesh>(m_vertices, m_indices);
  }

private:
  void palm(const std::array<unsigned int, 4>& roots) {
    // Each hexagonal finger base contributes two points to each face of
    // the palm. Join neighbouring bases at the web between the fingers.
    constexpr unsigned int sides = 18;
    std::array<unsigned int, sides> rim{};
    rim[0] = roots.back();
    rim[sides / 2] = roots.front() + 3;
    for (unsigned int i = 0; i < roots.size(); ++i) {
      auto const a = roots[i];
      rim[8 - 2 * i] = a + 2;
      rim[7 - 2 * i] = a + 1;
      rim[10 + 2 * i] = a + 4;
      rim[11 + 2 * i] = a + 5;
      if (i + 1 < roots.size()) {
        auto const b = roots[i + 1];
        triangle(a + 1, a, b + 2);
        triangle(a, b + 3, b + 2);
        triangle(a, a + 5, b + 3);
        triangle(a + 5, b + 4, b + 3);
      }
    }

    // Taper from the knuckles to a round wrist inside the leather wrap.
    constexpr std::array<Section, 4> sections{{{{-2, 29, 0}, 44, 17},
                                               {{-1, 9, 0}, 42, 28},
                                               {{0, -9, 0}, 36, 34},
                                               {{0, -35, 0}, 33, 33}}};
    for (auto const& ring : sections) {
      auto const start = static_cast<unsigned int>(m_vertices.size());
      for (unsigned int i = 0; i < sides; ++i) {
        float const angle = 2.0F * std::numbers::pi_v<float> * i / sides;
        float const x = std::cos(angle);
        float const z = -std::sin(angle);
        point(ring.centre + QVector3D(x * ring.width, 0, z * ring.depth),
              {x * ring.depth, 0, z * ring.width},
              0,
              0);
      }
      for (unsigned int i = 0; i < sides; ++i) {
        auto const j = (i + 1) % sides;
        triangle(start + i, start + j, rim[i]);
        triangle(start + j, rim[j], rim[i]);
      }
      for (unsigned int i = 0; i < sides; ++i) {
        rim[i] = start + i;
      }
    }
    auto const cap = static_cast<unsigned int>(m_vertices.size());
    point(sections.back().centre, {0, -1, 0}, 0, 0);
    for (unsigned int i = 0; i < sides; ++i) {
      triangle(cap, rim[(i + 1) % sides], rim[i]);
    }
  }

  void point(QVector3D p, QVector3D n, float u, float v) {
    p.setX(p.x() * m_side);
    if (!m_skeletal) {
      p *= 0.001F / k_hand_unit;
    }
    n.setX(n.x() * m_side);
    n.normalize();
    // The recessed sides of a finger receive less light than its crown.
    float const shade = 0.98F - 0.24F * n.y() * n.y();
    m_vertices.push_back({{p.x(), p.y(), p.z()},
                          {n.x(), n.y(), n.z()},
                          m_skeletal ? std::array{u, v} : std::array{-5.0F, shade}});
  }

  void triangle(unsigned int a, unsigned int b, unsigned int c) {
    if (m_side < 0.0F) {
      std::swap(b, c);
    }
    m_indices.insert(m_indices.end(), {a, b, c});
  }

  template <unsigned int Sides, std::size_t Rings = 5>
  void sweep(const std::array<Section, Rings>& path,
             QVector3D across,
             bool close_start = true) {
    auto const first = static_cast<unsigned int>(m_vertices.size());
    for (unsigned int i = 0; i < path.size(); ++i) {
      auto const& ring = path[i];
      bool const start = i == 0;
      bool const end = i + 1 == path.size();
      auto const axis =
          (path[end ? i : i + 1].centre - path[start ? i : i - 1].centre).normalized();
      auto const v = QVector3D::crossProduct(axis, across).normalized();
      auto const u = QVector3D::crossProduct(v, axis);
      float const cap = start && close_start ? -0.52F : (end ? 0.52F : 0.0F);
      for (unsigned int j = 0; j < Sides; ++j) {
        float const t = static_cast<float>(j) / Sides;
        float const angle = 2.0F * std::numbers::pi_v<float> * t;
        auto const a = u * std::cos(angle);
        auto const b = v * std::sin(angle);
        point(ring.centre + a * ring.width + b * ring.depth,
              (a * ring.depth + b * ring.width).normalized() + axis * cap,
              t,
              static_cast<float>(i) / (Rings - 1));
      }
    }
    unsigned int const cap = static_cast<unsigned int>(m_vertices.size());
    auto const tip = (path.back().centre - path[Rings - 2].centre).normalized();
    point(path.back().centre + tip * (path.back().width * 0.60F), tip, 0.5F, 1.0F);
    if (close_start) {
      auto const back = (path.front().centre - path[1].centre).normalized();
      point(
          path.front().centre + back * (path.front().width * 0.54F), back, 0.5F, 0.0F);
    }
    for (unsigned int j = 0; j < Sides; ++j) {
      unsigned int a = first + j;
      unsigned int b = first + (j + 1) % Sides;
      if (close_start) {
        triangle(cap + 1, b, a);
      }
      for (unsigned int i = 1; i < path.size(); ++i) {
        triangle(a, b, a + Sides);
        triangle(b, b + Sides, a + Sides);
        a += Sides;
        b += Sides;
      }
      triangle(cap, a, b);
    }
  }

  float m_side;
  bool m_skeletal;
  std::vector<GL::Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace

void fit_humanoid_grips(std::span<Creature::PrimitiveInstance> parts, bool skeletal) {
  static const std::array hands{HandBuilder(false, false).grip(),
                                HandBuilder(true, false).grip(),
                                HandBuilder(false, true).grip(),
                                HandBuilder(true, true).grip()};
  for (auto& part : parts) {
    auto const anchor = static_cast<HumanoidBone>(part.params.anchor_bone);
    if ((anchor == HumanoidBone::HandL || anchor == HumanoidBone::HandR) &&
        part.shape == Creature::PrimitiveShape::OrientedSphere) {
      bool const left = anchor == HumanoidBone::HandL;
      part.custom_mesh = hands[(skeletal ? 2U : 0U) + (left ? 1U : 0U)].get();
      if (skeletal) {
        part.params.half_extents.setZ(GL::HumanProportions::HAND_RADIUS * 0.72F);
      } else {
        part.shape = Creature::PrimitiveShape::Mesh;
        part.params.head_offset = {};
        part.params.half_extents = {k_hand_unit, k_hand_unit, k_hand_unit};
      }
    }
  }
}

auto hand_pose_for_loadout(const Creature::CreatureSpec& spec,
                           Creature::CreatureLOD lod,
                           std::span<const Creature::StaticAttachmentSpec> attachments)
    -> HandPose {
  auto const parts = spec.lod_full.primitives;
  if (lod != Creature::CreatureLOD::Full ||
      spec.topology.bones.data() != humanoid_topology().bones.data() ||
      std::none_of(parts.begin(), parts.end(), is_hand)) {
    return {};
  }
  HandPose pose{Grip::None, Grip::None};
  for (auto const& item : attachments) {
    if (item.grip == Grip::None) {
      continue;
    }
    if (item.socket_bone_index == k_left || item.span_end_bone == k_left) {
      pose.left = item.grip;
    }
    if (item.socket_bone_index == k_right || item.span_end_bone == k_right) {
      pose.right = item.grip;
    }
  }
  // The rear hand carries the spear. The lead hand also braces its shaft.
  if (pose.right == Grip::Spear && pose.left == Grip::None) {
    pose.left = Grip::Upright;
  } else if (pose.right == Grip::Bow && pose.left == Grip::None) {
    pose.left = Grip::Bow;
  }
  return pose;
}

void apply_hand_pose(Creature::BakedRiggedMeshCpu& body,
                     const Creature::CreatureSpec& spec,
                     std::span<const QMatrix4x4> bind,
                     HandPose pose) {
  if ((pose.left == Grip::Upright && pose.right == Grip::Upright) ||
      bind.size() < k_bone_count) {
    return;
  }
  auto const parts = spec.lod_full.primitives;
  auto const first_hand = std::find_if(parts.begin(), parts.end(), is_hand);
  if (first_hand == parts.end()) {
    return;
  }
  auto replace = [pose](Creature::BoneIndex bone) {
    return (bone == k_left && pose.left != Grip::Upright) ||
           (bone == k_right && pose.right != Grip::Upright);
  };
  // The packed body contains two upright grips. Replace only the rigid skin
  // on the selected sockets. Keep the arm, cuff and all equipment intact.
  constexpr auto removed = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> remap(body.vertices.size());
  std::uint32_t kept = 0;
  for (std::size_t i = 0; i < body.vertices.size(); ++i) {
    auto const& v = body.vertices[i];
    if (replace(v.bone_indices[0]) && v.color_role == first_hand->color_role &&
        v.bone_weights[0] == 1.0F) {
      remap[i] = removed;
    } else {
      remap[i] = kept;
      body.vertices[kept++] = v;
    }
  }
  body.vertices.resize(kept);
  std::size_t count = 0;
  for (std::size_t i = 0; i + 2 < body.indices.size(); i += 3) {
    auto const a = remap[body.indices[i]];
    auto const b = remap[body.indices[i + 1]];
    auto const c = remap[body.indices[i + 2]];
    if (a != removed && b != removed && c != removed) {
      body.indices[count++] = a;
      body.indices[count++] = b;
      body.indices[count++] = c;
    }
  }
  body.indices.resize(count);

  static const auto string_hand = HandBuilder(true, false).string_hand();
  static const std::array hands{HandBuilder(false, false).relaxed(),
                                HandBuilder(true, false).relaxed()};
  for (auto const& part : parts) {
    auto const hand = part.params.anchor_bone;
    if (!is_hand(part) || !replace(hand)) {
      continue;
    }
    bool const left = hand == k_left;
    auto const grip = left ? pose.left : pose.right;
    auto const anchor =
        grip == Grip::None ? k_bone_parents[hand] : static_cast<std::uint8_t>(hand);
    auto frame = bind[anchor];
    if (grip == Grip::Spear) {
      // The shaft was authored on a diagonal through the rear socket.
      auto const shaft = GL::resolve_spear_direction(GL::AnimationInputs{});
      frame.rotate(
          QQuaternion::rotationTo({0, 1, 0}, frame.inverted().mapVector(shaft)));
    } else if (grip == Grip::Bow) {
      if (!left) {
        // Seat the grip in the thumb web along the extended bow arm.
        frame.rotate(-23.0F, 0, 1, 0);
      }
    } else if (grip == Grip::Crossbar) {
      frame.rotate(left ? 90.0F : -90.0F, 0, 0, 1);
    } else {
      // Bare wrists should follow the forearm's roll, even when the unused
      // weapon socket is oriented for a shield.
      frame.setColumn(3, bind[hand].column(3));
      frame.rotate(left ? 112.0F : -112.0F, 0, 1, 0);
    }
    float const scale = part.params.half_extents.x();
    auto const& mesh = grip == Grip::None          ? *hands[left ? 1 : 0]
                       : left && grip == Grip::Bow ? *string_hand
                                                   : *part.custom_mesh;
    auto const first = static_cast<std::uint32_t>(body.vertices.size());
    for (auto const& v : mesh.get_vertices()) {
      auto const p =
          frame.map(QVector3D(v.position[0], v.position[1], v.position[2]) * scale);
      auto const n = frame.mapVector({v.normal[0], v.normal[1], v.normal[2]});
      body.vertices.push_back({{p.x(), p.y(), p.z()},
                               {n.x(), n.y(), n.z()},
                               v.tex_coord,
                               {anchor, 0, 0, 0},
                               {1.0F, 0.0F, 0.0F, 0.0F},
                               part.color_role});
    }
    for (auto i : mesh.get_indices()) {
      body.indices.push_back(first + i);
    }
  }
}
} // namespace Render::Humanoid
