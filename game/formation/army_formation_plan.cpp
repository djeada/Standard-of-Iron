#include <algorithm>
#include <cmath>
#include <functional>
#include <ranges>

#include "army_formation_planner.h"
#include "formation_frame.h"

namespace Game::Formation {

namespace {

constexpr float k_tolerated_displaced_share = 0.12F;

} // namespace

void ArmyFormationPlan::bend_to_ground() {
  for (auto& slot : slot_list) {
    QVector3D const offset = slot.world_position - anchor;
    slot.local_offset =
        planning::rotate_offset(QVector3D(offset.x(), 0.0F, offset.z()), -facing);
  }
}

auto ArmyFormationPlan::slot_for(EntityID entity) const -> const FormationSlot* {
  auto it =
      std::find_if(slot_list.begin(), slot_list.end(), [entity](const auto& slot) {
        return slot.occupant == entity;
      });
  return it == slot_list.end() ? nullptr : &(*it);
}

auto ArmyFormationPlan::placed_count() const -> int {
  return static_cast<int>(
      std::count_if(slot_list.begin(), slot_list.end(), [](const auto& s) {
        return s.status != SlotStatus::Blocked;
      }));
}

void number_ranks(std::vector<FormationSlot>& slot_list, float slot_spacing) {
  std::vector<FormationSlot*> front_to_back;
  for (auto& slot : slot_list) {
    front_to_back.push_back(&slot);
  }
  auto const depth = [](const FormationSlot* slot) {
    return slot->local_offset.z();
  };
  std::ranges::stable_sort(front_to_back, std::greater<>(), depth);

  float const band_gap = std::max(slot_spacing, 0.2F) * 0.5F;
  int rank = 0;
  float band_start = front_to_back.empty() ? 0.0F : depth(front_to_back.front());
  for (auto* slot : front_to_back) {
    if (band_start - depth(slot) > band_gap) {
      ++rank;
      band_start = depth(slot);
    }
    slot->rank = rank;
  }
}

auto ArmyFormationPlan::depth_bands() const -> std::vector<int> {
  std::vector<int> bands;
  for (const auto& slot : slot_list) {
    bands.resize(std::max(bands.size(), static_cast<std::size_t>(slot.rank) + 1U));
    ++bands[static_cast<std::size_t>(slot.rank)];
  }
  return bands;
}

auto ArmyFormationPlan::rank_count() const -> int {
  return static_cast<int>(depth_bands().size());
}

auto ArmyFormationPlan::file_count() const -> int {
  auto const bands = depth_bands();
  return bands.empty() ? 0 : *std::max_element(bands.begin(), bands.end());
}

auto ArmyFormationPlan::keeps_shape() const -> bool {
  if (!valid) {
    return false;
  }
  auto const tolerated = static_cast<int>(
      std::floor(static_cast<float>(slot_list.size()) * k_tolerated_displaced_share));
  return blocked_count <= tolerated &&
         blocked_count + adjusted_count <= std::max(1, tolerated);
}

} // namespace Game::Formation
