#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numbers>

#include "game/visuals/vessels.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/lot_parts.h"
#include "render/entity/market_lot.h"

namespace Render::GL::Dock {

inline constexpr float k_deg = 57.2957795F;
inline constexpr QVector3D k_void{0.11F, 0.095F, 0.08F};
inline constexpr QVector3D k_rope{0.52F, 0.43F, 0.28F};
inline constexpr QVector3D k_sack{0.74F, 0.64F, 0.46F};
inline constexpr QVector3D k_eye{0.92F, 0.90F, 0.84F};
inline constexpr QVector3D k_linen{0.87F, 0.81F, 0.67F};
inline constexpr QVector3D k_bronze{0.70F, 0.50F, 0.24F};
inline constexpr QVector3D k_beak{0.80F, 0.58F, 0.22F};

using Game::Visuals::Vessels::HullLines;

struct Paint {
  QVector3D colour;
  int slot{-1};
};

// One edge of a strake: its share of the beam, its height above the water
// amidships, and how much of the sheer it climbs towards the ends.
struct Edge {
  float share;
  float height;
  float follow;
};

// A point of a stem or stern timber: how far outboard of the hull's end and
// how far above the rail there.
struct Bend {
  float out;
  float up;
};

// One vessel on the water, whose surface is at 0: the hull and the fittings every kind
// shares are in dock_vessel.cpp, what makes a merchantman, a galley or a boat in
// dock_ship.cpp. Along the hull, on the x axis, runs t, -1 at the stern and 1 at the
// bow; the quay is on its side towards -z.
class Vessel {
public:
  Vessel(BuildingArchetypeDesc& desc,
         const DockLook& look,
         Game::Visuals::Vessels::Kind kind)
      : m_parts(desc)
      , m_desc(desc)
      , m_look(look)
      , m_kind(kind)
      , m_lines(Game::Visuals::Vessels::lines_of(kind)) {}

  void build();
  void moor_ship(float plank_x);
  void moor_boat();

private:
  [[nodiscard]] auto x_at(float t) const -> float { return m_lines.half_length * t; }
  [[nodiscard]] auto t_at(float x) const -> float { return x / m_lines.half_length; }
  [[nodiscard]] auto beam(float t) const -> float { return m_lines.beam(t); }
  [[nodiscard]] auto rail(float t) const -> float { return m_lines.rail(t); }
  [[nodiscard]] auto deck(float t) const -> float { return m_lines.deck(t); }
  [[nodiscard]] auto deck_under(float x) const -> float { return deck(t_at(x)); }
  [[nodiscard]] auto station(int index) const -> float {
    const float u = -1.0F + (2.0F * static_cast<float>(index) /
                             static_cast<float>(m_lines.sections));
    return 0.992F *
           ((0.6F * u) + (0.4F * std::sin(u * std::numbers::pi_v<float> * 0.5F)));
  }
  [[nodiscard]] auto edge(float t, float side, const Edge& e) const -> QVector3D {
    return {x_at(t),
            e.height + (e.follow * (rail(t) - rail(0.0F))),
            side * e.share * beam(t)};
  }
  [[nodiscard]] auto
  on_rail(float t, float side, float inboard = 0.0F) const -> QVector3D {
    return {x_at(t), rail(t), side * (beam(t) - inboard)};
  }
  [[nodiscard]] auto post_point(float fore, const Bend& bend) const -> QVector3D {
    return {x_at(fore) + (fore * bend.out), rail(fore) + bend.up, 0.0F};
  }

  void slab(const QVector3D& centre,
            const QVector3D& half,
            const QVector3D& euler,
            const Paint& paint) {
    if (paint.slot >= 0) {
      m_desc.add_palette_rotated_box(
          centre, half, euler, static_cast<std::uint8_t>(paint.slot));
    } else {
      m_desc.add_rotated_box(centre, half, euler, paint.colour);
    }
  }
  void rope(const QVector3D& from, const QVector3D& to, float radius = 0.007F) {
    m_parts.cylinder(from, to, radius, k_rope);
  }

  void plank(float t0,
             float t1,
             float side,
             const Edge& low,
             const Edge& high,
             float thickness,
             float proud,
             const Paint& paint);
  void hull();
  void cut(const BuildingOutline& outline,
           float half_width,
           const Paint& paint,
           float z = 0.0F);
  void timber_curve(float fore,
                    std::initializer_list<Bend> bends,
                    float half_thick,
                    float half_width,
                    const QVector3D& colour);
  void plumes(const QVector3D& root);
  void volute(const QVector3D& tip);
  void goose_head(const QVector3D& neck);
  void horse_head(const QVector3D& neck, float size);
  void stem_and_stern(bool galley);
  void oculus(float t);
  void steering_oars(float t);
  void pennant(const QVector3D& truck);
  auto mast_and_yard(float mast_x, float top, float yard_half) -> QVector3D;
  void brailed_sail(float mast_x, float yard_y, float yard_half, int swags);
  void furled_sail(float mast_x, float yard_y, float yard_half);
  void standing_rigging(const QVector3D& head, float mast_x, const Bend& stem_top);

  void fit_merchantman();
  void deckhouse();
  void hold_and_cargo(float mast_x);
  void artemon();

  void fit_galley();
  void helmsman_tent(float x0, float x1);
  void ram();
  void rowing_deck();
  void shield_rows();
  void boarding_bridge();

  void fit_boat();

  LotParts m_parts;
  BuildingArchetypeDesc& m_desc;
  const DockLook& m_look;
  Game::Visuals::Vessels::Kind m_kind;
  HullLines m_lines;
};

} // namespace Render::GL::Dock
