#include "formation_crowd.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <ranges>

#include "../../core/ambient_session.h"
#include "../../core/commander_climb.h"
#include "../../core/commander_ride.h"
#include "../../core/component.h"
#include "../../core/height_over_ground.h"
#include "../../core/world.h"
#include "../../units/rigid_body.h"
#include "../../units/spawn_type.h"
#include "../owner_registry.h"

namespace Game::Systems::Combat {
namespace {

using Engine::Core::EntityID;
using Index = Engine::Core::WorldSpatialIndex;

constexpr float k_mounted_width = 0.75F;
constexpr float k_mounted_half_length = 0.31F;
constexpr float k_lone_man_room = 0.24F;
// A man standing higher than this over the ground is out of everybody's way.
constexpr float k_overhead = 0.4F;

struct Velocity {
  float x{0.0F};
  float z{0.0F};
};

auto velocity_of(const Engine::Core::World& world, EntityID id) -> Velocity {
  if (auto const* leader = Engine::Core::leader_of(world.registry(), id)) {
    return {leader->fpv_motion_vx, leader->fpv_motion_vz};
  }
  auto const* facts = world.try_get<Engine::Core::MovementFactsComponent>(id);
  return facts != nullptr && facts->motor.valid
             ? Velocity{facts->motor.accepted_vx, facts->motor.accepted_vz}
             : Velocity{};
}

auto long_room(float half_width, float half_length) -> BodyRoom {
  return {.radius = half_width,
          .half_length = std::max(0.0F, half_length - half_width)};
}

auto lone_body_room(const Engine::Core::World& world, EntityID id) -> BodyRoom {
  if (auto const horse = Engine::Core::mount_under(world.registry(), id)) {
    return long_room(std::max(k_lone_man_room, horse->half_width()),
                     horse->half_length());
  }
  auto const& unit = *world.try_get<Engine::Core::UnitComponent>(id);
  auto const& scale = world.try_get<Engine::Core::TransformComponent>(id)->scale;
  auto const frame = Game::Units::standing_frame(unit.spawn_type);
  return frame ? long_room(frame->half_width * scale.x, frame->half_length * scale.z)
               : BodyRoom{.radius = k_lone_man_room};
}

// Whoever is up on a wall, in a howdah or in the air meets nobody down here. On a horse
// he is as high as its feet are.
auto on_the_ground(const Engine::Core::World& world, EntityID id) -> bool {
  auto const& registry = world.registry();
  float const saddle = Engine::Core::is_on_horseback(registry, id)
                           ? Engine::Core::rider_lift(registry, id)
                           : 0.0F;
  return Engine::Core::height_over_ground(registry, id) - saddle < k_overhead &&
         !world.has<Engine::Core::CommanderClimbComponent>(id);
}

// Where he stands and how he moves, as finely as it matters to the man beside him. A
// neighbour who shifts his weight does not wake a company that rests.
auto place_key(const Passerby& man) -> std::uint64_t {
  constexpr float k_shift = 0.04F;
  constexpr float k_pace = 0.10F;
  std::uint64_t key = 0U;
  for (float const value : {man.x / k_shift,
                            man.z / k_shift,
                            man.velocity_x / k_pace,
                            man.velocity_z / k_pace}) {
    key = (key ^ static_cast<std::uint32_t>(std::lrint(value))) * 0x9e3779b97f4a7c15ULL;
    key ^= key >> 29U;
  }
  return key;
}

auto body_at(float x,
             float z,
             const Velocity& velocity,
             float yaw,
             const BodyRoom& room) -> Passerby {
  Passerby body{.x = x,
                .z = z,
                .velocity_x = velocity.x,
                .velocity_z = velocity.z,
                .room = room.radius};
  if (room.half_length > 0.0F) {
    float const heading = yaw * std::numbers::pi_v<float> / 180.0F;
    body.spine_x = std::sin(heading) * room.half_length;
    body.spine_z = std::cos(heading) * room.half_length;
  }
  return body;
}

} // namespace

auto soldier_room(float spacing, bool mounted) -> BodyRoom {
  float const personal = std::max(0.28F, spacing * 0.72F);
  return mounted ? BodyRoom{.radius = std::max(k_mounted_width, personal) * 0.5F,
                            .half_length = k_mounted_half_length}
                 : BodyRoom{.radius = personal * 0.5F};
}

void CrowdBoard::Men::clear() {
  for (auto* column :
       {&x, &z, &velocity_x, &velocity_z, &room, &spine_x, &spine_z, &reach}) {
    column->clear();
  }
  slot.clear();
}

void CrowdBoard::Men::add(const Passerby& man,
                          float half_length,
                          std::uint16_t slot_index) {
  x.push_back(man.x);
  z.push_back(man.z);
  velocity_x.push_back(man.velocity_x);
  velocity_z.push_back(man.velocity_z);
  room.push_back(man.room);
  spine_x.push_back(man.spine_x);
  spine_z.push_back(man.spine_z);
  reach.push_back(man.room + half_length);
  slot.push_back(slot_index);
}

auto CrowdBoard::Men::at(std::size_t index) const -> Passerby {
  return {.x = x[index],
          .z = z[index],
          .velocity_x = velocity_x[index],
          .velocity_z = velocity_z[index],
          .room = room[index],
          .spine_x = spine_x[index],
          .spine_z = spine_z[index]};
}

void CrowdBoard::enlist(const Engine::Core::World& world,
                        EntityID id,
                        Company& company) {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
  auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
  if (unit == nullptr || transform == nullptr ||
      Game::Units::is_flying(unit->spawn_type) ||
      Game::Units::rigid_body_shape(unit->spawn_type).has_value() ||
      world.has<Engine::Core::RaftRiderComponent>(id) ||
      world.has<Engine::Core::PortalArrivalComponent>(id)) {
    return;
  }
  company.first_man = m_men.count();
  auto const add = [&](const Passerby& body, float half_length, std::uint16_t slot) {
    m_men.add(body, half_length, slot);
    company.places += place_key(body);
  };
  auto const* ranks = world.try_get<Engine::Core::FormationPresentationComponent>(id);
  bool const in_ranks = ranks != nullptr && !ranks->soldiers.empty();
  if (!in_ranks && on_the_ground(world, id)) {
    auto const room = lone_body_room(world, id);
    auto const& at = transform->position;
    add(body_at(at.x, at.z, velocity_of(world, id), transform->rotation.y, room),
        room.half_length,
        0U);
  } else if (in_ranks) {
    auto const room =
        soldier_room(ranks->spacing, Game::Units::is_cavalry(unit->spawn_type));
    for (auto const& man : ranks->soldiers) {
      if (man.alive && man.world_motion_valid &&
          man.height_above_ground() < k_overhead) {
        Velocity const velocity{man.world_velocity_x, man.world_velocity_z};
        add(body_at(man.world_x, man.world_z, velocity, man.world_yaw, room),
            room.half_length,
            man.slot_index);
      }
    }
  }
  company.man_count = m_men.count() - company.first_man;
  company.box = {.x = span_of(company, m_men.x, m_men.velocity_x),
                 .z = span_of(company, m_men.z, m_men.velocity_z)};
}

auto CrowdBoard::span_of(const Company& company,
                         const std::vector<float>& place,
                         const std::vector<float>& velocity) const -> Span {
  constexpr float k_far = 1.0e9F;
  Span span{.low = k_far, .high = -k_far, .slowest = k_far, .fastest = -k_far};
  for (std::size_t i = company.first_man; i < company.first_man + company.man_count;
       ++i) {
    span.low = std::min(span.low, place[i] - m_men.reach[i]);
    span.high = std::max(span.high, place[i] + m_men.reach[i]);
    span.slowest = std::min(span.slowest, velocity[i]);
    span.fastest = std::max(span.fastest, velocity[i]);
  }
  return span;
}

void CrowdBoard::survey(Engine::Core::World& world) {
  auto& index = world.spatial_index();
  index.refresh(world);
  auto const& entries = index.entries();
  m_companies.assign(entries.size(), {});
  m_left_to_right.clear();
  m_men.clear();
  for (std::uint32_t slot = 0U; slot < entries.size(); ++slot) {
    auto const& entry = entries[slot];
    if (!entry.is(Index::k_alive) ||
        entry.is(Index::k_building | Index::k_pending_removal)) {
      continue;
    }
    auto& company = m_companies[slot];
    company.owner_id = entry.owner_id;
    company.animal = entry.is(Index::k_wildlife);
    enlist(world, entry.id, company);
    if (company.man_count > 0U) {
      m_left_to_right.push_back(slot);
    }
  }
  pair_up(world);
  list_meetings();
}

// From left to right, every company is asked about those that begin before it ends.
void CrowdBoard::pair_up(const Engine::Core::World& world) {
  auto const* owners = Game::Session::services_for(world).owners;
  auto const begin = [this](std::uint32_t slot) {
    auto const& across = m_companies[slot].box.x;
    return across.low + (std::min(0.0F, across.slowest) * k_make_way_seconds);
  };
  auto const end = [this](std::uint32_t slot) {
    auto const& across = m_companies[slot].box.x;
    return across.high + (std::max(0.0F, across.fastest) * k_make_way_seconds);
  };
  std::ranges::sort(m_left_to_right, {}, [&](std::uint32_t slot) {
    return std::pair(begin(slot), slot);
  });
  m_pairs.clear();
  for (auto one = m_left_to_right.begin(); one != m_left_to_right.end(); ++one) {
    auto const& mine = m_companies[*one];
    float const last = end(*one);
    for (auto other = one + 1; other != m_left_to_right.end() && begin(*other) < last;
         ++other) {
      auto const& his = m_companies[*other];
      if (mine.box.meets(his.box, k_make_way_seconds)) {
        m_pairs.push_back(
            {.one = *one,
             .other = *other,
             .makes_way = mine.animal || his.animal ||
                          are_friends(owners, mine.owner_id, his.owner_id)});
      }
    }
  }
}

// Every pair is a meeting for both. Those of one company lie side by side.
void CrowdBoard::list_meetings() {
  for (auto const& pair : m_pairs) {
    ++m_companies[pair.one].meeting_count;
    ++m_companies[pair.other].meeting_count;
  }
  std::uint32_t first = 0U;
  for (auto& company : m_companies) {
    company.first_meeting = first;
    first += company.meeting_count;
    company.meeting_count = 0U;
  }
  m_meetings.resize(first);
  auto const meet = [this](std::uint32_t mine, std::uint32_t his, bool makes_way) {
    auto& company = m_companies[mine];
    m_meetings[company.first_meeting + company.meeting_count++] = {
        .company = his, .makes_way = makes_way};
    company.others_places += makes_way ? m_companies[his].places : 0U;
  };
  for (auto const& pair : m_pairs) {
    meet(pair.one, pair.other, pair.makes_way);
    meet(pair.other, pair.one, pair.makes_way);
  }
}

auto CrowdBoard::among_others(const Engine::Core::World& world,
                              EntityID company) const -> const Company* {
  auto const& index = world.spatial_index();
  auto const* entry = index.find(company);
  if (entry == nullptr) {
    return nullptr;
  }
  auto const slot = static_cast<std::size_t>(entry - index.entries().data());
  return slot < m_companies.size() && m_companies[slot].meeting_count > 0U
             ? &m_companies[slot]
             : nullptr;
}

void CrowdBoard::look_ahead(const Engine::Core::FormationSoldierPresentation& man,
                            const Company& company,
                            const Look& look,
                            std::vector<Passerby>& others) const {
  constexpr std::size_t k_abreast = 32U;
  others.clear();
  float const x = man.world_x;
  float const z = man.world_z;
  float const velocity_x = man.world_velocity_x;
  float const velocity_z = man.world_velocity_z;
  float const reach = look.room.radius + look.room.half_length;
  Box const his_own{.x = {x - reach, x + reach, velocity_x, velocity_x},
                    .z = {z - reach, z + reach, velocity_z, velocity_z}};

  // Holds him against so many men at once, each as they are when they pass nearest.
  auto const hold_against = [&](std::size_t first, std::size_t count, bool own) {
    std::array<float, k_abreast> room_left;
    for (std::size_t i = 0U; i < count; ++i) {
      std::size_t const at = first + i;
      float const gap_x = m_men.x[at] - x;
      float const gap_z = m_men.z[at] - z;
      float const closing_x = velocity_x - m_men.velocity_x[at];
      float const closing_z = velocity_z - m_men.velocity_z[at];
      float const closing_sq = (closing_x * closing_x) + (closing_z * closing_z);
      float const seconds = seconds_to_passing(
          (gap_x * closing_x) + (gap_z * closing_z), closing_sq, look.seconds);
      float const apart_x = gap_x - (closing_x * seconds);
      float const apart_z = gap_z - (closing_z * seconds);
      float const room = reach + m_men.reach[at];
      room_left[i] = (apart_x * apart_x) + (apart_z * apart_z) - (room * room);
    }
    for (std::size_t i = 0U; i < count; ++i) {
      if (room_left[i] < 0.0F && !(own && m_men.slot[first + i] == man.slot_index)) {
        others.push_back(m_men.at(first + i));
      }
    }
  };
  auto const meet = [&](const Company& other) {
    if (!his_own.meets(other.box, look.seconds)) {
      return;
    }
    for (std::size_t done = 0U; done < other.man_count; done += k_abreast) {
      hold_against(other.first_man + done,
                   std::min<std::size_t>(k_abreast, other.man_count - done),
                   &other == &company);
    }
  };

  meet(company);
  auto const meetings =
      std::span(m_meetings).subspan(company.first_meeting, company.meeting_count);
  for (auto const& meeting : meetings) {
    if (meeting.makes_way || look.enemies_too) {
      meet(m_companies[meeting.company]);
    }
  }
}

} // namespace Game::Systems::Combat
