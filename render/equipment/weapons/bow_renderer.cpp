#include "render/equipment/weapons/bow_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "animation/attack_pose_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/oriented_archetype_utils.h"
#include "render/equipment/primitive_archetype_utils.h"
#include "render/equipment/weapons/arrow_archetype_utils.h"
#include "render/frame/draw_context.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"
#include "render/math/math_utils.h"

namespace Render::GL {

namespace {
constexpr QVector3D k_dark_bow_color(0.22F, 0.145F, 0.085F);
constexpr float k_bow_length_scale = 1.05F;
constexpr float k_bow_thickness_scale = 0.44F;
constexpr float k_bow_depth_scale = 1.0F;
constexpr float k_bow_curve_boost = 1.0F;
constexpr float k_bow_grip_side_offset = 0.0F;
constexpr float k_bow_brace_scale = 0.6F;
constexpr float k_bow_brace_min = 0.10F;
constexpr float k_bow_brace_max = 0.20F;
constexpr float k_nocked_arrow_length = 0.78F;
constexpr float k_nocked_arrow_shaft_radius = 0.0065F;
constexpr float k_nocked_arrow_head_radius = 0.018F;
constexpr float k_nocked_arrow_head_length = 0.090F;
constexpr float k_nocked_arrow_fletching_radius = 0.019F;
constexpr float k_nocked_arrow_fletching_length = 0.055F;

enum BowPaletteSlot : std::uint8_t {
  k_bow_body_slot = 0U,
  k_bow_string_slot = 1U,
  k_bow_arrow_shaft_role = 2U,
  k_bow_arrow_head_role = 3U,
  k_bow_arrow_fletching_role = 4U,
};

struct BowResolvedGeometry {
  float rod_radius{0.0F};
  float string_radius{0.0F};
  float depth{0.0F};
  float half_height{0.0F};
  float curve_factor{0.0F};
  float string_setback{0.0F};
};

struct BowPlane {
  QVector3D top_end;
  QVector3D bot_end;
  QVector3D control;
  QVector3D string_center;
};

auto resolve_bow_geometry(const BowRenderConfig& config) -> BowResolvedGeometry {
  BowResolvedGeometry geometry;
  geometry.rod_radius = config.bow_rod_radius * k_bow_thickness_scale;
  geometry.string_radius = config.string_radius * k_bow_thickness_scale;
  geometry.depth = config.bow_depth * k_bow_depth_scale;
  geometry.half_height = (config.bow_top_y - config.bow_bot_y) * 0.5F *
                         config.bow_height_scale * k_bow_length_scale;
  geometry.curve_factor = config.bow_curve_factor * k_bow_curve_boost;
  geometry.string_setback =
      std::clamp(geometry.depth * geometry.curve_factor * k_bow_brace_scale,
                 k_bow_brace_min,
                 k_bow_brace_max);
  return geometry;
}

auto resolve_bow_plane(const BowRenderConfig& config,
                       const BowResolvedGeometry& geometry) -> BowPlane {
  float const plane_x = config.bow_x + k_bow_grip_side_offset;
  float const grip_z = config.bow_forward_offset;
  float const brace = geometry.string_setback;

  BowPlane plane;
  plane.top_end = QVector3D(plane_x, geometry.half_height, grip_z - brace);
  plane.bot_end = QVector3D(plane_x, -geometry.half_height, grip_z - brace);

  plane.control = QVector3D(plane_x, 0.0F, grip_z + brace);
  plane.string_center = QVector3D(plane_x, 0.0F, grip_z - brace);
  return plane;
}

// What of a bow's settings its shape depends on.
auto bow_pattern(const BowRenderConfig& config, const BowResolvedGeometry& geometry) {
  return std::tuple(geometry.rod_radius,
                    geometry.string_radius,
                    geometry.half_height,
                    geometry.string_setback,
                    geometry.curve_factor,
                    config.bow_x,
                    config.bow_forward_offset);
}

// Two limbs of horn and sinew that thin towards the tips. The more a bow is
// curved, the further its limbs belly out and its ears turn away from the
// archer.
void forge_limbs(WeaponForge& forge,
                 const BowPlane& plane,
                 const BowResolvedGeometry& geometry) {
  constexpr int k_string_step = 8;
  constexpr float k_ear_end = 1.03F;
  constexpr float k_pi = std::numbers::pi_v<float>;
  float const brace = geometry.string_setback;
  float const spring = std::max(0.0F, geometry.curve_factor - 0.8F);
  std::vector<ForgeCut> cuts;
  for (int i = -k_string_step - 1; i <= k_string_step + 1; ++i) {
    // One at the ends of the string; the ears reach past it.
    float const t =
        std::clamp(static_cast<float>(i) / k_string_step, -k_ear_end, k_ear_end);
    float const out = std::min(1.0F, std::abs(t));
    float const belly = 0.36F * spring * std::pow(std::sin(k_pi * out), 2.0F);
    float const ear = (1.6F + 6.0F * spring) * (std::abs(t) - out);
    float const thin = 1.0F - 0.44F * out;
    cuts.push_back({{plane.top_end.x(),
                     geometry.half_height * t,
                     plane.top_end.z() + brace * (1.0F - out * out + belly + ear)},
                    geometry.rod_radius * 1.14F * thin,
                    geometry.rod_radius * 1.32F * thin});
  }
  forge.draw_out(k_bow_body_slot, ForgeStock::Round, cuts);
}

auto forged_bow_body(const BowRenderConfig& config) -> const ForgedWeapon& {
  auto const geometry = resolve_bow_geometry(config);
  return forged_once(bow_pattern(config, geometry), [&](const auto&) {
    BowPlane const plane = resolve_bow_plane(config, geometry);
    WeaponForge forge{{1.0F, 0.0F, 0.0F}};
    forge_limbs(forge, plane, geometry);
    // A wrapped grip with a lip above and below the hand.
    QVector3D const grip(plane.top_end.x(), 0.0F, config.bow_forward_offset);
    float const r = geometry.rod_radius;
    auto const wrap = [&](float y, float thick) {
      return ForgeCut{grip + QVector3D(0.0F, y, 0.0F), r * thick, r * thick};
    };
    forge.draw_out(k_bow_body_slot,
                   ForgeStock::Round,
                   {wrap(-0.082F, 1.30F),
                    wrap(-0.074F, 1.64F),
                    wrap(-0.060F, 1.42F),
                    wrap(0.060F, 1.42F),
                    wrap(0.074F, 1.64F),
                    wrap(0.082F, 1.30F)});
    return std::move(forge).finish("bow_" + std::to_string(geometry.half_height) + "_" +
                                   std::to_string(geometry.curve_factor) + "_" +
                                   std::to_string(geometry.string_setback));
  });
}

auto forged_bow_string(const BowRenderConfig& config) -> const ForgedWeapon& {
  auto const geometry = resolve_bow_geometry(config);
  return forged_once(bow_pattern(config, geometry), [&](const auto&) {
    BowPlane const plane = resolve_bow_plane(config, geometry);
    float const r = geometry.string_radius;
    WeaponForge forge{{1.0F, 0.0F, 0.0F}};
    forge.draw_out(k_bow_string_slot,
                   ForgeStock::Round,
                   {{plane.bot_end, r, r},
                    {plane.string_center + QVector3D(0, Animation::k_bow_arrow_rest, 0),
                     r * 1.15F,
                     r * 1.15F},
                    {plane.top_end, r, r}});
    return std::move(forge).finish("bow_string_" +
                                   std::to_string(geometry.half_height) + "_" +
                                   std::to_string(geometry.string_setback));
  });
}

auto nocked_arrow_archetype(const BowRenderConfig& config) -> const RenderArchetype& {
  auto const geometry = resolve_bow_geometry(config);
  using Pattern = std::tuple<float, float, float>;
  Pattern const pattern(
      geometry.string_setback, config.bow_x, config.bow_forward_offset);
  static std::deque<std::pair<Pattern, RenderArchetype>> cache;
  for (const auto& [known, archetype] : cache) {
    if (known == pattern) {
      return archetype;
    }
  }

  QVector3D const nock =
      resolve_bow_plane(config, geometry).string_center +
      QVector3D(Animation::k_bow_arrow_side, Animation::k_bow_arrow_rest, 0.0F);
  QVector3D const along(0.0F, 0.0F, 1.0F);
  auto const part = [&](float from, float to, float radius) {
    auto model = oriented_segment_transform(
        QMatrix4x4{}, nock + along * from, along * (to - from));
    model.scale(radius, 1.0F, radius);
    return model;
  };
  constexpr float k_head_root = k_nocked_arrow_length - k_nocked_arrow_head_length;
  RenderArchetypeBuilder builder{"bow_nocked_arrow_" +
                                 std::to_string(geometry.string_setback)};
  add_generated_equipment_primitive(builder,
                                    generated_cylinder(nock,
                                                       nock + along * k_head_root,
                                                       k_nocked_arrow_shaft_radius,
                                                       k_arrow_shaft_slot,
                                                       1.0F,
                                                       config.material_id));
  builder.add_palette_mesh(
      arrow_point_mesh(),
      part(k_head_root, k_nocked_arrow_length, k_nocked_arrow_head_radius),
      k_arrow_head_slot,
      nullptr,
      1.0F,
      config.material_id);
  builder.add_palette_mesh(
      arrow_feathers_mesh(),
      part(0.0F, k_nocked_arrow_fletching_length, k_nocked_arrow_fletching_radius),
      k_arrow_fletching_slot,
      nullptr,
      1.0F,
      config.material_id);
  return cache.emplace_back(pattern, std::move(builder).build()).second;
}

auto resting_axis(QVector3D right) -> QVector3D {
  right.setY(0.0F);
  return right.lengthSquared() < 1e-6F ? QVector3D(1, 0, 0) : right.normalized();
}

auto bow_body_transform(const QMatrix4x4& parent,
                        const QVector3D& grip,
                        const QVector3D& outward,
                        const QVector3D& bow_up,
                        const QVector3D& bow_forward) -> QMatrix4x4 {
  QMatrix4x4 local;
  local.setColumn(0, QVector4D(outward, 0.0F));
  local.setColumn(1, QVector4D(bow_up, 0.0F));
  local.setColumn(2, QVector4D(bow_forward, 0.0F));
  local.setColumn(3, QVector4D(grip, 1.0F));
  return parent * local;
}
} // namespace

auto forged_bow(const BowRenderConfig& config) -> std::array<const ForgedWeapon*, 2> {
  return {&forged_bow_body(config), &forged_bow_string(config)};
}

BowRenderer::BowRenderer(BowRenderConfig config)
    : m_base(config) {
}

void BowRenderer::render(const DrawContext& ctx,
                         const BodyFrames& frames,
                         const HumanoidPalette& palette,
                         const HumanoidAnimationContext& anim,
                         EquipmentBatch& batch) {
  submit(m_base, ctx, frames, palette, anim, batch);
}

void BowRenderer::submit(const BowRenderConfig& m_config,
                         const DrawContext& ctx,
                         const BodyFrames& frames,
                         const HumanoidPalette& palette,
                         const HumanoidAnimationContext& anim,
                         EquipmentBatch& batch) {
  auto const socket = Render::Humanoid::socket_attachment_frame(
      frames.hand_r, Render::Humanoid::HumanoidSocket::GripR);
  auto const geometry = resolve_bow_geometry(m_config);
  auto const plane = resolve_bow_plane(m_config, geometry);
  bool const shooting = anim.inputs.is_attacking && !anim.inputs.is_melee;
  float const phase = anim.inputs.has_authored_action_phase
                          ? anim.inputs.authored_action_phase
                          : anim.attack_phase;
  float const hold = hold_transition_amount(anim.inputs);
  // A held bow starts tipped down, then levels out as it reaches the cheek.
  auto const outward =
      shooting ? socket.right.normalized() : resting_axis(socket.right);
  auto up = shooting ? socket.up.normalized() : QVector3D(0, 1, 0);
  if (hold > 0.0F && !anim.inputs.is_mounted) {
    auto const pose = Animation::resolve_humanoid_bow_draw_pose(
        {.draw_phase = shooting ? phase : 0.0F});
    auto const& axis = pose.bow_up;
    up = (up * (1.0F - hold) + QVector3D(axis.x, axis.y, axis.z) * hold).normalized();
  }
  auto const forward = QVector3D::crossProduct(outward, up).normalized();
  auto const bow = bow_body_transform(ctx.model, socket.origin, outward, up, forward);

  // The direct renderer and the skinned mesh use the same release marker.
  // Never connect a third segment to the wrist during follow-through.
  float depth = shooting ? Animation::bow_nock_depth(phase) : 0.0F;
  if (!shooting && hold > 0.0F) {
    auto const hook = frames.hand_l.origin +
                      frames.hand_l.right * Animation::k_string_hook.x +
                      frames.hand_l.forward * Animation::k_string_hook.z;
    float const reach = QVector3D::dotProduct(socket.origin - hook, forward);
    depth =
        std::lerp(geometry.string_setback,
                  std::clamp(reach,
                             geometry.string_setback,
                             Animation::bow_nock_depth(Animation::k_bow_anchor_phase)),
                  hold);
  }
  bool const nocked = depth > 0.0F;
  float const draw = std::max(0.0F, depth - geometry.string_setback);
  float const tip_sweep = 0.30F * draw;
  float const tip_drop = 0.41F * draw * draw;
  auto const rest =
      QVector3D(Animation::k_bow_arrow_side, Animation::k_bow_arrow_rest, 0.0F);
  auto const nock =
      plane.string_center + (nocked ? rest : QVector3D{}) - QVector3D(0, 0, draw);

  if (m_config.draw_body) {
    auto limbs = bow;
    limbs.translate(0.0F, 0.0F, m_config.bow_forward_offset);
    limbs.scale(1.0F,
                1.0F - tip_drop / std::max(0.1F, geometry.half_height),
                1.0F + tip_sweep / geometry.string_setback);
    limbs.translate(0.0F, 0.0F, -m_config.bow_forward_offset);
    std::array<QVector3D, 1> const colors{k_dark_bow_color};
    append_equipment_archetype(
        batch, forged_bow_body(m_config).archetype, limbs, colors);
  }
  if (m_config.draw_string) {
    auto const top = plane.top_end - QVector3D(0, tip_drop, tip_sweep);
    auto const bottom = plane.bot_end + QVector3D(0, tip_drop, -tip_sweep);
    auto const& string = single_cylinder_archetype(
        geometry.string_radius, m_config.material_id, "bow_string");
    std::array<QVector3D, 1> const colors{m_config.string_color};
    append_equipment_archetype(
        batch,
        string,
        oriented_segment_transform(bow, top, nock - top, {1, 0, 0}),
        colors);
    append_equipment_archetype(
        batch,
        string,
        oriented_segment_transform(bow, nock, bottom - nock, {1, 0, 0}),
        colors);
  }
  if (m_config.arrow_visibility != ArrowVisibility::Hidden &&
      (nocked || (!shooting &&
                  m_config.arrow_visibility == ArrowVisibility::IdleAndAttackCycle))) {
    auto arrow = bow;
    arrow.translate(0.0F, 0.0F, -draw);
    std::array<QVector3D, 3> const colors{
        palette.wood, m_config.metal_color, m_config.fletching_color};
    append_equipment_archetype(batch, nocked_arrow_archetype(m_config), arrow, colors);
  }
}

auto bow_fill_role_colors(const HumanoidPalette& palette,
                          QVector3D* out,
                          std::size_t max) -> std::uint32_t {
  if (max < k_bow_role_count) {
    return 0;
  }
  constexpr BowRenderConfig cfg{};
  out[k_bow_body_slot] = k_dark_bow_color;
  out[k_bow_string_slot] = cfg.string_color;
  out[k_bow_arrow_shaft_role] = palette.wood;
  out[k_bow_arrow_head_role] = cfg.metal_color;
  out[k_bow_arrow_fletching_role] = cfg.fletching_color;
  return k_bow_role_count;
}

auto bow_make_static_attachments(const BowRenderConfig& config,
                                 std::uint8_t base_role_byte)
    -> std::array<Render::Creature::StaticAttachmentSpec, 3> {
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandR;
  QMatrix4x4 const bind_bone =
      Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)];
  auto const bind_grip = Render::Humanoid::socket_attachment_frame(
      Render::Humanoid::humanoid_bind_body_frames().hand_r,
      Render::Humanoid::HumanoidSocket::GripR);
  QMatrix4x4 bind_socket;
  bind_socket.setColumn(0, QVector4D(bind_grip.right, 0.0F));
  bind_socket.setColumn(1, QVector4D(bind_grip.up, 0.0F));
  bind_socket.setColumn(2, QVector4D(bind_grip.forward, 0.0F));
  bind_socket.setColumn(3, QVector4D(bind_grip.origin, 1.0F));
  bool bind_socket_invertible = false;
  QMatrix4x4 const bind_socket_inverse = bind_socket.inverted(&bind_socket_invertible);
  QVector3D const grip = bind_socket.column(3).toVector3D();
  auto const outward = resting_axis(bind_grip.right);
  QMatrix4x4 const unit_pose = bow_body_transform(QMatrix4x4{},
                                                  grip,
                                                  outward,
                                                  QVector3D(0.0F, 1.0F, 0.0F),
                                                  QVector3D(0.0F, 0.0F, 1.0F));
  QMatrix4x4 const mesh_from_socket =
      bind_socket_invertible ? bind_socket_inverse * unit_pose : unit_pose;

  auto body_spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &forged_bow_body(config).archetype,
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = mesh_from_socket,
  });
  using Part = Render::Creature::BowAttachment::Part;
  auto const geometry = resolve_bow_geometry(config);
  body_spec.grip = Render::Creature::AttachmentGrip::Bow;
  body_spec.bow = {Part::Limbs, geometry.string_setback, geometry.half_height};
  body_spec.palette_role_remap[k_bow_body_slot] = base_role_byte;

  auto string_spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &forged_bow_string(config).archetype,
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = mesh_from_socket,
  });
  string_spec.grip = Render::Creature::AttachmentGrip::Bow;
  string_spec.bow = {Part::String, geometry.string_setback, geometry.half_height};
  string_spec.palette_role_remap[k_bow_string_slot] =
      static_cast<std::uint8_t>(base_role_byte + 1U);

  auto arrow_spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &nocked_arrow_archetype(config),
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = mesh_from_socket,
  });
  arrow_spec.grip = Render::Creature::AttachmentGrip::None;
  arrow_spec.bow = {Part::Arrow, geometry.string_setback, geometry.half_height};
  arrow_spec.palette_role_remap[k_arrow_shaft_slot] =

      static_cast<std::uint8_t>(base_role_byte + k_bow_arrow_shaft_role);
  arrow_spec.palette_role_remap[k_arrow_head_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_bow_arrow_head_role);
  arrow_spec.palette_role_remap[k_arrow_fletching_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_bow_arrow_fletching_role);

  return {body_spec, string_spec, arrow_spec};
}

} // namespace Render::GL
