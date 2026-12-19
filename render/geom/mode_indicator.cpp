#include "render/geom/mode_indicator.h"

#include <QVector2D>

#include <cmath>
#include <initializer_list>
#include <numbers>

#include "render/geom/shared_geometry_cache.h"

namespace Render::Geom {

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;

constexpr float k_glyph_fit_radius = 0.380F;
constexpr float k_glyph_face_depth = 0.072F;
constexpr float k_glyph_detail_depth = 0.086F;

constexpr GlyphBuilder::GlyphExtrusion k_glyph_extrusion{
    .outline_depth = 0.018F,
    .outline_width = 0.026F,
    .back_depth = 0.020F,
    .face_depth = k_glyph_face_depth,
    .shadow_depth = -0.022F,
    .shadow_width = 0.046F,
    .shadow_offset = {0.012F, -0.022F},
};

struct KindStyle {
  IndicatorKind kind;
  QVector3D color;
  bool has_glyph;
};

constexpr std::array<KindStyle, k_indicator_kind_count> k_kind_styles = {{
    {IndicatorKind::Idle, {0.62F, 0.64F, 0.68F}, false},
    {IndicatorKind::Move, {0.50F, 0.86F, 0.98F}, true},
    {IndicatorKind::Attack, {0.90F, 0.27F, 0.20F}, true},
    {IndicatorKind::Patrol, {0.98F, 0.90F, 0.56F}, true},
    {IndicatorKind::Guard, {0.34F, 0.56F, 1.00F}, true},
    {IndicatorKind::Hold, {1.00F, 0.60F, 0.16F}, true},
    {IndicatorKind::Construct, {0.92F, 0.72F, 0.40F}, true},
    {IndicatorKind::Repair, {0.30F, 0.78F, 0.72F}, true},
    {IndicatorKind::Dismantle, {0.78F, 0.46F, 0.30F}, true},
    {IndicatorKind::ChopWood, {0.66F, 0.90F, 0.26F}, true},
    {IndicatorKind::MineStone, {0.80F, 0.82F, 0.86F}, true},
    {IndicatorKind::MineIron, {0.56F, 0.66F, 0.92F}, true},
    {IndicatorKind::HarvestGrain, {0.96F, 0.80F, 0.32F}, true},
    {IndicatorKind::SlaughterSheep, {0.94F, 0.62F, 0.50F}, true},
    {IndicatorKind::AutoGather, {0.86F, 0.94F, 0.44F}, true},
    {IndicatorKind::Deliver, {0.94F, 0.78F, 0.94F}, true},
    {IndicatorKind::Heal, {0.72F, 1.00F, 0.72F}, true},
    {IndicatorKind::Train, {0.80F, 0.58F, 1.00F}, true},
    {IndicatorKind::Blocked, {1.00F, 0.36F, 0.12F}, true},
    {IndicatorKind::Ferry, {0.36F, 0.70F, 0.86F}, true},
}};

[[nodiscard]] auto style_for(IndicatorKind kind) noexcept -> const KindStyle& {
  auto const index = static_cast<std::size_t>(kind);
  if (index < k_kind_styles.size() && k_kind_styles[index].kind == kind) {
    return k_kind_styles[index];
  }
  return k_kind_styles.front();
}

void add_sword(GlyphBuilder& builder, float rotation) {
  const std::array<QVector2D, 4> blade = {{
      {-0.056F, -0.07F},
      {0.056F, -0.07F},
      {0.042F, 0.30F},
      {-0.042F, 0.30F},
  }};
  builder.set_transform({0.0F, -0.02F}, rotation);
  builder.convex(blade);
  builder.arrow_head({0.0F, 0.46F}, {0.0F, 1.0F}, 0.16F, 0.042F);
  builder.bar({-0.155F, -0.07F}, {0.155F, -0.07F}, 0.072F);
  builder.bar({0.0F, -0.07F}, {0.0F, -0.28F}, 0.068F);
  builder.disc({0.0F, -0.30F}, 0.054F, 18);
  builder.reset_transform();
}

void build_attack(GlyphBuilder& builder) {
  builder.begin_glyph();
  add_sword(builder, 0.72F);
  add_sword(builder, -0.72F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_guard(GlyphBuilder& builder) {
  const std::array<QVector2D, 7> shield = {{
      {-0.29F, 0.32F},
      {0.29F, 0.32F},
      {0.29F, 0.02F},
      {0.17F, -0.22F},
      {0.00F, -0.38F},
      {-0.17F, -0.22F},
      {-0.29F, 0.02F},
  }};
  const std::array<QVector2D, 3> chevron = {{
      {-0.15F, 0.11F},
      {0.00F, -0.04F},
      {0.15F, 0.11F},
  }};
  builder.begin_glyph();
  builder.convex(shield);
  builder.end_glyph(k_glyph_extrusion);

  builder.set_layer(GlyphLayer::Accent);
  builder.set_depth(k_glyph_detail_depth);
  builder.polyline(chevron, 0.086F);
}

void build_hold(GlyphBuilder& builder) {
  const std::array<QVector2D, 4> banner = {{
      {0.02F, 0.38F},
      {0.36F, 0.29F},
      {0.36F, 0.09F},
      {0.02F, 0.18F},
  }};
  builder.begin_glyph();
  builder.bar({-0.04F, 0.42F}, {-0.04F, -0.26F}, 0.090F);
  builder.convex(banner);
  builder.rect({-0.02F, -0.30F}, {0.13F, 0.045F});
  builder.rect({-0.02F, -0.38F}, {0.23F, 0.050F});
  builder.end_glyph(k_glyph_extrusion);
}

void build_patrol(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.bar({-0.30F, 0.16F}, {0.15F, 0.16F}, 0.105F);
  builder.arrow_head({0.36F, 0.16F}, {1.0F, 0.0F}, 0.21F, 0.150F);
  builder.bar({0.30F, -0.16F}, {-0.15F, -0.16F}, 0.105F);
  builder.arrow_head({-0.36F, -0.16F}, {-1.0F, 0.0F}, 0.21F, 0.150F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_move(GlyphBuilder& builder) {
  const std::array<QVector2D, 3> chevron = {{
      {-0.26F, -0.04F},
      {0.00F, 0.19F},
      {0.26F, -0.04F},
  }};
  const std::array<QVector2D, 3> chevron_low = {{
      {-0.26F, -0.27F},
      {0.00F, -0.04F},
      {0.26F, -0.27F},
  }};
  builder.begin_glyph();
  builder.polyline(chevron, 0.128F);
  builder.polyline(chevron_low, 0.128F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_construct(GlyphBuilder& builder) {
  const std::array<QVector2D, 6> head = {{
      {-0.26F, 0.36F},
      {0.26F, 0.36F},
      {0.30F, 0.28F},
      {0.26F, 0.16F},
      {-0.26F, 0.16F},
      {-0.30F, 0.28F},
  }};
  builder.begin_glyph();
  builder.set_transform({0.02F, -0.02F}, -0.30F);
  builder.convex(head);
  builder.bar({0.0F, 0.20F}, {0.0F, -0.36F}, 0.098F);
  builder.reset_transform();
  builder.end_glyph(k_glyph_extrusion);
}

void build_repair(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.bar({-0.17F, -0.21F}, {0.17F, 0.21F}, 0.104F);
  builder.ring({0.23F, 0.27F}, 0.082F, 0.180F, 20, 1.10F, 4.55F);
  builder.ring({-0.23F, -0.27F}, 0.082F, 0.180F, 20, 1.10F + k_pi, 4.55F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_dismantle(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.rect({-0.180F, -0.32F}, {0.145F, 0.078F});
  builder.rect({0.155F, -0.32F}, {0.145F, 0.078F});
  builder.rect({-0.290F, -0.15F}, {0.035F, 0.078F});
  builder.rect({-0.020F, -0.15F}, {0.185F, 0.078F});
  builder.rect({0.255F, -0.15F}, {0.050F, 0.078F});
  builder.rect({-0.180F, 0.02F}, {0.145F, 0.078F});
  builder.rect({0.105F, 0.02F}, {0.100F, 0.078F});
  builder.rect({-0.24F, 0.19F}, {0.085F, 0.078F});
  builder.rect({0.13F, 0.25F}, {0.115F, 0.070F}, 0.55F);
  builder.rect({0.33F, 0.09F}, {0.070F, 0.055F}, -0.75F);
  builder.end_glyph(k_glyph_extrusion);
}

void add_axe(GlyphBuilder& builder) {
  const std::array<QVector2D, 5> bit = {{
      {0.06F, 0.345F},
      {0.30F, 0.325F},
      {0.44F, 0.20F},
      {0.42F, 0.02F},
      {0.06F, 0.19F},
  }};

  builder.bar({0.0F, 0.32F}, {0.0F, -0.38F}, 0.092F);
  builder.rect({0.005F, 0.25F}, {0.075F, 0.095F});
  builder.convex(bit);
}

void build_chop_wood(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.set_transform({-0.03F, 0.0F}, 0.30F);
  add_axe(builder);
  builder.reset_transform();
  builder.end_glyph(k_glyph_extrusion);
}

void add_pickaxe(GlyphBuilder& builder) {

  builder.bar({0.0F, 0.24F}, {0.0F, -0.38F}, 0.092F);

  for (int side = 0; side < 2; ++side) {
    float const sign = side == 0 ? -1.0F : 1.0F;
    builder.quad(
        {0.0F, 0.30F}, {sign * 0.19F, 0.245F}, {sign * 0.17F, 0.120F}, {0.0F, 0.165F});
    builder.quad({sign * 0.19F, 0.245F},
                 {sign * 0.34F, 0.135F},
                 {sign * 0.29F, 0.020F},
                 {sign * 0.17F, 0.120F});
    builder.tri({sign * 0.34F, 0.135F}, {sign * 0.45F, -0.10F}, {sign * 0.29F, 0.020F});
  }
}

void build_mine_stone(GlyphBuilder& builder) {
  builder.begin_glyph();

  builder.set_transform({0.0F, -0.02F}, -0.34F);
  add_pickaxe(builder);
  builder.reset_transform();
  builder.end_glyph(k_glyph_extrusion);
}

void build_mine_iron(GlyphBuilder& builder) {
  const std::array<QVector2D, 4> lower = {{
      {-0.40F, -0.32F},
      {0.36F, -0.32F},
      {0.28F, -0.11F},
      {-0.32F, -0.11F},
  }};
  const std::array<QVector2D, 4> upper = {{
      {-0.14F, -0.03F},
      {0.42F, -0.03F},
      {0.34F, 0.18F},
      {-0.06F, 0.18F},
  }};
  builder.begin_glyph();
  builder.convex(lower);
  builder.convex(upper);
  builder.end_glyph(k_glyph_extrusion);

  builder.set_layer(GlyphLayer::Accent);
  builder.set_depth(k_glyph_detail_depth);
  builder.bar({0.04F, 0.115F}, {0.22F, 0.115F}, 0.036F);
  builder.bar({-0.22F, -0.175F}, {0.04F, -0.175F}, 0.036F);
}

void build_harvest_grain(GlyphBuilder& builder) {

  builder.begin_glyph();
  builder.bar({-0.24F, -0.34F}, {-0.06F, 0.06F}, 0.070F);
  builder.bar({0.06F, -0.36F}, {0.14F, 0.02F}, 0.070F);
  builder.bar({0.30F, -0.34F}, {0.32F, 0.04F}, 0.070F);
  for (float const x : {-0.06F, 0.14F, 0.32F}) {
    builder.disc({x, 0.14F}, 0.085F, 12);
    builder.disc({x - 0.07F, 0.05F}, 0.060F, 10);
    builder.disc({x + 0.07F, 0.05F}, 0.060F, 10);
    builder.disc({x - 0.05F, 0.22F}, 0.050F, 10);
    builder.disc({x + 0.05F, 0.22F}, 0.050F, 10);
    builder.tri({x - 0.03F, 0.24F}, {x + 0.03F, 0.24F}, {x, 0.36F});
  }
  builder.bar({-0.30F, -0.30F}, {0.38F, -0.30F}, 0.040F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_slaughter_sheep(GlyphBuilder& builder) {
  const std::array<QVector2D, 5> haunch = {{
      {-0.32F, -0.30F},
      {0.20F, -0.30F},
      {0.32F, -0.06F},
      {0.12F, 0.12F},
      {-0.30F, 0.02F},
  }};
  builder.begin_glyph();
  builder.convex(haunch);
  builder.bar({0.20F, 0.06F}, {0.40F, 0.30F}, 0.090F);
  builder.disc({0.42F, 0.32F}, 0.075F, 12);
  builder.bar({-0.34F, 0.36F}, {-0.06F, 0.08F}, 0.052F);
  builder.bar({-0.40F, 0.30F}, {-0.28F, 0.42F}, 0.048F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_auto_gather(GlyphBuilder& builder) {
  const std::array<QVector2D, 4> pile = {{
      {-0.26F, -0.36F},
      {0.26F, -0.36F},
      {0.16F, -0.14F},
      {-0.16F, -0.14F},
  }};
  builder.begin_glyph();
  builder.convex(pile);
  for (int side = 0; side < 2; ++side) {
    float const sign = side == 0 ? -1.0F : 1.0F;
    builder.bar({sign * 0.35F, 0.38F}, {sign * 0.22F, 0.14F}, 0.086F);
    builder.arrow_head(
        {sign * 0.129F, -0.027F}, {-sign * 0.478F, -0.878F}, 0.20F, 0.150F);
  }
  builder.end_glyph(k_glyph_extrusion);
}

void build_ferry(GlyphBuilder& builder) {
  const std::array<QVector2D, 5> wave = {{
      {-0.36F, -0.28F},
      {-0.18F, -0.20F},
      {0.00F, -0.28F},
      {0.18F, -0.20F},
      {0.36F, -0.28F},
  }};
  builder.begin_glyph();
  builder.rect({0.00F, 0.02F}, {0.34F, 0.075F});
  builder.bar({-0.22F, 0.12F}, {-0.22F, -0.08F}, 0.070F);
  builder.bar({0.22F, 0.12F}, {0.22F, -0.08F}, 0.070F);
  builder.bar({0.00F, 0.40F}, {0.00F, 0.09F}, 0.070F);
  builder.polyline(wave, 0.090F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_deliver(GlyphBuilder& builder) {
  const std::array<QVector2D, 4> crate = {{
      {-0.28F, -0.34F},
      {0.28F, -0.34F},
      {0.24F, -0.05F},
      {-0.24F, -0.05F},
  }};
  builder.begin_glyph();
  builder.convex(crate);
  builder.rect({0.0F, 0.005F}, {0.30F, 0.058F});
  builder.bar({0.0F, 0.42F}, {0.0F, 0.24F}, 0.100F);
  builder.arrow_head({0.0F, 0.11F}, {0.0F, -1.0F}, 0.16F, 0.145F);
  builder.end_glyph(k_glyph_extrusion);

  builder.set_layer(GlyphLayer::Accent);
  builder.set_depth(k_glyph_detail_depth);
  builder.bar({-0.17F, -0.21F}, {0.17F, -0.21F}, 0.044F);
}

void build_heal(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.bar({0.0F, -0.30F}, {0.0F, 0.30F}, 0.170F);
  builder.bar({-0.29F, 0.0F}, {0.29F, 0.0F}, 0.160F);
  builder.end_glyph(k_glyph_extrusion);
}

void build_train(GlyphBuilder& builder) {
  const std::array<QVector2D, 4> upper = {{
      {-0.20F, 0.22F},
      {0.20F, 0.22F},
      {0.035F, -0.025F},
      {-0.035F, -0.025F},
  }};
  const std::array<QVector2D, 4> lower = {{
      {-0.20F, -0.22F},
      {0.20F, -0.22F},
      {0.035F, 0.025F},
      {-0.035F, 0.025F},
  }};
  builder.begin_glyph();
  builder.convex(upper);
  builder.convex(lower);
  builder.rect({0.0F, 0.29F}, {0.26F, 0.070F});
  builder.rect({0.0F, -0.29F}, {0.26F, 0.070F});
  builder.end_glyph(k_glyph_extrusion);

  builder.set_layer(GlyphLayer::Accent);
  builder.set_depth(k_glyph_detail_depth);
  builder.tri({-0.115F, -0.175F}, {0.115F, -0.175F}, {0.0F, -0.035F});
}

void build_blocked(GlyphBuilder& builder) {
  const std::array<QVector2D, 6> warning = {{
      {-0.06F, 0.34F},
      {0.06F, 0.34F},
      {0.34F, -0.19F},
      {0.29F, -0.27F},
      {-0.29F, -0.27F},
      {-0.34F, -0.19F},
  }};
  builder.begin_glyph();
  builder.convex(warning);
  builder.end_glyph(k_glyph_extrusion);

  builder.set_layer(GlyphLayer::Outline);
  builder.set_depth(k_glyph_detail_depth);
  builder.bar({0.0F, 0.17F}, {0.0F, -0.04F}, 0.094F);
  builder.disc({0.0F, -0.14F}, 0.060F, 12);
}

void build_idle(GlyphBuilder& builder) {
  builder.begin_glyph();
  builder.disc({-0.30F, 0.0F}, 0.115F, 16);
  builder.disc({0.0F, 0.0F}, 0.115F, 16);
  builder.disc({0.30F, 0.0F}, 0.115F, 16);
  builder.end_glyph(k_glyph_extrusion);
}

} // namespace

auto indicator_has_glyph(IndicatorKind kind) noexcept -> bool {
  return style_for(kind).has_glyph;
}

auto indicator_base_color(IndicatorKind kind) noexcept -> QVector3D {
  return style_for(kind).color;
}

auto indicator_color(IndicatorKind kind, IndicatorState state) noexcept -> QVector3D {
  QVector3D const base = indicator_base_color(kind);
  switch (state) {
  case IndicatorState::Active:
    return base;
  case IndicatorState::Queued:

    return base * 0.80F + QVector3D(0.06F, 0.06F, 0.07F);
  case IndicatorState::Unavailable:
    return base * 0.35F + QVector3D(1.0F, 0.30F, 0.22F) * 0.65F;
  case IndicatorState::Interrupted:
    return base * 0.40F + QVector3D(1.0F, 0.72F, 0.24F) * 0.60F;
  case IndicatorState::Locked:

    return base * 0.45F + QVector3D(0.98F, 0.86F, 0.42F) * 0.55F;
  }
  return base;
}

auto indicator_state_alpha(IndicatorState state) noexcept -> float {
  switch (state) {
  case IndicatorState::Active:
    return k_indicator_alpha;
  case IndicatorState::Queued:
    return k_indicator_alpha * 0.78F;
  case IndicatorState::Unavailable:
  case IndicatorState::Interrupted:
  case IndicatorState::Locked:
    return k_indicator_alpha;
  }
  return k_indicator_alpha;
}

auto build_indicator_glyph(IndicatorKind kind) -> GlyphBuilder {
  GlyphBuilder builder;
  builder.set_normal_style(GlyphNormal::Front);
  builder.reset_transform();
  builder.set_layer(GlyphLayer::Glyph);
  builder.set_depth(k_glyph_face_depth);
  std::size_t const glyph_start = builder.vertex_mark();

  switch (kind) {
  case IndicatorKind::Idle:
    build_idle(builder);
    break;
  case IndicatorKind::Move:
    build_move(builder);
    break;
  case IndicatorKind::Attack:
    build_attack(builder);
    break;
  case IndicatorKind::Patrol:
    build_patrol(builder);
    break;
  case IndicatorKind::Guard:
    build_guard(builder);
    break;
  case IndicatorKind::Hold:
    build_hold(builder);
    break;
  case IndicatorKind::Construct:
    build_construct(builder);
    break;
  case IndicatorKind::Repair:
    build_repair(builder);
    break;
  case IndicatorKind::Dismantle:
    build_dismantle(builder);
    break;
  case IndicatorKind::ChopWood:
    build_chop_wood(builder);
    break;
  case IndicatorKind::MineStone:
    build_mine_stone(builder);
    break;
  case IndicatorKind::MineIron:
    build_mine_iron(builder);
    break;
  case IndicatorKind::HarvestGrain:
    build_harvest_grain(builder);
    break;
  case IndicatorKind::SlaughterSheep:
    build_slaughter_sheep(builder);
    break;
  case IndicatorKind::AutoGather:
    build_auto_gather(builder);
    break;
  case IndicatorKind::Deliver:
    build_deliver(builder);
    break;
  case IndicatorKind::Heal:
    build_heal(builder);
    break;
  case IndicatorKind::Train:
    build_train(builder);
    break;
  case IndicatorKind::Blocked:
    build_blocked(builder);
    break;
  case IndicatorKind::Ferry:
    build_ferry(builder);
    break;
  }

  builder.center_since(glyph_start);
  builder.fit_since(glyph_start, k_glyph_fit_radius);
  builder.normalize_extent(0.5F);
  return builder;
}

auto build_layout_glyph(LayoutIndicator kind) -> GlyphBuilder {
  GlyphBuilder builder;
  builder.begin_glyph();
  switch (kind) {
  case LayoutIndicator::Testudo:
    builder.rect({0.0F, 0.25F}, {0.40F, 0.075F});
    builder.rect({-0.18F, -0.10F}, {0.13F, 0.18F});
    builder.rect({0.18F, -0.10F}, {0.13F, 0.18F});
    break;
  case LayoutIndicator::ShieldWall:
    for (float x : {-0.30F, 0.0F, 0.30F}) {
      builder.rect({x, 0.0F}, {0.095F, 0.24F});
    }
    break;
  case LayoutIndicator::Wedge:
    builder.bar({-0.35F, -0.23F}, {0.04F, 0.23F}, 0.17F);
    builder.bar({0.35F, -0.23F}, {-0.04F, 0.23F}, 0.17F);
    break;
  case LayoutIndicator::LooseOrder:
    for (float x : {-0.30F, 0.0F, 0.30F}) {
      builder.disc({x, 0.16F}, 0.09F, 8);
    }
    builder.disc({-0.15F, -0.16F}, 0.09F, 8);
    builder.disc({0.15F, -0.16F}, 0.09F, 8);
    break;
  }
  builder.end_glyph(k_glyph_extrusion);
  builder.center_since(0);
  builder.normalize_extent(0.5F);
  return builder;
}

auto ModeIndicator::mesh_for(int mode_type) -> Render::GL::Mesh* {
  if (mode_type < 0 || mode_type > static_cast<int>(LayoutIndicator::LooseOrder)) {
    return nullptr;
  }
  auto const index = static_cast<std::size_t>(mode_type);
  return Render::GL::SharedGeometryCache::instance().get_or_build(
      Render::GL::geometry_key("geom/mode_indicator", index), [index] {
        return index < k_indicator_kind_count
                   ? build_indicator_glyph(static_cast<IndicatorKind>(index)).build()
                   : build_layout_glyph(static_cast<LayoutIndicator>(index)).build();
      });
}

} // namespace Render::Geom
