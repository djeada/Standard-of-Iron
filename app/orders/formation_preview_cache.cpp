#include "app/orders/formation_preview_cache.h"

#include <cmath>

#include "game/core/world.h"
#include "game/formation/formation_doctrine.h"

namespace App::Controllers {

namespace {
constexpr float k_anchor_epsilon = 0.05F;
constexpr float k_facing_epsilon = 0.25F;
} // namespace

void FormationPreviewCache::invalidate_layout() {
  m_layout_valid = false;
  m_dirty = true;
}

void FormationPreviewCache::clear() {
  m_plan = Game::Formation::ArmyFormationPlan{};
  m_unavailable_reasons.clear();
  m_members.clear();
  invalidate_layout();
}

void FormationPreviewCache::update_availability() {
  m_unavailable_reasons.clear();
  const auto roles = Game::Formation::ArmyFormationPlanner::combined_roles(m_members);
  const auto& registry = Game::Formation::DoctrineRegistry::instance();
  for (const auto intent : Game::Formation::all_intents()) {
    const auto reason = registry.availability_reason(
        m_layout.doctrine, intent, roles, static_cast<int>(m_members.size()));
    if (!reason.empty()) {
      m_unavailable_reasons.insert(
          QString::fromLatin1(Game::Formation::intent_to_string(intent)),
          QString::fromStdString(reason));
    }
  }
}

auto FormationPreviewCache::refresh(
    Engine::Core::World* world,
    const Game::Formation::ArmyFormationRequest& request,
    bool placing) -> Refresh {
  using Game::Formation::ArmyFormationPlanner;

  if (world == nullptr || request.members.empty() || !placing) {
    clear();
    return Refresh::Changed;
  }

  if (!m_dirty && m_plan.valid &&
      (request.anchor - m_previewed_anchor).lengthSquared() <
          k_anchor_epsilon * k_anchor_epsilon &&
      std::abs(request.facing - m_previewed_facing) < k_facing_epsilon) {
    return Refresh::Unchanged;
  }

  if (m_members.empty()) {
    m_members = ArmyFormationPlanner::collect_members(*world, request.members);
  }

  auto const signature = ArmyFormationPlanner::layout_signature(m_members, request);
  if (!m_layout_valid || m_layout.signature != signature) {
    m_layout = ArmyFormationPlanner::build_layout(m_members, request);
    // Eligibility depends on the members and resolved doctrine, not the cursor.
    if (request.members.size() > 1 &&
        (!m_layout_valid || m_layout.doctrine != m_plan.doctrine)) {
      update_availability();
    }
    m_layout_valid = true;
  }

  m_plan = ArmyFormationPlanner::fit_to_ground(m_layout, m_members, request);
  m_previewed_anchor = request.anchor;
  m_previewed_facing = request.facing;
  m_dirty = false;
  return Refresh::Changed;
}

} // namespace App::Controllers
