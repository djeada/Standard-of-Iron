#include "formation_silhouette.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <utility>

#include "formation_battle_orders.h"
#include "formation_row_split.h"
#include "formation_silhouette_shapes.h"
#include "formation_slot_adjust.h"

namespace Game::Formation::planning {

namespace {

constexpr float k_lateral_gap_metres = 1.6F;
constexpr float k_rank_gap_metres = 2.0F;
constexpr int k_smallest_line = 3;

using Indices = std::vector<std::size_t>;
using RowList = std::vector<Indices>;

// Cuts `from` into consecutive rows of the given sizes.
auto slice(const Indices& from, const std::vector<int>& sizes) -> RowList {
  RowList out;
  std::size_t at = 0;
  for (int const size : sizes) {
    auto const n = std::min(from.size() - at, static_cast<std::size_t>(size));
    out.emplace_back(from.begin() + static_cast<std::ptrdiff_t>(at),
                     from.begin() + static_cast<std::ptrdiff_t>(at + n));
    at += n;
  }
  return out;
}

// The last of `front` beyond its first `keep` move into the ranks behind,
// nearest first, while those have room under their width.
void step_back(Indices& front,
               std::size_t keep,
               const std::vector<std::pair<Indices*, std::size_t>>& behind) {
  keep = std::min(keep, front.size());
  for (const auto& [row, width] : behind) {
    while (front.size() > keep && row->size() < width) {
      row->push_back(front.back());
      front.pop_back();
    }
  }
}

auto is_wing(ArmyRole role) -> bool {
  return role == ArmyRole::LeftFlank || role == ArmyRole::RightFlank;
}

auto is_core_role(ArmyRole role) -> bool {
  return role == ArmyRole::Centre || role == ArmyRole::Screen ||
         role == ArmyRole::Vanguard;
}

struct Tier {
  ArmyRole role{ArmyRole::Centre};
  bool core{false};
  float mean_z{0.0F};
  Indices members;
};

struct FrontRow {
  float front_z{0.0F};
  float front_half_depth{0.0F};
  float front_half_width{0.0F};
  float widest_z{0.0F};
  float widest_half_width{0.0F};
};

class SilhouetteLayout {
public:
  SilhouetteLayout(std::vector<FormationSlot>& slot_list,
                   const SlotExtents& extents,
                   const SilhouetteParams& params)
      : m_slots(slot_list)
      , m_extents(extents)
      , m_params(params) {
    float const gap_scale = std::clamp(params.options.spacing_scale, 0.5F, 2.5F);
    m_lateral_gap = std::max(k_lateral_gap_metres, params.spacing) * gap_scale;
    m_rank_gap = std::max(k_rank_gap_metres, params.spacing) * gap_scale;
  }

  void run() {
    if (place_battle_order(m_slots, m_extents, m_params, {m_lateral_gap, m_rank_gap})) {
      return;
    }
    partition_into_tiers();
    if (m_tiers.empty()) {
      return;
    }
    size_rows();
    if (intent() == ArmyFormationIntent::Defensive && place_defensive_square()) {
      return;
    }
    auto placed_rows = rows_fitted_to_depth();
    auto const front = place_rows(placed_rows);
    place_wing(m_left_wing, -1.0F, front);
    place_wing(m_right_wing, 1.0F, front);
    if (intent() == ArmyFormationIntent::Encirclement) {
      bend_into_crescent(m_slots, m_left_wing, m_right_wing, front.front_half_width);
    }
    recentre_on_centroid(m_slots);
  }

private:
  [[nodiscard]] auto half_width(std::size_t index) const -> float {
    return m_slots[index].half_width;
  }
  [[nodiscard]] auto half_depth(std::size_t index) const -> float {
    return m_slots[index].half_depth;
  }
  [[nodiscard]] auto z_of(std::size_t index) const -> float {
    return m_slots[index].local_offset.z();
  }
  [[nodiscard]] auto intent() const -> ArmyFormationIntent { return m_params.intent; }
  [[nodiscard]] auto owns_rows() const -> bool {
    return intent_owns_its_rows(intent());
  }
  [[nodiscard]] auto drawn_to_frontage() const -> bool {
    return m_params.frontage > 0.01F && !owns_rows();
  }

  void partition_into_tiers();
  void fold_reserve_into_core();
  void sort_and_order_tiers();
  void size_rows();
  [[nodiscard]] auto has_fighters() const -> bool;
  [[nodiscard]] auto in_missile_band(const Tier& tier) const -> bool;
  [[nodiscard]] auto body_count() const -> int;
  [[nodiscard]] auto band_width() const -> int;
  struct Bands {
    Indices missiles;
    Indices fighters;
    Indices others;
  };
  [[nodiscard]] auto split_bands() const -> Bands;
  [[nodiscard]] auto ranks_from(std::size_t count,
                                std::size_t from) const -> std::vector<int>;
  [[nodiscard]] auto
  body_ranks(const Bands& bands) const -> std::pair<RowList, RowList>;
  [[nodiscard]] auto wing_width(const Indices& wing) const -> float;
  void cap_rows_to_template_frontage();
  auto place_defensive_square() -> bool;
  [[nodiscard]] auto ranged_placement() const -> RangedPlacement;
  [[nodiscard]] auto build_rows() const -> RowList;
  [[nodiscard]] auto rows_depth(const RowList& rows) const -> float;
  auto rows_fitted_to_depth() -> RowList;
  [[nodiscard]] auto row_half_depth_of(const Indices& row) const -> float;
  [[nodiscard]] auto row_bodies_width(const Indices& row) const -> float;
  [[nodiscard]] auto row_gap_for(const Indices& row) const -> float;
  auto place_rows(const RowList& rows) -> FrontRow;
  void place_wing(Indices& wing, float side, const FrontRow& front);

  std::vector<FormationSlot>& m_slots;
  const SlotExtents& m_extents;
  const SilhouetteParams& m_params;
  float m_lateral_gap{0.0F};
  float m_rank_gap{0.0F};

  Indices m_left_wing;
  Indices m_right_wing;
  std::vector<Tier> m_tiers;

  float m_average_width{0.0F};
  // The shape's ranks, drawn for every troop of the body (all but the wings
  // and the missile troops' own band); roles only decide who stands in front.
  std::vector<int> m_rows;
  int m_row_capacity{1};
};

void SilhouetteLayout::partition_into_tiers() {
  // Flanking riders ride out to the wings of a body; a column has no wings,
  // and riders with no body to flank are the body themselves.
  bool const has_body =
      std::any_of(m_slots.begin(), m_slots.end(), [](const auto& slot) {
        return !is_wing(slot.role);
      });
  bool const wings_apart = has_body && intent() != ArmyFormationIntent::Column;
  for (std::size_t i = 0; i < m_slots.size(); ++i) {
    auto const role = m_slots[i].role;
    if (wings_apart && role == ArmyRole::LeftFlank) {
      m_left_wing.push_back(i);
      continue;
    }
    if (wings_apart && role == ArmyRole::RightFlank) {
      m_right_wing.push_back(i);
      continue;
    }
    bool const core = is_core_role(role) || is_wing(role);
    auto tier = std::find_if(m_tiers.begin(), m_tiers.end(), [&](const Tier& t) {
      return core ? t.core : (!t.core && t.role == role);
    });
    if (tier == m_tiers.end()) {
      m_tiers.push_back({role, core, 0.0F, {}});
      tier = std::prev(m_tiers.end());
    }
    tier->members.push_back(i);
  }
  fold_reserve_into_core();
  sort_and_order_tiers();
}

void SilhouetteLayout::fold_reserve_into_core() {
  // A reserve is a body held back behind a fighting line. Line and
  // Encirclement promise every fighter in the one broad rank (holding a
  // doctrine's reserve back made a Roman line two ranks deep, the same as its
  // battle array), and two or three troops have no line to stand behind:
  // holding them back turned a small wedge into a single file. In both cases
  // the reserve's fighters join the core and take its shape.
  if (intent() == ArmyFormationIntent::Defensive) {
    return;
  }
  bool const one_rank = intent() == ArmyFormationIntent::Line ||
                        intent() == ArmyFormationIntent::Encirclement;
  int core = 0;
  for (const auto& tier : m_tiers) {
    core += tier.core ? static_cast<int>(tier.members.size()) : 0;
  }
  if (!one_rank && core >= k_smallest_line) {
    return;
  }
  auto core_tier = std::find_if(
      m_tiers.begin(), m_tiers.end(), [](const Tier& t) { return t.core; });
  if (core_tier == m_tiers.end()) {
    m_tiers.push_back({ArmyRole::Centre, true, 0.0F, {}});
    core_tier = std::prev(m_tiers.end());
  }
  // Only fighting troops step up; priests, casters and engines stay behind.
  RoleTagSet const fighters = to_mask(RoleTag::LineInfantry) |
                              to_mask(RoleTag::HeavyInfantry) |
                              to_mask(RoleTag::SpearInfantry) |
                              to_mask(RoleTag::Cavalry) | to_mask(RoleTag::Elephant);
  RoleTagSet const held_back = to_mask(RoleTag::Support) | to_mask(RoleTag::Caster) |
                               to_mask(RoleTag::Command) | to_mask(RoleTag::Siege) |
                               to_mask(RoleTag::Worker) | to_mask(RoleTag::Civilian) |
                               to_mask(RoleTag::Ranged);
  Indices stepping_up;
  for (auto& tier : m_tiers) {
    if (tier.core || tier.role != ArmyRole::Reserve) {
      continue;
    }
    auto const stays = std::stable_partition(
        tier.members.begin(), tier.members.end(), [&](std::size_t index) {
          RoleTagSet const roles =
              index < m_extents.roles.size() ? m_extents.roles[index] : 0U;
          return !has_any_role(roles, fighters) || has_any_role(roles, held_back);
        });
    stepping_up.insert(stepping_up.end(), stays, tier.members.end());
    tier.members.erase(stays, tier.members.end());
  }
  if (stepping_up.empty()) {
    if (core_tier->members.empty()) {
      m_tiers.erase(core_tier);
    }
    return;
  }
  // core_tier may have moved if it was appended; find it again.
  core_tier = std::find_if(
      m_tiers.begin(), m_tiers.end(), [](const Tier& t) { return t.core; });
  core_tier->members.insert(
      core_tier->members.end(), stepping_up.begin(), stepping_up.end());
  m_tiers.erase(std::remove_if(m_tiers.begin(),
                               m_tiers.end(),
                               [](const Tier& t) { return t.members.empty(); }),
                m_tiers.end());
}

void SilhouetteLayout::sort_and_order_tiers() {
  for (auto& tier : m_tiers) {
    float sum = 0.0F;
    for (auto const index : tier.members) {
      sum += z_of(index);
    }
    tier.mean_z =
        sum / static_cast<float>(std::max<std::size_t>(1U, tier.members.size()));
    std::stable_sort(
        tier.members.begin(), tier.members.end(), [&](std::size_t a, std::size_t b) {
          float const za = z_of(a);
          float const zb = z_of(b);
          if (std::abs(za - zb) > 0.25F) {
            return za > zb;
          }
          return m_slots[a].local_offset.x() < m_slots[b].local_offset.x();
        });
  }
  std::stable_sort(m_tiers.begin(), m_tiers.end(), [](const Tier& a, const Tier& b) {
    return a.mean_z > b.mean_z;
  });
  if (intent() == ArmyFormationIntent::Assault &&
      m_params.options.ranged_placement == RangedPlacement::Automatic) {
    std::stable_partition(m_tiers.begin(), m_tiers.end(), [](const Tier& tier) {
      return tier.role != ArmyRole::Ranged;
    });
  }
}

void SilhouetteLayout::size_rows() {
  std::size_t counted = 0;
  int body = 0;
  for (const auto& tier : m_tiers) {
    for (auto const index : tier.members) {
      m_average_width += 2.0F * half_width(index) + m_lateral_gap;
      ++counted;
    }
    body += in_missile_band(tier) ? 0 : static_cast<int>(tier.members.size());
  }
  m_average_width /= static_cast<float>(std::max<std::size_t>(1U, counted));

  if (drawn_to_frontage()) {
    int const per_row = std::max(
        1, static_cast<int>(std::floor(m_params.frontage / m_average_width)) + 1);
    m_rows = even_rows(body, (body + per_row - 1) / per_row);
  } else {
    bool const has_rear_tier = std::any_of(
        m_tiers.begin(), m_tiers.end(), [](const Tier& t) { return !t.core; });
    float const doctrine_depth_bias =
        m_params.tmpl.depth_scale / std::max(0.1F, m_params.tmpl.frontage_scale);
    m_rows = silhouette_rows(
        intent(), body, m_params.options, has_rear_tier, doctrine_depth_bias);
  }
  m_row_capacity = std::max(1, *std::max_element(m_rows.begin(), m_rows.end()));
  cap_rows_to_template_frontage();
}

auto SilhouetteLayout::has_fighters() const -> bool {
  return std::any_of(
      m_tiers.begin(), m_tiers.end(), [](const Tier& t) { return t.core; });
}

// Missile troops with fighters to screen or back stand in a band of their own,
// ahead of the shape or behind it as the placement asks.
auto SilhouetteLayout::in_missile_band(const Tier& tier) const -> bool {
  return tier.role == ArmyRole::Ranged && has_fighters();
}

auto SilhouetteLayout::body_count() const -> int {
  return std::accumulate(m_rows.begin(), m_rows.end(), 0);
}

// As broad as the shape would be for the whole army, so a few fighters with
// many archers do not stack the archers into a file.
auto SilhouetteLayout::band_width() const -> int {
  int width = m_row_capacity;
  if (!drawn_to_frontage()) {
    int everyone = 0;
    for (const auto& tier : m_tiers) {
      everyone += static_cast<int>(tier.members.size());
    }
    for (int const size : silhouette_rows(intent(), everyone, m_params.options)) {
      width = std::max(width, size);
    }
  }
  return width;
}

auto SilhouetteLayout::wing_width(const Indices& wing) const -> float {
  float width = 0.0F;
  for (std::size_t k = 0; k < wing.size(); k += 2U) {
    float column = half_width(wing[k]);
    if (k + 1U < wing.size()) {
      column = std::max(column, half_width(wing[k + 1U]));
    }
    width += 2.0F * column + m_lateral_gap;
  }
  return width;
}

void SilhouetteLayout::cap_rows_to_template_frontage() {
  auto const& tmpl = m_params.tmpl;
  if (tmpl.max_frontage <= 0.1F || m_params.frontage > 0.01F || owns_rows()) {
    return;
  }
  float const core_room =
      std::max(m_average_width,
               tmpl.max_frontage - wing_width(m_left_wing) - wing_width(m_right_wing));
  int const fits = std::max(
      1, static_cast<int>(std::floor((core_room + m_lateral_gap) / m_average_width)));
  if (m_row_capacity > fits) {
    m_row_capacity = fits;
    m_rows = even_rows(body_count(), (body_count() + fits - 1) / fits);
  }
}

auto SilhouetteLayout::place_defensive_square() -> bool {
  // Defensive always closes: fighting troops face outward on every side and
  // missile troops shelter inside. A face is only worth holding with someone
  // on it, so when too few fighters stand on the outside the reserve steps
  // out to join them, and with fewer than three on the outside the missile
  // troops do too.
  Indices perimeter = m_left_wing;
  Indices reserve;
  Indices sheltered;
  for (const auto& tier : m_tiers) {
    Indices* target = &reserve;
    if (tier.core) {
      target = &perimeter;
    } else if (tier.role == ArmyRole::Ranged) {
      target = &sheltered;
    }
    target->insert(target->end(), tier.members.begin(), tier.members.end());
  }
  perimeter.insert(perimeter.end(), m_right_wing.begin(), m_right_wing.end());
  auto const take_all = [&perimeter](Indices& from) {
    perimeter.insert(perimeter.end(), from.begin(), from.end());
    from.clear();
  };
  if (static_cast<int>(perimeter.size()) < 4) {
    take_all(reserve);
  }
  if (static_cast<int>(perimeter.size()) < k_smallest_line) {
    take_all(sheltered);
  }
  Indices inner = sheltered;
  inner.insert(inner.end(), reserve.begin(), reserve.end());
  HollowSquareMembers const members{perimeter, inner};
  if (static_cast<int>(perimeter.size()) <= k_ring_maximum) {
    place_ring(m_slots, members, m_lateral_gap, m_rank_gap);
  } else {
    place_hollow_square(m_slots, members, m_lateral_gap, m_rank_gap);
  }
  recentre_on_centroid(m_slots);
  return true;
}

auto SilhouetteLayout::ranged_placement() const -> RangedPlacement {
  RangedPlacement placement = m_params.options.ranged_placement;
  if (placement == RangedPlacement::Automatic) {
    placement = intent() == ArmyFormationIntent::Assault ? RangedPlacement::Rear
                                                         : m_params.tmpl.default_ranged;
  }
  return placement;
}

auto SilhouetteLayout::split_bands() const -> Bands {
  Bands bands;
  for (const auto& tier : m_tiers) {
    Indices* into = &bands.others;
    if (in_missile_band(tier)) {
      into = &bands.missiles;
    } else if (tier.core) {
      into = &bands.fighters;
    }
    into->insert(into->end(), tier.members.begin(), tier.members.end());
  }
  return bands;
}

// Ranks of the shape from rank `from` on, then ranks as broad as its widest,
// until `count` troops have places.
auto SilhouetteLayout::ranks_from(std::size_t count,
                                  std::size_t from) const -> std::vector<int> {
  std::vector<int> sizes;
  for (std::size_t r = from; count > 0U; ++r) {
    auto const room =
        static_cast<std::size_t>(r < m_rows.size() ? m_rows[r] : m_row_capacity);
    sizes.push_back(static_cast<int>(std::min(count, room)));
    count -= std::min(count, room);
  }
  return sizes;
}

// Fighters take the shape's ranks from the front. With enough of them to hold
// the front rank, the engines, commander and crews take the shape up again on
// a rank of their own; with too few, they help make the shape up beside them.
auto SilhouetteLayout::body_ranks(const Bands& bands) const
    -> std::pair<RowList, RowList> {
  const auto& fighters = bands.fighters;
  if (!fighters.empty() &&
      fighters.size() >= static_cast<std::size_t>(m_rows.front())) {
    auto fighter_rows = slice(fighters, ranks_from(fighters.size(), 0U));
    auto other_rows =
        slice(bands.others, ranks_from(bands.others.size(), fighter_rows.size()));
    return {std::move(fighter_rows), std::move(other_rows)};
  }
  Indices body = fighters;
  body.insert(body.end(), bands.others.begin(), bands.others.end());
  RowList rows = slice(body, ranks_from(body.size(), 0U));
  RowList front;
  if (!fighters.empty()) {
    front.push_back(std::move(rows.front()));
    rows.erase(rows.begin());
  }
  return {std::move(front), std::move(rows)};
}

auto SilhouetteLayout::build_rows() const -> RowList {
  auto const bands = split_bands();
  auto [fighter_rows, other_rows] = body_ranks(bands);
  int const width = band_width();
  auto const missiles = static_cast<int>(bands.missiles.size());
  RowList missile_rows =
      slice(bands.missiles, even_rows(missiles, (missiles + width - 1) / width));
  auto const placement = ranged_placement();
  bool const missiles_ahead = placement != RangedPlacement::Rear;

  // Whoever is not a fighter gives up his place in the front rank while a rank
  // behind has room for him, nearest first; a missile band held back stands
  // straight behind the fighters.
  if (!fighter_rows.empty()) {
    std::vector<std::pair<Indices*, std::size_t>> behind;
    if (!missiles_ahead) {
      for (auto& row : missile_rows) {
        behind.emplace_back(&row, static_cast<std::size_t>(width));
      }
    }
    for (auto& row : other_rows) {
      behind.emplace_back(&row, static_cast<std::size_t>(m_row_capacity));
    }
    step_back(fighter_rows.front(), bands.fighters.size(), behind);
  }

  RowList rows;
  auto const append = [&rows](RowList& from) {
    std::move(from.begin(), from.end(), std::back_inserter(rows));
  };
  if (missiles_ahead && !missile_rows.empty()) {
    append(missile_rows);
    // A skirmish screen stands well out, a gap between it and the shape.
    if (placement == RangedPlacement::Skirmish) {
      rows.emplace_back();
    }
  }
  append(fighter_rows);
  if (!missiles_ahead) {
    append(missile_rows);
  }
  append(other_rows);
  for (auto& row : rows) {
    std::stable_sort(row.begin(), row.end(), [&](std::size_t a, std::size_t b) {
      return m_slots[a].local_offset.x() < m_slots[b].local_offset.x();
    });
  }
  return rows;
}

auto SilhouetteLayout::row_half_depth_of(const Indices& row) const -> float {
  float row_half_depth = 0.0F;
  for (auto const index : row) {
    row_half_depth = std::max(row_half_depth, half_depth(index));
  }
  return row_half_depth;
}

auto SilhouetteLayout::rows_depth(const RowList& rows) const -> float {
  float depth = 0.0F;
  float previous = 0.0F;
  bool first_row = true;
  for (const auto& row : rows) {
    if (row.empty()) {
      depth += m_rank_gap + 2.0F * previous;
      continue;
    }
    float const row_half_depth = row_half_depth_of(row);
    if (!first_row) {
      depth += previous + m_rank_gap + row_half_depth;
    }
    first_row = false;
    previous = row_half_depth;
  }
  return depth;
}

auto SilhouetteLayout::rows_fitted_to_depth() -> RowList {
  auto placed_rows = build_rows();
  int wedge_growth = 1;
  while (m_params.tmpl.max_depth > 0.1F &&
         rows_depth(placed_rows) > m_params.tmpl.max_depth &&
         m_row_capacity < body_count()) {
    if (intent() == ArmyFormationIntent::Assault && m_rows.size() > 2U) {
      m_rows = wedge_rows(body_count(), ++wedge_growth);
      m_row_capacity = std::max(m_row_capacity, m_rows.back());
    } else {
      ++m_row_capacity;
      int const body = body_count();
      m_rows = intent() == ArmyFormationIntent::Column
                   ? full_rows(body, m_row_capacity)
                   : even_rows(body, (body + m_row_capacity - 1) / m_row_capacity);
    }
    placed_rows = build_rows();
  }
  return placed_rows;
}

auto SilhouetteLayout::row_bodies_width(const Indices& row) const -> float {
  float width = 0.0F;
  for (auto const index : row) {
    width += 2.0F * half_width(index);
  }
  return width;
}

auto SilhouetteLayout::row_gap_for(const Indices& row) const -> float {
  float gap = m_lateral_gap;
  if (m_params.frontage > 0.01F && row.size() > 1U && !owns_rows()) {
    float const outer = half_width(row.front()) + half_width(row.back());
    float const spaced_width =
        row_bodies_width(row) + m_lateral_gap * static_cast<float>(row.size() - 1U);
    float const bodies =
        spaced_width - m_lateral_gap * static_cast<float>(row.size() - 1U) - outer;
    gap = std::max(m_lateral_gap,
                   (m_params.frontage - bodies) / static_cast<float>(row.size() - 1U));
  }
  return gap;
}

auto SilhouetteLayout::place_rows(const RowList& rows) -> FrontRow {
  // A column marches on fixed files: every troop on one lateral pitch,
  // whatever its own width, so the files run straight instead of wandering
  // with each rank's mix of horse and foot.
  bool const grid = intent() == ArmyFormationIntent::Column;
  float grid_pitch = 0.0F;
  if (grid) {
    for (const auto& row : rows) {
      for (auto const index : row) {
        grid_pitch = std::max(grid_pitch, 2.0F * half_width(index));
      }
    }
    grid_pitch += m_lateral_gap;
  }
  // The faction's own array stands chequered: each rank behind the first is
  // shifted half a place so its troops cover the gaps of the rank ahead.
  bool const staggered = intent() == ArmyFormationIntent::FactionDefault;

  FrontRow front;
  float z = 0.0F;
  float previous_half_depth = 0.0F;
  float previous_pitch = 0.0F;
  std::size_t previous_size = 0U;
  bool first = true;
  int rank = 0;
  for (auto const& row : rows) {
    if (row.empty()) {
      z -= m_rank_gap + 2.0F * previous_half_depth;
      continue;
    }
    float const row_half_depth = row_half_depth_of(row);
    float const gap = row_gap_for(row);
    float const width =
        grid ? grid_pitch * static_cast<float>(row.size()) - m_lateral_gap
             : row_bodies_width(row) + gap * static_cast<float>(row.size() - 1U);
    if (!first) {
      z -= previous_half_depth + m_rank_gap + row_half_depth;
    }
    float const own_pitch = (width + gap) / static_cast<float>(row.size());
    // A chequered rank keeps the pitch of the rank ahead, so each of its
    // troops stands behind a gap whatever their widths.
    bool const chequered =
        staggered && !first && rank % 2 == 1 && (previous_size - row.size()) % 2U == 0U;
    float pitch = 0.0F;
    if (grid) {
      pitch = grid_pitch;
    } else if (chequered) {
      pitch = std::max(own_pitch, previous_pitch);
    }
    float const shift = chequered ? pitch * 0.5F : 0.0F;
    float x = -width * 0.5F;
    int file = 0;
    for (auto const index : row) {
      float const hw = half_width(index);
      float const centre = pitch > 0.0F ? (static_cast<float>(file) -
                                           static_cast<float>(row.size() - 1U) * 0.5F) *
                                                  pitch +
                                              shift
                                        : x + hw;
      m_slots[index].local_offset = QVector3D(centre, 0.0F, z);
      ++file;
      x += 2.0F * hw + gap;
    }
    if (first) {
      front.front_z = z;
      front.front_half_depth = row_half_depth;
      front.front_half_width = width * 0.5F;
      first = false;
    }
    float const half_span = chequered
                                ? pitch * static_cast<float>(row.size()) * 0.5F + shift
                                : width * 0.5F;
    if (half_span > front.widest_half_width) {
      front.widest_half_width = half_span;
      front.widest_z = z;
    }
    previous_half_depth = row_half_depth;
    previous_pitch = own_pitch;
    previous_size = row.size();
    ++rank;
  }
  return front;
}

void SilhouetteLayout::place_wing(Indices& wing, float side, const FrontRow& front) {
  std::stable_sort(wing.begin(), wing.end(), [&](std::size_t a, std::size_t b) {
    return side * m_slots[a].local_offset.x() < side * m_slots[b].local_offset.x();
  });
  bool const beside_widest = intent() == ArmyFormationIntent::Assault;
  float const base_z = beside_widest ? front.widest_z : front.front_z;
  float x = (beside_widest ? front.widest_half_width : front.front_half_width) +
            m_lateral_gap;
  float column_width = 0.0F;
  float wing_z = base_z;
  for (std::size_t k = 0; k < wing.size(); ++k) {
    auto& slot = m_slots[wing[k]];
    float const hw = half_width(wing[k]);
    float const hd = half_depth(wing[k]);
    column_width = std::max(column_width, hw);
    slot.local_offset = QVector3D(side * (x + hw), 0.0F, wing_z);
    wing_z -= 2.0F * hd + m_rank_gap;
    if ((k + 1U) % 2U == 0U) {
      x += 2.0F * column_width + m_lateral_gap;
      column_width = 0.0F;
      wing_z = base_z;
    }
  }
}

} // namespace

void regularize_silhouette(std::vector<FormationSlot>& slot_list,
                           const SlotExtents& extents,
                           const SilhouetteParams& params) {
  if (slot_list.size() < 2U) {
    return;
  }
  SilhouetteLayout(slot_list, extents, params).run();
}

} // namespace Game::Formation::planning
