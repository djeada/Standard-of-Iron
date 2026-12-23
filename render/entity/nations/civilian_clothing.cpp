#include "render/entity/nations/civilian_clothing.h"

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/equipment/armor/sheet_mesh.h"
#include "render/equipment/armor/torso_local_archetype_utils.h"
#include "render/equipment/attachment_builder.h"
#include "render/frame/render_archetype.h"
#include "render/geom/garment_shell.h"
#include "render/geom/primitives.h"

namespace Render::GL::CivilianClothing {
namespace {

constexpr std::uint8_t k_gem = 0;
constexpr std::uint8_t k_dye = 1;
constexpr std::uint8_t k_gold = 2;

// The tunic underneath is already skinned. Only the folded sash and the
// cincture need extra fabric. Keep the sash tucked under both ends.
struct WrapFabric {
  std::unique_ptr<Mesh> sash;
  std::unique_ptr<Mesh> belt;

  WrapFabric(bool carthage, bool feminine, bool minimal) {
    constexpr unsigned radial = 32;
    float const w = feminine ? 0.132F : 0.158F;
    float const d = feminine ? 0.084F : 0.098F;
    auto const form = make_garment_shell(
        {{0.110F, w, d, 0.001F},
         {0.158F, w + 0.006F, d + 0.005F, 0.002F},
         {0.280F, feminine ? 0.150F : 0.188F, feminine ? 0.103F : 0.111F, 0.008F},
         {feminine ? 0.327F : 0.352F,
          feminine ? 0.161F : 0.202F,
          feminine ? 0.111F : 0.124F,
          feminine ? 0.011F : 0.008F},
         {feminine ? 0.376F : 0.397F,
          feminine ? 0.169F : 0.216F,
          feminine ? 0.104F : 0.116F,
          0.006F},
         {feminine ? 0.410F : 0.452F,
          feminine ? 0.190F : 0.251F,
          feminine ? 0.093F : 0.109F,
          0.005F}},
        radial,
        minimal ? 1U : 3U);
    float const side = carthage ? -1.0F : 1.0F;
    constexpr float front = std::numbers::pi_v<float> * 0.5F;
    sash = make_garment_sash(*form,
                             radial,
                             0.110F,
                             front - 0.66F * side,
                             front + 0.55F * side,
                             carthage ? 0.188F : 0.28F);
    belt = make_garment_shell({{0.061F, d + 0.014F, w + 0.033F},
                               {0.073F, d + 0.018F, w + 0.027F},
                               {0.088F, d + 0.014F, w + 0.019F},
                               {0.103F, d + 0.013F, w + 0.015F},
                               {0.120F, d + 0.014F, w + 0.014F},
                               {0.131F, d + 0.016F, w + 0.015F},
                               {0.136F, d - 0.003F, w - 0.002F}},
                              minimal ? 16U : radial,
                              minimal ? 1U : 2U,
                              false,
                              0,
                              GarmentDetail::Belt);
  }

  void add_to(RenderArchetypeBuilder& builder) const {
    builder.add_palette_mesh(sash.get(), QMatrix4x4{}, k_dye);
    QMatrix4x4 front_buckle;
    front_buckle.rotate(90.0F, 0.0F, 1.0F, 0.0F);
    builder.add_palette_mesh(belt.get(), front_buckle, k_dye);
  }
};

struct Wrap {
  WrapFabric full;
  WrapFabric minimal;
  RenderArchetype archetype;

  Wrap(const char* name, bool carthage, bool feminine)
      : full(carthage, feminine, false)
      , minimal(carthage, feminine, true) {
    RenderArchetypeBuilder builder(name);
    full.add_to(builder);
    builder.use_lod(RenderArchetypeLod::Minimal);
    minimal.add_to(builder);
    archetype = std::move(builder).build();
  }
};

// The outer edge sweeps down from the pinned shoulder. The higher rings
// converge on the neckline, with the woven border following the folds.
auto shoulder_wrap(bool carthage,
                   bool feminine,
                   bool minimal) -> std::unique_ptr<Mesh> {
  constexpr std::array<GarmentSection, 11> tunic{{{0.396F, 0.240F, 0.132F},
                                                  {0.408F, 0.245F, 0.135F},
                                                  {0.422F, 0.249F, 0.134F},
                                                  {0.440F, 0.256F, 0.129F},
                                                  {0.455F, 0.260F, 0.128F},
                                                  {0.480F, 0.263F, 0.119F},
                                                  {0.499F, 0.245F, 0.110F},
                                                  {0.513F, 0.205F, 0.096F},
                                                  {0.526F, 0.159F, 0.084F},
                                                  {0.539F, 0.095F, 0.072F},
                                                  {0.542F, 0.051F, 0.046F}}};
  constexpr std::array<GarmentSection, 11> dress{{{0.355F, 0.170F, 0.118F},
                                                  {0.369F, 0.176F, 0.120F},
                                                  {0.387F, 0.184F, 0.116F},
                                                  {0.402F, 0.192F, 0.110F},
                                                  {0.420F, 0.199F, 0.106F},
                                                  {0.435F, 0.202F, 0.099F},
                                                  {0.449F, 0.185F, 0.092F},
                                                  {0.463F, 0.158F, 0.083F},
                                                  {0.478F, 0.121F, 0.076F},
                                                  {0.493F, 0.077F, 0.063F},
                                                  {0.509F, 0.044F, 0.043F}}};
  auto const& profile = feminine ? dress : tunic;
  SheetGrid grid;
  grid.rows = minimal ? 6 : profile.size();
  grid.columns = minimal ? 17 : 41;
  for (int row = 0; row < grid.rows; ++row) {
    auto const& ring = profile[minimal ? row * 2 : row];
    float const v =
        (ring.y - profile.front().y) / (profile.back().y - profile.front().y);
    float const edge = 1.0F - v;
    for (int col = 0; col < grid.columns; ++col) {
      float const angle =
          std::numbers::pi_v<float> * (2.0F * col / (grid.columns - 1) - 1.0F);
      float const x = std::sin(angle);
      float const z = std::cos(angle);
      float const pin = carthage ? x : -x;
      float const lift = (feminine ? 0.043F : 0.067F) * x * x + 0.017F * pin +
                         (carthage ? 0.008F : 0.0F);
      float const crease = edge * (0.0035F * std::cos(10.0F * angle + v * 1.7F));
      grid.positions.emplace_back((ring.width + crease) * x,
                                  ring.y + edge * lift,
                                  0.004F + (ring.depth + crease) * z);
      grid.uvs.emplace_back(static_cast<float>(GarmentDetail::Hem) + 0.50F + 0.49F * x,
                            v);
    }
  }
  return make_thick_sheet_mesh(grid, false, 0.006F);
}

struct Mantle {
  std::unique_ptr<Mesh> full;
  std::unique_ptr<Mesh> minimal;
  RenderArchetype archetype;

  Mantle(const char* name, bool carthage, bool feminine)
      : full(shoulder_wrap(carthage, feminine, false))
      , minimal(shoulder_wrap(carthage, feminine, true)) {
    RenderArchetypeBuilder builder(name);
    builder.add_palette_mesh(full.get(), QMatrix4x4{}, k_dye);
    float const side = carthage ? 1.0F : -1.0F;
    QMatrix4x4 pin;
    if (feminine) {
      pin.translate(side * 0.084F, 0.412F, 0.106F);
    } else {
      pin.translate(side * 0.112F, 0.460F, 0.119F);
    }
    pin.rotate(side * 16.0F, 0.0F, 1.0F, 0.0F);
    pin.rotate(-16.0F, 1.0F, 0.0F, 0.0F);
    QMatrix4x4 rim = pin;
    rim.scale(0.024F, 0.024F, 0.016F);
    builder.add_palette_mesh(get_unit_sphere(8, 14), rim, k_gold);
    pin.translate(0.0F, 0.0F, 0.014F);
    pin.scale(0.0115F, 0.0115F, 0.0095F);
    builder.add_palette_mesh(get_unit_sphere(6, 12), pin, k_gem);
    builder.use_lod(RenderArchetypeLod::Minimal);
    builder.add_palette_mesh(minimal.get(), QMatrix4x4{}, k_dye);
    builder.add_palette_mesh(get_unit_sphere(4, 6), rim, k_gold);
    archetype = std::move(builder).build();
  }
};

} // namespace

auto waist_wrap(bool carthage, bool feminine) -> const RenderArchetype& {
  static const Wrap wraps[2][2] = {
      {{"roman_waist_wrap", false, false}, {"roman_waist_wrap_woman", false, true}},
      {{"punic_waist_wrap", true, false}, {"punic_waist_wrap_woman", true, true}}};
  return wraps[carthage][feminine].archetype;
}

auto mantle(bool carthage, bool feminine) -> const RenderArchetype& {
  static const Mantle mantles[2][2] = {{{"roman_civilian_mantle", false, false},
                                        {"roman_civilian_mantle_woman", false, true}},
                                       {{"carthage_civilian_sash", true, false},
                                        {"carthage_civilian_sash_woman", true, true}}};
  return mantles[carthage][feminine].archetype;
}

auto fit(const RenderArchetype& garment,
         std::uint16_t chest,
         std::uint8_t base_role) -> Render::Creature::StaticAttachmentSpec {
  using Render::Humanoid::HumanoidBone;
  auto const spine = static_cast<std::uint16_t>(HumanoidBone::Spine);
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &garment,
      .socket_bone_index = chest,
      .unit_local_pose_at_bind = Render::Humanoid::humanoid_bind_palette()[spine],
  });
  spec.palette_role_remap[k_gem] = base_role;
  spec.palette_role_remap[k_dye] = static_cast<std::uint8_t>(base_role + 1U);
  spec.palette_role_remap[k_gold] = Render::Humanoid::k_humanoid_metal_role;
  Render::GL::fit_armor_over_tunic(spec);
  return spec;
}
} // namespace Render::GL::CivilianClothing
