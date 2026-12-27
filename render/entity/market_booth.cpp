#include "render/entity/market_booth.h"

#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"

namespace Render::GL {
namespace {

constexpr float k_overhang = 0.055F;
constexpr QVector3D k_rope{0.62F, 0.45F, 0.24F};

class BoothBuilder {
public:
  BoothBuilder(BuildingArchetypeDesc& desc, const MarketBooth& booth)
      : m_desc(desc)
      , m_booth(booth) {}

  void build() {
    add_frame();
    add_counter();
    add_tent();
    add_curtain();
  }

private:
  void block(float u,
             float y,
             float w,
             float half_u,
             float half_y,
             float half_w,
             const QVector3D& color) {
    m_desc.add_box(m_booth.at(u, y, w),
                   m_booth.along_z ? QVector3D(half_w, half_y, half_u)
                                   : QVector3D(half_u, half_y, half_w),
                   color,
                   k_building_state_mask_intact);
  }

  // Peeled poles in the ground, a longer one across their tops and rope round the
  // joints.
  void add_frame() {
    const float corner_u = m_booth.half_run;
    const float corner_w = m_booth.half_depth;
    int stick = 0;
    const auto pole = [&](const QVector3D& foot, const QVector3D& head, float radius) {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      m_desc.add_axial_mesh(rough_pole_mesh,
                            foot,
                            head,
                            radius,
                            weathered(m_booth.timber, m_booth.seed + stick++, 0.16F),
                            k_building_state_mask_intact);
    };
    const auto lash = [&](const QVector3D& at, float radius) {
      BuildingPartMaterial const rope(m_desc, k_building_material_cloth);
      m_desc.add_axial_mesh(lashing_mesh,
                            at - QVector3D(0.0F, radius * 1.4F, 0.0F),
                            at + QVector3D(0.0F, radius * 1.4F, 0.0F),
                            radius * 1.30F,
                            k_rope,
                            k_building_state_mask_intact);
    };
    for (const float u : {-corner_u, corner_u}) {
      const float aside = u > 0.0F ? 0.018F : -0.018F;
      for (const float w : {-corner_w, corner_w}) {
        const float out = w > 0.0F ? 0.020F : -0.020F;
        pole(m_booth.at(u + aside, m_booth.ground, w + out),
             m_booth.at(u, m_booth.eave + 0.035F, w),
             0.017F);
        lash(m_booth.at(u, m_booth.eave - 0.004F, w), 0.017F);
      }
      pole(m_booth.at(u + aside, m_booth.ground, 0.0F),
           m_booth.at(u, m_booth.ridge + 0.030F, 0.0F),
           0.019F);
      lash(m_booth.at(u, m_booth.ridge - 0.012F, 0.0F), 0.020F);
    }
    pole(
        m_booth.at(
            -m_booth.half_run - k_overhang - 0.05F, m_booth.ridge - 0.026F, 0.0F),
        m_booth.at(m_booth.half_run + k_overhang + 0.06F, m_booth.ridge - 0.022F, 0.0F),
        0.017F);
  }

  // A cloth hangs over the front of the counter and hides the boards.
  void add_counter() {
    const float w = m_booth.counter_w();
    const float top = m_booth.counter_top;
    constexpr float k_board = 0.018F;
    {
      BuildingPartMaterial const wood(m_desc, k_building_material_wood);
      const float body = (top - k_board - m_booth.ground) * 0.5F;
      block(0.0F,
            m_booth.ground + body,
            w,
            m_booth.half_run - 0.07F,
            body,
            0.070F,
            m_booth.timber_dark);
      block(0.0F,
            top - (k_board * 0.5F),
            w,
            m_booth.half_run - 0.04F,
            k_board * 0.5F,
            0.095F,
            m_booth.timber);
    }
    const float half = m_booth.half_run - 0.05F;
    const float face = w + 0.100F;
    hang({.back_from = m_booth.at(-half, top - 0.004F, face - 0.004F),
          .back_to = m_booth.at(half, top - 0.004F, face - 0.004F),
          .front_from = m_booth.at(-half, top - 0.10F, face + 0.004F),
          .front_to = m_booth.at(half, top - 0.10F, face + 0.004F),
          .sag = 0.0F,
          .droop = 0.0F,
          .fall = 0.055F,
          .ripple = 0.010F,
          .folds = 6,
          .seed = m_booth.seed + 2,
          .dyed = !m_booth.dyed});
  }

  // One cloth thrown over the ridge pole and tied down to the corner poles.
  void add_tent() {
    const float run = m_booth.half_run + k_overhang;
    const float reach = m_booth.half_depth + 0.012F;
    for (const float side : {-1.0F, 1.0F}) {
      const auto uneven = [&](int corner) {
        return (decay_hash(m_booth.seed + corner + (side > 0.0F ? 2 : 0)) - 0.5F) *
               0.030F;
      };
      hang({.back_from = m_booth.at(-run, m_booth.ridge + 0.014F, 0.0F),
            .back_to = m_booth.at(run, m_booth.ridge + 0.014F, 0.0F),
            .front_from = m_booth.at(-run, m_booth.eave + uneven(5), side * reach),
            .front_to = m_booth.at(run, m_booth.eave + uneven(6), side * reach),
            .sag = 0.055F,
            .droop = 0.040F,
            .fall = 0.070F,
            .ripple = 0.009F,
            .folds = 4,
            .seed = m_booth.seed + (side > 0.0F ? 1 : 0),
            .dyed = m_booth.dyed});
    }
  }

  void add_curtain() {
    const float half = m_booth.half_run - 0.02F;
    const float w = -m_booth.half_depth + 0.025F;
    const float foot = m_booth.ground + 0.16F;
    hang({.back_from = m_booth.at(-half, m_booth.eave - 0.02F, w),
          .back_to = m_booth.at(half, m_booth.eave - 0.02F, w),
          .front_from = m_booth.at(-half, foot, w - 0.015F),
          .front_to = m_booth.at(half, foot, w - 0.015F),
          .sag = 0.0F,
          .droop = 0.0F,
          .fall = 0.09F,
          .ripple = 0.020F,
          .folds = 6,
          .seed = m_booth.seed + 3});
  }

  void hang(const BuildingSheet& sheet) {
    m_desc.add_palette_cloth(sheet, m_booth.cloth_slot, BuildingStateMask::Normal);
  }

  BuildingArchetypeDesc& m_desc;
  const MarketBooth& m_booth;
};

} // namespace

void add_market_booth(BuildingArchetypeDesc& desc, const MarketBooth& booth) {
  BoothBuilder(desc, booth).build();
}

} // namespace Render::GL
