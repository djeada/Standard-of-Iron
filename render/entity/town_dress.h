#pragma once

#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <span>

#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_outlines.h"

// What the buildings of one town share, so that a stable and a market hall look as if
// the same masons had built them: the socle they stand on, their limewashed walls with
// openings of the nation's own shape, and the moulding that crowns them.
//
// A wall runs along x at `face` and looks towards `out` (1 is +z).
namespace Render::GL::Dress {

// What one nation builds with, everywhere in its towns.
struct Style {
  Outline::Head head{Outline::Head::Arch};
  // The dark base course and the pale stone of frames and crowns.
  QVector3D socle;
  QVector3D trim;
  QVector3D stone;
  QVector3D stone_shade;
  // Of yards and of terraces.
  QVector3D paving;
  QVector3D timber;
  QVector3D timber_light;
  QVector3D timber_dark;
  QVector3D tile;
  QVector3D tile_light;
  QVector3D tile_dark;

  // Carthage builds terraces behind a parapet and pillars, Rome pantiled gables and
  // round columns.
  [[nodiscard]] auto punic() const -> bool { return head == Outline::Head::Battered; }
};
[[nodiscard]] auto roman_style() -> const Style&;
[[nodiscard]] auto carthage_style() -> const Style&;

struct Wall {
  float x0{-1.0F};
  float x1{1.0F};
  float foot{0.0F};
  float top{1.0F};
  float face{0.0F};
  float out{1.0F};
  float thickness{0.08F};
  std::span<const Outline::Opening> openings;
  Outline::Break broken{};
};

void add_wall(BuildingArchetypeDesc& desc,
              const Style& style,
              const Wall& wall,
              BuildingStateMask states = BuildingStateMask::All);
// Rome frames an opening with dressed stone, Carthage paints a border round it.
void add_surrounds(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const Wall& wall,
                   float width,
                   BuildingStateMask states = BuildingStateMask::All);
// The dark base course, left out where the way through goes down to the ground.
void add_socle(BuildingArchetypeDesc& desc,
               const Style& style,
               const Wall& wall,
               float height,
               float proud,
               BuildingStateMask states = BuildingStateMask::All);

// A light too small to look into: its frame, a sill of pale stone, and in it either its
// boards or the dark, which lights up in the evening.
struct Window {
  // Where its middle lies along the wall.
  float at{0.0F};
  float half{0.12F};
  float sill{0.3F};
  float top{0.6F};
  float face{0.0F};
  float out{1.0F};
  // The wall looks along z (2) or along x (0).
  int axis{2};
  float frame{0.04F};
  float proud{0.028F};
  bool shut{false};
};
void add_window(BuildingArchetypeDesc& desc,
                const Style& style,
                const Window& window,
                BuildingStateMask states = BuildingStateMask::All);

// The head of a house door: a painted board in its owner's colours under a cornice.
// `opening` is the way through and `width` the breadth of the frame round it.
struct DoorHead {
  Outline::Opening opening;
  float face{0.0F};
  float width{0.05F};
  float board{0.06F};
  float cornice{0.05F};
};
void add_door_head(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const DoorHead& head,
                   BuildingStateMask states = k_building_state_mask_intact);

// Broad slabs, all but alike, with narrow joints between them.
struct Paving {
  float x0{-1.0F};
  float x1{1.0F};
  float z0{-1.0F};
  float z1{1.0F};
  float foot{0.0F};
  float top{0.1F};
  int across{5};
  int deep{5};
  int seed{0};
};
void add_paving(BuildingArchetypeDesc& desc, const Style& style, const Paving& paving);

// The nation's crown moulding along a wall, with the painted band under it.
struct Cornice {
  // It runs along x (0) or z (2).
  int axis{0};
  float x0{-1.0F};
  float x1{1.0F};
  float face{0.0F};
  float out{1.0F};
  float foot{1.0F};
  float height{0.12F};
  float flare{0.06F};
  // How far it reaches back from the face.
  float depth{0.04F};
  float band{0.05F};
};
void add_cornice(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Cornice& cornice,
                 BuildingStateMask states = BuildingStateMask::All);

// A section carried all the way round a block without a seam at its corners. Its first
// coordinate is measured outwards from the faces of the block, its second up from
// `foot`.
void add_ring(BuildingArchetypeDesc& desc,
              const BuildingOutline& section,
              const QVector3D& foot,
              float half_x,
              float half_z,
              const QVector3D& color,
              BuildingStateMask states = BuildingStateMask::All);

// The crown moulding all round a block. It is closed on top unless it reaches only so
// deep, which leaves a parapet.
struct Crown {
  QVector3D foot;
  float half_x{1.0F};
  float half_z{1.0F};
  float height{0.12F};
  float flare{0.06F};
  float depth{100.0F};
};
void add_crown(BuildingArchetypeDesc& desc,
               Outline::Head head,
               const Crown& crown,
               const QVector3D& color,
               BuildingStateMask states = BuildingStateMask::All);

// The painted band that runs round a block under its crown, on its walls only.
struct Band {
  QVector3D foot;
  float half_x{1.0F};
  float half_z{1.0F};
  float height{0.05F};
};
void add_band(BuildingArchetypeDesc& desc,
              const Band& band,
              BuildingStateMask states = BuildingStateMask::All);

// A wall without a way in. Shallow blind bays between its socle and its crown keep it
// from looking like the side of a box.
struct BlindWall {
  float x0{-1.0F};
  float x1{1.0F};
  float foot{0.0F};
  float socle_top{0.15F};
  float top{1.0F};
  float face{0.0F};
  float out{1.0F};
  float thickness{0.09F};
  // How deep the bays are, and how far the socle stands out.
  float relief{0.035F};
  float proud{0.016F};
  std::span<const Outline::Opening> bays;
};
void add_blind_wall(BuildingArchetypeDesc& desc,
                    const Style& style,
                    const BlindWall& wall);

// The narrow side of a building: a plain wall along z at x = `face`. It stands between
// the walls at its rear and its front and closes the corners over their ends.
struct EndWall {
  float face{1.0F};
  float out{1.0F};
  float rear{-1.0F};
  float front{1.0F};
  float foot{0.0F};
  float socle_top{0.15F};
  float top{1.0F};
  float thickness{0.09F};
  float proud{0.013F};
};
void add_end_wall(BuildingArchetypeDesc& desc, const Style& style, const EndWall& wall);

// What is left of four walls when a building has come down: broken courses over the
// dark socle, open where the way in was.
struct Ruin {
  float x0{-1.0F};
  float x1{1.0F};
  float rear{-1.0F};
  float front{1.0F};
  float way_from{0.0F};
  float way_to{0.0F};
  float foot{0.0F};
  // How high it still stands above its foot.
  float low{0.22F};
  float high{0.62F};
  float socle{0.15F};
  float thickness{0.09F};
  float stone{0.17F};
  int seed{0};
};
void add_ruin(BuildingArchetypeDesc& desc, const Style& style, const Ruin& ruin);

// What the ends of a terrace do.
enum class TerraceEnds {
  // The crown goes round the corners of a building that stands by itself.
  Crowned,
  // Party walls, their parapets in one plane with the walls under them.
  Walled,
  // It runs through to the terrace of its neighbour.
  Open
};

// A flat roof behind a parapet that flares into the nation's crown.
struct Terrace {
  // The faces of the walls under it.
  float x0{-1.0F};
  float x1{1.0F};
  float rear{-1.0F};
  float front{1.0F};
  // Where one stands on it, and where its parapet ends.
  float deck{1.0F};
  float top{1.1F};
  float crown{0.15F};
  float flare{0.06F};
  float rear_flare{0.035F};
  float parapet{0.07F};
  // The painted band under the crown.
  float band{0.05F};
  // So many low vaults lie on it side by side, each over one bay.
  int vaults{0};
  float vault_rise{0.15F};
  TerraceEnds ends{TerraceEnds::Crowned};
};
void add_terrace(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Terrace& terrace);

// A square pillar that leans in towards its neck: a dark foot, limewash, the painted
// band and the nation's crown. Gates hang on them, and water runs from them.
struct Pillar {
  QVector3D foot;
  float half{0.1F};
  // Where its crown begins. A broken one has none.
  float top{0.8F};
  float socle{0.09F};
  float crown{0.10F};
  float flare{0.042F};
};
void add_pillar(BuildingArchetypeDesc& desc,
                const Style& style,
                const Pillar& pillar,
                BuildingStateMask states = BuildingStateMask::All);

// What carries a beam: in Rome a round column that swells and tapers under its square
// abacus, in Carthage a pillar that narrows towards a flared head.
struct Support {
  QVector3D foot;
  float height{0.8F};
  float radius{0.05F};
};
void add_support(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Support& support);

// The low wall round a yard. It leans in from both sides under a rounded coping, or has
// lost that where it is broken.
struct YardWall {
  // It runs along x (0) or z (2), with its middle line at `across`.
  int axis{0};
  float across{0.0F};
  float from{-1.0F};
  float to{1.0F};
  float top{1.0F};
  float half{0.20F};
  bool broken{false};
};
void add_yard_wall(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const YardWall& wall);

// A plastered flue that ends in the crown of the house, black inside.
struct Flue {
  QVector3D foot;
  float half{0.060F};
  float top{0.5F};
  float crown{0.055F};
  float flare{0.024F};
};
void add_flue(BuildingArchetypeDesc& desc, const Style& style, const Flue& flue);

// What a house that stands by itself is raised on: a pale step, the dark socle of its
// walls, and a flight up to its door between two cheeks. On one of them burns the fire
// of the nation.
struct Footing {
  // Half its breadth, and that of the walls on it.
  float half{1.14F};
  float walls{1.02F};
  float step{0.09F};
  float top{0.20F};
  // Half the breadth of the flight.
  float way{0.33F};
};
void add_footing(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Footing& footing);

// Dressed stone at the four corners of a block, up to a height for each side of it.
struct Corners {
  QVector2D middle{0.0F, 0.0F};
  float half_x{1.0F};
  float half_z{1.0F};
  float foot{0.0F};
  float left_top{1.0F};
  float right_top{1.0F};
  float width{0.12F};
  float proud{0.012F};
};
void add_corners(BuildingArchetypeDesc& desc,
                 const Style& style,
                 const Corners& corners);

// A small room on a flat roof, where the stairs come up. Its door faces +z, so far from
// its middle.
void add_roof_room(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const Game::Visuals::Town::Block& room,
                   float deck,
                   float door = 0.0F);

// Cloth on four posts over a flat roof, for the evenings.
void add_roof_shade(BuildingArchetypeDesc& desc,
                    const Style& style,
                    const Game::Visuals::Town::Block& shade,
                    float deck);

// A room behind an opening, deep enough to look into.
struct Room {
  float x0{-0.3F};
  float x1{0.3F};
  float foot{0.0F};
  float top{0.7F};
  float front{0.0F};
  float out{1.0F};
  float depth{0.5F};
  // A passage has no back.
  bool through{false};
};
void add_room(BuildingArchetypeDesc& desc, const Room& room);

// Upright planks behind an opening, held by two rails.
void add_plank_door(BuildingArchetypeDesc& desc,
                    const Outline::Opening& opening,
                    float foot,
                    float z,
                    float out,
                    const QVector3D& timber,
                    int seed,
                    BuildingStateMask states = k_building_state_mask_intact);

// Hay or cut leaves as they lie when they are thrown down: steep below, round above.
void add_heap(BuildingArchetypeDesc& desc,
              const QVector3D& foot,
              float radius,
              float height,
              const QVector3D& color);

// Straw trodden out round a place, `half` its reach along x and z.
void add_straw(BuildingArchetypeDesc& desc,
               const QVector3D& middle,
               const QVector2D& half,
               const QVector3D& color,
               int seed);

// Woven cloth pegged to a wall or tied to poles behind, and tied to poles at its front.
struct Awning {
  float x0{-0.5F};
  float x1{0.5F};
  // The two edges, each a place in z and y.
  QVector2D back;
  QVector2D front;
  float sag{0.07F};
  float fall{0.06F};
  int ties{2};
  int seed{0};
  // See BuildingSheet.
  bool dyed{false};
  std::uint8_t cloth_slot{3};
};
[[nodiscard]] auto awning_sheet(const Awning& awning) -> BuildingSheet;
void add_awning(BuildingArchetypeDesc& desc,
                const Awning& awning,
                BuildingStateMask states = k_building_state_mask_intact);

// A rough pole that a corner of cloth is lashed to. It leans a little to `lean`.
struct TentPole {
  QVector3D tie;
  float ground{0.0F};
  float radius{0.018F};
  QVector2D lean{0.0F, 0.0F};
};
void add_tent_pole(BuildingArchetypeDesc& desc,
                   const Style& style,
                   const TentPole& pole,
                   BuildingStateMask states = k_building_state_mask_intact);
// One at every tie of the front edge, and at both ends of the back edge if nothing else
// holds it.
void add_awning_poles(BuildingArchetypeDesc& desc,
                      const Style& style,
                      const Awning& awning,
                      float ground,
                      bool behind = false,
                      BuildingStateMask states = k_building_state_mask_intact);

} // namespace Render::GL::Dress
