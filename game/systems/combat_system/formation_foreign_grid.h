#pragma once

#include <cstdint>
#include <vector>

#include "../../core/entity.h"

namespace Game::Systems::Combat {

struct ForeignSoldier {
  Engine::Core::EntityID entity_id{0};
  std::uint16_t slot_index{0};
  float x{0.0F};
  float z{0.0F};
};

// Everyone fighting this tick, for "who stands near me". Each soldier in a melee
// asks once a tick, so the answer has to cost a few reads: the fighters lie in
// one array sorted by map column and then by row, and one column of a
// neighbourhood is one unbroken run of it.
//
// Fill it with insert(), call index() once, then ask gather() as often as needed.
class ForeignSoldierGrid {
public:
  void clear();
  void insert(const ForeignSoldier& soldier);
  void index();

  // The soldiers closer than `radius`, by column, then row, then the order they
  // were inserted in.
  void gather(Engine::Core::EntityID self,
              std::uint16_t self_slot,
              float x,
              float z,
              float radius,
              std::vector<ForeignSoldier>& out) const;

private:
  struct Fighter {
    ForeignSoldier soldier;
    std::int32_t column{0};
    std::int32_t row{0};
  };

  std::vector<Fighter> m_fighters;
  // Where each column starts in m_fighters, one past the last column included.
  std::vector<std::uint32_t> m_column_starts;
  std::int32_t m_first_column{0};
  std::vector<Fighter> m_sorting;
  std::vector<std::uint32_t> m_row_starts;
};

} // namespace Game::Systems::Combat
