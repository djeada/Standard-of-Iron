#include "render/entity/settlement_birds.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/ambient_people.h"
#include "render/entity/ambient_visibility.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/home_activity.h"
#include "render/frame/draw_context.h"
#include "render/geom/props/waterbird_mesh.h"

namespace Render::GL {
namespace {
constexpr float k_degrees = 180.0F / std::numbers::pi_v<float>;
using Pose = std::array<QMatrix4x4, static_cast<unsigned>(BirdJoint::Count)>;

struct Surface {
  unsigned joint;
  QVector3D colour;
  std::unique_ptr<Mesh> mesh;
};
using Model = std::vector<Surface>;

auto create(Waterbird species, bool distant) -> Model {
  Model model;
  for (auto const& part : build_waterbird_mesh(species, distant)) {
    model.push_back({static_cast<unsigned>(part.joint),
                     part.colour,
                     std::make_unique<Mesh>(part.vertices, part.indices)});
  }
  return model;
}

auto model_for(Waterbird species, bool distant) -> const Model& {
  if (species == Waterbird::Gull) {
    static const std::array flock{create(Waterbird::Gull, false),
                                  create(Waterbird::Gull, true)};
    return flock[distant ? 1 : 0];
  }
  static const std::array flock{create(Waterbird::Goose, false),
                                create(Waterbird::Goose, true)};
  return flock[distant ? 1 : 0];
}

void draw(ISubmitter& out, const Model& model, const Pose& pose, float visibility) {
  for (auto const& part : model) {
    out.mesh(part.mesh.get(), pose[part.joint], part.colour, nullptr, visibility);
  }
}

auto gull_pose(QMatrix4x4 body, float time) -> Pose {
  Pose pose{};
  pose[static_cast<unsigned>(BirdJoint::Body)] = body;
  // Alternate a short flurry of wing beats with a long gliding turn.
  float const lift = std::max(0.0F, std::cos(1.43F * time));
  float const beat = 7.0F + 33.0F * lift * lift * std::sin(12.81F * time);
  for (int side : {-1, 1}) {
    auto wing = body;
    wing.rotate(side * beat, 0, 0, 1);
    pose[static_cast<unsigned>(side < 0 ? BirdJoint::LeftWing : BirdJoint::RightWing)] =
        wing;
  }
  return pose;
}

auto goose_pose(const QMatrix4x4& root, float time, float speed) -> Pose {
  Pose pose{};
  float const step = std::sin(time * 9.7F);
  float const stretch = std::max(0.0F, 1.0F - 6.0F * (1.0F - std::sin(time * .67F)));
  float const peck = std::max(0.0F, 1.0F - 5.0F * (1.0F - std::cos(time * 1.35F)));
  auto body = root;
  body.translate(0, .27F + .013F * std::abs(step) * speed, 0);
  body.rotate(13.0F * peck, 1, 0, 0);
  body.rotate(step * 3.4F * speed, 0, 0, 1);
  pose[static_cast<unsigned>(BirdJoint::Body)] = body;
  auto head = body;
  head.translate(0, .053F, .141F);
  head.rotate(17 * std::sin(time * 1.57F), 0, 1, 0);
  head.rotate(14.0F + 4.0F * step + 59.0F * peck, 1, 0, 0);
  pose[static_cast<unsigned>(BirdJoint::Head)] = head;
  head.translate(0, .38F, .16F);
  head.rotate(2.0F + stretch * 20.0F, 1, 0, 0);
  pose[static_cast<unsigned>(BirdJoint::Bill)] = head;
  for (int s : {-1, 1}) {
    auto foot = root;
    foot.translate(.069F * s,
                   .212F + .056F * speed * std::max(0.0F, s * step),
                   .069F * s * std::cos(time * 9.7F) * speed);
    pose[static_cast<unsigned>(s < 0 ? BirdJoint::LeftFoot : BirdJoint::RightFoot)] =
        foot;
    auto wing = body;
    wing.translate(.099F * s, .066F, .059F);
    wing.rotate(s * 74.0F * (1 - stretch), 0, 1, 0);
    wing.rotate(
        s * (-27.0F + stretch * (37.0F + 33.0F * std::sin(11.0F * time))), 0, 0, 1);
    pose[static_cast<unsigned>(s < 0 ? BirdJoint::LeftWing : BirdJoint::RightWing)] =
        wing;
  }
  return pose;
}

} // namespace

void submit_settlement_birds(const DrawContext& ctx,
                             ISubmitter& out,
                             BirdHabitat habitat,
                             std::uint32_t seed) {
  bool const quay = habitat == BirdHabitat::Quay;
  float const far = quay ? 54.0F : 30.0F;
  if (ctx.template_prewarm || ctx.submission_visibility == nullptr ||
      ctx.distance_sq >= far * far || !ctx.home_activity ||
      !ctx.home_activity->actors_allowed) {
    return;
  }
  // One circling pair for a stretch of waterfront, even in a dense harbour.
  auto const hash = ambient_hash(seed);
  if (quay && hash % 5U != 0U)
    return;
  auto const& visibility = *ctx.submission_visibility;
  QVector3D const origin = ctx.model.column(3).toVector3D();
  auto const* fog = visibility.snapshot();
  if (ctx.submission_fog_mode != SubmissionFogMode::Ignore && fog != nullptr &&
      fog->initialized && !fog->is_visible_world(origin.x(), origin.z()))
    return;
  float const scale = ctx.model.column(0).toVector3D().length();
  if (scale < 0.001F)
    return;
  float const pixels =
      ctx.screen_metrics.projected_radius_px_from_distance_sq(ctx.distance_sq, scale);
  float const coverage = ambient_visibility(ctx.distance_sq, far, pixels, 6.0F);
  if (coverage <= 0.0F)
    return;
  bool const distant = pixels < 0 ? ctx.distance_sq > 13 * 13 : pixels < 56;
  float const clock = ctx.animation_time + .001F * static_cast<float>(hash & 0xffffU);
  // Positions follow the lot. Body sizes stay in world units so that
  // a change in building scale cannot turn a bird into a person-sized prop.
  for (int j = 0; j < 2; ++j) {
    float const t = clock + j * 2.83F;
    QMatrix4x4 model = ctx.model;
    if (quay) {
      float const a = t * (.77F + .1F * j);
      float const r = 3.0F + 1.24F * j;
      model.translate(r * std::cos(a),
                      3.20F + .42F * j + .33F * std::sin(t * 1.38F),
                      1.53F + r * std::sin(a));
      model.rotate(-a * k_degrees, 0, 1, 0);
      model.rotate(-9.0F * std::cos(t * 1.38F), 1, 0, 0);
      model.rotate(14.0F + 5.0F * std::cos(t * .65F), 0, 0, 1);
      model.scale(.88F / scale);
    } else {
      // A short foraging circuit just outside the front of the stalls.
      // Keep separate territories so even a pair stopping to feed cannot overlap.
      float const a = .87F * t;
      float const x = (j == 0 ? -.64F : .64F) + .36F * std::sin(a);
      float const z = 1.68F + .145F * std::cos(a);
      model.translate(x, 0, z);
      auto foot = model.column(3);
      foot.setY(doorstep_ground_height(
          ctx.world_view.terrain(), foot.toVector3D(), origin.y(), z - 1.30F));
      model.setColumn(3, foot);
      model.rotate(
          k_degrees * std::atan2(.36F * std::cos(a), -.145F * std::sin(a)), 0, 1, 0);
      model.scale((j == 0 ? .71F : .64F) / scale);
    }
    auto const center = model.map(QVector3D(0, quay ? 0 : .32F, 0));
    if (!visibility.accepts_sphere(
            center, quay ? .60F : .48F, ctx.submission_fog_mode, FogExtent::Anchor))
      continue;
    if (quay) {
      draw(out, model_for(Waterbird::Gull, distant), gull_pose(model, t), coverage);
    } else {
      draw(out,
           model_for(Waterbird::Goose, distant),
           goose_pose(model, t, .40F + .60F * std::abs(std::cos(.87F * t))),
           coverage);
    }
  }
}

} // namespace Render::GL
