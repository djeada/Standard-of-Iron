#include "goods.h"

#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>

#include "cast.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "render/frame/palette.h"
#include "render/frame/render_archetype.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"
#include "render/geom/stone.h"

namespace Miniatures {

namespace {

using Render::GL::ISubmitter;

const QVector3D k_bark{0.36F, 0.20F, 0.10F};
const QVector3D k_bark_light{0.46F, 0.27F, 0.13F};
const QVector3D k_cut_wood{0.74F, 0.53F, 0.29F};
const QVector3D k_ashlar{0.44F, 0.45F, 0.47F};
const QVector3D k_ashlar_dark{0.34F, 0.35F, 0.37F};
const QVector3D k_iron{0.17F, 0.19F, 0.23F};
const QVector3D k_iron_light{0.24F, 0.27F, 0.32F};
const QVector3D k_gold{0.66F, 0.38F, 0.06F};
const QVector3D k_gold_dark{0.48F, 0.25F, 0.03F};
const QVector3D k_linen{0.72F, 0.61F, 0.43F};
const QVector3D k_linen_dark{0.60F, 0.49F, 0.32F};
const QVector3D k_cord{0.72F, 0.14F, 0.13F};
const QVector3D k_clay{0.27F, 0.105F, 0.05F};
const QVector3D k_clay_dark{0.18F, 0.065F, 0.03F};

struct Spot {
  float x;
  float y;
  float z;
  float turn;
};

void block(ISubmitter& out,
           const Spot& at,
           const QVector3D& size,
           const QVector3D& color) {
  QMatrix4x4 model;
  model.translate(at.x, at.y + (size.y() * 0.5F), at.z);
  model.rotate(at.turn, 0.0F, 1.0F, 0.0F);
  model.scale(size * 0.5F);
  out.mesh(Render::GL::get_unit_cube(), model, color);
}

void ball(ISubmitter& out,
          const QVector3D& center,
          const QVector3D& radii,
          const QVector3D& color) {
  QMatrix4x4 model;
  model.translate(center);
  model.scale(radii);
  out.mesh(Render::GL::get_unit_sphere(), model, color);
}

// Coins and logs are round, also seen from close by.
void rod(ISubmitter& out,
         const QVector3D& from,
         const QVector3D& to,
         float radius,
         const QVector3D& color) {
  constexpr int k_sides = 28;
  QMatrix4x4 model;
  model.translate((from + to) * 0.5F);
  model.rotate(QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), to - from));
  model.scale(radius, (to - from).length(), radius);
  out.mesh(Render::GL::get_unit_cylinder(k_sides), model, color);
}

void stack_logs(ISubmitter& out, int count) {
  constexpr float k_radius = 0.125F;
  constexpr float k_half = 0.52F;
  constexpr std::array<int, 3> k_rows{4, 3, 2};
  QMatrix4x4 yard;
  yard.rotate(-30.0F, 0.0F, 1.0F, 0.0F);
  int laid = 0;
  for (std::size_t row = 0; row < k_rows.size(); ++row) {
    for (int i = 0; i < k_rows.at(row) && laid < count; ++i, ++laid) {
      const float x =
          (static_cast<float>(i) - (static_cast<float>(k_rows.at(row) - 1) * 0.5F)) *
          2.0F * k_radius;
      const float y = k_radius * (1.0F + (static_cast<float>(row) * std::sqrt(3.0F)));
      const float slip = 0.04F * std::sin(static_cast<float>(laid) * 5.0F);
      const QVector3D back = yard.map(QVector3D(x, y, slip - k_half));
      const QVector3D front = yard.map(QVector3D(x, y, slip + k_half));
      const QVector3D face = yard.map(QVector3D(x, y, slip + k_half + 0.012F));
      rod(out, back, front, k_radius * 0.98F, laid % 2 == 0 ? k_bark : k_bark_light);
      rod(out, front, face, k_radius * 0.80F, k_cut_wood);
    }
  }
}

void stack_blocks(ISubmitter& out, int count) {
  constexpr float k_course = 0.29F;
  const QVector3D size{0.46F, k_course - 0.012F, 0.36F};
  constexpr std::array<Spot, k_most_goods> k_spots{{{-0.50F, 0.0F, 0.06F, 4.0F},
                                                    {0.00F, 0.0F, 0.02F, -3.0F},
                                                    {0.50F, 0.0F, 0.08F, 3.0F},
                                                    {-0.26F, 1.0F, 0.04F, -4.0F},
                                                    {0.25F, 1.0F, 0.05F, 5.0F},
                                                    {0.00F, 2.0F, 0.04F, -7.0F},
                                                    {-0.30F, 0.0F, 0.50F, 9.0F},
                                                    {0.27F, 0.0F, 0.52F, -12.0F},
                                                    {-0.02F, 1.0F, 0.48F, 6.0F}}};
  for (int i = 0; i < count; ++i) {
    Spot at = k_spots.at(static_cast<std::size_t>(i));
    at.y *= k_course;
    block(out, at, size, i % 3 == 1 ? k_ashlar_dark : k_ashlar);
  }
}

void cross_bars(ISubmitter& out, int count) {
  constexpr float k_course = 0.115F;
  const QVector3D size{0.86F, k_course - 0.008F, 0.17F};
  for (int i = 0; i < count; ++i) {
    const int course = i / 3;
    constexpr std::array<float, 3> k_offsets{0.0F, 0.24F, -0.24F};
    const float offset = k_offsets.at(static_cast<std::size_t>(i % 3));
    const bool across = course % 2 == 1;
    const float turn = across ? 62.0F : -28.0F;
    const float angle = turn * 3.14159265F / 180.0F;
    block(out,
          {.x = std::sin(angle) * offset,
           .y = static_cast<float>(course) * k_course,
           .z = std::cos(angle) * offset,
           .turn = turn},
          size,
          i % 2 == 0 ? k_iron : k_iron_light);
  }
}

void stack_coins(ISubmitter& out, int count) {
  constexpr std::array<Spot, k_most_goods> k_spots{{{-0.02F, 0.0F, -0.04F, 11.0F},
                                                    {0.29F, 0.0F, -0.08F, 9.0F},
                                                    {-0.33F, 0.0F, -0.09F, 10.0F},
                                                    {0.14F, 0.0F, 0.20F, 7.0F},
                                                    {-0.18F, 0.0F, 0.21F, 8.0F},
                                                    {0.13F, 0.0F, -0.34F, 12.0F},
                                                    {-0.18F, 0.0F, -0.35F, 11.0F},
                                                    {0.45F, 0.0F, 0.17F, 5.0F},
                                                    {-0.47F, 0.0F, 0.20F, 4.0F}}};
  constexpr float k_coin = 0.052F;
  for (int i = 0; i < count; ++i) {
    const Spot& pile = k_spots.at(static_cast<std::size_t>(i));
    for (int coin = 0; coin < static_cast<int>(pile.turn); ++coin) {
      const float wobble = static_cast<float>((coin * 7) + i);
      const QVector3D foot(pile.x + (0.012F * std::sin(wobble)),
                           static_cast<float>(coin) * k_coin,
                           pile.z + (0.012F * std::cos(wobble)));
      rod(out,
          foot,
          foot + QVector3D(0.0F, k_coin * 0.90F, 0.0F),
          0.135F,
          coin % 2 == 0 ? k_gold : k_gold_dark);
    }
  }
}

void stand_sacks(ISubmitter& out, int count) {
  constexpr std::array<Spot, k_most_goods> k_spots{{{-0.25F, 0.0F, 0.0F, 0.0F},
                                                    {0.25F, 0.0F, -0.02F, 0.0F},
                                                    {0.02F, 0.0F, 0.34F, 0.0F},
                                                    {-0.02F, 0.44F, 0.04F, 0.0F},
                                                    {-0.68F, 0.0F, 0.06F, 0.0F},
                                                    {0.68F, 0.0F, 0.04F, 0.0F},
                                                    {0.46F, 0.44F, 0.02F, 0.0F},
                                                    {-0.48F, 0.44F, 0.02F, 0.0F},
                                                    {0.50F, 0.0F, 0.38F, 0.0F}}};
  for (int i = 0; i < count; ++i) {
    const Spot& at = k_spots.at(static_cast<std::size_t>(i));
    const QVector3D foot(at.x, at.y, at.z);
    const QVector3D linen = i % 2 == 0 ? k_linen : k_linen_dark;
    ball(out, foot + QVector3D(0.0F, 0.21F, 0.0F), {0.245F, 0.225F, 0.215F}, linen);
    ball(out, foot + QVector3D(0.0F, 0.37F, 0.0F), {0.15F, 0.12F, 0.135F}, linen);
    rod(out,
        foot + QVector3D(0.0F, 0.445F, 0.0F),
        foot + QVector3D(0.0F, 0.480F, 0.0F),
        0.070F,
        k_cord);
    ball(out, foot + QVector3D(0.0F, 0.52F, 0.0F), {0.105F, 0.05F, 0.095F}, linen);
  }
}

} // namespace

void float_raft(ISubmitter& out) {
  constexpr int k_logs = 7;
  constexpr float k_radius = 0.10F;
  QMatrix4x4 river;
  river.rotate(24.0F, 0.0F, 1.0F, 0.0F);
  const auto lay = [&](const QVector3D& from,
                       const QVector3D& to,
                       float radius,
                       const QVector3D& color) {
    rod(out, river.map(from), river.map(to), radius, color);
  };
  for (int i = 0; i < k_logs; ++i) {
    const float z = (static_cast<float>(i) - (0.5F * (k_logs - 1))) * 2.0F * k_radius;
    const float slip = 0.05F * std::sin(static_cast<float>(i) * 5.0F);
    const QVector3D left(slip - 0.80F, -k_radius, z);
    const QVector3D right(slip + 0.80F, -k_radius, z);
    lay(left, right, k_radius * 0.98F, i % 2 == 0 ? k_bark : k_bark_light);
    lay(left, left - QVector3D(0.012F, 0.0F, 0.0F), k_radius * 0.8F, k_cut_wood);
    lay(right, right + QVector3D(0.012F, 0.0F, 0.0F), k_radius * 0.8F, k_cut_wood);
  }
  for (const float x : {-0.55F, 0.55F}) {
    lay({x, 0.02F, -0.72F}, {x, 0.02F, 0.72F}, 0.035F, k_linen);
  }
  lay({0.62F, -0.4F, 0.30F}, {0.40F, 1.9F, 0.18F}, 0.03F, k_bark_light);
}

auto pile_goods(ISubmitter& out, const QString& kind, int count) -> bool {
  const int things = std::clamp(count, 0, k_most_goods);
  if (kind == QStringLiteral("wood")) {
    stack_logs(out, things);
  } else if (kind == QStringLiteral("stone")) {
    stack_blocks(out, things);
  } else if (kind == QStringLiteral("iron")) {
    cross_bars(out, things);
  } else if (kind == QStringLiteral("gold")) {
    stack_coins(out, things);
  } else if (kind == QStringLiteral("food")) {
    stand_sacks(out, things);
  } else {
    return false;
  }
  return true;
}

// A jug with two handles, as it stands beside a well, or empty on its side.
void set_down_jug(ISubmitter& out, bool empty) {
  QMatrix4x4 pose;
  if (empty) {
    pose.rotate(24.0F, 0.0F, 1.0F, 0.0F);
    pose.translate(-0.46F, 0.25F, 0.0F);
    pose.rotate(-94.0F, 0.0F, 0.0F, 1.0F);
  }
  const auto swell = [&](float height, const QVector3D& radii) {
    QMatrix4x4 model = pose;
    model.translate(0.0F, height, 0.0F);
    model.scale(radii);
    out.mesh(Render::GL::get_unit_sphere(), model, k_clay);
  };
  const auto bar = [&](const QVector3D& from,
                       const QVector3D& to,
                       float radius,
                       const QVector3D& color) {
    rod(out, pose.map(from), pose.map(to), radius, color);
  };
  swell(0.40F, {0.25F, 0.36F, 0.25F});
  swell(0.56F, {0.235F, 0.17F, 0.235F});
  bar({0.0F, 0.0F, 0.0F}, {0.0F, 0.10F, 0.0F}, 0.11F, k_clay_dark);
  bar({0.0F, 0.66F, 0.0F}, {0.0F, 0.92F, 0.0F}, 0.085F, k_clay);
  bar({0.0F, 0.90F, 0.0F}, {0.0F, 0.95F, 0.0F}, 0.125F, k_clay_dark);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D neck(side * 0.09F, 0.86F, 0.0F);
    const QVector3D elbow(side * 0.24F, 0.82F, 0.0F);
    const QVector3D shoulder(side * 0.20F, 0.62F, 0.0F);
    bar(neck, elbow, 0.030F, k_clay_dark);
    bar(elbow, shoulder, 0.030F, k_clay_dark);
  }
}

// The shield the nation's own men carry, upright and turned a little to the light.
void stand_shield(ISubmitter& out, Game::Systems::NationID nation) {
  // On an arm it lies in the shade of its man. Here it stands in the open.
  constexpr float k_open_light = 0.42F;
  Render::GL::HumanoidPalette palette;
  palette.team_cloth = dye_of(nation);
  palette.leather = QVector3D(0.30F, 0.18F, 0.10F);
  std::array<QVector3D, Render::GL::k_roman_scutum_role_count> colors;
  const Render::GL::RenderArchetype* shield = nullptr;
  if (nation == Game::Systems::NationID::Carthage) {
    shield = Render::GL::carthage_shield_make_static_attachment({}, 0).archetype;
    static_cast<void>(Render::GL::carthage_shield_fill_role_colors(
        palette, colors.data(), colors.size()));
  } else {
    shield = &Render::GL::roman_scutum_archetype();
    static_cast<void>(Render::GL::roman_scutum_fill_role_colors(
        palette, colors.data(), colors.size()));
  }
  QMatrix4x4 stand;
  stand.translate(0.0F, 0.6F, 0.0F);
  stand.rotate(20.0F, 0.0F, 1.0F, 0.0F);
  stand.rotate(-7.0F, 1.0F, 0.0F, 0.0F);
  stand.scale(1.05F);
  for (const auto& part : shield->lods.front().draws) {
    out.mesh(part.mesh,
             stand * part.local_model,
             colors.at(part.palette_slot) * k_open_light);
  }
}

void roll_boulder(ISubmitter& out) {
  QMatrix4x4 model;
  model.translate(0.42F, 0.36F, 0.02F);
  model.rotate(24.0F, 0.3F, 1.0F, 0.2F);
  model.scale(0.40F, 0.37F, 0.38F);
  out.mesh(Render::Geom::Stone::get(), model, k_ashlar_dark);
}

} // namespace Miniatures
