#include "army_formation_planner.h"

#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <unordered_map>
#include <utility>

#include "../core/world.h"
#include "../systems/navigation/nav_grid.h"
#include "formation_frame.h"
#include "formation_ground.h"
#include "formation_seed.h"
#include "formation_silhouette.h"
#include "formation_slot_adjust.h"
#include "formation_slot_fitter.h"

namespace Game::Formation {

using planning::Bounds;
using planning::k_deg_to_rad;

namespace {

using MemberIndex = std::unordered_map<EntityID, const ArmyFormationMember*>;

class Hasher {
public:
  void mix(std::uint64_t value) {
    m_state ^= value + 0x9e3779b97f4a7c15ULL + (m_state << 6U) + (m_state >> 2U);
  }

  void mix_float(float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    mix(static_cast<std::uint64_t>(bits));
  }

  void mix(const std::string& value) {
    for (char const character : value) {
      mix(static_cast<std::uint64_t>(static_cast<unsigned char>(character)));
    }
    mix(value.size());
  }

  [[nodiscard]] auto value() const -> std::uint64_t { return m_state; }

private:
  std::uint64_t m_state{0xcbf29ce484222325ULL};
};

auto index_members(const std::vector<ArmyFormationMember>& members) -> MemberIndex {
  MemberIndex by_id;
  by_id.reserve(members.size());
  for (const auto& member : members) {
    by_id.emplace(member.entity_id, &member);
  }
  return by_id;
}

void hash_members(Hasher& hasher, const std::vector<ArmyFormationMember>& members) {
  for (const auto& member : members) {
    hasher.mix(member.entity_id);
    hasher.mix(static_cast<std::uint64_t>(member.troop_type));
    hasher.mix(static_cast<std::uint64_t>(member.roles));
    hasher.mix(member.doctrine);
    hasher.mix(static_cast<std::uint64_t>(member.allied));
    hasher.mix_float(member.footprint);

    hasher.mix_float(member.current_position.x());
    hasher.mix_float(member.current_position.z());
  }
}

void hash_options(Hasher& hasher, const ArmyFormationOptions& options) {
  hasher.mix(static_cast<std::uint64_t>(options.flank_preference));
  hasher.mix(static_cast<std::uint64_t>(options.ranged_placement));
  hasher.mix(static_cast<std::uint64_t>(options.mixed_policy));
  hasher.mix_float(options.frontage_scale);
  hasher.mix_float(options.depth_scale);
  hasher.mix_float(options.spacing_scale);
  hasher.mix(static_cast<std::uint64_t>(options.reserve_rows));
  hasher.mix(static_cast<std::uint64_t>(options.preserve_member_order));
  hasher.mix(static_cast<std::uint64_t>(options.doctrine_locked));
}

// How badly a formation sits: by who has to leave his place and how far it moved over.
auto misfit(const ArmyFormationPlan& plan, const QVector3D& spot) -> float {
  float const pitch = std::max(1.0F, plan.slot_spacing);
  return static_cast<float>(4 * plan.adjusted_count) + (plan.narrowed ? 1.0F : 0.0F) +
         (plan.anchor - spot).length() / pitch * 0.5F;
}

auto anchor_shifts(const ArmyFormationLayout& layout,
                   float facing) -> std::array<QVector3D, 6> {
  float const yaw = facing * k_deg_to_rad;
  QVector3D const forward(std::sin(yaw), 0.0F, std::cos(yaw));
  QVector3D const lateral(std::cos(yaw), 0.0F, -std::sin(yaw));
  float const depth = std::max(layout.depth, layout.slot_spacing);
  float const frontage = std::max(layout.frontage, layout.slot_spacing);
  return {forward * (-0.25F * depth),
          forward * (-0.5F * depth),
          lateral * (-0.25F * frontage),
          lateral * (0.25F * frontage),
          forward * (0.25F * depth),
          forward * (0.5F * depth)};
}

auto slot_extents_of(const std::vector<FormationSlot>& slot_list,
                     const MemberIndex& by_id) -> planning::SlotExtents {
  planning::SlotExtents extents;
  extents.roles.reserve(slot_list.size());
  extents.troop.reserve(slot_list.size());
  extents.allied.reserve(slot_list.size());
  for (const auto& slot : slot_list) {
    auto const it = by_id.find(slot.occupant);
    bool const known = it != by_id.end();
    extents.roles.push_back(known ? it->second->roles : 0U);
    extents.troop.push_back(known ? static_cast<int>(it->second->troop_type) : -1);
    extents.allied.push_back(known && it->second->allied ? 1U : 0U);
  }
  return extents;
}

void arrange_members(ArmyFormationLayout& layout,
                     const MemberIndex& members_by_id,
                     const ArmyFormationRequest& request,
                     const DoctrineIntentTemplate& tmpl) {
  planning::regularize_silhouette(
      layout.slot_list,
      slot_extents_of(layout.slot_list, members_by_id),
      {request.intent, request.frontage, layout.spacing, request.options, tmpl});

  planning::separate_footprints(layout.slot_list, layout.footprint_gap);
  planning::recentre_on_centroid(layout.slot_list);

  Bounds bounds;
  for (const auto& slot : layout.slot_list) {
    bounds.expand(slot.local_offset);
  }
  layout.frontage = bounds.width();
  layout.depth = bounds.depth();
  layout.valid = true;
}

auto reject(ArmyFormationLayout& layout, std::string reason) -> ArmyFormationLayout {
  layout.rejection_reason = std::move(reason);
  return std::move(layout);
}

// Everybody at the offset given for him, whatever his part in a battle.
auto loose_layout(const std::vector<ArmyFormationMember>& members,
                  const std::function<QVector3D(std::size_t)>& offset_of)
    -> ArmyFormationLayout {
  ArmyFormationLayout layout;
  layout.valid = !members.empty();
  Bounds bounds;
  for (std::size_t i = 0; i < members.size(); ++i) {
    FormationSlot slot;
    slot.id = static_cast<int>(i);
    slot.occupant = members[i].entity_id;
    slot.local_offset = offset_of(i);
    slot.heavy = members[i].heavy;
    bounds.expand(slot.local_offset);
    layout.slot_list.push_back(slot);
  }
  layout.frontage = bounds.width();
  layout.depth = bounds.depth();
  planning::recentre_on_centroid(layout.slot_list);
  return layout;
}

using Ground = std::optional<planning::FormationGround>;

auto ground_for(const ArmyFormationRequest& request) -> Ground {
  auto* grid = Game::Systems::NavGrid::get_pathfinder();
  return request.resolve_terrain && grid != nullptr
             ? Ground(std::in_place, *grid, request.anchor)
             : std::nullopt;
}

// Where the army is sent, or the nearest ground to it.
auto spot_on(Ground& ground, const ArmyFormationRequest& request) -> QVector3D {
  return ground ? ground->under(false).centre() : request.anchor;
}

auto front_to_back_slot_order(const std::vector<FormationSlot>& placed)
    -> std::vector<std::size_t> {
  std::vector<std::size_t> ordered(placed.size());
  std::iota(ordered.begin(), ordered.end(), 0U);
  std::ranges::stable_sort(ordered, {}, [&placed](std::size_t i) {
    const auto& offset = placed[i].local_offset;
    return std::pair(-offset.z(), std::abs(offset.x()));
  });
  return ordered;
}

// A formation as it is drawn on the ground, and the ground it takes up.
struct Drawing {
  ArmyFormationPlan plan;
  planning::SlotTerrainFitter fitter;
};

auto footprint_of(const FormationSlot& slot) -> planning::Footprint {
  return {slot.half_width, slot.half_depth, slot.heavy};
}

// Whoever cannot stand where he is drawn is marked as adjusted.
auto draw(Ground& ground,
          const ArmyFormationLayout& layout,
          const ArmyFormationRequest& request,
          const QVector3D& anchor) -> Drawing {
  Drawing drawing{.plan = {},
                  .fitter = {layout.slot_spacing,
                             layout.footprint_gap,
                             request.facing,
                             ground ? &*ground : nullptr}};
  auto& [plan, fitter] = drawing;
  static_cast<ArmyFormationLayout&>(plan) = layout;
  plan.anchor = anchor;
  plan.facing = request.facing;
  for (const auto& held : request.held_by_others) {
    fitter.leave_to_others(held.centre, held.radius);
  }
  for (auto const i : front_to_back_slot_order(plan.slot_list)) {
    auto& slot = plan.slot_list[i];
    QVector3D const offset = planning::rotate_offset(slot.local_offset, request.facing);
    slot.world_position = {
        anchor.x() + offset.x(), anchor.y(), anchor.z() + offset.z()};
    slot.facing = request.facing + slot.local_facing;
    bool const stands = fitter.stands_at(slot.world_position, footprint_of(slot));
    slot.status = stands ? SlotStatus::Valid : SlotStatus::Adjusted;
    plan.adjusted_count += stands ? 0 : 1;
  }
  return drawing;
}

// Finds room for whoever cannot stand where he is drawn.
auto find_room(Ground& ground, Drawing drawing) -> ArmyFormationPlan {
  auto& [plan, fitter] = drawing;
  for (auto const i : front_to_back_slot_order(plan.slot_list)) {
    auto& slot = plan.slot_list[i];
    if (slot.status != SlotStatus::Adjusted) {
      continue;
    }
    auto const room = fitter.room_for(slot.world_position, footprint_of(slot));
    slot.world_position = room.value_or(plan.anchor);
    // Over a gateway is not where the army was sent, but near enough to wait.
    if (!room || ground->under(slot.heavy).is_beyond_a_gateway(*room)) {
      slot.status = SlotStatus::Blocked;
      --plan.adjusted_count;
      ++plan.blocked_count;
    }
  }
  plan.valid = plan.valid && plan.placed_count() > 0;
  if (!plan.valid && plan.rejection_reason.empty()) {
    plan.rejection_reason =
        QCoreApplication::translate(
            "Formation", "No part of this formation fits on the chosen ground.")
            .toStdString();
  }
  return std::move(plan);
}

// The same formation with everybody that much closer to the others.
auto closed_up(ArmyFormationLayout layout, float share) -> ArmyFormationLayout {
  for (auto& slot : layout.slot_list) {
    slot.local_offset *= share;
    slot.half_width *= share;
    slot.half_depth *= share;
  }
  layout.frontage *= share;
  layout.depth *= share;
  layout.slot_spacing *= share;
  layout.footprint_gap *= share;
  return layout;
}

// Before anybody stays outside they all stand closer.
auto settle(Ground& ground,
            const Drawing& drawing,
            const ArmyFormationRequest& request) -> ArmyFormationPlan {
  auto const& drawn = drawing.plan;
  auto plan = find_room(ground, drawing);
  for (float const share : {0.75F, 0.5F}) {
    if (plan.blocked_count > 0) {
      plan = find_room(ground,
                       draw(ground, closed_up(drawn, share), request, drawn.anchor));
    }
  }
  return plan;
}

} // namespace

auto ArmyFormationPlanner::fit_to_ground(
    const ArmyFormationLayout& first_layout,
    const std::vector<ArmyFormationMember>& members,
    const ArmyFormationRequest& request) -> ArmyFormationPlan {
  constexpr int k_narrower_attempts = 3;
  constexpr float k_narrowing = 0.62F;

  auto ground = ground_for(request);
  QVector3D const spot = spot_on(ground, request);
  Drawing best = draw(ground, first_layout, request, spot);
  if (!ground || !first_layout.valid) {
    return settle(ground, best, request);
  }
  auto const keep_the_better = [&](Drawing&& drawing) {
    if (misfit(drawing.plan, spot) < misfit(best.plan, spot)) {
      best = std::move(drawing);
    }
  };

  for (const auto& shift : anchor_shifts(first_layout, request.facing)) {
    // An army that moves over a little does not move over a wall.
    if (!best.plan.keeps_shape() && ground->under(false).holds(spot + shift)) {
      keep_the_better(draw(ground, first_layout, request, spot + shift));
    }
  }

  ArmyFormationRequest narrower = request;
  narrower.frontage =
      request.frontage > 0.01F ? request.frontage : first_layout.frontage;
  for (int i = 0; i < k_narrower_attempts && !best.plan.keeps_shape(); ++i) {
    narrower.frontage = std::max(1.0F, narrower.frontage * k_narrowing);
    auto layout = build_layout(members, narrower);
    layout.narrowed = true;
    keep_the_better(draw(ground, layout, request, spot));
  }
  return settle(ground, best, request);
}

auto ArmyFormationPlanner::plan(const std::vector<ArmyFormationMember>& members,
                                const ArmyFormationRequest& request)
    -> ArmyFormationPlan {
  return fit_to_ground(build_layout(members, request), members, request);
}

auto ArmyFormationPlanner::plan(Engine::Core::World& world,
                                const ArmyFormationRequest& request)
    -> ArmyFormationPlan {
  return plan(collect_members(world, request.members), request);
}

auto ArmyFormationPlanner::kind_of(const ArmyFormationMember& member) -> std::uint64_t {
  Hasher hasher;
  hasher.mix(static_cast<std::uint64_t>(member.troop_type));
  hasher.mix(static_cast<std::uint64_t>(member.individuals));
  hasher.mix(static_cast<std::uint64_t>(member.heavy));

  if (member.allied) {
    hasher.mix(0xa111edULL);
  }
  return hasher.value();
}

auto ArmyFormationPlanner::footprints_overlap(const FormationSlot& a,
                                              const FormationSlot& b,
                                              float gap) -> bool {
  auto const axes = planning::frame_axes(a.facing);
  QVector3D const offset = b.world_position - a.world_position;
  return planning::local_overlap(QVector3D::dotProduct(offset, axes.lateral),
                                 QVector3D::dotProduct(offset, axes.depth),
                                 a.half_width,
                                 a.half_depth,
                                 b.half_width,
                                 b.half_depth,
                                 gap);
}

auto ArmyFormationPlanner::first_overlap(const std::vector<FormationSlot>& slot_list,
                                         float gap) -> std::pair<int, int> {
  for (std::size_t i = 0; i < slot_list.size(); ++i) {
    if (slot_list[i].status == SlotStatus::Blocked) {
      continue;
    }
    for (std::size_t j = i + 1; j < slot_list.size(); ++j) {
      if (slot_list[j].status == SlotStatus::Blocked) {
        continue;
      }
      if (footprints_overlap(slot_list[i], slot_list[j], gap)) {
        return {static_cast<int>(i), static_cast<int>(j)};
      }
    }
  }
  return {-1, -1};
}

auto ArmyFormationPlanner::layout_signature(
    const std::vector<ArmyFormationMember>& members,
    const ArmyFormationRequest& request) -> std::uint64_t {
  Hasher hasher;
  hash_members(hasher, members);

  hasher.mix_float(request.facing);
  hasher.mix(static_cast<std::uint64_t>(request.intent));
  for (const auto& member : members) {
    hasher.mix(static_cast<std::uint64_t>(member.individuals));
  }
  hasher.mix(request.doctrine);
  hasher.mix_float(request.spacing);
  hasher.mix_float(request.frontage);
  hash_options(hasher, request.options);

  return hasher.value();
}

auto ArmyFormationPlanner::build_layout(const std::vector<ArmyFormationMember>& members,
                                        const ArmyFormationRequest& request)
    -> ArmyFormationLayout {
  ArmyFormationLayout layout;
  layout.intent = request.intent;
  layout.signature = layout_signature(members, request);

  if (members.empty()) {
    return reject(layout,
                  QCoreApplication::translate(
                      "Formation", "No units eligible for formation placement.")
                      .toStdString());
  }

  layout.doctrine = resolve_doctrine(members, request);
  const auto& doctrine = DoctrineRegistry::instance().get_or_neutral(layout.doctrine);
  auto const reason = DoctrineRegistry::instance().availability_reason(
      layout.doctrine,
      request.intent,
      combined_roles(members),
      static_cast<int>(members.size()));
  if (!reason.empty()) {
    return reject(layout, reason);
  }
  const auto* tmpl = doctrine.resolve_template(request.intent);
  if (tmpl == nullptr) {
    return reject(
        layout,
        QCoreApplication::translate(
            "Formation", "This doctrine has no template for the chosen formation.")
            .toStdString());
  }

  float const spacing =
      std::max(0.2F,
               request.spacing * tmpl->spacing_scale *
                   std::clamp(request.options.spacing_scale, 0.4F, 2.5F));
  layout.spacing = spacing;
  // The lane left between troops: most of a pace, never less than half a metre.
  float const lane = std::max(0.45F, spacing * 0.9F);
  layout.footprint_gap = lane * 0.5F;

  float files_aspect = tmpl->unit_files_aspect;
  if (is_battle_order_intent(request.intent) && files_aspect > 0.0F) {
    files_aspect *= std::clamp(request.options.frontage_scale, 0.4F, 3.0F) /
                    std::clamp(request.options.depth_scale, 0.4F, 3.0F);
  }
  std::vector<ArmyFormationMember> shaped = members;
  for (auto& member : shaped) {
    shape_member_for_intent(member, files_aspect);
  }
  float narrowest = std::numeric_limits<float>::max();
  for (const auto& member : shaped) {
    narrowest = std::min(narrowest, member.half_width * 2.0F);
  }
  layout.slot_spacing = std::max(spacing, narrowest + lane);
  layout.slot_list =
      planning::seed_slots(shaped, *tmpl, request.options, request.facing);
  if (layout.slot_list.empty()) {
    return reject(layout, "The formation template produced no slot_list.");
  }

  arrange_members(layout, index_members(shaped), request, *tmpl);
  number_ranks(layout.slot_list, layout.slot_spacing);
  return layout;
}

auto ArmyFormationPlanner::place(const ArmyFormationLayout& layout,
                                 const ArmyFormationRequest& request)
    -> ArmyFormationPlan {
  auto ground = ground_for(request);
  return settle(
      ground, draw(ground, layout, request, spot_on(ground, request)), request);
}

auto ArmyFormationPlanner::fits(const ArmyFormationLayout& layout,
                                const ArmyFormationRequest& request) -> bool {
  auto ground = ground_for(request);
  return draw(ground, layout, request, request.anchor).plan.adjusted_count == 0;
}

auto ArmyFormationPlanner::scatter_offsets(int count,
                                           float spacing) -> std::vector<QVector3D> {
  std::vector<QVector3D> offsets;
  if (count <= 0) {
    return offsets;
  }
  offsets.reserve(static_cast<std::size_t>(count));
  int const side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
  for (int i = 0; i < count; ++i) {
    float const column = static_cast<float>(i % side);
    float const row = static_cast<float>(i / side);
    float const half = static_cast<float>(side - 1) * 0.5F;
    offsets.emplace_back((column - half) * spacing, 0.0F, (row - half) * spacing);
  }
  return offsets;
}

auto ArmyFormationPlanner::scatter_layout(
    const std::vector<ArmyFormationMember>& members) -> ArmyFormationLayout {
  auto const side_of = [&](std::size_t i) {
    return 2.0F * members[i].footprint;
  };
  float ground = 0.0F;
  std::vector<std::size_t> widest_first(members.size());
  for (std::size_t i = 0; i < members.size(); ++i) {
    widest_first[i] = i;
    ground += side_of(i) * side_of(i);
  }
  std::ranges::stable_sort(widest_first, std::greater<>{}, side_of);

  // In rows about as long as the whole block is deep.
  constexpr float k_rounding = 0.01F;
  float const row_length = std::sqrt(ground) - k_rounding;
  std::vector<QVector3D> offsets(members.size());
  QVector3D corner;
  float row_depth = 0.0F;
  for (auto const i : widest_first) {
    if (corner.x() >= row_length) {
      corner = {0.0F, 0.0F, corner.z() + row_depth};
      row_depth = 0.0F;
    }
    float const side = side_of(i);
    offsets[i] = corner + QVector3D(side, 0.0F, side) * 0.5F;
    corner.setX(corner.x() + side);
    row_depth = std::max(row_depth, side);
  }

  auto layout = loose_layout(members, [&offsets](std::size_t i) { return offsets[i]; });
  for (std::size_t i = 0; i < members.size(); ++i) {
    layout.slot_list[i].half_width = side_of(i) * 0.5F;
    layout.slot_list[i].half_depth = side_of(i) * 0.5F;
  }
  layout.slot_spacing = members.empty() ? 1.0F : side_of(widest_first.back());
  layout.spacing = layout.slot_spacing;
  return layout;
}

auto ArmyFormationPlanner::present_layout(
    const std::vector<ArmyFormationMember>& members,
    float facing) -> ArmyFormationLayout {
  return loose_layout(members, [&members, facing](std::size_t i) {
    return planning::rotate_offset(members[i].current_position, -facing);
  });
}

} // namespace Game::Formation
