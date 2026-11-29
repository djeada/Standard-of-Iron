#include "render/entity/skirmisher_renderer.h"

#include <QQuaternion>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "animation/clip_manifest.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/humanoid/schema/humanoid_proportion_profiles.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/equipment/armor/allied_garments.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/weapons/shield_anchor.h"
#include "render/equipment/weapons/shield_renderer.h"
#include "render/geom/garment_shell.h"

namespace Render::GL {
namespace {
using Render::Humanoid::HumanoidBone;
constexpr std::uint8_t k_gear_roles = 9U;
constexpr std::uint8_t k_shield_roles = 17U;
constexpr std::uint8_t k_tunic_roles = 23U;
constexpr std::uint8_t k_slinger_tunic_roles = 17U;
constexpr std::uint8_t k_slinger_goatskin_roles =
    k_slinger_tunic_roles + static_cast<std::uint8_t>(k_allied_tunic_role_count);
enum GearColor : std::uint8_t {
  Linen,
  Leather,
  Fur,
  Dark,
  Ivory,
  Metal,
  Crimson,
  Wood
};

auto parma_config() -> const ShieldRenderConfig& {
  static const ShieldRenderConfig config = [] {
    ShieldRenderConfig c;
    c.shield_radius = 0.108F;
    c.shield_color = {0.42F, 0.065F, 0.045F};
    c.trim_color = {0.72F, 0.55F, 0.29F};
    c.metal_color = {0.68F, 0.69F, 0.66F};
    c.dome_depth = 0.18F;
    c.has_radial_decoration = true;
    return c;
  }();
  return config;
}

auto wolf_pelt() -> const RenderArchetype& {
  static const auto value = [] {
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_ellipsoid({0.0F, 0.57F, -0.17F}, {1.04F, 0.67F, 1.12F}, Fur),
        generated_ellipsoid({0.0F, 0.96F, -0.24F}, {0.63F, 0.31F, 0.93F}, Dark),
        generated_ellipsoid({0.0F, 0.59F, 0.79F}, {0.58F, 0.30F, 0.70F}, Fur),
        generated_ellipsoid({0.0F, 0.43F, 1.15F}, {0.40F, 0.16F, 0.49F}, Linen),
        generated_ellipsoid({0.0F, 0.48F, 1.56F}, {0.27F, 0.17F, 0.16F}, Dark),
        generated_ellipsoid({0.0F, 0.30F, 1.09F}, {0.39F, 0.055F, 0.44F}, Dark),
        generated_ellipsoid({0.0F, -0.18F, -0.82F}, {1.02F, 0.86F, 0.43F}, Fur),
    };
    for (float side : {-1.0F, 1.0F}) {
      p.push_back(generated_cone(
          {side * 0.71F, 0.95F, -0.30F}, {side * 0.84F, 1.48F, -0.49F}, 0.27F, Fur));
      p.push_back(generated_cone(
          {side * 0.72F, 1.07F, -0.10F}, {side * 0.82F, 1.37F, -0.31F}, 0.13F, Dark));
      p.push_back(generated_ellipsoid(
          {side * 0.54F, 0.64F, 0.93F}, {0.18F, 0.105F, 0.10F}, Dark));
      p.push_back(generated_sphere({side * 0.55F, 0.65F, 1.01F}, 0.042F, Wood));
      p.push_back(generated_ellipsoid(
          {side * 0.59F, 0.79F, 0.83F}, {0.29F, 0.10F, 0.23F}, Fur));
      p.push_back(generated_ellipsoid(
          {side * 0.67F, 0.22F, 0.53F}, {0.32F, 0.28F, 0.44F}, Linen));
      p.push_back(generated_cone(
          {side * 0.30F, 0.30F, 1.26F}, {side * 0.28F, 0.10F, 1.29F}, 0.052F, Ivory));
      for (int i = 0; i < 3; ++i) {
        float const y = 0.17F - static_cast<float>(i) * 0.27F;
        p.push_back(generated_cone({side * 0.85F, y, -0.48F},
                                   {side * 1.10F, y - 0.36F, -0.63F},
                                   0.22F,
                                   i == 1 ? Linen : Fur));
      }
    }
    return build_generated_equipment_archetype("velites/wolf_pelt", p);
  }();
  return value;
}

auto slinger_headband() -> const RenderArchetype& {
  static const auto value = [] {
    // The hair and wrap share the brow contour so the wrap sits on the head.
    static const auto hair = make_garment_shell({{0.26F, 0.94F, 1.04F},
                                                 {0.58F, 0.855F, 0.95F, -0.012F},
                                                 {0.91F, 0.65F, 0.73F, -0.015F},
                                                 {1.15F, 0.29F, 0.33F, -0.015F},
                                                 {1.21F, 0.04F, 0.05F, -0.015F}},
                                                24,
                                                2,
                                                true);
    static const auto wrap = make_garment_shell(
        {{0.23F, 0.95F, 1.05F}, {0.32F, 0.96F, 1.06F}, {0.47F, 0.90F, 1.00F}}, 24, 2);
    RenderArchetypeBuilder builder{"slinger/headband"};
    builder.add_palette_mesh(hair.get(), QMatrix4x4{}, Dark);
    builder.add_palette_mesh(wrap.get(), QMatrix4x4{}, Crimson);
    for (float side : {-1.0F, 1.0F}) {
      add_generated_equipment_primitive(
          builder,
          generated_cylinder({0.03F, 0.35F, -1.00F},
                             {side * 0.22F, -0.46F + side * 0.10F, -0.91F},
                             0.043F,
                             Crimson));
    }
    return std::move(builder).build();
  }();
  return value;
}

auto hand_weapon(bool velites) -> const RenderArchetype& {
  static const auto sling = [] {
    // Finger loop at the fist, two pale cords and a broad leather cradle with
    // the stone in it, sized to read against the tunic at game zoom.
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_sphere({0.0F, -0.012F, 0.0F}, 0.024F, Ivory),
        generated_ellipsoid({0.0F, -0.50F, 0.020F}, {0.078F, 0.054F, 0.032F}, Leather),
        generated_ellipsoid({0.0F, -0.50F, 0.044F}, {0.050F, 0.030F, 0.010F}, Dark),
        generated_sphere({0.0F, -0.492F, 0.046F}, 0.034F, Metal),
    };
    for (float side : {-1.0F, 1.0F}) {
      QVector3D const pinch(side * 0.010F, -0.02F, 0.0F);
      QVector3D const bend(side * 0.050F, -0.26F, 0.030F);
      QVector3D const cradle(side * 0.070F, -0.49F, 0.018F);
      p.push_back(generated_cylinder(pinch, bend, 0.013F, Ivory));
      p.push_back(generated_cylinder(bend, cradle, 0.013F, Ivory));
    }
    return build_generated_equipment_archetype("slinger/sling", p);
  }();
  static const auto javelin = [] {
    std::array p{
        generated_cylinder({0.0F, -0.55F, 0.0F}, {0.0F, 0.57F, 0.0F}, 0.012F, Wood),
        generated_cylinder({0.0F, -0.07F, 0.0F}, {0.0F, 0.07F, 0.0F}, 0.018F, Leather),
        generated_cylinder({0.0F, -0.55F, 0.0F}, {0.0F, -0.48F, 0.0F}, 0.014F, Metal),
        generated_cylinder({0.0F, 0.51F, 0.0F}, {0.0F, 0.57F, 0.0F}, 0.017F, Linen),
        generated_cylinder(
            {0.0F, 0.54F, 0.0F}, {0.0F, 0.72F, 0.0F}, 0.010F, Metal, 1.0F, 3),
        generated_cone(
            {0.0F, 0.70F, 0.0F}, {0.0F, 0.88F, 0.0F}, 0.029F, Metal, 1.0F, 3),
    };
    return build_generated_equipment_archetype("velites/javelin", p);
  }();
  return velites ? javelin : sling;
}

auto velites_field_gear() -> const RenderArchetype& {
  static const auto gear = [] {
    auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
    QVector3D const chest = bind.torso.origin;
    QVector3D const waist = bind.waist.origin;
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_ellipsoid(
            waist + QVector3D(0.23F, -0.018F, 0.105F), {0.095F, 0.051F, 0.028F}, Dark),
        generated_box(waist + QVector3D(0.23F, -0.063F, 0.128F),
                      {0.014F, 0.040F, 0.008F},
                      Leather),
        generated_sphere(
            waist + QVector3D(0.23F, -0.073F, 0.140F), 0.012F, Metal, 1.0F, 3),
    };
    p.push_back(generated_ellipsoid(
        waist + QVector3D(0.23F, -0.075F, 0.06F), {0.100F, 0.120F, 0.065F}, Leather));

    for (int i = 0; i < 5; ++i) {
      float const x = 0.17F + static_cast<float>(i) * 0.029F;
      p.push_back(generated_cylinder(waist + QVector3D(x, -0.031F, 0.132F),
                                     waist + QVector3D(x + 0.005F, -0.044F, 0.132F),
                                     0.0025F,
                                     Linen));
    }
    p.push_back(generated_ellipsoid(
        chest + QVector3D(0.0F, -0.06F, -0.14F), {0.23F, 0.25F, 0.080F}, Fur));
    p.push_back(generated_ellipsoid(
        chest + QVector3D(0.0F, -0.035F, -0.20F), {0.105F, 0.23F, 0.026F}, Dark));
    for (float side : {-1.0F, 1.0F}) {
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.17F, 0.08F, -0.015F),
                                      {0.14F, 0.080F, 0.17F},
                                      Fur));
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.16F, -0.025F, 0.13F),
                                      {0.068F, 0.135F, 0.032F},
                                      Linen));
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.17F, -0.16F, 0.13F),
                                      {0.060F, 0.045F, 0.036F},
                                      Fur));
      for (int i = 0; i < 5; ++i) {
        float const x = side * (0.035F + 0.041F * static_cast<float>(i));
        float const y = -0.23F + 0.025F * static_cast<float>(i);
        p.push_back(generated_cone(chest + QVector3D(x, y + 0.06F, -0.17F),
                                   chest + QVector3D(x * 1.13F, y - 0.055F, -0.19F),
                                   0.033F,
                                   i % 2 == 0 ? Fur : Linen));
      }
    }
    p.push_back(generated_cylinder(chest + QVector3D(-0.13F, 0.01F, 0.15F),
                                   chest + QVector3D(0.13F, 0.01F, 0.15F),
                                   0.010F,
                                   Leather));
    p.push_back(generated_sphere(
        chest + QVector3D(0.0F, 0.01F, 0.16F), 0.020F, Metal, 1.0F, 3));

    for (int i = 0; i < 3; ++i) {
      float const x = -0.08F + 0.040F * static_cast<float>(i);
      QVector3D const a = waist + QVector3D(x + 0.12F, -0.15F, -0.25F);
      QVector3D const b =
          chest + QVector3D(x - 0.12F, 0.40F + 0.035F * static_cast<float>(i), -0.26F);
      p.push_back(generated_cylinder(a, b, 0.011F, Wood));
      p.push_back(
          generated_cone(b, b + (b - a).normalized() * 0.15F, 0.025F, Metal, 1.0F, 3));
    }
    for (float y : {-0.08F, 0.10F}) {
      p.push_back(generated_cylinder(chest + QVector3D(-0.16F, y, -0.275F),
                                     chest + QVector3D(-0.035F, y, -0.275F),
                                     0.015F,
                                     Leather));
    }
    RenderArchetypeBuilder builder{"velites/field_gear"};
    for (auto const& primitive : p) {
      add_generated_equipment_primitive(builder, primitive);
    }

    auto strap = [&](const QVector3D& a, const QVector3D& b, float half_width) {
      QMatrix4x4 model;
      model.translate((a + b) * 0.5F);
      model.rotate(
          QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), (b - a).normalized()));
      model.scale(half_width, (b - a).length() * 0.5F, 0.006F);
      builder.add_palette_mesh(get_unit_cube(), model, Leather, nullptr, 1.0F, 1);
    };
    strap(chest + QVector3D(-0.17F, 0.08F, 0.155F),
          waist + QVector3D(0.19F, -0.015F, 0.155F),
          0.024F);
    strap(chest + QVector3D(-0.17F, 0.08F, -0.17F),
          waist + QVector3D(0.19F, -0.015F, -0.17F),
          0.024F);
    strap(chest + QVector3D(-0.17F, 0.08F, -0.17F),
          chest + QVector3D(-0.17F, 0.08F, 0.155F),
          0.024F);
    return std::move(builder).build();
  }();
  return gear;
}

auto slinger_waist_gear() -> const RenderArchetype& {
  static const auto gear = [] {
    // The stone bag rides the off-hand hip, clear of the throwing arm: a
    // slouched hide sack with a dark rolled lip and stones heaped in its mouth.
    std::array const bag{
        generated_ellipsoid(
            {-0.225F, -0.105F, 0.030F}, {0.094F, 0.130F, 0.082F}, Leather),
        generated_ellipsoid({-0.230F, -0.190F, 0.033F}, {0.084F, 0.066F, 0.074F}, Fur),
        generated_ellipsoid({-0.225F, -0.002F, 0.032F}, {0.086F, 0.030F, 0.078F}, Dark),
        generated_sphere({-0.246F, 0.022F, 0.056F}, 0.033F, Metal),
        generated_sphere({-0.200F, 0.024F, 0.018F}, 0.031F, Ivory),
        generated_sphere({-0.236F, 0.028F, 0.002F}, 0.028F, Metal),
    };
    RenderArchetypeBuilder builder{"slinger/waist_gear"};
    for (const auto& piece : bag) {
      add_generated_equipment_primitive(builder, piece);
    }
    return std::move(builder).build();
  }();
  return gear;
}

auto slinger_bag_strap() -> const RenderArchetype& {
  static const auto gear = [] {
    // Strap from the throwing shoulder across the chest to the bag's hip.
    auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
    QVector3D const chest = bind.torso.origin;
    QVector3D const waist = bind.waist.origin;
    RenderArchetypeBuilder builder{"slinger/bag_strap"};
    auto strap = [&](const QVector3D& a, const QVector3D& b, float half_width) {
      QMatrix4x4 model;
      model.translate((a + b) * 0.5F);
      model.rotate(
          QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), (b - a).normalized()));
      model.scale(half_width, (b - a).length() * 0.5F, 0.007F);
      builder.add_palette_mesh(get_unit_cube(), model, Dark, nullptr, 1.0F, 1);
    };
    // Only the chest run: the goatskin hides the back, and a strap carried
    // over the shoulder stands off the tunic like a wire frame from the side.
    strap(chest + QVector3D(0.15F, 0.10F, 0.150F),
          waist + QVector3D(-0.19F, -0.015F, 0.152F),
          0.022F);
    return std::move(builder).build();
  }();
  return gear;
}

auto goatskin_config() -> const CloakConfig& {
  static const CloakConfig config = [] {
    CloakConfig cfg;
    cfg.primary_color = {0.22F, 0.17F, 0.12F};
    cfg.trim_color = {0.22F, 0.17F, 0.12F};
    cfg.length_scale = 0.52F;
    cfg.width_scale = 0.84F;
    cfg.shoulder_anchor_up = 0.10F;
    cfg.show_clasp = false;
    return cfg;
  }();
  return config;
}

auto gear_attachment(const RenderArchetype& archetype,
                     HumanoidBone bone,
                     const QMatrix4x4& pose = {})
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = Render::Equipment::build_static_attachment(
      {.archetype = &archetype,
       .socket_bone_index = static_cast<std::uint16_t>(bone),
       .unit_local_pose_at_bind = pose});
  for (std::uint8_t i = 0; i < 8U; ++i) {
    spec.palette_role_remap[i] = k_gear_roles + i;
  }
  return spec;
}

template <bool Velites>
auto fill_gear_colors(const void* raw,
                      QVector3D* out,
                      std::uint32_t count,
                      std::size_t max) -> std::uint32_t {
  constexpr std::size_t gear_role_count =
      Velites ? 18U : 8U + k_allied_tunic_role_count + k_cloak_role_count;
  if (raw == nullptr || count > max || max - count < gear_role_count) {
    return count;
  }
  auto const& p = static_cast<const HumanoidVariant*>(raw)->palette;
  std::array<QVector3D, 8> const colors{
      {{0.66F, 0.62F, 0.51F},
       p.leather,
       {0.34F, 0.36F, 0.33F},
       {0.12F, 0.105F, 0.085F},
       {0.88F, 0.84F, 0.68F},
       {0.72F, 0.73F, 0.70F},
       Velites ? QVector3D(0.60F, 0.12F, 0.09F) : QVector3D(0.46F, 0.10F, 0.33F),
       {0.48F, 0.30F, 0.15F}}};
  for (auto const& color : colors) {
    out[count++] = color;
  }
  if constexpr (Velites) {
    count += shield_fill_role_colors(p, parma_config(), out + count, max - count);
    auto const tunic_start = count;
    count += iberian_tunic_fill_role_colors(p, out + count, max - count);
    out[tunic_start + 1U] = colors[Crimson];
  } else {
    // Undyed island wool with a Carthaginian purple neck band, then the
    // goatskin thrown over the shoulders.
    auto const tunic_start = count;
    count += iberian_tunic_fill_role_colors(p, out + count, max - count);
    out[tunic_start + 1U] = colors[Crimson];
    count += cloak_fill_role_colors_with_primary(
        goatskin_config().primary_color, p, out + count, max - count);
  }
  return count;
}

auto make_spec(bool velites) -> Render::Creature::Pipeline::UnitVisualSpec {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 head = attachment_frame_transform(bind.head);

  head.scale(0.168F * (velites ? 1.0F : Render::Humanoid::k_slinger_head_scale));
  std::vector<StaticAttachmentSpec> attachments{
      gear_attachment(
          velites ? wolf_pelt() : slinger_headband(), HumanoidBone::Head, head),
      gear_attachment(hand_weapon(velites),
                      HumanoidBone::HandR,
                      attachment_frame_transform(bind.grip_r)),
  };
  if (velites) {
    attachments.push_back(gear_attachment(velites_field_gear(), HumanoidBone::Chest));
    attachments.push_back(iberian_tunic_make_static_attachment(k_tunic_roles));
    attachments.push_back(
        iberian_hem_band_make_static_attachment(true, k_tunic_roles + 1U));
    attachments.push_back(
        iberian_hem_band_make_static_attachment(false, k_tunic_roles + 1U));
    attachments.push_back(
        shield_make_static_attachment(parma_config(), k_shield_roles));
  } else {
    attachments.push_back(iberian_tunic_make_static_attachment(k_slinger_tunic_roles));
    attachments.push_back(
        cloak_make_static_attachment(goatskin_config(),
                                     shared_cloak_meshes(goatskin_config()),
                                     static_cast<std::uint16_t>(HumanoidBone::Chest),
                                     k_slinger_goatskin_roles));
    attachments.push_back(gear_attachment(slinger_bag_strap(), HumanoidBone::Chest));
    attachments.push_back(gear_attachment(slinger_waist_gear(),
                                          HumanoidBone::Pelvis,
                                          attachment_frame_transform(bind.waist)));
  }
  UnitVisualSpec spec;
  spec.debug_name = velites ? "troops/roman/velites" : "troops/carthage/slinger";
  spec.kind = CreatureKind::Humanoid;
  spec.creature_asset_id = k_humanoid_asset;
  spec.scaling =
      velites ? Humanoid::k_ranged_infantry_proportion_profile.as_pipeline_scaling()
              : ProportionScaling{0.94F, 1.05F, 0.90F};
  spec.archetype_id = ArchetypeRegistry::instance().register_unit_archetype(
      spec.debug_name,
      spec.kind,
      attachments,
      velites ? fill_gear_colors<true> : fill_gear_colors<false>,
      static_cast<std::uint8_t>(
          velites ? Render::Humanoid::HumanoidBodyVariant::Clean
                  : Render::Humanoid::HumanoidBodyVariant::BalearicSlinger));
  spec.animation_manifest.ranged_clip_override =
      velites ? Animation::k_humanoid_javelin_throw_clip
              : Animation::k_humanoid_sling_throw_clip;
  spec.animation_manifest.melee_clip_override = Animation::k_humanoid_archer_melee_clip;
  return spec;
}

class SkirmisherRenderer final : public HumanoidRendererBase {
public:
  explicit SkirmisherRenderer(bool velites)
      : HumanoidRendererBase(make_spec(velites))
      , m_velites(velites) {}
  void get_variant(const DrawContext& ctx,
                   std::uint32_t seed,
                   HumanoidVariant& v) const override {
    HumanoidRendererBase::get_variant(ctx, seed, v);
    float const variation = 0.89F + static_cast<float>(seed % 17U) * 0.013F;
    v.palette.cloth =
        (m_velites ? QVector3D(0.86F, 0.82F, 0.72F) : QVector3D(0.50F, 0.45F, 0.37F)) *
        variation;
    v.palette.leather = {0.30F, 0.18F, 0.09F};
    v.palette.leather_dark = {0.20F, 0.13F, 0.08F};
    v.facial_hair.style = m_velites ? FacialHairStyle::None : FacialHairStyle::Stubble;
  }
  void adjust_variation(const DrawContext&,
                        std::uint32_t,
                        VariationParams& v) const override {
    v.bulk_scale *= m_velites ? 0.96F : 0.92F;
    v.stance_width *= m_velites ? 1.06F : 0.97F;
  }

private:
  bool m_velites;
};
} // namespace

void register_skirmisher_renderers(EntityRendererRegistry& registry) {
  register_humanoid_renderer(
      registry, "troops/carthage/slinger", std::make_shared<SkirmisherRenderer>(false));
  register_humanoid_renderer(
      registry, "troops/roman/velites", std::make_shared<SkirmisherRenderer>(true));
}
} // namespace Render::GL
