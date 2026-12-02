#pragma once

#include <QSize>

#include <memory>

#include "render/geom/campaign_map/campaign_map_view_state.h"

namespace Render::GL::CampaignMap {

class CampaignMapRenderer;

// The campaign map as a host sees it: no GL type crosses this header. A Qt
// Quick item gives it a framebuffer size, copies its state in, and asks it to
// draw; CampaignMapRenderer (campaign_map_renderer.h) does the GL work.
class CampaignMap {
public:
  CampaignMap();
  ~CampaignMap();
  CampaignMap(const CampaignMap&) = delete;
  auto operator=(const CampaignMap&) -> CampaignMap& = delete;
  CampaignMap(CampaignMap&&) = delete;
  auto operator=(CampaignMap&&) -> CampaignMap& = delete;

  void set_target_size(const QSize& size);
  // Draws one frame into the bound framebuffer. Returns true when the map is
  // animating and wants another frame soon.
  auto render() -> bool;
  void synchronize(const CampaignMapViewState& view);

private:
  std::unique_ptr<CampaignMapRenderer> m_renderer;
};

} // namespace Render::GL::CampaignMap
