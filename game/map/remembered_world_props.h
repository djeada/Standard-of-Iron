#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <vector>

#include "map_definition.h"
#include "visibility_service.h"

namespace Game::Map {

// The landscape as the local player last saw it. A tree felled, or a boulder or
// ore vein worked out, where the player has no eyes keeps standing in their view
// until they see that ground again, and a prop raised out of sight (an undead
// shrine) stays hidden until then, so the fog never reports what happened
// behind it.
class RememberedWorldProps {
public:
  using PositionOf = std::function<QVector3D(const WorldProp&)>;

  // Takes the live props and the local player's visibility. Returns true when
  // props() changed, which is when the scatter has to be rebuilt.
  auto sync(const std::vector<WorldProp>& live,
            std::uint64_t live_revision,
            std::uint64_t map_revision,
            const VisibilityService::Snapshot* visibility,
            const PositionOf& position_of) -> bool;

  [[nodiscard]] auto props() const -> const std::vector<WorldProp>& { return m_props; }
  // False until the first sync: until then props() is empty, not the map.
  [[nodiscard]] auto primed() const -> bool { return m_primed; }
  [[nodiscard]] auto remembered_count() const -> std::size_t {
    return m_remembered.size();
  }
  [[nodiscard]] auto unseen_new_count() const -> std::size_t {
    return m_unseen_new.size();
  }

  void reset();

private:
  struct Remembered {
    WorldProp prop;
    QVector3D position;
  };

  void rebuild_props(const std::vector<WorldProp>& live);

  std::vector<WorldProp> m_live;
  std::vector<Remembered> m_remembered;
  std::vector<Remembered> m_unseen_new;
  std::vector<WorldProp> m_props;
  std::uint64_t m_live_revision = 0;
  std::uint64_t m_map_revision = 0;
  std::uint64_t m_visibility_version = 0;
  bool m_primed = false;
};

} // namespace Game::Map
