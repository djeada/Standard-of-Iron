#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"

namespace Render::GL::BackendPipelines {

// A corner of a tree or of a smaller plant, and what its shader has to know of it.
struct FoliageVertex {
  QVector3D position;
  QVector3D normal;
  // The number of the spray it belongs to. The fraction runs across a twig or a leaf,
  // from edge to edge, and on wood around the stem.
  float spray{0.0F};
  // 0 where a spray grows out of the wood, 1 at its tips. On wood the way up the stem.
  float along{0.0F};
  // How much of the sky a leaf sees: 0 in the heart of the crown, 1 all outside. What
  // is no green leaf adds its kind to that, and wood has k_wood alone.
  float open{0.0F};
};

inline constexpr float k_wood = -1.0F;
inline constexpr float k_green = 0.0F;
inline constexpr float k_dry = 2.0F;
inline constexpr float k_bloom = 4.0F;

struct FoliageMesh {
  std::vector<FoliageVertex> vertices;
  std::vector<std::uint16_t> indices;
};

// How a plant is grown: leaf by leaf, or as whole boughs of the same outline. Those are
// for its shadow and for woods on the horizon. Seen any closer they are scraps of
// paper.
enum class Leafage : std::uint8_t {
  EveryLeaf,
  WholeBoughs
};

// A plant and its coarser versions, of which its whole boughs are the last.
struct FoliageModel {
  std::vector<FoliageVertex> vertices;
  std::vector<std::uint32_t> indices;
  DetailLevels levels;
};
[[nodiscard]] auto foliage_model(const FoliageMesh& every_leaf,
                                 const FoliageMesh& whole_boughs) -> FoliageModel;

// Leaves that turn on by the golden angle never lie on top of each other.
inline constexpr float k_golden_turn = 2.39996F;

// The same share between 0 and 1 for the same number, every time.
[[nodiscard]] auto chance(unsigned seed) -> float;
[[nodiscard]] auto chance(unsigned seed, float low, float high) -> float;

// The rounded shape a crown or a bough has as a whole. Its leaves are lit as parts of
// that shape: lit each by itself they would only flicker.
struct Crown {
  QVector3D middle;
  QVector3D radii{1.0F, 1.0F, 1.0F};

  [[nodiscard]] auto outward(const QVector3D& at) const -> QVector3D;
};

// Grows plants out of wood, leaves by the blade, the tuft and the spray, and the dark
// mass behind them.
// Every leaf is a real one. There are no cut-out pictures, whose edges crawl. Seen up
// close a twig may still be split into leaflets by its shader (foliage_leaflet()).
class FoliageBuilder {
public:
  explicit FoliageBuilder(Leafage leafage = Leafage::EveryLeaf)
      : m_leafage(leafage) {}

  struct Joint {
    QVector3D at;
    float radius{0.0F};
  };
  // A stem or a limb through some joints. `ridge` is how gnarled it is.
  void limb(std::span<const Joint> joints, unsigned sides, float ridge, unsigned seed);

  // A flat spray with twigs on both sides of its rib: a fir's bough, a cypress's
  // plume, a fern's leaf.
  struct Spray {
    QVector3D base;
    QVector3D tip;
    // Which side is its upper one.
    QVector3D up{0.0F, 1.0F, 0.0F};
    // How far its middle arches above the straight line to the tip.
    float arch{0.0F};
    // How far its longest twigs reach from the rib, and how far they hang below it.
    float width{0.1F};
    float fold{0.3F};
    // How far each twig points ahead, in steps between two twigs.
    float sweep{0.9F};
    unsigned twigs{5};
    float open_base{0.1F};
    float open_tip{1.0F};
    float kind{k_green};
  };
  void spray(const Spray& shape, const Crown& crown, unsigned seed);

  // Narrow leaves that fan out from one point, each a little folded along its rib.
  struct Tuft {
    QVector3D at;
    // The way it grows, as a unit vector.
    QVector3D out{0.0F, 1.0F, 0.0F};
    float length{0.1F};
    // Of one leaf, from its rib to its edge.
    float width{0.02F};
    // How far the leaves lean away from `out`: 0 not at all, 1 to a right angle.
    float spread{0.7F};
    unsigned leaves{6};
    float open_base{0.3F};
    float open_tip{1.0F};
    float kind{k_green};
  };
  void tuft(const Tuft& shape, const Crown& crown, unsigned seed);

  // One long leaf that bends over: a reed's, an iris's.
  struct Blade {
    QVector3D base;
    QVector3D tip;
    float arch{0.0F};
    float width{0.03F};
    float open_base{0.2F};
    float open_tip{1.0F};
    float kind{k_green};
  };
  void blade(const Blade& shape, const Crown& crown, unsigned seed);

  // The mass of a crown behind its leaves. `along` is 0 all over it, by which its
  // shader knows it.
  void heart(const Crown& shape, float open, unsigned seed);

  // A heart with tufts all over it that lean every which way.
  struct Cloud {
    QVector3D middle;
    QVector3D radii;
    unsigned tufts{20};
  };
  struct Leaves {
    unsigned in_a_tuft{7};
    float length{0.1F};
    float width{0.02F};
    // How open the mass behind them is.
    float heart{0.54F};
  };
  // The crown of an olive, a bush. It is dark where two clouds meet, and no leaves are
  // spent on what lies inside another one.
  void clouds(std::span<const Cloud> all,
              const Leaves& leaves,
              const Crown& crown,
              unsigned seed);

  [[nodiscard]] auto finish() -> FoliageMesh;

private:
  // What to write for a place `across` a twig of the spray that is being grown.
  [[nodiscard]] auto place(float across) const -> float;
  auto corner(const FoliageVertex& vertex) -> unsigned;
  // Wound to face the way the normals at its corners point.
  void triangle(unsigned a, unsigned b, unsigned c);
  // `open` tells how open a place is before its own bulges take their share.
  void heart(const Crown& shape,
             const std::function<float(const QVector3D&)>& open,
             unsigned seed);

  [[nodiscard]] auto grows_every_leaf() const -> bool {
    return m_leafage == Leafage::EveryLeaf;
  }

  Leafage m_leafage;
  FoliageMesh m_mesh;
  unsigned m_sprays{0};
};

} // namespace Render::GL::BackendPipelines
