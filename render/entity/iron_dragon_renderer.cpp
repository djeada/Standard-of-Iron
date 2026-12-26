#include "render/entity/iron_dragon_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <vector>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/units/iron_dragon_geometry.h"
#include "render/entity/registry.h"
#include "render/equipment/sepulcher/palette.h"
#include "render/frame/local_lighting.h"
#include "render/frame/material_classification.h"
#include "render/geom/mesh.h"
#include "render/geom/props/prop_mesh_builder.h"

namespace Render::GL {
namespace {
using V = QVector3D;
using namespace Sepulcher;
namespace Dragon = Game::Units::IronDragonGeometry;

constexpr V k_cinder{1.0F, .29F, .038F};
constexpr V k_marrow{.42F, .085F, .09F};
constexpr V k_membrane{.24F, .055F, .09F};
constexpr V k_hinge{0,
                    Dragon::k_mouth_height - Dragon::k_flight_height + .29F,
                    Dragon::k_mouth_forward - .66F};
constexpr float k_wrist_x = 1.45F;
constexpr float k_wrist_y = .25F;

// Rigid surfaces are shared by all dragons. Keep one mesh per material on
// each joint so the wing, ribs and teeth cost no per-frame tessellation.
struct Surface {
  std::unique_ptr<Mesh> mesh;
  V colour;
  int material;
};

using Joint = std::vector<Surface>;

struct Section {
  float z;
  float y;
  float width;
  float height;
};

struct Sculpt {
  BackendPipelines::PropMeshVerts vertices;
  BackendPipelines::PropMeshIndices indices;

  void taper(V a, V b, float root, float tip = .003F) {
    BackendPipelines::append_prop_limb(vertices, indices, a, b, root, tip, 6);
  }

  void triangle(V a, V b, V c) {
    auto const normal = V::crossProduct(b - a, c - a).normalized();
    for (auto p : {a, b, c}) {
      indices.push_back(static_cast<std::uint16_t>(vertices.size()));
      vertices.emplace_back(p, normal);
    }
  }

  void sheet(V a, V b, V c) {
    triangle(a, b, c);
    triangle(a, c, b);
  }

  // Cross sections along +Z. Flat cheek planes catch the light even from
  // the battle camera, where the outline of the skull is only a few pixels.
  void loft(std::initializer_list<Section> sections) {
    constexpr std::array<float, 8> x{1, .77F, 0, -.77F, -1, -.72F, 0, .72F};
    constexpr std::array<float, 8> y{0, .70F, 1, .70F, 0, -.85F, -1, -.85F};
    auto point = [&](Section r, unsigned i) {
      return V{x[i] * r.width, r.y + y[i] * r.height, r.z};
    };
    auto const first = *sections.begin();
    auto const last = *(sections.end() - 1);
    for (unsigned i = 0; i < x.size(); ++i) {
      auto const j = (i + 1) % x.size();
      triangle({0, first.y, first.z}, point(first, j), point(first, i));
      triangle({0, last.y, last.z}, point(last, i), point(last, j));
      auto prev = first;
      for (auto r = sections.begin() + 1; r != sections.end(); ++r) {
        triangle(point(prev, i), point(prev, j), point(*r, j));
        triangle(point(prev, i), point(*r, j), point(*r, i));
        prev = *r;
      }
    }
  }

  void attach(Joint& joint, V colour, int material = k_material_metal) const {
    std::vector<Vertex> buffer;
    buffer.reserve(vertices.size());
    for (const auto& [p, n] : vertices) {
      buffer.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {}});
    }
    std::vector<unsigned> const faces(indices.begin(), indices.end());
    joint.push_back({std::make_unique<Mesh>(buffer, faces), colour, material});
  }
};

auto torso() -> Joint {
  Joint body;
  Sculpt iron, bone, heart, hide;
  hide.loft({{-.84F, 0, .16F, .15F},
             {-.55F, -.02F, .31F, .29F},
             {-.30F, -.01F, .27F, .26F},
             {.24F, .01F, .37F, .36F},
             {.54F, .08F, .27F, .28F},
             {.82F, .32F, .19F, .22F},
             {1.19F, .42F, .165F, .16F}});
  heart.loft({{-.35F, 0, .22F, .22F}, {.11F, 0, .39F, .38F}, {.45F, 0, .30F, .26F}});
  iron.loft({{.22F, .04F, .425F, .39F},
             {.40F, .07F, .46F, .42F},
             {.64F, .17F, .29F, .31F}});
  for (float s : {-1.F, 1.F}) {
    // The cage opens over a burning heart. The ends hook back under the keel.
    for (int i = 0; i < 5; ++i) {
      float const z = .21F - .145F * i;
      float const radius = .43F - .025F * i;
      V const elbow{s * radius, 0, z - .08F};
      bone.taper({s * .10F, radius * .85F, z}, elbow, .067F, .047F);
      bone.taper(elbow, {s * .085F, -.34F, z + .01F}, .053F, .022F);
    }
    bone.taper({s * .31F, .35F, .32F}, {s * .465F, .06F, .37F}, .031F, .022F);
    bone.taper({s * .465F, .06F, .37F}, {s * .29F, -.28F, .36F}, .023F, .015F);
    iron.taper({s * .26F, .21F, .35F}, {s * .59F, .52F, .09F}, .14F);
    for (float z : {.67F, .83F, .99F}) {
      float const y = .2F + .52F * (z - .6F);
      bone.taper({s * .04F, y + .235F, z}, {s * .205F, y, z}, .05F, .036F);
      bone.taper({s * .205F, y, z}, {s * .04F, y - .20F, z + .06F}, .036F, .022F);
    }
    // Tucked hind legs, forearms and recurved talons.
    for (float z : {-.5F, .39F}) {
      V const knee{s * .40F, -.32F, z - .22F};
      V const foot{s * .31F, -.61F, z - .07F};
      iron.taper({s * .19F, 0, z}, knee, z < 0 ? .19F : .13F, .1F);
      bone.taper(knee, foot, .088F, .054F);
      iron.taper(knee + (foot - knee) * .53F, foot, .11F, .085F);
      for (int i = -1; i <= 1; ++i) {
        V const knuckle = foot + V{.085F * i, -.071F, .11F};
        iron.taper(foot, knuckle, .069F, .046F);
        bone.taper(knuckle, knuckle + V{0, -.136F, -.055F}, .045F);
      }
    }
  }
  for (int i = 0; i < 10; ++i) {
    float const z = -.64F + .18F * i;
    float const y = .22F + .23F * (z + .54F);
    bone.taper({0, y - .06F, z}, {0, y + .16F, z - .145F}, .084F);
  }
  hide.attach(body, k_grave_leather_dark, k_material_leather);
  heart.attach(body, k_cinder);
  iron.attach(body, k_grave_iron);
  bone.attach(body, k_bone);
  return body;
}

auto skull() -> Joint {
  Joint head;
  Sculpt bone, iron, ember, sockets;
  bone.loft({{-.16F, .05F, .135F, .12F},
             {.01F, .095F, .254F, .215F},
             {.21F, .075F, .23F, .14F},
             {.43F, .046F, .126F, .078F},
             {.61F, .043F, .141F, .09F},
             {.71F, -.008F, .078F, .067F}});
  iron.taper({0, .25F, -.08F}, {0, .115F, .48F}, .093F, .017F);
  for (float s : {-1.F, 1.F}) {
    V const bend{s * .36F, .395F, -.23F};
    iron.taper({s * .14F, .15F, .05F}, bend, .123F, .079F);
    bone.taper(bend, {s * .40F, .60F, -.50F}, .083F);
    bone.taper({s * .16F, .015F, .14F}, {s * .45F, .064F, -.16F}, .091F);
    sockets.taper({s * .222F, .132F, .12F}, {s * .15F, .065F, .39F}, .097F, .024F);
    ember.taper({s * .30F, .148F, .138F}, {s * .20F, .071F, .327F}, .034F, .014F);
    iron.taper({s * .307F, .245F, -.063F}, {s * .157F, .10F, .355F}, .081F, .035F);
    sockets.taper({s * .101F, .086F, .59F}, {s * .08F, .038F, .70F}, .034F, .016F);
    for (int i = 0; i < 5; ++i) {
      float const z = .25F + .085F * i;
      float const x = s * (i == 0 ? .152F : .096F);
      bone.taper({x, .018F, z}, {x, i == 3 ? -.179F : -.116F, z - .036F}, .037F);
    }
  }
  bone.attach(head, k_bone);
  sockets.attach(head, k_grave_leather_dark);
  iron.attach(head, k_grave_iron);
  ember.attach(head, {1.F, .65F, .105F});
  return head;
}

auto jaw() -> Joint {
  Joint mandible;
  Sculpt bone, fire;
  bone.loft({{0, -.07F, .178F, .091F},
             {.30F, -.12F, .132F, .04F},
             {.59F, -.104F, .112F, .036F},
             {.68F, -.085F, .06F, .021F}});
  for (float s : {-1.F, 1.F}) {
    bone.taper({s * .088F, -.117F, .57F}, {s * .12F, .022F, .64F}, .034F);
  }
  fire.taper({0, -.04F, .12F}, {0, -.069F, .58F}, .115F, .059F);
  bone.attach(mandible, k_bone);
  fire.attach(mandible, k_cinder);
  return mandible;
}

auto arm(float s) -> Joint {
  Joint wing;
  Sculpt membrane, iron, bone;
  V const shoulder{s * .25F, .12F, .34F};
  V const hip{s * .17F, .06F, -.66F};
  V const elbow{s * .87F, .22F, .13F};
  V const wrist{s * k_wrist_x, k_wrist_y, .86F};
  V const spur{s * k_wrist_x, k_wrist_y, -1.42F};
  V const scallop{s * .92F, .11F, -.68F};
  membrane.sheet(shoulder, elbow, hip);
  membrane.sheet(elbow, hip, scallop);
  membrane.sheet(elbow, wrist, scallop);
  membrane.sheet(wrist, spur, scallop);
  iron.taper(shoulder, elbow, .14F, .093F);
  bone.taper(elbow, wrist, .09F, .067F);
  bone.taper(elbow, {s * .97F, .32F, -.19F}, .073F);
  iron.taper(wrist, {s * 1.39F, .40F, 1.17F}, .095F);
  bone.taper({s * 1.418F, .33F, 1.035F}, {s * 1.32F, .34F, 1.25F}, .065F);
  membrane.attach(wing, k_membrane, k_material_leather);
  iron.attach(wing, k_grave_iron);
  bone.attach(wing, k_bone);
  return wing;
}

auto fan(float s) -> Joint {
  Joint wing;
  Sculpt membrane, web, spars;
  // The innermost spar coincides with the wrist's axis of rotation. The
  // membrane stays sewn to the arm through the whole recovery stroke.
  V const wrist{s * k_wrist_x, k_wrist_y, .86F};
  std::array<V, 4> const tips{{{s * k_wrist_x, k_wrist_y, -1.42F},
                                {s * 2.26F, -.14F, -1.26F},
                                {s * 2.94F, -.23F, -.80F},
                                {s * 3.46F, -.21F, .035F}}};
  for (unsigned i = 0; i < tips.size(); ++i) {
    auto const a = tips[i];
    spars.taper(wrist, a, i == 3 ? .075F : .046F, .009F);
    if (i == 0) {
      continue;
    }
    auto const b = tips[i - 1];
    V const middle = (a + b) * .5F;
    V const billow = wrist * .59F + middle * .41F + V{0, .13F, 0};
    V const notch = middle * .80F + wrist * .20F;
    V const tear = notch * .71F + b * .29F;
    V const split = tear * .78F + wrist * .22F;
    web.sheet(wrist, a, billow);
    web.sheet(wrist, billow, b);
    membrane.sheet(billow, a, notch);
    membrane.sheet(billow, notch, split);
    membrane.sheet(billow, split, tear);
    membrane.sheet(billow, tear, b);
  }
  membrane.attach(wing, k_membrane, k_material_leather);
  web.attach(wing, k_marrow, k_material_leather);
  spars.attach(wing, k_bone);
  return wing;
}

constexpr float k_segment = .615F;

auto tail_segment(int index) -> Joint {
  Joint segment;
  Sculpt iron, bone;
  float const radius = .177F - index * .043F;
  iron.taper({0, 0, .045F}, {0, 0, -k_segment - .04F}, radius, radius - .035F);
  bone.taper({0, 0, 0}, {0, 0, -.085F}, radius + .018F, radius + .003F);
  for (float z : {-.13F, -.38F}) {
    bone.taper({0, radius * .65F, z}, {0, radius * 2.08F, z - .19F}, .44F * radius);
  }
  if (index == 2) {
    for (float s : {-1.F, 1.F}) {
      V const barb{s * .205F, 0, -.48F};
      iron.sheet({0, 0, -.40F}, barb, {0, 0, -.99F});
      bone.taper(barb, {0, 0, -.99F}, .05F);
    }
  }
  iron.attach(segment, k_grave_iron);
  bone.attach(segment, k_bone);
  return segment;
}

auto fire() -> Joint {
  Joint flare;
  Sculpt core, tongue, sparks;
  core.loft({{0, 0, .052F, .056F},
             {.31F, 0, .116F, .12F},
             {.55F, .025F, .143F, .137F},
             {.81F, -.015F, .069F, .07F},
             {1.08F, .021F, .006F, .01F}});
  for (int i = 0; i < 7; ++i) {
    float const angle = i * .898F;
    V const ray{std::cos(angle), std::sin(angle), 0};
    V const tip = ray * .16F + V{0, 0, .61F};
    tongue.taper({0, 0, .19F}, tip, .047F, .066F);
    tongue.taper(tip, ray * .14F + V{0, .07F, .86F + .29F * (i % 3)}, .069F);
    sparks.taper(ray * .27F + V{0, 0, .67F}, ray * .30F + V{0, .02F, .81F}, .018F);
  }
  core.attach(flare, {1.F, .87F, .34F});
  tongue.attach(flare, {1.F, .315F, .024F});
  sparks.attach(flare, {1.F, .73F, .095F});
  return flare;
}

struct DragonModel {
  Joint body = torso();
  Joint head = skull();
  Joint mandible = jaw();
  Joint flare = fire();
  std::array<Joint, 2> arms{arm(-1), arm(1)};
  std::array<Joint, 2> fingers{fan(-1), fan(1)};
  std::array<Joint, 3> tail{tail_segment(0), tail_segment(1), tail_segment(2)};
};

auto smooth(float start, float end, float phase) -> float {
  float const u = std::clamp((phase - start) / (end - start), 0.F, 1.F);
  return u * u * (3.F - 2.F * u);
}

void submit_dragon(const DrawContext& ctx, ISubmitter& out) {
  using namespace Engine::Core;
  if (ctx.entity == nullptr || ctx.entity->registry() == nullptr) {
    return;
  }
  static const DragonModel dragon;
  auto const& registry = *ctx.entity->registry();
  auto const id = ctx.entity->get_id();
  auto const* pose = registry.try_get<CreaturePresentationComponent>(id);
  auto const* motion = registry.try_get<MotionPresentationComponent>(id);
  float const speed = motion != nullptr ? std::clamp(motion->speed / 4.F, 0.F, 1.F) : 0;
  float const fall = pose && pose->is_dead ? 1.F
                     : pose && pose->is_dying ? pose->death_progress
                                              : 0.F;
  float const sink = pose ? pose->death_sink_progress : 0.F;
  float phase = 0.F;
  if (pose && pose->snapshot_valid) {
    phase = pose->authored_action_running ? pose->authored_action_phase : 0.F;
  } else if (auto const* action = registry.try_get<RpgCommanderActionComponent>(id);
             action && action->action_running) {
    phase = action->normalized_action_time;
  }

  // Rear back, then hold the jaws on the missile origin through release.
  float const charge = smooth(.04F, .38F, phase) *
                       (1.F - smooth(.54F, .88F, phase)) * (1.F - fall);
  float const burst = smooth(.34F, .46F, phase) * (1.F - smooth(.51F, .69F, phase));
  float const rear = charge * (1.F - smooth(.28F, .45F, phase));
  float const idle = (1.F - charge) * (1.F - fall);
  float const time = ctx.animation_time + .391F * (id % 101U);
  float const beat = time * 5.34F;
  float const glide = speed * smooth(-.3F, .6F, std::sin(time * 1.46F));
  float const amplitude = (1.F - .85F * glide) * (1.F - fall);
  float const heave = -.133F * std::sin(beat - .74F) * amplitude;
  auto draw = [&](const Joint& part, const QMatrix4x4& frame) {
    for (const auto& layer : part) {
      out.mesh(layer.mesh.get(),
               frame,
               layer.colour,
               nullptr,
               ctx.alpha_multiplier,
               layer.material);
    }
  };

  auto body = ctx.model;
  body.translate(0,
                 Dragon::k_flight_height + heave * idle -
                     (Dragon::k_flight_height - .37F) * fall * fall - sink * 1.4F,
                 0);
  body.rotate((2.8F * std::cos(beat) + 6.F * speed) * idle - 9.F * rear, 1, 0, 0);
  body.rotate(5.F * std::sin(1.46F * time) * speed * idle + 63.F * fall, 0, 0, 1);
  draw(dragon.body, body);

  for (unsigned i = 0; i < 2; ++i) {
    float const s = i == 0 ? -1.F : 1.F;
    float const stroke = 14.F + 31.F * amplitude * std::sin(beat) + 22.F * fall;
    float const flex = -17.F - amplitude * 25.F * std::cos(beat) - 72.F * fall;
    auto wing = body;
    wing.translate(s * .25F, .12F, 0);
    wing.rotate(s * stroke, 0, 0, 1);
    wing.translate(-s * .25F, -.12F, 0);
    draw(dragon.arms[i], wing);
    wing.translate(s * k_wrist_x, k_wrist_y, 0);
    wing.rotate(s * flex, 0, 0, 1);
    wing.translate(-s * k_wrist_x, -k_wrist_y, 0);
    draw(dragon.fingers[i], wing);
  }

  auto tail = body;
  tail.translate(0, 0, -.75F);
  for (unsigned i = 0; i < dragon.tail.size(); ++i) {
    float const wave = time * 2.2F - i * .82F;
    tail.rotate(14.F * std::sin(wave) * (1.F - fall), 0, 1, 0);
    tail.rotate((7.F * std::cos(wave) - 5.F) * (1.F - fall), 1, 0, 0);
    draw(dragon.tail[i], tail);
    tail.translate(0, 0, -k_segment);
  }

  auto head = body;
  head.translate(k_hinge);
  head.rotate(9.F * std::sin(time * 1.61F) * idle, 0, 1, 0);
  head.rotate(9.F + 6.F * burst - 15.F * rear + 3.F * std::sin(beat) * idle, 1, 0, 0);
  draw(dragon.head, head);
  auto lower = head;
  lower.rotate(1.8F + 25.F * charge + 1.3F * std::sin(time * 2.F), 1, 0, 0);
  draw(dragon.mandible, lower);

  if (charge > 0) {
    float const flicker = 1.F + .09F * std::sin(time * 43.F);
    out.local_light(
        {head.map(V{0, -.11F, .57F}), k_cinder, 2.F, charge * 2.F * flicker});
    auto flame = head;
    flame.rotate(15.F, 1, 0, 0);
    flame.translate(0, -.055F, .18F);
    flame.rotate(time * 255.F, 0, 0, 1);
    flame.scale(charge, charge, (.31F + .76F * burst) * flicker);
    draw(dragon.flare, flame);
  }
}

} // namespace

void register_iron_dragon_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer("troops/iron_sepulcher/iron_dragon", submit_dragon);
  registry.register_renderer("iron_dragon", submit_dragon);
}

} // namespace Render::GL
