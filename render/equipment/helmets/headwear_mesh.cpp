#include "render/equipment/helmets/headwear_mesh.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/equipment/armor/sheet_mesh.h"
#include "render/equipment/helmets/helmet_alignment.h"
#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL::Headwear {

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_tau = 2.0F * k_pi;
constexpr float k_head_socket_radius = 0.16F;
constexpr float k_attachment_scale = k_head_socket_radius * k_headwear_uniform_scale;

struct LockSample {
  QVector3D position;
  float tone;
  float comb = 0.0F;
};

class MeshBuilder {
public:
  auto vertex(LockSample sample) -> unsigned int {
    auto const index = vertex(sample.position);
    m_vertices[index].tex_coord = {sample.tone, sample.comb};
    return index;
  }
  auto vertex(const QVector3D& position) -> unsigned int {
    auto const index = static_cast<unsigned int>(m_vertices.size());
    Vertex v{};
    v.position = {position.x(), position.y(), position.z()};
    m_vertices.push_back(v);
    return index;
  }

  void triangle(unsigned int a, unsigned int b, unsigned int c) {
    auto position = [this](unsigned int i) {
      auto const& p = m_vertices[i].position;
      return QVector3D(p[0], p[1], p[2]);
    };
    QVector3D const normal =
        QVector3D::crossProduct(position(b) - position(a), position(c) - position(a));
    m_indices.insert(m_indices.end(), {a, b, c});
    for (auto const i : {a, b, c}) {
      auto& n = m_vertices[i].normal;
      n[0] += normal.x();
      n[1] += normal.y();
      n[2] += normal.z();
    }
  }

  void quad(unsigned int a, unsigned int b, unsigned int c, unsigned int d) {
    triangle(a, b, c);
    triangle(a, c, d);
  }

  template <typename Surface>
  void tube(unsigned int steps, unsigned int sides, bool closed, Surface surface) {
    auto const base = static_cast<unsigned int>(m_vertices.size());
    unsigned int const rings = closed ? steps : steps + 1U;
    for (unsigned int i = 0; i < rings; ++i) {
      float const u = static_cast<float>(i) / static_cast<float>(steps);
      for (unsigned int j = 0; j < sides; ++j) {
        float const angle = k_tau * static_cast<float>(j) / static_cast<float>(sides);
        vertex(surface(u, angle));
      }
    }
    for (unsigned int i = 0; i < steps; ++i) {
      unsigned int const next = (i + 1U) % rings;
      for (unsigned int j = 0; j < sides; ++j) {
        unsigned int const k = (j + 1U) % sides;
        quad(base + i * sides + j,
             base + next * sides + j,
             base + next * sides + k,
             base + i * sides + k);
      }
    }
  }

  auto build() -> std::unique_ptr<Mesh> {
    for (auto& v : m_vertices) {
      QVector3D const n = QVector3D(v.normal[0], v.normal[1], v.normal[2]).normalized();
      v.normal = {n.x(), n.y(), n.z()};
    }
    return std::make_unique<Mesh>(m_vertices, m_indices);
  }

private:
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

template <unsigned int k_columns, unsigned int k_rings, typename Surface>
void append_scalp(MeshBuilder& mesh, Surface surface) {
  for (unsigned int row = 0; row < k_rings; ++row) {
    float const v = static_cast<float>(row) / static_cast<float>(k_rings);
    for (unsigned int col = 0; col < k_columns; ++col) {
      float const angle =
          k_tau * static_cast<float>(col) / static_cast<float>(k_columns);
      mesh.vertex(surface(angle, v));
    }
  }
  for (unsigned int row = 0; row + 1U < k_rings; ++row) {
    for (unsigned int col = 0; col < k_columns; ++col) {
      unsigned int const next = (col + 1U) % k_columns;
      mesh.quad(row * k_columns + col,
                row * k_columns + next,
                (row + 1U) * k_columns + next,
                (row + 1U) * k_columns + col);
    }
  }

  unsigned int const top = mesh.vertex(surface(0.0F, 1.0F));
  unsigned int const last = (k_rings - 1U) * k_columns;
  for (unsigned int col = 0; col < k_columns; ++col) {
    mesh.triangle(last + col, last + (col + 1U) % k_columns, top);
  }
}

// Hair is sculpted in head space so the hairline follows the same cheek,
// temple and nape contour as the skin, then fitted to the helmet socket.
auto to_socket(QVector3D p) -> QVector3D {
  return p / k_attachment_scale - k_headwear_local_offset;
}

auto ease(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto crest(float t) -> float {
  return std::exp(-t * t);
}

auto hairline(float a, bool swept = false) -> float {
  float const temple = std::abs(a);
  float const front = swept ? 0.052F + 0.017F * crest((a - 0.31F) / 0.51F) -
                                  0.009F * crest((a + 0.74F) / 0.41F) -
                                  0.004F * crest((a - 0.31F) / 0.084F)
                            : 0.047F + 0.009F * crest((temple - 0.44F) / 0.31F) -
                                  0.005F * crest(a / 0.18F);
  float const side = -0.007F - 0.033F * crest((temple - 1.29F) / 0.175F);
  float const nape = -0.085F + 0.008F * std::cos(a * 5.0F);
  return std::lerp(std::lerp(front, side, ease((temple - 0.73F) / 0.58F)),
                   nape,
                   ease((temple - 1.48F) / 0.68F));
}

// Short, combed locks for uncovered heads, with a flatter cut for hats.
// Under a wrap only the curls at the temples and nape are exposed.
enum class Crop {
  Short,
  Close,
  Wrapped
};

auto crop(float angle, float v, Crop cut) -> LockSample {
  float const a = angle > k_pi ? angle - k_tau : angle;
  float const wave = std::sin(k_pi * v);
  float const front = std::max(0.0F, std::cos(a));
  float const phase = 16.0F * a + 0.62F * std::sin(5.0F * a + 0.5F) +
                      0.54F * std::sin(7.0F * a + 3.0F * v);
  float const lock = 0.5F + 0.5F * std::cos(phase);
  float const fringe = front * front * (0.008F + 0.007F * std::sin(4.0F * a + 1.4F));
  bool const close = cut != Crop::Short;
  float const curl = (cut == Crop::Wrapped ? 0.010F : 0.004F) * (1.0F - front) * lock;
  float const line = hairline(a) - (close ? 0.0F : fringe * lock) - curl;
  constexpr float top = HumanProportions::HEAD_RADIUS * 1.42F;
  float const y = top * std::sin(std::lerp(std::asin(line / top), k_pi * 0.5F, v));
  float const sweep = close ? 0.18F * std::sin(a) : -0.32F + 0.13F * std::sin(a);
  auto const skin = Render::Humanoid::humanoid_head_point(y, a + sweep * wave);
  auto const normal = Render::Humanoid::humanoid_head_normal(skin);
  float const roots = ease(v / 0.145F);
  float const blend = 1.0F - ease((v - 0.58F) / 0.42F);
  float const ridge = 0.76F * lock + 0.24F * std::cos(2.0F * phase + 2.5F * v);
  float const lift = close ? 0.005F + blend * (0.005F + curl) * ridge
                           : 0.010F + blend * ((0.006F + 0.010F * front) * ridge +
                                               0.009F * front * wave * wave);
  auto const p = skin + normal * std::lerp(-0.003F, lift, roots);
  return {to_socket(p),
          0.88F + blend * (0.47F * ridge - 0.14F) - 0.24F * (1.0F - roots),
          4.0F + std::abs(phase)};
}

auto make_crop(Crop cut, bool minimal) -> std::unique_ptr<Mesh> {
  MeshBuilder mesh;
  auto surface = [cut](float a, float v) {
    return crop(a, v, cut);
  };
  if (minimal) {
    append_scalp<32U, 7U>(mesh, surface);
  } else if (cut == Crop::Short) {
    append_scalp<112U, 16U>(mesh, surface);
  } else {
    append_scalp<80U, 12U>(mesh, surface);
  }
  return mesh.build();
}

// Trace the locks from the hairline back towards the part. Keep the two
// banks continuous over the crown, with more volume on the long side.
auto crown(float angle, float v, GatheredHair style) -> LockSample {
  bool const swept = style == GatheredHair::Swept;
  bool const tied = style == GatheredHair::Tied;
  constexpr auto woman = Render::Humanoid::HumanoidHeadStyle::Woman;
  float const a = angle > k_pi ? angle - k_tau : angle;
  float const wave = std::sin(k_pi * v);
  float const part = swept ? 0.31F : 0.0F;
  float const front = 1.0F - ease((std::abs(a) - 0.85F) / 0.95F);
  float const swoop =
      wave * std::lerp(0.35F * std::sin(a), -0.50F * std::sin(a - part), front);
  float const line =
      hairline(a, swept) + (swept ? 0.0007F : 0.0025F) * front * std::sin(11.0F * a);
  float const top = HumanProportions::HEAD_RADIUS * 1.38F;
  float const latitude = std::asin(line / top);
  float const y = top * std::sin(std::lerp(latitude, k_pi * 0.5F, v));
  auto const skin = Render::Humanoid::humanoid_head_point(y, a + swoop, woman);
  auto const normal = Render::Humanoid::humanoid_head_normal(skin, woman);

  // The longer bank sweeps diagonally over the temple. Comb the ridges
  // along that curve so they continue around the profile without a join.
  float const back_phase = 19.0F * (a - part) + 0.85F * std::sin(5.0F * a) +
                           0.55F * std::cos(a * 8.0F + v * 5.0F) + 0.9F * v;
  float const dist = std::abs(a - part);
  float const wave_phase =
      7.5F * dist - 28.0F * v - 4.5F * std::sin(4.0F * v + dist * 1.25F);
  float const phase = swept ? std::lerp(back_phase, wave_phase, front) : back_phase;
  float const lock = 0.5F + 0.5F * std::cos(phase);
  float const comb = 0.5F + 0.5F * std::cos(2.0F * phase + 0.6F * std::sin(7.0F * v));
  float const ridge = 0.72F * lock + 0.28F * comb;
  float const seam = crest((a - part) / 0.107F);
  float const roll = swept ? (0.021F * crest((a + 0.49F) / 0.95F) +
                              0.015F * crest((a - 0.84F) / 0.63F)) *
                                 crest((v - 0.275F) / 0.39F) * (1.0F - seam)
                           : 0.0F;
  float const roots = ease(v / (swept ? 0.105F : 0.145F));
  float const blend = 1.0F - ease((v - 0.58F) / 0.42F);
  float const volume =
      (tied ? 0.004F : 0.010F) +
      blend * (roll + (tied ? 0.004F : (swept ? 0.0065F : 0.009F)) * ridge -
               (tied ? 0.0F : 0.005F) * seam);
  auto const p = skin + normal * std::lerp(-0.0025F, volume, roots);
  float const tone =
      1.0F + blend * ((swept ? 0.35F : 0.50F) * (ridge - 0.45F) - 0.31F * seam) -
      0.30F * (1.0F - roots);
  return {to_socket(p), tone, 4.0F + std::abs(phase)};
}

// A three-strand plait. The second harmonic takes each lock over one
// neighbour and under the next. The whole braid follows the skull.
void crown_braid(MeshBuilder& mesh, bool beaded, bool jewellery, bool minimal = false) {
  constexpr auto woman = Render::Humanoid::HumanoidHeadStyle::Woman;
  for (unsigned strand = 0; strand < (minimal ? 1U : 3U); ++strand) {
    if (jewellery != (beaded && strand == 1)) {
      continue;
    }
    mesh.tube(minimal ? 32U : 144U, minimal ? 5U : 6U, true, [=](float u, float v) {
      float const a = k_tau * u;
      float const phase = 10.0F * a + strand * (k_tau / 3.0F);
      float const y = (beaded ? 0.029F : 0.045F) + 0.041F * std::cos(a);
      auto const p = Render::Humanoid::humanoid_head_point(y, a, woman);
      auto const n = Render::Humanoid::humanoid_head_normal(p, woman);
      auto const up =
          QVector3D::crossProduct(n, {std::cos(a), -0.32F * std::sin(a), -std::sin(a)})
              .normalized();
      float const radius = minimal ? 0.016F : (jewellery ? 0.0040F : 0.0076F);
      float const height =
          (minimal ? 0.0F : 0.014F * std::sin(phase)) + radius * std::sin(v);
      float const depth = 0.019F + (minimal ? 0.0F : 0.005F * std::sin(2.0F * phase)) +
                          radius * std::cos(v);
      return LockSample{to_socket(p + up * height + n * depth),
                        0.94F + 0.22F * std::cos(v)};
    });
  }
}

// Carry the part and the comb direction all the way around the back of
// the head. Below the ears the hair falls away from the chin, then curves
// under itself so the underside is closed even when looking up at the face.
auto waves(float a, float v, bool minimal) -> LockSample {
  constexpr auto woman = Render::Humanoid::HumanoidHeadStyle::Woman;
  float const side = std::abs(a);
  float const back = ease((side - 1.15F) / 0.42F);
  float const line = hairline(a) - 0.006F * crest((side - 0.72F) / 0.36F) -
                     0.004F * crest((a + 0.12F) / 0.23F);
  constexpr float top = HumanProportions::HEAD_RADIUS * 1.38F;
  float const high = top * std::sin(std::lerp(std::asin(line / top), k_pi * 0.5F, v));

  float const sway = std::sin(k_pi * v);
  float const ripple = std::sin(11.0F * v + 0.8F * std::cos(3.0F * a));
  float const phi = a +
                    (-0.37F * std::sin(a) + 0.095F * std::sin(3.0F * a + 0.4F)) * sway +
                    0.147F * back * ripple * (1.0F - ease(v / 0.75F));
  float const phase = 21.0F * a + 1.23F * std::sin(4.0F * a) - 1.5F * v +
                      0.84F * std::cos(7.0F * a + 5.0F * v);
  float const ridge =
      0.5F + 0.36F * std::cos(phase) + 0.14F * std::cos(2.0F * phase + 2.7F * v);
  float const low = -0.148F - 0.012F * std::cos(5.0F * a) - 0.014F * ridge;
  float const turn = 1.0F - ease(v / 0.14F);
  float const along = std::clamp((v - 0.14F) / 0.86F, 0.0F, 1.0F);
  float const fall =
      std::lerp(low, top, std::sin(0.5F * k_pi * along)) + 0.071F * turn * turn;
  float const y = std::lerp(high, fall, back);

  float const hanging = back * (1.0F - ease((y + 0.048F) / 0.07F));
  float const support = std::lerp(y, std::max(-0.034F, y), hanging);
  auto p = Render::Humanoid::humanoid_head_point(support, phi, woman);
  auto const n = Render::Humanoid::humanoid_head_normal(p, woman);
  p.setY(y);
  float const roots = ease(v / 0.16F);
  float const fade = 1.0F - ease((v - 0.58F) / 0.42F);
  float const rolled = 0.015F * crest((side - 0.66F) / 0.53F);
  float const body = 0.008F + (0.008F + 0.011F * hanging) * ridge + rolled -
                     0.008F * crest((a + 0.12F) / 0.092F);
  float const volume =
      std::lerp(0.009F, body, fade) +
      hanging *
          (0.010F +
           0.0105F * std::sin(6.6F * k_pi * v - 3.1F + 0.45F * std::cos(a * 5.0F)) +
           0.0035F * std::sin(3.0F * a));
  float const lift = std::lerp(-0.003F, volume, roots) - 0.063F * back * turn -
                     0.022F * hanging * (1.0F - ease((y + 0.16F) / 0.066F));
  p += n * (lift * (1.0F - hanging)) +
       QVector3D(std::sin(phi), 0.0F, std::cos(phi)) * (lift * hanging);
  float const tone = 0.88F + fade * (0.57F * (ridge - 0.5F)) - 0.42F * (1.0F - roots);
  return {to_socket(p), tone, minimal ? 0.0F : 4.0F + std::abs(phase)};
}

// Behind each ear the gathered section turns in towards the nape.
// The outer contour survives at distance without individual flyaways.
void swept_sides(MeshBuilder& mesh, bool minimal) {
  for (float side : {-1.0F, 1.0F}) {
    mesh.tube(minimal ? 7U : 17U, minimal ? 6U : 12U, false, [=](float t, float v) {
      float const fullness = std::sin(t * k_pi);
      float const phase = 4.0F * v + 3.0F * t + side;
      float const fold = std::cos(phase);
      float const radius =
          std::sqrt(0.001F + std::max(fullness, 0.0F)) * (1.0F + 0.085F * fold);
      // The lock broadens below the ear, then folds behind the earring
      // and back up under the knot. Keep the two ends inside the hair.
      float const roll = ease((t - 0.68F) / 0.32F);
      float const x = side * (0.094F + 0.018F * fullness +
                              0.013F * ease((t - 0.2F) / 0.5F) - 0.073F * roll);
      float const y =
          0.084F - 0.236F * t - 0.048F * ease((t - 0.33F) / 0.55F) + 0.112F * roll;
      float const z = -0.007F - 0.043F * t - 0.062F * ease((t - 0.55F) / 0.45F);
      float const cross = 0.025F * radius * std::cos(v);
      QVector3D p{x + (1.0F - roll) * cross,
                  y - side * roll * cross,
                  z - 0.046F * radius * std::sin(v)};
      return LockSample{to_socket(p), 0.87F + 0.14F * fold, 18.0F + phase};
    });
  }
}

// Each forelock leaves the roll above the brow, then curls back against
// the cheek. The tips are offset so the two sides don't mirror exactly.
void temple_locks(MeshBuilder& mesh, GatheredHair style) {
  bool const loose = style == GatheredHair::Wavy;
  bool const swept = style == GatheredHair::Swept;
  bool const tied = style == GatheredHair::Tied;
  for (float side : {-1.0F, 1.0F}) {
    mesh.tube(18U, 8U, false, [&](float t, float section) {
      float const curve = std::sin(k_pi * t);
      float const length = (loose   ? 0.196F
                            : tied  ? 0.126F
                            : swept ? 0.157F
                                    : 0.154F) +
                           side * 0.007F;
      float const y = 0.074F - length * t;
      float const curl = (loose ? 0.16F : 0.105F) * std::sin(11.9F * t + side * 0.18F);
      float const a = side * (0.76F + (swept ? 0.37F : 0.48F) * ease(t / 0.52F) +
                              (swept ? 0.48F : 1.0F) * curl);
      constexpr auto woman = Render::Humanoid::HumanoidHeadStyle::Woman;
      auto const skin = Render::Humanoid::humanoid_head_point(y, a, woman);
      auto const n = QVector3D(std::sin(a), 0.0F, std::cos(a));
      auto const tangent = QVector3D(std::cos(a), 0.0F, -std::sin(a));
      float const taper = std::sqrt(1.001F - t) * (1.0F - 0.38F * t);
      float const lift = (loose   ? 0.027F
                          : swept ? 0.022F
                                  : 0.014F) *
                             t +
                         0.011F * curve;
      auto const p =
          skin + n * (lift + (swept ? 0.014F : 0.011F) * taper * std::cos(section)) +
          tangent * ((swept ? 0.023F : 0.020F) * taper * std::sin(section));
      return LockSample{to_socket(p),
                        0.96F + 0.19F * std::cos(section * 2.0F),
                        9.0F + 5.0F * std::sin(section)};
    });
  }
}

auto make_gathered_hair(GatheredHair style, bool minimal) -> std::unique_ptr<Mesh> {
  MeshBuilder mesh;
  auto surface = [style](float a, float v) {
    return crown(a, v, style);
  };
  if (style == GatheredHair::Wavy) {
    auto loose = [minimal](float a, float v) {
      return waves(a > k_pi ? a - k_tau : a, v, minimal);
    };
    if (minimal) {
      append_scalp<36U, 10U>(mesh, loose);
    } else {
      append_scalp<128U, 27U>(mesh, loose);
    }
  } else if (minimal) {
    append_scalp<32U, 7U>(mesh, surface);
  } else {
    append_scalp<112U, 18U>(mesh, surface);
  }
  if (style == GatheredHair::Swept) {
    swept_sides(mesh, minimal);
  }
  bool const high = style == GatheredHair::Braided;
  bool const beaded = style == GatheredHair::Beaded;
  if (high || beaded) {
    crown_braid(mesh, beaded, false, minimal);
  }

  if (!minimal) {
    temple_locks(mesh, style);
  }
  if (style == GatheredHair::Wavy) {
    return mesh.build();
  }

  // A knot with the hair turning into its centre. Ridges follow the
  // twist all the way around the volume, including its underside.
  mesh.tube(minimal ? 16U : 56U, minimal ? 6U : 13U, true, [=](float u, float v) {
    float const a = k_tau * u;
    float const angle = a - 0.85F * std::sin(v);
    float const fold =
        0.5F + 0.5F * std::cos(10.0F * a + 0.7F * std::sin(a * 3.0F) + v);
    float const radius = 0.53F + 0.515F * std::cos(v) + 0.075F * fold;
    QVector3D p(0.066F * radius * std::cos(angle),
                (high ? 0.088F : -0.049F) + 0.056F * radius * std::sin(angle),
                (high ? -0.110F : -0.118F) +
                    0.048F * std::sin(v) * (1.0F + 0.08F * fold));
    return LockSample{to_socket(p), 0.70F + 0.55F * fold, 4.0F + 5.0F * fold};
  });
  return mesh.build();
}

auto make_hair_jewellery(bool beaded) -> std::unique_ptr<Mesh> {
  MeshBuilder mesh;
  if (beaded) {
    crown_braid(mesh, true, true);
  }
  // Turn a small pendant, narrow link and round stud as a single piece.
  constexpr std::array<QVector2D, 12> profile{{{0.0004F, -0.086F},
                                               {0.0032F, -0.085F},
                                               {0.0040F, -0.081F},
                                               {0.0034F, -0.075F},
                                               {0.0014F, -0.070F},
                                               {0.0014F, -0.065F},
                                               {0.0045F, -0.064F},
                                               {0.0063F, -0.062F},
                                               {0.0069F, -0.059F},
                                               {0.0059F, -0.056F},
                                               {0.0038F, -0.054F},
                                               {0.0003F, -0.053F}}};
  for (float side : {-1.0F, 1.0F}) {
    mesh.tube(profile.size() - 1, 10U, false, [&](float t, float v) {
      auto const p = profile[std::lround(t * (profile.size() - 1))];
      return to_socket(
          {side * 0.125F + p.x() * std::cos(v), p.y(), 0.0035F + p.x() * std::sin(v)});
    });
  }
  return mesh.build();
}

// Over the crown the cloth follows half an ellipse. Below ear level the
// pleats hang free, clearing the low knot without closing across the face.
auto veil_point(float angle, float t) -> QVector3D {
  float const fall = std::max(0.0F, t - 1.0F);
  float const latitude = std::min(t, 1.0F) * (0.5F * k_pi);
  float const r = std::sin(latitude);
  float const side = std::sin(angle);
  float const back = std::cos(angle);
  float const pleats =
      std::cos(10.0F * angle + 0.36F * t) + 0.40F * std::sin(17.0F * angle - 0.65F * t);
  float const fold = (0.003F * r + 0.013F * fall) * pleats;
  float const width = 0.159F + 0.008F * fall + fold;
  float const front = 0.034F - 0.063F * ease(t) - 0.066F * ease(fall);
  float const depth = 0.21F - 0.05F * ease(t) - 0.072F * ease(fall) + fold;
  float const hem = 0.183F + 0.044F * back + 0.008F * pleats;
  return {r * width * side,
          0.157F * std::cos(latitude) + 0.0015F * r * side - fall * hem,
          front - r * depth * back};
}

auto make_veil(bool minimal) -> std::unique_ptr<Mesh> {
  SheetGrid grid;
  grid.columns = minimal ? 13 : 41;
  grid.rows = minimal ? 9 : 23;
  for (int row = 0; row < grid.rows; ++row) {
    float const v = static_cast<float>(row) / (grid.rows - 1);
    for (int col = 0; col < grid.columns; ++col) {
      float const u = static_cast<float>(col) / (grid.columns - 1);
      // The first row is tucked inside the cord at the top of the arch.
      auto const p = veil_point(k_pi * (u - 0.5F), std::max(0.004F, 2.0F * v));
      grid.positions.push_back(to_socket(p));
      grid.uvs.emplace_back(u, v);
    }
  }
  return make_thick_sheet_mesh(grid, false, 0.0035F / k_attachment_scale);
}

auto make_veil_border() -> std::unique_ptr<Mesh> {
  MeshBuilder mesh;
  mesh.tube(44U, 8U, false, [](float u, float v) {
    float const t = 4.0F * u - 2.0F;
    float const angle = std::copysign(0.5F * k_pi, t);
    auto const p = veil_point(angle, std::abs(t));
    auto const tangent =
        (veil_point(angle, std::abs(t) + 0.001F) - p) * std::copysign(1.0F, t);
    auto const across = QVector3D::crossProduct(tangent, {0, 0, 1}).normalized();
    auto const forward = QVector3D::crossProduct(across, tangent).normalized();
    return to_socket(p + 0.0036F * (across * std::cos(v) + forward * std::sin(v)));
  });
  mesh.tube(40U, 6U, false, [](float u, float v) {
    float const angle = k_pi * (u - 0.5F);
    auto const p = veil_point(angle, 2.0F);
    QVector3D const outward(std::sin(angle), 0.0F, -std::cos(angle));
    return to_socket(p +
                     0.0028F * (outward * std::cos(v) + QVector3D(0, std::sin(v), 0)));
  });
  return mesh.build();
}

// Successive folds are part of the same cloth. Each turns in, rises at
// one temple and overlaps the last without leaving holes at the crossing.
auto make_turban_wraps(bool minimal) -> std::unique_ptr<Mesh> {
  struct Fold {
    float radius;
    float height;
    float slope;
  };
  constexpr std::array<Fold, 25> profile{
      {{0.91F, 0.008F, 0.122F},   {1.12F, -0.030F, 0.126F},  {1.228F, -0.014F, 0.135F},
       {1.261F, 0.046F, 0.127F},  {1.268F, 0.144F, 0.119F},  {1.251F, 0.229F, 0.112F},
       {1.221F, 0.262F, 0.111F},  {1.289F, 0.270F, 0.104F},  {1.317F, 0.332F, 0.073F},
       {1.305F, 0.457F, -0.002F}, {1.272F, 0.55F, -0.058F},  {1.222F, 0.574F, -0.074F},
       {1.264F, 0.599F, -0.081F}, {1.265F, 0.685F, -0.094F}, {1.194F, 0.826F, -0.112F},
       {1.094F, 0.911F, -0.101F}, {1.034F, 0.923F, -0.101F}, {1.053F, 0.966F, -0.093F},
       {1.005F, 1.076F, -0.063F}, {0.874F, 1.161F, -0.023F}, {0.742F, 1.200F, 0.026F},
       {0.683F, 1.186F, 0.035F},  {0.573F, 1.270F, 0.058F},  {0.318F, 1.360F, 0.036F},
       {0.0F, 1.381F, 0.0F}}};
  auto surface = [&](float angle, float v) {
    auto const& fold = profile[std::lround(v * (profile.size() - 1U))];
    float const x = std::sin(angle);
    float const z = std::cos(angle);
    float const rise = (z - 1.0F) * 0.084F * (1.0F - v) + x * fold.slope;
    float const crease = 0.015F * std::cos(angle * 9.0F + v * 5.0F) +
                         0.012F * std::sin(angle * 5.0F - v * 4.0F);
    float const r = fold.radius * (1.0F + crease);
    return QVector3D(
        r * x, fold.height + rise + crease * fold.radius, -0.05F + r * 1.065F * z);
  };
  MeshBuilder mesh;
  if (minimal) {
    append_scalp<20U, 8U>(mesh, surface);
  } else {
    append_scalp<56U, profile.size() - 1U>(mesh, surface);
  }
  return mesh.build();
}

auto make_turban_tail() -> std::unique_ptr<Mesh> {
  SheetGrid grid;
  grid.columns = 9;
  grid.rows = 15;
  for (int row = 0; row < grid.rows; ++row) {
    float const v = static_cast<float>(row) / static_cast<float>(grid.rows - 1);
    for (int col = 0; col < grid.columns; ++col) {
      float const u = static_cast<float>(col) / static_cast<float>(grid.columns - 1);
      float const across = 2.0F * u - 1.0F;
      float const width = 0.18F + 0.07F * std::sin(k_pi * v) - 0.035F * v;
      float const pleat = 0.035F * std::cos(3.0F * k_pi * across + 0.6F * v);
      grid.positions.emplace_back(0.28F + 0.14F * v + width * across,
                                  0.49F - 1.52F * v + 0.055F * across * v * v,
                                  -1.355F - 0.12F * std::sin(k_pi * v) + pleat);
      grid.uvs.emplace_back(u, v);
    }
  }
  return make_thick_sheet_mesh(grid, false, 0.018F);
}

} // namespace

auto hair_cap(bool minimal) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/hair_cap", minimal),
      [=] { return make_crop(Crop::Close, minimal); });
}

auto civilian_locks(bool wrapped, bool minimal) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/civilian_locks", (wrapped ? 2U : 0U) + minimal),
      [=] { return make_crop(wrapped ? Crop::Wrapped : Crop::Short, minimal); });
}

auto gathered_hair(GatheredHair style, bool minimal) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/gathered_hair",
                   2U * static_cast<unsigned>(style) + minimal),
      [=] { return make_gathered_hair(style, minimal); });
}

auto hair_jewellery(bool beaded) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/hair_jewellery", beaded ? 1U : 0U),
      [=] { return make_hair_jewellery(beaded); });
}

auto palla_veil(bool minimal) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/palla_veil", minimal),
      [=] { return make_veil(minimal); });
}

auto palla_border() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/palla_border"),
      [] { return make_veil_border(); });
}

auto turban_wraps(bool minimal) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/turban_wraps", minimal),
      [=] { return make_turban_wraps(minimal); });
}

auto turban_tail() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/headwear/turban_tail"),
      [] { return make_turban_tail(); });
}

} // namespace Render::GL::Headwear
