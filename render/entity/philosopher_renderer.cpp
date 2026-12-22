#include "render/entity/philosopher_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string_view>
#include <utility>

#include "animation/clip_manifest.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/schema/humanoid_proportion_profiles.h"
#include "render/entity/registry.h"
#include "render/equipment/attachment_builder.h"
#include "render/frame/render_archetype.h"
#include "render/geom/garment_shell.h"
#include "render/geom/primitives.h"

namespace Render::GL {
namespace {

using Bone = Render::Humanoid::HumanoidBone;
using Socket = Render::Humanoid::HumanoidSocket;
using Render::Equipment::compose_basis_unit_local;

enum class School {
  Roman,
  Punic
};

// Both rigs share materials for their ornaments. The outer cloth is nation
// specific, and the belt and brooch carry the player's own colour.
enum MaterialSlot : std::uint8_t {
  Linen,
  Trim,
  Fold,
  Gold,
  Leather,
  Team,
  Hair,
  Paper,
  Count
};
constexpr auto k_first_role = Render::Humanoid::k_humanoid_role_count + 1U;
static_assert(Count <= Render::Creature::StaticAttachmentSpec::k_palette_slot_count);

template <School school>
auto scholar_colors(const void* variant,
                    QVector3D* out,
                    std::uint32_t base,
                    std::size_t capacity) -> std::uint32_t {
  if (variant == nullptr || base + Count > capacity) {
    return base;
  }
  const auto& palette = static_cast<const HumanoidVariant*>(variant)->palette;
  auto* cloth = out + base;
  cloth[Linen] = palette.cloth;
  cloth[Team] = palette.team_cloth;
  cloth[Leather] = {0.40F, 0.19F, 0.085F};
  cloth[Gold] = {1.0F, 0.73F, 0.22F};
  cloth[Paper] = {1.0F, 0.91F, 0.67F};
  if constexpr (school == School::Roman) {
    cloth[Trim] = {0.71F, 0.055F, 0.12F};
    cloth[Fold] = {0.78F, 0.69F, 0.57F};
    cloth[Hair] = {0.87F, 0.87F, 0.89F};
  } else {
    cloth[Trim] = {0.99F, 0.52F, 0.09F};
    cloth[Fold] = {0.025F, 0.21F, 0.24F};
    cloth[Hair] = {0.17F, 0.11F, 0.08F};
  }
  return base + Count;
}

void oval(RenderArchetypeBuilder& builder,
          MaterialSlot slot,
          QVector3D center,
          QVector3D radii,
          float tilt = 0.0F,
          float yaw = 0.0F) {
  QMatrix4x4 m;
  m.translate(center);
  m.rotate(yaw, 0, 1, 0);
  m.rotate(tilt, 0, 0, 1);
  m.scale(radii);
  builder.add_palette_mesh(get_unit_sphere(8, 12), m, slot);
}

// Shear an elliptical band so the fabric wraps continuously across the
// shoulders, around the back and under the opposite arm.
void band(RenderArchetypeBuilder& builder,
          MaterialSlot slot,
          float height,
          float width,
          float depth,
          float thickness,
          float slope = 0.0F) {
  QMatrix4x4 m;
  m.translate(0, height, 0);
  m(1, 0) = slope;
  m.scale(width, thickness, depth);
  static const auto trim = make_garment_shell(
      {{-0.50F, 0.94F, 0.94F}, {-0.41F, 1, 1}, {0.41F, 1, 1}, {0.50F, 0.94F, 0.94F}},
      48,
      1);
  builder.add_palette_mesh(trim.get(), m, slot);
}

auto roman_hair() -> const RenderArchetype& {
  static const auto hair = [] {
    RenderArchetypeBuilder b{"roman_philosopher_laurel"};
    oval(b, Hair, {0, 0.070F, -0.017F}, {0.170F, 0.158F, 0.169F});
    constexpr float pi = std::numbers::pi_v<float>;
    for (int i = 0; i < 16; ++i) {
      float const t = i * (pi / 8.0F);
      float const front = std::cos(t);
      oval(b,
           Hair,
           {0.135F * std::sin(t), 0.021F + 0.095F * front, 0.147F * front - 0.007F},
           {0.055F, 0.071F, 0.055F});
    }
    // Two branches curve up to the temples, leaving the forehead open.
    for (float side : {-1.0F, 1.0F}) {
      for (int i = 0; i < 10; ++i) {
        float const t = 0.32F + i * 0.29F;
        float const x = side * 0.174F * std::sin(t);
        float const z = 0.187F * std::cos(t);
        QVector3D const center(x, 0.069F + 0.056F * std::cos(t), z);
        oval(b,
             Gold,
             center,
             {0.056F, 0.023F, 0.020F},
             side * (i % 2 ? -42 : -12),
             side * t * 180.0F / pi);
      }
    }
    return std::move(b).build();
  }();
  return hair;
}

auto punic_turban() -> const RenderArchetype& {
  static const auto headdress = [] {
    RenderArchetypeBuilder b{"punic_philosopher_headwrap"};
    oval(b, Fold, {0, 0.102F, -0.012F}, {0.191F, 0.195F, 0.199F});
    oval(b, Paper, {0, 0.176F, -0.018F}, {0.192F, 0.129F, 0.193F}, -10);
    oval(b, Paper, {-0.005F, 0.128F, 0}, {0.22F, 0.097F, 0.213F}, -15);
    oval(b, Linen, {0, 0.097F, 0}, {0.215F, 0.083F, 0.226F}, 11);
    oval(b, Paper, {0, 0.067F, 0}, {0.202F, 0.060F, 0.216F}, -10);
    oval(b, Gold, {0, 0.104F, 0.213F}, {0.046F, 0.067F, 0.020F});
    oval(b, Team, {0, 0.104F, 0.231F}, {0.027F, 0.039F, 0.012F});
    // A long trailing end folds over the nape, visible from behind.
    oval(b, Paper, {-0.087F, -0.093F, -0.144F}, {0.081F, 0.203F, 0.050F}, -11);
    oval(b, Trim, {-0.102F, -0.124F, -0.175F}, {0.029F, 0.168F, 0.029F}, -14);
    return std::move(b).build();
  }();
  return headdress;
}

// Touching rings must have identical pleats and bone weights. Separate,
// oversized cylinders would pull away from the knees during a stride.
auto sewn_edge(GarmentSection lower, GarmentSection upper) {
  return make_garment_shell({lower, upper}, 48, 1, false, 12, GarmentDetail::Hem);
}

auto roman_toga() -> const RenderArchetype& {
  static const auto toga = [] {
    RenderArchetypeBuilder b{"roman_philosopher_toga"};
    constexpr GarmentSection rim{-1.085F, 0.348F, 0.287F, 0.013F, 0.014F};
    constexpr GarmentSection braid{-1.03F, 0.342F, 0.288F, 0.017F, 0.014F};
    constexpr GarmentSection hem{-1.015F, 0.340F, 0.288F, 0.018F, 0.014F};
    static const auto border = sewn_edge(rim, braid);
    static const auto piping = sewn_edge(braid, hem);
    static const auto tunic =
        make_garment_shell({hem,
                            {-0.77F, 0.311F, 0.29F, 0.035F, 0.015F},
                            {-0.607F, 0.288F, 0.222F, 0.021F, 0.012F},
                            {-0.458F, 0.228F, 0.165F},
                            {-0.16F, 0.226F, 0.177F},
                            {0, 0.244F, 0.158F},
                            {0.046F, 0.118F, 0.105F}},
                           48,
                           3,
                           true,
                           12,
                           GarmentDetail::Tunic);
    b.add_palette_mesh(tunic.get(), {}, Linen);
    b.add_palette_mesh(border.get(), {}, Trim);
    b.add_palette_mesh(piping.get(), {}, Gold);
    band(b, Team, -0.435F, 0.241F, 0.18F, 0.071F);
    band(b, Gold, -0.399F, 0.238F, 0.18F, 0.013F);
    // Gather the wide crimson border at the raised shoulder.
    band(b, Fold, -0.236F, 0.242F, 0.202F, 0.202F, -0.91F);
    band(b, Trim, -0.193F, 0.247F, 0.213F, 0.138F, -0.91F);
    band(b, Gold, -0.268F, 0.247F, 0.211F, 0.016F, -0.91F);
    oval(b, Trim, {-0.220F, 0.001F, 0}, {0.091F, 0.086F, 0.169F}, -26);
    oval(b, Gold, {-0.182F, -0.045F, 0.158F}, {0.045F, 0.045F, 0.021F});
    oval(b, Team, {-0.182F, -0.045F, 0.175F}, {0.028F, 0.028F, 0.012F});
    oval(b, Linen, {0.234F, -0.041F, 0}, {0.094F, 0.099F, 0.098F});
    // A pleated fold drops from the right hip across the front of the toga.
    constexpr GarmentSection fold_rim{-0.112F, 0.344F, 0.316F, 0.022F, 0.007F};
    constexpr GarmentSection fold_edge{-0.076F, 0.341F, 0.314F, 0.022F, 0.007F};
    static const auto fold_trim = sewn_edge(fold_rim, fold_edge);
    static const auto fold =
        make_garment_shell({fold_edge,
                            {0.03F, 0.327F, 0.305F, 0.024F, 0.01F},
                            {0.096F, 0.316F, 0.291F, 0.025F, 0.008F}},
                           48,
                           3,
                           false,
                           12);
    QMatrix4x4 drape;
    drape.translate(0, -0.678F, 0);
    drape(1, 0) = 0.48F;
    b.add_palette_mesh(fold.get(), drape, Fold);
    b.add_palette_mesh(fold_trim.get(), drape, Trim);
    return std::move(b).build();
  }();
  return toga;
}

auto punic_robe() -> const RenderArchetype& {
  static const auto robe = [] {
    RenderArchetypeBuilder b{"punic_philosopher_mantle"};
    constexpr GarmentSection rim{-1.19F, 0.362F, 0.297F, 0.013F, 0.017F};
    constexpr GarmentSection stripe{-1.161F, 0.359F, 0.296F, 0.015F, 0.017F};
    constexpr GarmentSection border{-1.122F, 0.355F, 0.295F, 0.017F, 0.017F};
    constexpr GarmentSection braid{-1.089F, 0.351F, 0.295F, 0.019F, 0.017F};
    constexpr GarmentSection hem{-1.068F, 0.349F, 0.294F, 0.021F, 0.017F};
    static const auto lower = sewn_edge(rim, stripe);
    static const auto ribbon = sewn_edge(stripe, border);
    static const auto upper = sewn_edge(border, braid);
    static const auto piping = sewn_edge(braid, hem);
    static const auto tunic =
        make_garment_shell({hem,
                            {-0.810F, 0.32F, 0.29F, 0.035F, 0.015F},
                            {-0.607F, 0.297F, 0.220F, 0.021F, 0.012F},
                            {-0.52F, 0.271F, 0.203F},
                            {-0.454F, 0.228F, 0.165F},
                            {-0.16F, 0.220F, 0.172F},
                            {0.012F, 0.216F, 0.151F}},
                           48,
                           3,
                           true,
                           12,
                           GarmentDetail::Tunic);
    b.add_palette_mesh(tunic.get(), {}, Linen);
    b.add_palette_mesh(lower.get(), {}, Fold);
    b.add_palette_mesh(ribbon.get(), {}, Trim);
    b.add_palette_mesh(upper.get(), {}, Fold);
    b.add_palette_mesh(piping.get(), {}, Gold);
    band(b, Team, -0.426F, 0.240F, 0.176F, 0.086F);
    band(b, Gold, -0.475F, 0.248F, 0.182F, 0.018F);
    // A broad striped shoulder mantle and pendant give the Punic scholar
    // a different outline even when viewed from above.
    static const auto mantle = make_garment_shell({{-0.234F, 0.294F, 0.218F, 0, 0.014F},
                                                   {-0.088F, 0.314F, 0.205F},
                                                   {0.038F, 0.277F, 0.154F},
                                                   {0.086F, 0.121F, 0.104F}},
                                                  40,
                                                  4,
                                                  true,
                                                  10);
    b.add_palette_mesh(mantle.get(), {}, Fold);
    band(b, Trim, -0.202F, 0.300F, 0.225F, 0.054F);
    band(b, Gold, -0.146F, 0.312F, 0.223F, 0.014F);
    band(b, Linen, -0.067F, 0.317F, 0.210F, 0.063F);
    band(b, Trim, -0.024F, 0.307F, 0.201F, 0.02F);
    for (float side : {-1.0F, 1.0F}) {
      b.add_palette_cylinder(
          {side * 0.18F, 0.042F, 0.130F}, {0, -0.197F, 0.239F}, 0.013F, Gold);
    }
    oval(b, Gold, {0, -0.206F, 0.233F}, {0.057F, 0.070F, 0.018F});
    oval(b, Team, {0, -0.206F, 0.250F}, {0.037F, 0.048F, 0.01F});
    return std::move(b).build();
  }();
  return robe;
}

auto scroll() -> const RenderArchetype& {
  static const auto scroll = [] {
    RenderArchetypeBuilder b{"philosopher_papyrus"};
    // Carrying loop passes through the left palm.
    for (float end : {-0.074F, 0.074F}) {
      b.add_palette_cylinder({0, end, 0}, {-0.104F, 0, 0}, 0.016F, Leather);
    }
    b.add_palette_cylinder({0, -0.246F, 0}, {0, 0.246F, 0}, 0.021F, Leather);
    b.add_palette_cylinder({0, -0.199F, 0}, {0, 0.199F, 0}, 0.048F, Paper);
    for (float side : {-1.0F, 1.0F}) {
      b.add_palette_cylinder(
          {0, side * 0.093F, 0}, {0, side * 0.127F, 0}, 0.051F, Trim);
      b.add_palette_cylinder(
          {0, side * 0.199F, 0}, {0, side * 0.215F, 0}, 0.051F, Gold);
    }
    return std::move(b).build();
  }();
  return scroll;
}

auto writing_tablet() -> const RenderArchetype& {
  static const auto tablet = [] {
    RenderArchetypeBuilder b{"philosopher_writing_tablet"};
    for (float end : {-0.093F, 0.093F}) {
      b.add_palette_cylinder({0, end, 0}, {-0.138F, 0, 0}, 0.019F, Leather);
    }
    b.add_palette_box({0, 0, 0}, {0.035F, 0.17F, 0.115F}, Leather);
    b.add_palette_box({0, 0, 0}, {0.037F, 0.145F, 0.09F}, Fold);
    b.add_palette_box({0, 0, 0}, {0.038F, 0.017F, 0.116F}, Trim);
    b.add_palette_box({0, 0.121F, 0}, {0.038F, 0.007F, 0.091F}, Gold);
    b.add_palette_box({0, -0.121F, 0}, {0.038F, 0.007F, 0.091F}, Gold);
    return std::move(b).build();
  }();
  return tablet;
}

auto attach(const RenderArchetype& model,
            Bone bone,
            const QMatrix4x4& pose) -> Render::Creature::StaticAttachmentSpec {
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &model,
      .socket_bone_index = static_cast<std::uint16_t>(bone),
      .unit_local_pose_at_bind = pose,
  });
  for (std::uint8_t i = 0; i < Count; ++i) {
    spec.palette_role_remap[i] = static_cast<std::uint8_t>(k_first_role + i);
  }
  return spec;
}

template <School school>
auto make_scholar(std::string_view key) -> Render::Creature::ArchetypeId {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  const auto* base = registry.get(Render::Creature::ArchetypeRegistry::k_humanoid_base);
  if (base == nullptr) {
    return Render::Creature::k_invalid_archetype;
  }
  constexpr bool roman = school == School::Roman;
  const auto& frames = Render::Humanoid::humanoid_bind_body_frames();
  auto bind = [](const AttachmentFrame& frame) {
    return compose_basis_unit_local(frame.origin, frame.right, frame.up, frame.forward);
  };
  auto robe =
      attach(roman ? roman_toga() : punic_robe(), Bone::Chest, bind(frames.torso));
  robe.drape.enabled = true;
  robe.drape.pelvis_bone = static_cast<std::uint16_t>(Bone::Pelvis);
  robe.drape.leg_l_bone = static_cast<std::uint16_t>(Bone::HipL);
  robe.drape.leg_r_bone = static_cast<std::uint16_t>(Bone::HipR);
  robe.drape.top_y = frames.waist.origin.y() + 0.056F;
  robe.drape.bottom_y = frames.waist.origin.y() - 0.22F;
  robe.drape.leg_share = 0.76F;
  robe.drape.leg_crossfade_half_width = 0.185F;

  auto desc = *base;
  desc.debug_name = key;
  desc.bake_attachments[desc.bake_attachment_count++] = robe;
  desc.bake_attachments[desc.bake_attachment_count++] =
      attach(roman ? roman_hair() : punic_turban(), Bone::Head, bind(frames.head));
  auto grip = Render::Humanoid::bind_socket_transform(Socket::GripL);
  grip.translate(roman ? 0.102F : 0.136F, 0, -0.024F);
  grip.rotate(roman ? 64.0F : -17.0F, 1, 0, 0);
  if constexpr (!roman) {
    grip.rotate(15, 0, 1, 0);
  }
  desc.bake_attachments[desc.bake_attachment_count++] =
      attach(roman ? scroll() : writing_tablet(), Bone::HandL, grip);
  desc.role_count = static_cast<std::uint8_t>(k_first_role + Count);
  desc.append_extra_role_colors_fn(&scholar_colors<school>);
  return registry.register_archetype(std::move(desc));
}

template <School school>
class PhilosopherRenderer final : public HumanoidRendererBase {
public:
  explicit PhilosopherRenderer(std::string_view key) {
    static const auto archetype = make_scholar<school>(key);
    Render::Creature::Pipeline::UnitVisualSpec spec{};
    spec.debug_name = key;
    spec.scaling = Humanoid::k_support_proportion_profile.as_pipeline_scaling();
    spec.archetype_id = archetype;
    // He hurls the bolt overarm, as Zeus does on the coins.
    spec.animation_manifest.ranged_clip_override =
        Animation::k_humanoid_javelin_throw_clip;
    set_visual_spec(spec);
  }
  void get_variant(const DrawContext& ctx,
                   std::uint32_t seed,
                   HumanoidVariant& variant) const override {
    HumanoidRendererBase::get_variant(ctx, seed, variant);
    if constexpr (school == School::Roman) {
      variant.palette.cloth = {0.98F, 0.945F, 0.82F};
      variant.facial_hair.style = FacialHairStyle::ShortBeard;
      variant.facial_hair.color = {0.86F, 0.85F, 0.81F};
      variant.facial_hair.greyness = 0.92F;
    } else {
      variant.palette.cloth = {0.07F, 0.55F, 0.52F};
      variant.facial_hair.style = FacialHairStyle::LongBeard;
      variant.facial_hair.color = {0.22F, 0.12F, 0.065F};
      variant.facial_hair.greyness = 0.13F;
    }
  }
};
} // namespace

void register_philosopher_renderers(EntityRendererRegistry& registry) {
  constexpr auto roman = "troops/roman/philosopher";
  constexpr auto punic = "troops/carthage/philosopher";
  register_humanoid_renderer(
      registry, roman, std::make_shared<PhilosopherRenderer<School::Roman>>(roman));
  register_humanoid_renderer(
      registry, punic, std::make_shared<PhilosopherRenderer<School::Punic>>(punic));
}
} // namespace Render::GL
