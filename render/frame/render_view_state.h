#pragma once

#include <cstdint>

#include "game/core/entity.h"
#include "render/frame/world_render_mode.h"

namespace Render::GL {

class RenderViewState {
public:
  void set_hovered_entity_id(Engine::Core::EntityID id) noexcept {
    m_hovered_entity_id = id;
  }
  [[nodiscard]] auto hovered_entity_id() const noexcept -> Engine::Core::EntityID {
    return m_hovered_entity_id;
  }

  void set_local_owner_id(int owner_id) noexcept { m_local_owner_id = owner_id; }
  [[nodiscard]] auto local_owner_id() const noexcept -> int { return m_local_owner_id; }

  void set_order_marker_spectator_mode(bool enabled) noexcept {
    m_order_marker_spectator_mode = enabled;
  }
  [[nodiscard]] auto order_marker_spectator_mode() const noexcept -> bool {
    return m_order_marker_spectator_mode;
  }

  void set_order_marker_all_owners(bool enabled) noexcept {
    m_order_marker_all_owners = enabled;
  }

  // Flags, rings, zones and auras are drawn for someone looking down on the
  // army. From the commander's own eyes they would lie about on the grass.
  [[nodiscard]] auto command_marks_visible() const noexcept -> bool {
    return !m_cinematic_mode && m_world_render_mode != WorldRenderMode::Rpg;
  }

  [[nodiscard]] auto
  order_markers_visible_for_owner(int owner_id) const noexcept -> bool {
    if (!command_marks_visible() || m_order_marker_spectator_mode) {
      return false;
    }
    return m_order_marker_all_owners || owner_id == m_local_owner_id;
  }

  void set_cinematic_mode(bool enabled) noexcept { m_cinematic_mode = enabled; }
  [[nodiscard]] auto cinematic_mode() const noexcept -> bool {
    return m_cinematic_mode;
  }

  void set_force_full_creature_lod(bool enabled) noexcept {
    m_force_full_creature_lod = enabled;
  }
  [[nodiscard]] auto force_full_creature_lod() const noexcept -> bool {
    return m_force_full_creature_lod;
  }

  void set_world_render_mode(WorldRenderMode mode) noexcept {
    m_world_render_mode = mode;
  }
  [[nodiscard]] auto world_render_mode() const noexcept -> WorldRenderMode {
    return m_world_render_mode;
  }

  void set_rpg_camera_focus(Engine::Core::EntityID entity_id) noexcept {
    m_rpg_camera_focus_id = entity_id;
  }
  [[nodiscard]] auto rpg_camera_focus() const noexcept -> Engine::Core::EntityID {
    return m_rpg_camera_focus_id;
  }

  void set_rpg_lens_detached(bool detached) noexcept { m_rpg_lens_detached = detached; }
  [[nodiscard]] auto rpg_lens_gap_applies() const noexcept -> bool {
    return m_world_render_mode == WorldRenderMode::Rpg && m_rpg_camera_focus_id != 0 &&
           !m_rpg_lens_detached;
  }

private:
  Engine::Core::EntityID m_hovered_entity_id = 0;
  Engine::Core::EntityID m_rpg_camera_focus_id = 0;
  WorldRenderMode m_world_render_mode = WorldRenderMode::Rts;
  int m_local_owner_id = 1;
  bool m_order_marker_spectator_mode = false;
  bool m_order_marker_all_owners = false;
  bool m_force_full_creature_lod = false;
  bool m_cinematic_mode = false;
  bool m_rpg_lens_detached = false;
};

} // namespace Render::GL
