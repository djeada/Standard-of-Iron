#include "remembered_world_props.h"

#include <algorithm>
#include <unordered_set>

#include "render_visibility_rules.h"

namespace Game::Map {

namespace {

auto fogged(const VisibilityService::Snapshot* visibility,
            const QVector3D& at) -> bool {
  return visibility != nullptr && visibility->initialized &&
         classify_world_visibility(*visibility, at.x(), at.z()) !=
             RenderVisibilityState::Visible;
}

} // namespace

auto RememberedWorldProps::sync(const std::vector<WorldProp>& live,
                                std::uint64_t live_revision,
                                std::uint64_t map_revision,
                                const VisibilityService::Snapshot* visibility,
                                const PositionOf& position_of) -> bool {
  const bool fog_active = visibility != nullptr && visibility->initialized;
  if (!m_primed || map_revision != m_map_revision || !fog_active) {
    const bool had_memory = !m_remembered.empty() || !m_unseen_new.empty();
    const bool changed = !m_primed || had_memory || live_revision != m_live_revision;
    m_remembered.clear();
    m_unseen_new.clear();
    m_live = live;
    m_live_revision = live_revision;
    m_map_revision = map_revision;
    m_visibility_version = visibility != nullptr ? visibility->version : 0;
    m_primed = true;
    if (changed) {
      rebuild_props(live);
    }
    return changed;
  }

  bool changed = false;
  if (live_revision != m_live_revision) {
    std::unordered_set<std::uint64_t> still_standing;
    still_standing.reserve(live.size());
    for (const auto& prop : live) {
      still_standing.insert(prop.id);
    }
    std::unordered_set<std::uint64_t> known;
    known.reserve(m_live.size());
    for (const auto& prop : m_live) {
      known.insert(prop.id);
      if (still_standing.contains(prop.id) ||
          (!is_harvestable_world_prop_type(prop.type) &&
           prop.type != WorldProp::Type::MagicShrine)) {
        continue;
      }
      const QVector3D at = position_of(prop);
      if (fogged(visibility, at)) {
        m_remembered.push_back({prop, at});
      }
    }
    std::erase_if(m_unseen_new, [&still_standing](const Remembered& r) {
      return !still_standing.contains(r.prop.id);
    });
    for (const auto& prop : live) {
      if (known.contains(prop.id)) {
        continue;
      }
      const QVector3D at = position_of(prop);
      if (fogged(visibility, at)) {
        m_unseen_new.push_back({prop, at});
      }
    }
    m_live = live;
    m_live_revision = live_revision;
    changed = true;
  }

  if (visibility->version != m_visibility_version || changed) {
    m_visibility_version = visibility->version;
    const auto in_sight = [visibility](const Remembered& r) {
      return !fogged(visibility, r.position);
    };
    const auto seen =
        std::erase_if(m_remembered, in_sight) + std::erase_if(m_unseen_new, in_sight);
    changed = changed || seen > 0;
  }

  if (changed) {
    rebuild_props(live);
  }
  return changed;
}

void RememberedWorldProps::rebuild_props(const std::vector<WorldProp>& live) {
  m_props.clear();
  m_props.reserve(live.size() + m_remembered.size());
  for (const auto& prop : live) {
    const bool hidden =
        std::any_of(m_unseen_new.begin(),
                    m_unseen_new.end(),
                    [&prop](const Remembered& r) { return r.prop.id == prop.id; });
    if (!hidden) {
      m_props.push_back(prop);
    }
  }
  for (const auto& remembered : m_remembered) {
    m_props.push_back(remembered.prop);
  }
}

void RememberedWorldProps::reset() {
  m_live.clear();
  m_remembered.clear();
  m_unseen_new.clear();
  m_props.clear();
  m_live_revision = 0;
  m_map_revision = 0;
  m_visibility_version = 0;
  m_primed = false;
}

} // namespace Game::Map
