#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <ranges>
#include <set>
#include <string>
#include <utility>

#include "animation/rig/issue_weapons.h"
#include "render/equipment/weapons/commander_weapon_looks.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/geom/equipment_uv.h"

namespace {

using Render::GL::ForgedWeapon;
using Render::GL::SpearRenderConfig;
using Render::GL::SwordForm;
using Render::GL::SwordRenderConfig;

constexpr std::array k_forms{SwordForm::Gladius,
                             SwordForm::Antennae,
                             SwordForm::LaTene,
                             SwordForm::Falcata,
                             SwordForm::Leaf,
                             SwordForm::Barrow};

auto point_of(const Render::GL::Vertex& v) -> QVector3D {
  return {v.position[0], v.position[1], v.position[2]};
}

template <typename Visit>
void each_vertex(const ForgedWeapon& weapon, Visit visit) {
  for (const auto& mesh : weapon.meshes) {
    for (const auto& vertex : mesh->get_vertices()) {
      visit(point_of(vertex));
    }
  }
}

// Every edge must be walked once in each direction, and the faces must enclose
// a positive volume: closed, and not inside out. The distance levels are
// thinned from these meshes and tear where a part is open.
void expect_solid(const Render::GL::Mesh& mesh, const std::string& name) {
  using Corner = std::array<long, 3>;
  auto const corner = [](const QVector3D& p) {
    return Corner{std::lround(p.x() * 1.0e5F),
                  std::lround(p.y() * 1.0e5F),
                  std::lround(p.z() * 1.0e5F)};
  };
  const auto& vertices = mesh.get_vertices();
  const auto& indices = mesh.get_indices();
  std::map<std::pair<Corner, Corner>, int> edges;
  float volume = 0.0F;
  for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
    std::array const p{point_of(vertices[indices[i]]),
                       point_of(vertices[indices[i + 1]]),
                       point_of(vertices[indices[i + 2]])};
    volume += QVector3D::dotProduct(p[0], QVector3D::crossProduct(p[1], p[2])) / 6.0F;
    for (std::size_t j = 0; j < 3; ++j) {
      auto const a = corner(p[j]);
      auto const b = corner(p[(j + 1) % 3]);
      if (a != b) {
        edges[std::minmax(a, b)] += a < b ? 1 : -1;
      }
    }
  }
  EXPECT_GT(volume, 0.0F) << name << " is inside out";
  auto const open =
      std::ranges::count_if(edges, [](const auto& edge) { return edge.second != 0; });
  EXPECT_EQ(open, 0) << name << " has open edges";
}

TEST(WeaponForge, EveryWeaponIsMadeOfClosedSolids) {
  for (const auto& id : Render::GL::commander_weapon_visual_ids()) {
    const auto look = Render::GL::commander_weapon_look(id);
    ASSERT_TRUE(look.has_value()) << id;
    for (const auto* part : look->parts) {
      for (const auto& mesh : part->meshes) {
        expect_solid(*mesh, id);
      }
    }
  }
}

TEST(WeaponForge, CuttingEdgesFollowTheBladeAndStopAtTheGrip) {
  const auto check_blade = [](const ForgedWeapon& weapon, float root) {
    constexpr float k_ridge = Render::GL::EquipmentUv::k_blade;
    bool ridge = false;
    bool edge = false;
    bool tip = false;
    for (const auto& mesh : weapon.meshes) {
      for (const auto& vertex : mesh->get_vertices()) {
        const auto [u, v] = vertex.tex_coord;
        if (u < k_ridge) {
          continue;
        }
        // A curved blade can lean below the centre of its first cut.
        EXPECT_GE(vertex.position[1], root - 0.02F);
        EXPECT_TRUE(u == k_ridge || u == k_ridge + 1.0F);
        ridge |= u == k_ridge && v < 1.0F;
        edge |= u == k_ridge + 1.0F && v < 1.0F;
        tip |= v == 1.0F;
      }
    }
    EXPECT_TRUE(ridge && edge && tip);
  };
  for (const auto form : k_forms) {
    SCOPED_TRACE(static_cast<int>(form));
    SwordRenderConfig sword;
    sword.form = form;
    check_blade(Render::GL::forged_sword(sword), 0.0F);
  }
  const SpearRenderConfig spear;
  check_blade(Render::GL::forged_spear(spear), spear.spear_length);
}

TEST(WeaponForge, ABladeEndsInOnePointAtItsLength) {
  for (const auto form : k_forms) {
    SwordRenderConfig config;
    config.form = form;
    config.sword_length = 0.9F;
    std::set<std::pair<float, float>> tips;
    float highest = 0.0F;
    each_vertex(Render::GL::forged_sword(config), [&](const QVector3D& p) {
      highest = std::max(highest, p.y());
      if (p.y() > config.sword_length - 1.0e-4F) {
        tips.insert({p.x(), p.z()});
      }
    });
    SCOPED_TRACE(static_cast<int>(form));
    EXPECT_FLOAT_EQ(highest, config.sword_length);
    EXPECT_EQ(tips.size(), 1U);
  }
}

// The hand closes round the grip below the guard: nothing but the grip may be
// where the fingers are.
TEST(WeaponForge, TheFingersFindOnlyTheGripInTheHand) {
  constexpr float k_fist_half = 0.025F;
  for (const auto form : k_forms) {
    SwordRenderConfig config;
    config.form = form;
    SCOPED_TRACE(static_cast<int>(form));
    each_vertex(Render::GL::forged_sword(config), [&](const QVector3D& p) {
      const float from_palm =
          p.y() + Animation::Rig::IssueWeapon::sword_blade_from_grip;
      if (std::abs(from_palm) < k_fist_half) {
        EXPECT_LT(std::hypot(p.x(), p.z()), 0.036F) << "at " << p.y();
      }
    });
  }
}

TEST(WeaponForge, EachFormIsASwordOfItsOwnAndColourDoesNotForgeAnother) {
  std::set<const ForgedWeapon*> swords;
  for (const auto form : k_forms) {
    SwordRenderConfig config;
    config.form = form;
    swords.insert(&Render::GL::forged_sword(config));
    config.metal_color = {1.0F, 0.0F, 0.0F};
    swords.insert(&Render::GL::forged_sword(config));
  }
  EXPECT_EQ(swords.size(), k_forms.size());
}

TEST(WeaponForge, ASpearReachesFromItsButtToItsPoint) {
  namespace Issue = Animation::Rig::IssueWeapon;
  const SpearRenderConfig config;
  float low = 0.0F;
  float high = 0.0F;
  each_vertex(Render::GL::forged_spear(config), [&](const QVector3D& p) {
    low = std::min(low, p.y());
    high = std::max(high, p.y());
  });
  EXPECT_FLOAT_EQ(low, -Issue::spear_butt_behind_grip);
  EXPECT_FLOAT_EQ(high, Issue::spear_length);
}

} // namespace
