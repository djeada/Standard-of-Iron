#include "render/geom/sculpt/hair.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "render/geom/sculpt/anatomy.h"

namespace Render::GL::Sculpt {

namespace {

constexpr float k_turn = 6.2831853F;

// A value between -1 and 1 that is never the same for two locks.
auto whim(int lock, int salt) -> float {
  float const wave = std::sin((static_cast<float>(lock) * 12.9898F) +
                              (static_cast<float>(salt) * 78.233F)) *
                     43758.547F;
  return ((wave - std::floor(wave)) * 2.0F) - 1.0F;
}

// The spot on a bare head nearest to `p`, or `lift` above it.
auto on_head(QVector3D p, float lift) -> QVector3D {
  constexpr float k_step = 0.002F;
  for (int step = 0; step < 10; ++step) {
    QVector3D const out(face(p + QVector3D(k_step, 0.0F, 0.0F)) -
                            face(p - QVector3D(k_step, 0.0F, 0.0F)),
                        face(p + QVector3D(0.0F, k_step, 0.0F)) -
                            face(p - QVector3D(0.0F, k_step, 0.0F)),
                        face(p + QVector3D(0.0F, 0.0F, k_step)) -
                            face(p - QVector3D(0.0F, 0.0F, k_step)));
    p -= unit(out) * ((face(p) - lift) * 0.9F);
  }
  return p;
}

// Hair falls away from the crown, which lies a little behind the top of the head.
// `fall` is the angle from the crown, `bearing` goes round it from the brow to the
// right ear.
auto on_scalp(float bearing, float fall, float lift) -> QVector3D {
  constexpr QVector3D k_centre(-0.012F, 0.038F, 0.0F);
  constexpr QVector3D k_crown(-0.342F, 0.940F, 0.0F);
  constexpr QVector3D k_ahead(0.940F, 0.342F, 0.0F);
  QVector3D const across =
      (k_ahead * std::cos(bearing)) + (QVector3D(0.0F, 0.0F, 1.0F) * std::sin(bearing));
  return on_head(
      k_centre + (((k_crown * std::cos(fall)) + (across * std::sin(fall))) * 0.110F),
      lift);
}

// The scalp between the locks, ending at the line that `edge` gives for a spot.
template <typename Edge>
auto covered(Hair hair, float thick, Edge edge) -> Field {
  auto const locks = std::make_shared<const Hair>(std::move(hair));
  return [locks, thick, edge](const QVector3D& p) {
    float const cap = egg(p,
                          {-0.0110F, 0.0370F, 0.0F},
                          {0.1050F + thick, 0.1045F + thick, 0.0845F + thick});
    return fuse(overlap(cap, edge(p) - p.y(), 0.010F), locks->distance(p), 0.005F);
  };
}

// High over the brow, clear of the ears and down to the nape.
auto hairline(const QVector3D& p) -> float {
  float const side = std::abs(p.z());
  return 0.080F - (0.140F * ramp(0.040F, -0.075F, p.x())) +
         (0.028F * ramp(0.050F, 0.085F, side) * ramp(-0.050F, 0.020F, p.x()));
}

} // namespace

void Hair::lock(const QVector3D& root,
                const QVector3D& middle,
                const QVector3D& tip,
                float thick) {
  constexpr std::array<float, k_points> k_swell{
      0.60F, 0.95F, 1.00F, 0.86F, 0.60F, 0.22F};
  Strand strand;
  // The curve is made to pass through `middle` itself.
  strand.path = bend<k_points>(root, (middle * 2.0F) - ((root + tip) * 0.5F), tip);
  strand.middle = (root + tip) * 0.5F;
  strand.reach = 0.0F;
  for (std::size_t i = 0; i < k_points; ++i) {
    strand.radius[i] = thick * k_swell[i];
    strand.reach = std::max(
        strand.reach, length_of(strand.path[i] - strand.middle) + strand.radius[i]);
  }
  m_strands.push_back(strand);
}

void Hair::curl(const QVector3D& at, const QVector3D& outward, float radius) {
  m_whorls.push_back({at, unit(outward), radius});
}

auto Hair::distance(const QVector3D& q) const -> float {
  constexpr float k_melt = 0.0045F;
  if (float const away = length_of(q) - k_head_reach; away > 0.030F) {
    return away;
  }
  float nearest = k_far;
  for (Strand const& strand : m_strands) {
    if (length_of(q - strand.middle) - strand.reach > nearest + k_melt) {
      continue;
    }
    float solid = k_far;
    for (std::size_t i = 0; i + 1 < k_points; ++i) {
      solid = std::min(solid,
                       limb(q,
                            strand.path[i],
                            strand.path[i + 1],
                            strand.radius[i],
                            strand.radius[i + 1]));
    }
    nearest = fuse(nearest, solid, k_melt);
  }
  for (Whorl const& whorl : m_whorls) {
    QVector3D const from = q - whorl.at;
    if (length_of(from) - (whorl.radius * 1.5F) > nearest + k_melt) {
      continue;
    }
    // A round boss with a dimple in the middle, which is all a curl is from afar.
    float solid = egg(q, whorl.at, {whorl.radius, whorl.radius, whorl.radius});
    solid = std::min(solid,
                     ring(q,
                          whorl.at + (whorl.axis * (whorl.radius * 0.45F)),
                          whorl.axis,
                          whorl.radius * 0.66F,
                          whorl.radius * 0.48F));
    solid = cut_away(
        solid,
        ball(q, whorl.at + (whorl.axis * (whorl.radius * 1.15F)), whorl.radius * 0.42F),
        whorl.radius * 0.35F);
    nearest = fuse(nearest, solid, k_melt);
  }
  return nearest;
}

auto cropped_hair() -> Field {
  struct Row {
    float fall;
    int locks;
    float length;
    float thick;
  };
  constexpr std::array<Row, 5> k_rows{{{0.36F, 6, 0.62F, 0.0165F},
                                       {0.78F, 11, 0.62F, 0.0165F},
                                       {1.16F, 14, 0.58F, 0.0160F},
                                       {1.50F, 16, 0.52F, 0.0150F},
                                       {1.84F, 15, 0.46F, 0.0140F}}};
  Hair hair;
  int count = 0;
  for (std::size_t r = 0; r < k_rows.size(); ++r) {
    Row const& row = k_rows[r];
    for (int i = 0; i < row.locks; ++i, ++count) {
      float const bearing = (static_cast<float>(i) + (r % 2 == 0 ? 0.0F : 0.5F)) *
                                k_turn / static_cast<float>(row.locks) +
                            (0.10F * whim(count, 1));
      // Only the back of the head has a fifth row; elsewhere are brow and ears.
      if (r == 4 && std::cos(bearing) > -0.30F) {
        continue;
      }
      float const sweep = (0.20F + (0.07F * whim(count, 2))) * (r < 2 ? 1.5F : 1.0F);
      float const length = row.length * (1.0F + (0.12F * whim(count, 3)));
      QVector3D const root =
          on_scalp(bearing - sweep, row.fall - (length * 0.5F), -0.004F);
      QVector3D const middle = on_scalp(bearing + (sweep * 0.45F), row.fall, 0.0035F);
      QVector3D const tip =
          on_scalp(bearing + (sweep * 0.10F), row.fall + (length * 0.5F), 0.0035F);
      hair.lock(root, middle, tip, row.thick);
    }
  }
  return covered(std::move(hair), 0.0050F, hairline);
}

auto cropped_beard() -> Field {
  // How far round from the ear (0) to the chin (1) a spot on the jaw lies, and the
  // two lines the beard is shaved to.
  auto const round_jaw = [](const QVector3D& p) {
    return 1.0F -
           std::clamp(std::atan2(std::abs(p.z()), p.x() - 0.020F) / 1.62F, 0.0F, 1.0F);
  };
  auto const cheek = [](float t) {
    return mix(-0.012F, -0.0850F, ramp(0.0F, 0.88F, t));
  };
  auto const throat = [](float t) {
    return mix(-0.070F, -0.126F, ramp(0.0F, 0.90F, t));
  };

  Hair hair;
  constexpr int k_tufts = 9;
  int count = 0;
  for (float const side : {-1.0F, 1.0F}) {
    for (int row = 0; row < 4; ++row) {
      for (int i = 0; i < k_tufts; ++i, ++count) {
        float const t = (static_cast<float>(i) + (row % 2 == 0 ? 0.5F : 0.0F)) /
                        (static_cast<float>(k_tufts) - 0.5F);
        float const angle = mix(1.62F, 0.0F, t);
        float const y =
            mix(cheek(t) - 0.015F, throat(t), static_cast<float>(row) / 3.0F);
        QVector3D const at(
            0.020F + (0.085F * std::cos(angle)), y, side * 0.080F * std::sin(angle));
        QVector3D const root = on_head(at + QVector3D(0.0F, 0.009F, 0.0F), 0.0020F);
        QVector3D const tip =
            on_head(at + QVector3D(0.004F, -0.013F, -side * 0.005F), 0.0050F);
        QVector3D const drift(0.0F, 0.0F, side * 0.004F * whim(count, 4));
        float const thick = mix(0.0045F, 0.0072F, ramp(0.0F, 0.22F, t));
        hair.lock(root, on_head(((root + tip) * 0.5F) + drift, 0.0042F), tip, thick);
      }
    }
    for (int i = 0; i < 4; ++i) {
      auto const out = static_cast<float>(i);
      hair.lock(
          on_head({0.110F, -0.0480F, side * (0.003F + (0.0070F * out))}, 0.000F),
          on_head({0.108F, -0.0545F, side * (0.009F + (0.0085F * out))}, 0.0010F),
          on_head(
              {0.100F, -0.0610F - (0.0040F * out), side * (0.015F + (0.0085F * out))},
              0.0008F),
          0.0056F);
    }
  }
  auto const tufts = std::make_shared<const Hair>(std::move(hair));
  return [tufts, round_jaw, cheek, throat](const QVector3D& p) {
    float const t = round_jaw(p);
    // Shaved to a clean edge: thinned out, it would look torn off the cheek.
    // Only towards the ear does it lie flat.
    float shell = face(p) - mix(0.0015F, 0.0058F, ramp(0.0F, 0.22F, t));
    shell = overlap(shell, p.y() - cheek(t), 0.003F);
    shell = overlap(shell, throat(t) - p.y(), 0.006F);
    shell = overlap(shell, 0.004F - p.x(), 0.006F);
    return fuse(shell, tufts->distance(p), 0.005F);
  };
}

auto curled_hair() -> Field {
  struct Row {
    float fall;
    int curls;
    float radius;
  };
  constexpr std::array<Row, 6> k_rows{{{0.05F, 1, 0.0180F},
                                       {0.42F, 7, 0.0190F},
                                       {0.78F, 11, 0.0190F},
                                       {1.12F, 14, 0.0195F},
                                       {1.46F, 16, 0.0200F},
                                       {1.82F, 16, 0.0190F}}};
  Hair hair;
  int count = 0;
  for (std::size_t r = 0; r < k_rows.size(); ++r) {
    Row const& row = k_rows[r];
    for (int i = 0; i < row.curls; ++i, ++count) {
      float const bearing = (static_cast<float>(i) + (r % 2 == 0 ? 0.0F : 0.5F)) *
                                k_turn / static_cast<float>(row.curls) +
                            (0.06F * whim(count, 1));
      if (r == 5 && std::cos(bearing) > -0.20F) {
        continue;
      }
      QVector3D const at =
          on_scalp(bearing, row.fall + (0.05F * whim(count, 2)), 0.004F);
      QVector3D const out =
          unit(on_scalp(bearing, row.fall, 0.040F) - on_scalp(bearing, row.fall, 0.0F));
      hair.curl(at, out, row.radius * (1.0F + (0.10F * whim(count, 3))));
    }
  }
  return covered(std::move(hair), 0.0125F, hairline);
}

auto curled_beard() -> Field {
  Hair hair;
  int count = 0;
  for (float const side : {-1.0F, 1.0F}) {
    for (int row = 0; row < 5; ++row) {
      auto const down = static_cast<float>(row) / 4.0F;
      int const curls = 7 - (row > 2 ? row - 2 : 0);
      for (int i = 0; i < curls; ++i, ++count) {
        float const t = (static_cast<float>(i) + (row % 2 == 0 ? 0.5F : 0.0F)) /
                        (static_cast<float>(curls) - 0.5F);
        float const angle = mix(mix(1.66F, 1.20F, down), 0.0F, t);
        float const y = mix(mix(-0.026F, -0.090F, ramp(0.0F, 0.85F, t)),
                            mix(-0.100F, -0.168F, ramp(0.0F, 0.90F, t)),
                            down);
        float const full = 0.006F + (0.014F * down);
        QVector3D const out =
            unit({std::cos(angle), -0.10F - (0.45F * down), side * std::sin(angle)});
        QVector3D const on_jaw(0.018F + ((0.078F + full) * std::cos(angle)),
                               std::max(y, -0.118F),
                               side * (0.070F + full) * std::sin(angle));
        QVector3D at = on_head(on_jaw, 0.004F + (0.010F * down));
        at.setY(std::min(at.y(), y));
        hair.curl(at, out, 0.0165F * (1.0F + (0.10F * whim(count, 5))));
      }
    }
    for (int i = 0; i < 4; ++i) {
      auto const out = static_cast<float>(i);
      hair.lock(
          on_head({0.110F, -0.0465F, side * (0.002F + (0.0070F * out))}, 0.0010F),
          on_head({0.108F, -0.0540F, side * (0.010F + (0.0085F * out))}, 0.0050F),
          on_head(
              {0.096F, -0.0640F - (0.0045F * out), side * (0.020F + (0.0085F * out))},
              0.0060F),
          0.0088F);
    }
  }
  auto const curls = std::make_shared<const Hair>(std::move(hair));
  // The mass behind the curls, so that the beard has a chin to hang from.
  return [curls](const QVector3D& p) {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float const mass = egg(q, {0.050F, -0.112F, 0.0F}, {0.050F, 0.050F, 0.050F});
    return fuse(mass, curls->distance(p), 0.006F);
  };
}

auto long_beard() -> Field {
  return [curls = curled_beard()](const QVector3D& p) {
    float const down = along(p, {0.072F, -0.120F, 0.0F}, {0.092F, -0.330F, 0.0F});
    float point =
        limb(p, {0.072F, -0.120F, 0.0F}, {0.092F, -0.330F, 0.0F}, 0.054F, 0.026F);
    // It has been put in curl papers: rolls from side to side, cut square below.
    point += 0.0110F * (1.0F - pleat(down * 40.0F));
    point = overlap(point, -0.330F - p.y(), 0.010F);
    return fuse(curls(p), point, 0.016F);
  };
}

auto wild_hair() -> Field {
  struct Row {
    float fall;
    int locks;
    float lift;
  };
  constexpr std::array<Row, 4> k_rows{{{0.30F, 5, 0.060F},
                                       {0.78F, 9, 0.056F},
                                       {1.24F, 11, 0.050F},
                                       {1.70F, 11, 0.044F}}};
  Hair hair;
  int count = 0;
  for (std::size_t r = 0; r < k_rows.size(); ++r) {
    Row const& row = k_rows[r];
    for (int i = 0; i < row.locks; ++i, ++count) {
      float const bearing = (static_cast<float>(i) + (r % 2 == 0 ? 0.0F : 0.5F)) *
                                k_turn / static_cast<float>(row.locks) +
                            (0.08F * whim(count, 1));
      // Only the back of the head goes down that far.
      if (r == 3 && std::cos(bearing) > -0.25F) {
        continue;
      }
      float const lift = row.lift * (1.0F + (0.25F * whim(count, 2)));
      QVector3D const root = on_scalp(bearing, row.fall - 0.10F, -0.006F);
      QVector3D const middle =
          on_scalp(bearing + 0.10F, row.fall + 0.10F, lift * 0.35F);
      QVector3D const tip =
          on_scalp(bearing + (0.18F * whim(count, 3)), row.fall + 0.20F, lift) +
          QVector3D(-0.012F, 0.018F, 0.0F);
      hair.lock(root, middle, tip, 0.0205F);
    }
  }
  return covered(std::move(hair), 0.0070F, hairline);
}

auto wild_beard() -> Field {
  Hair hair;
  constexpr int k_locks = 7;
  int count = 0;
  for (float const side : {-1.0F, 1.0F}) {
    for (int i = 0; i < k_locks; ++i, ++count) {
      // From the ear round to the chin, every lock longer than the last, and both
      // halves drawn out to a point of their own.
      float const t = static_cast<float>(i) / static_cast<float>(k_locks - 1);
      float const angle = mix(1.50F, 0.12F, t);
      QVector3D const at(0.020F + (0.085F * std::cos(angle)),
                         mix(-0.030F, -0.094F, ramp(0.0F, 0.9F, t)),
                         side * 0.080F * std::sin(angle));
      QVector3D const root = on_head(at, -0.002F);
      QVector3D const tip(mix(0.036F, 0.108F, t),
                          mix(-0.098F, -0.196F, t) + (0.006F * whim(count, 1)),
                          side * mix(0.078F, 0.020F, t));
      QVector3D const middle =
          ((root + tip) * 0.5F) + QVector3D(0.008F, 0.0F, side * 0.010F);
      hair.lock(root, middle, tip, mix(0.0130F, 0.0160F, t));
    }
    for (int i = 0; i < 3; ++i) {
      auto const out = static_cast<float>(i);
      hair.lock(on_head({0.110F, -0.0475F, side * (0.004F + (0.0080F * out))}, 0.0010F),
                on_head({0.106F, -0.0560F, side * (0.020F + (0.0080F * out))}, 0.0060F),
                QVector3D(0.092F - (0.006F * out),
                          -0.094F - (0.012F * out),
                          side * (0.040F + (0.0060F * out))),
                0.0092F);
    }
  }
  auto const locks = std::make_shared<const Hair>(std::move(hair));
  return [locks](const QVector3D& p) {
    QVector3D const q(p.x(), p.y(), std::abs(p.z()));
    float const mass = egg(q, {0.056F, -0.108F, 0.016F}, {0.040F, 0.046F, 0.040F});
    return fuse(mass, locks->distance(p), 0.006F);
  };
}

auto parted_hair() -> Field {
  Hair hair;
  constexpr int k_waves = 8;
  int count = 0;
  for (float const side : {-1.0F, 1.0F}) {
    for (int i = 0; i < k_waves; ++i, ++count) {
      float const t = static_cast<float>(i) / static_cast<float>(k_waves - 1);
      // Each strand leaves the parting, dips over the temple and runs back.
      QVector3D const root = on_head(
          {mix(0.098F, -0.050F, t), mix(0.088F, 0.150F, t), side * 0.004F}, 0.001F);
      QVector3D const low = on_head({mix(0.050F, -0.050F, t),
                                     mix(0.026F, 0.120F, t),
                                     side * mix(0.095F, 0.060F, t)},
                                    0.0055F);
      QVector3D const back = on_head(
          {-0.118F, mix(-0.012F, 0.060F, t), side * mix(0.030F, 0.014F, t)}, 0.004F);
      QVector3D const half = on_head(
          (root + low) * 0.5F + QVector3D(0.004F, 0.010F, side * 0.012F), 0.0055F);
      QVector3D const behind = on_head(
          (low + back) * 0.5F + QVector3D(-0.010F, 0.006F, side * 0.020F), 0.0055F);
      float const thick = 0.0128F * (1.0F + (0.06F * whim(count, 6)));
      hair.lock(root, half, low + ((back - low) * 0.12F), thick);
      hair.lock(half + ((low - half) * 0.45F), low, behind, thick);
      hair.lock(low + ((behind - low) * 0.40F), behind, back, thick);
    }
  }
  // The knot at the back, wound from three turns.
  for (int turn = 0; turn < 5; ++turn) {
    float const at = k_turn * static_cast<float>(turn) / 5.0F;
    hair.curl({-0.128F, 0.016F + (0.022F * std::cos(at)), 0.024F * std::sin(at)},
              {-1.0F, 0.6F * std::cos(at), 0.6F * std::sin(at)},
              0.0240F);
  }
  return covered(std::move(hair), 0.0030F, [](const QVector3D& p) {
    return 0.074F - (0.122F * ramp(0.070F, -0.090F, p.x()));
  });
}

} // namespace Render::GL::Sculpt
