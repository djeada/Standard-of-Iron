#include "formation_seed.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "formation_frame.h"
#include "formation_row_split.h"
#include "formation_slot_adjust.h"

namespace Game::Formation::planning {

namespace {

// One step of the order; any length would do, as long as ranks a step apart
// read as different ranks.
constexpr float k_step = 1.0F;

using MemberRefs = std::vector<const ArmyFormationMember*>;

struct AssignedLine {
  const DoctrineLineRule* rule{nullptr};
  MemberRefs members;
};

// Each troop stands in the first line whose rule takes it, or the last line.
auto assign_lines(const DoctrineIntentTemplate& tmpl,
                  const std::vector<ArmyFormationMember>& members)
    -> std::vector<AssignedLine> {
  std::vector<AssignedLine> lines;
  lines.reserve(tmpl.lines.size());
  for (const auto& rule : tmpl.lines) {
    lines.push_back({&rule, {}});
  }
  if (lines.empty()) {
    return lines;
  }
  for (const auto& member : members) {
    auto line = std::find_if(lines.begin(), lines.end(), [&](const AssignedLine& l) {
      return l.rule->matches(member.roles);
    });
    (line == lines.end() ? lines.back() : *line).members.push_back(&member);
  }
  return lines;
}

auto left_to_right(const QVector3D& lateral_axis) {
  return [lateral_axis](const ArmyFormationMember* a, const ArmyFormationMember* b) {
    float const a_lateral = QVector3D::dotProduct(a->current_position, lateral_axis);
    float const b_lateral = QVector3D::dotProduct(b->current_position, lateral_axis);
    if (a_lateral != b_lateral) {
      return a_lateral < b_lateral;
    }
    return a->entity_id < b->entity_id;
  };
}

// Like troops side by side, each kind from left to right as they stand now.
void order_line(MemberRefs& members, const QVector3D& lateral_axis) {
  auto const by_lateral = left_to_right(lateral_axis);
  std::stable_sort(members.begin(),
                   members.end(),
                   [&](const ArmyFormationMember* a, const ArmyFormationMember* b) {
                     if (a->troop_type != b->troop_type) {
                       return static_cast<int>(a->troop_type) <
                              static_cast<int>(b->troop_type);
                     }
                     return by_lateral(a, b);
                   });
}

auto flank_right_weight(const DoctrineLineRule& rule,
                        FlankPreference preference) -> float {
  switch (preference) {
  case FlankPreference::StrongLeft:
    return 0.35F;
  case FlankPreference::StrongRight:
    return 0.65F;
  case FlankPreference::Split:
    return 0.5F;
  case FlankPreference::Balanced:
    break;
  }
  return rule.right_side_weight;
}

// How many of `total` riders take the left flank; with two or more, each
// flank gets at least one.
auto left_flank_count(int total, float right_weight) -> int {
  int const right = std::clamp(
      static_cast<int>(std::lround(static_cast<float>(total) * right_weight)),
      0,
      total);
  if (total < 2) {
    return total - right;
  }
  return std::clamp(total - right, 1, total - 1);
}

class Seeder {
public:
  Seeder(std::size_t count, bool counts_files)
      : m_counts_files(counts_files) {
    m_out.reserve(count);
  }

  void put(const ArmyFormationMember& member, ArmyRole role, float x, float z) {
    FormationSlot slot;
    slot.id = static_cast<int>(m_out.size());
    slot.role = role;
    slot.local_offset = QVector3D(x, 0.0F, z);
    slot.occupant = member.entity_id;
    slot.half_width = member.half_width;
    slot.half_depth = member.half_depth;
    slot.heavy = member.heavy;
    slot.files = m_counts_files ? member.files : 0;
    m_out.push_back(slot);
  }

  // A line's ranks, as many abreast as its rule allows, behind the last line.
  void line(const DoctrineLineRule& rule, const MemberRefs& members) {
    std::size_t index = 0;
    auto const rows = balanced_rows(
        static_cast<int>(members.size()), rule.max_per_row, rule.min_per_row);
    for (int const in_row : rows) {
      for (int col = 0; col < in_row; ++col) {
        float const x =
            (static_cast<float>(col) - static_cast<float>(in_row - 1) * 0.5F) * k_step;
        m_half_width = std::max(m_half_width, std::abs(x));
        put(*members[index++], rule.role, x, m_z);
      }
      m_z -= k_step;
    }
    m_z -= k_step;
  }

  // Riders level with the front, the left ones beyond the line's left end and
  // the right ones beyond its right.
  void flanks(const DoctrineLineRule& rule,
              MemberRefs members,
              const QVector3D& lateral_axis,
              FlankPreference preference) {
    std::stable_sort(members.begin(), members.end(), left_to_right(lateral_axis));
    auto const total = static_cast<int>(members.size());
    int const left = left_flank_count(total, flank_right_weight(rule, preference));
    for (int i = 0; i < total; ++i) {
      bool const on_left = i < left;
      float const out = static_cast<float>(on_left ? left - i : i - left + 1) * k_step;
      put(*members[static_cast<std::size_t>(i)],
          on_left ? ArmyRole::LeftFlank : ArmyRole::RightFlank,
          on_left ? -(m_half_width + out) : m_half_width + out,
          0.0F);
    }
  }

  [[nodiscard]] auto take() -> std::vector<FormationSlot> { return std::move(m_out); }

private:
  std::vector<FormationSlot> m_out;
  bool m_counts_files{false};
  float m_z{0.0F};
  float m_half_width{0.0F};
};

} // namespace

auto seed_slots(const std::vector<ArmyFormationMember>& members,
                const DoctrineIntentTemplate& tmpl,
                const ArmyFormationOptions& options,
                float facing) -> std::vector<FormationSlot> {
  float const yaw = facing * k_deg_to_rad;
  QVector3D const lateral_axis(std::cos(yaw), 0.0F, -std::sin(yaw));

  auto lines = assign_lines(tmpl, members);
  if (!options.preserve_member_order) {
    for (auto& line : lines) {
      order_line(line.members, lateral_axis);
    }
  }

  Seeder seeder(members.size(), tmpl.unit_files_aspect > 0.0F);
  for (const auto& line : lines) {
    if (line.rule->placement != LinePlacement::SplitFlanks && !line.members.empty()) {
      seeder.line(*line.rule, line.members);
    }
  }
  FlankPreference const preference =
      options.flank_preference == FlankPreference::Balanced ? tmpl.default_flank
                                                            : options.flank_preference;
  for (const auto& line : lines) {
    if (line.rule->placement == LinePlacement::SplitFlanks && !line.members.empty()) {
      seeder.flanks(*line.rule, line.members, lateral_axis, preference);
    }
  }

  auto slot_list = seeder.take();
  int const reserve_rows =
      options.reserve_rows >= 0 ? options.reserve_rows : tmpl.reserve_rows;
  apply_reserve_rows(slot_list, reserve_rows, k_step);
  return slot_list;
}

} // namespace Game::Formation::planning
