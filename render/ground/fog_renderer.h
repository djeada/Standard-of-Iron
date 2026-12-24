#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/map/visibility_service.h"
#include "render/frame/draw_commands.h"
#include "render/frame/i_draw_source.h"
#include "render/geom/instance_block.h"
#include "render/geom/texture_image.h"
#include "render/ground/visibility_mask_encoder.h"

namespace Render::GL {
class FrameSubmitter;
class DrawResources;

class FogRenderer : public IDrawSource {
public:
  FogRenderer() = default;
  ~FogRenderer() override = default;

  void set_enabled(bool enabled) { m_enabled = enabled; }
  [[nodiscard]] auto is_enabled() const -> bool { return m_enabled; }
  void set_soft_reveal_enabled(bool enabled);

  // Shows this player's view of the map; null shows all of it. Asking again for the
  // view already shown costs nothing, so it can be called for every frame.
  void present(const Game::Map::VisibilityService::SnapshotPtr& visibility);

  void update_mask(int width,
                   int height,
                   float tile_size,
                   const std::vector<std::uint8_t>& cells);

  void submit(FrameSubmitter& renderer, const DrawResources* resources) override;

  auto prepare_mask(FrameSubmitter& renderer) -> FogMaskResources;

  void advance_reveal(float dt_seconds);

  [[nodiscard]] auto patch_count() const -> std::size_t { return m_instances.size(); }
  [[nodiscard]] auto patch_at(std::size_t index) const -> FogInstanceData {
    return index < m_instances.size() ? m_instances[index] : FogInstanceData{};
  }
  [[nodiscard]] auto fog_amount_at(int grid_x, int grid_z) const -> float;
  [[nodiscard]] auto is_settled() const -> bool { return m_settled; }

private:
  void rebuild_patches();
  void upload_mask(FrameSubmitter& renderer);
  void upload_instances();
  void clear_state();
  void mark_mask_dirty(int x, int z);

  using FogInstance = FogInstanceData;

  bool m_enabled = true;
  bool m_soft_reveal_enabled = false;
  Game::Map::VisibilityService::SnapshotPtr m_presented;
  int m_width = 0;
  int m_height = 0;
  float m_tile_size = 1.0F;

  std::vector<std::uint8_t> m_cells;
  std::vector<float> m_fog_amount;
  std::vector<float> m_target_fog;

  std::vector<float> m_seen_amount;
  bool m_settled = true;
  bool m_patches_dirty = false;

  Ground::MaskRegion m_mask_dirty;
  // Split widely separated reveals into a bounded number of uploads.
  static constexpr int k_regions_per_axis = 4;
  static constexpr int k_regions = k_regions_per_axis * k_regions_per_axis;
  std::array<Ground::MaskRegion, k_regions> m_dirty_regions{};
  std::vector<std::size_t> m_fading_cells;
  std::vector<std::uint8_t> m_fade_queued;
  float m_last_time = -1.0F;

  std::vector<FogInstance> m_instances;
  std::unique_ptr<InstanceBlock> m_instance_block;
  bool m_instances_dirty = false;

  std::unique_ptr<TextureImage> m_mask_texture;
  std::array<std::vector<unsigned char>, k_regions> m_mask_texels;
  std::vector<float> m_mask_filter_rows;
  int m_mask_texture_width = 0;
  int m_mask_texture_height = 0;
};

} // namespace Render::GL
