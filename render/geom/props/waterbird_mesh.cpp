#include "render/geom/props/waterbird_mesh.h"

#include <QMatrix4x4>

#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace Render::GL {
namespace {
using Joint = BirdJoint;
using V = QVector3D;

constexpr V k_down{0.97F, 0.945F, 0.862F};
constexpr V k_quill{0.834F, 0.797F, 0.713F};
constexpr V k_ink{0.095F, 0.065F, 0.061F};
constexpr V k_orange{0.967F, 0.442F, 0.077F};
constexpr V k_silver{0.66F, 0.707F, 0.727F};
constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

struct Section {
  float y;
  float z;
  float width;
  float depth;
};

class Builder {
public:
  std::vector<BirdSurface> surfaces;

  auto surface(Joint joint, V colour) -> BirdSurface& {
    return surfaces.emplace_back(BirdSurface{joint, colour, {}, {}});
  }

  // Cross sections follow the spine. A shared ring at each bend keeps the
  // neck smooth without overlapping beads when it pitches to peck.
  static void loft(BirdSurface& mesh,
                   const auto& rings,
                   unsigned sides,
                   const QMatrix4x4& frame = {}) {
    auto const first = static_cast<unsigned>(mesh.vertices.size());
    auto const count = static_cast<unsigned>(rings.size());
    for (unsigned j = 0; j < count; ++j) {
      auto const& r = rings[j];
      auto const& prev = rings[j == 0 ? 0 : j - 1];
      auto const& next = rings[j + 1 == count ? j : j + 1];
      for (unsigned i = 0; i < sides; ++i) {
        float const a = i * k_tau / sides;
        float const c = std::cos(a);
        float const s = std::sin(a);
        V const p = frame.map(V{r.width * c, r.y, r.z + r.depth * s});
        V const along{c * (next.width - prev.width),
                      next.y - prev.y,
                      next.z - prev.z + s * (next.depth - prev.depth)};
        V const across{-r.width * s, 0, r.depth * c};
        V const n = frame.mapVector(V::crossProduct(along, across)).normalized();
        mesh.vertices.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {}});
        if (j > 0) {
          unsigned const a0 = first + (j - 1) * sides + i;
          unsigned const a1 = first + (j - 1) * sides + (i + 1) % sides;
          mesh.indices.insert(mesh.indices.end(),
                              {a0, a0 + sides, a1, a1, a0 + sides, a1 + sides});
        }
      }
    }
  }

  static void oval(BirdSurface& mesh,
                   V center,
                   V radius,
                   unsigned sides,
                   float yaw = 0,
                   float pitch = 0) {
    QMatrix4x4 frame;
    frame.translate(center);
    frame.rotate(yaw, 0, 1, 0);
    frame.rotate(pitch, 1, 0, 0);
    // Use a single pole at either end. The analytic ellipsoid normal
    // remains well conditioned even on the smallest eye or feather.
    unsigned const first = static_cast<unsigned>(mesh.vertices.size());
    unsigned const rows = sides >= 10 ? 8U : (sides == 4 ? 3U : 5U);
    auto vertex = [&](float x, float y, float z) {
      auto const p = frame.map(V{x * radius.x(), y * radius.y(), z * radius.z()});
      auto const n = frame.mapVector(V{x / radius.x(), y / radius.y(), z / radius.z()})
                         .normalized();
      mesh.vertices.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {}});
    };
    vertex(0, -1, 0);
    for (unsigned j = 1; j < rows; ++j) {
      float const latitude = k_tau * (0.5F * j / rows - 0.25F);
      float const r = std::cos(latitude);
      for (unsigned i = 0; i < sides; ++i) {
        float const a = i * k_tau / sides;
        vertex(r * std::cos(a), std::sin(latitude), r * std::sin(a));
      }
    }
    unsigned const last = static_cast<unsigned>(mesh.vertices.size());
    vertex(0, 1, 0);
    for (unsigned i = 0; i < sides; ++i) {
      unsigned a = first + 1U + i;
      unsigned b = first + 1U + (i + 1U) % sides;
      mesh.indices.insert(mesh.indices.end(), {first, a, b});
      for (unsigned j = 2; j < rows; ++j) {
        mesh.indices.insert(mesh.indices.end(),
                            {a, a + sides, b, b, a + sides, b + sides});
        a += sides;
        b += sides;
      }
      mesh.indices.insert(mesh.indices.end(), {a, last, b});
    }
  }

  void goose(bool distant) {
    auto& body = surface(Joint::Body, k_down);
    oval(body, {0, 0, 0}, {.137F, .132F, .276F}, distant ? 8 : 16);
    oval(body, {0, .029F, .14F}, {.113F, .125F, .151F}, distant ? 6 : 10);
    if (!distant) {
      auto& tail = surface(Joint::Body, k_quill);
      for (int j = -2; j <= 2; ++j) {
        oval(tail,
             {.038F * j, .056F, -.197F},
             {.041F, .038F, .176F},
             6,
             -6.8F * j,
             22.0F);
      }
    }
    auto& head = surface(Joint::Head, k_down);
    constexpr std::array<Section, 8> neck{{{-.015F, 0, .097F, .103F},
                                           {.053F, .045F, .087F, .094F},
                                           {.112F, .081F, .074F, .077F},
                                           {.173F, .090F, .061F, .066F},
                                           {.232F, .082F, .054F, .059F},
                                           {.305F, .064F, .049F, .054F},
                                           {.357F, .069F, .054F, .057F},
                                           {.405F, .086F, .056F, .06F}}};
    loft(head, neck, distant ? 6 : 12);
    oval(head, {0, .409F, .107F}, {.083F, .084F, .114F}, distant ? 8 : 14);
    auto& bill = surface(Joint::Head, k_orange);
    oval(bill, {0, .402F, .228F}, {.057F, .031F, .086F}, distant ? 6 : 10, 0, 5.5F);
    auto& jaw = surface(Joint::Bill, {.86F, .36F, .049F});
    oval(jaw, {0, 0, .065F}, {.051F, .016F, .072F}, distant ? 5 : 9);
    auto& eyes = surface(Joint::Head, k_ink);
    for (float side : {-1.0F, 1.0F}) {
      oval(eyes, {side * .065F, .422F, .161F}, {.019F, .021F, .015F}, distant ? 5 : 8);
      if (!distant) {
        oval(eyes, {side * .031F, .422F, .245F}, {.005F, .004F, .009F}, 5);
      }
    }
    if (!distant) {
      auto& light = surface(Joint::Head, {1, 1, .97F});
      for (float side : {-1.0F, 1.0F}) {
        oval(light, {side * .070F, .429F, .175F}, {.005F, .005F, .005F}, 5);
      }
    }
    for (float side : {-1.0F, 1.0F}) {
      auto& wing = surface(side < 0 ? Joint::LeftWing : Joint::RightWing, k_down);
      oval(wing, {.134F * side, 0, -.038F}, {.186F, .057F, .149F}, distant ? 6 : 10);
      int const feathers = distant ? 3 : 7;
      for (int j = 0; j < feathers; ++j) {
        float const t = static_cast<float>(j) / (feathers - 1);
        oval(wing,
             {side * (.248F - .166F * t), .006F, .033F - .17F * t},
             {.225F, .027F, distant ? .066F : .048F},
             distant ? 5 : 7,
             side * (16.6F + 64.1F * t));
      }
      auto& foot = surface(side < 0 ? Joint::LeftFoot : Joint::RightFoot, k_orange);
      constexpr std::array<Section, 3> leg{{{-.196F, .001F, .014F, .014F},
                                            {-.091F, -.033F, .018F, .018F},
                                            {.02F, 0, .022F, .022F}}};
      loft(foot, leg, 6);
      oval(foot, {0, -.196F, .047F}, {.05F, .016F, .08F}, distant ? 5 : 8);
      if (!distant) {
        for (int i = -1; i <= 1; ++i) {
          oval(foot, {i * .023F, -.197F, .066F}, {.012F, .011F, .066F}, 5, i * 22.0F);
        }
      }
    }
  }

  void gull(bool distant) {
    auto& body = surface(Joint::Body, k_down);
    oval(body, {0, 0, 0}, {.064F, .062F, .197F}, distant ? 5 : 10);
    oval(body, {0, .062F, .126F}, {.058F, .058F, .068F}, distant ? 5 : 8);
    oval(body, {0, .024F, -.172F}, {.078F, .014F, .102F}, distant ? 4 : 6, 0, 10);
    auto& bill = surface(Joint::Body, {.95F, .635F, .104F});
    oval(bill, {0, .052F, .208F}, {.016F, .018F, .05F}, distant ? 4 : 5, 0, 7);
    if (!distant) {
      auto& eyes = surface(Joint::Body, k_ink);
      for (float side : {-1.0F, 1.0F}) {
        oval(eyes, {side * .046F, .072F, .156F}, {.009F, .009F, .009F}, 5);
      }
    }
    for (float side : {-1.0F, 1.0F}) {
      Joint const joint = side < 0 ? Joint::LeftWing : Joint::RightWing;
      auto& wing = surface(joint, k_silver);
      oval(wing,
           {side * .164F, .04F, .018F},
           {.172F, .025F, .097F},
           distant ? 5 : 8,
           -side * 8.0F);
      oval(wing,
           {side * .349F, .049F, -.005F},
           {.177F, .02F, .071F},
           distant ? 5 : 8,
           side * 27.0F);
      auto& tips = surface(joint, k_ink);
      oval(tips,
           {.492F * side, .026F, -.061F},
           {.11F, .012F, .035F},
           distant ? 4 : 6,
           side * 33.0F);
    }
  }
};
} // namespace

auto build_waterbird_mesh(Waterbird species, bool distant) -> std::vector<BirdSurface> {
  Builder model;
  if (species == Waterbird::Goose) {
    model.goose(distant);
  } else {
    model.gull(distant);
  }
  return std::move(model.surfaces);
}

} // namespace Render::GL
