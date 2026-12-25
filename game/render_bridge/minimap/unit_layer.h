#pragma once

#include <QImage>
#include <QRect>

#include <array>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "../../units/spawn_type.h"
#include "minimap_marks.h"

class QPainter;

namespace Game::Map::Minimap {

enum class MarkerClass : std::uint8_t {
  Troop = 0,
  Building = 1,
  Stronghold = 2,
};

inline constexpr std::uint8_t k_capture_steps = 12;

struct UnitMarker {
  float world_x = 0.0F;
  float world_z = 0.0F;
  int owner_id = 0;
  bool is_selected = false;
  MarkerClass marker_class = MarkerClass::Troop;
  MarkSide side = MarkSide::Own;
  // What the building is and how it is turned, which decide its outline.
  Game::Units::SpawnType building_type = Game::Units::SpawnType::Home;
  float rotation_deg = 0.0F;
  std::uint8_t capture_step = 0;
  int capture_owner_id = 0;
  bool contested = false;
  bool burning = false;
  // One of the viewer's own or allied troops hiding in a wood: its edge is leaf
  // green. Never set for an enemy.
  bool sheltered = false;
};

using VisibilityCheckFn = std::function<bool(float world_x, float world_z)>;

using PlayerColorFn = std::function<bool(
    int owner_id, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b)>;

// Who holds a marker when nobody has registered a colour for them.
[[nodiscard]] constexpr auto default_owner_pigment(int owner_id) -> Pigment {
  switch (owner_id) {
  case 1:
    return {46.0F, 74.0F, 140.0F};
  case 2:
    return {156.0F, 46.0F, 34.0F};
  case 3:
    return {58.0F, 112.0F, 70.0F};
  case 4:
    return {176.0F, 138.0F, 46.0F};
  case 5:
    return {112.0F, 52.0F, 116.0F};
  case 6:
    return {46.0F, 122.0F, 124.0F};
  default:
    return Palette::NEUTRAL;
  }
}

class UnitLayer {
public:
  UnitLayer() = default;

  void init(int width,
            int height,
            float world_width,
            float world_height,
            float tile_size = 1.0F);

  [[nodiscard]] auto is_initialized() const -> bool { return !m_image.isNull(); }

  void update(const std::vector<UnitMarker>& markers);

  void update(const std::vector<UnitMarker>& markers,
              int local_owner_id,
              const VisibilityCheckFn& visibility_check,
              const PlayerColorFn& player_color_fn = nullptr);

  [[nodiscard]] auto get_image() const -> const QImage& { return m_image; }

  [[nodiscard]] auto content_rect() const -> const QRect& { return m_content_rect; }

  [[nodiscard]] auto world_to_pixel(float world_x,
                                    float world_z) const -> std::pair<float, float>;

  [[nodiscard]] auto structure_redraws() const -> std::uint64_t {
    return m_structure_redraws;
  }

private:
  struct PlacedMarker {
    float px = 0.0F;
    float py = 0.0F;
    const UnitMarker* marker = nullptr;
    // How far it can change the picture around it, in pixels.
    float reach = 0.0F;
    // What it looks like. Buildings only.
    std::uint64_t signature = 0;
  };

  // Every owner's colour, looked up once for each update.
  class OwnerColors {
  public:
    void start(const PlayerColorFn* player_color_fn);
    [[nodiscard]] auto of(int owner_id) -> Pigment;

  private:
    const PlayerColorFn* m_player_color_fn = nullptr;
    std::vector<std::pair<int, Pigment>> m_known;
  };

  // Buildings are painted once and laid under the troops. The picture is divided into
  // tiles, and a tile is painted again only when something that reaches into it is new,
  // gone or different.
  void refresh_structures();
  void repaint_structures(const QRect& part);
  [[nodiscard]] auto structure_signature(const PlacedMarker& placed) -> std::uint64_t;
  [[nodiscard]] auto reach_of(const UnitMarker& marker) -> float;

  void draw_stronghold(QPainter& painter, const PlacedMarker& placed);
  void draw_capture_ring(QPainter& painter, const PlacedMarker& placed);
  // Men inside their own stronghold are part of its mark, unless they are selected.
  void leave_out_garrisons();
  void draw_troops(QPainter& painter);

  QImage m_image;
  int m_width = 0;
  int m_height = 0;
  float m_unit = 1.0F;
  float m_inv_tile_size = 1.0F;

  float m_scale_x = 1.0F;
  float m_scale_y = 1.0F;
  float m_offset_x = 0.0F;
  float m_offset_y = 0.0F;

  QRect m_content_rect;
  QRect m_troop_rect;

  QImage m_structure_image;
  QRect m_structure_rect;
  int m_tile_size = 1;
  int m_tiles_across = 0;
  int m_tiles_down = 0;
  std::vector<std::uint64_t> m_tile_signatures;
  std::vector<std::uint64_t> m_new_tile_signatures;
  std::uint64_t m_all_signatures = 0;
  std::vector<QRect> m_repainted;
  std::uint64_t m_structure_redraws = 0;
  // By type of building, nought until it is asked for.
  std::array<float, 256> m_building_reach{};

  OwnerColors m_owner_colors;
  // The strongholds come after all other buildings.
  std::vector<PlacedMarker> m_structures;
  std::size_t m_first_stronghold = 0;
  std::vector<PlacedMarker> m_stronghold_scratch;
  std::vector<PlacedMarker> m_troops;
};

} // namespace Game::Map::Minimap
