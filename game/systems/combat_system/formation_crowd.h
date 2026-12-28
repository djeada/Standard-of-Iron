#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "../../core/entity_id.h"

namespace Engine::Core {
class World;
struct FormationSoldierPresentation;
} // namespace Engine::Core

namespace Game::Systems::Combat {

// How far ahead a man sees somebody coming.
inline constexpr float k_make_way_seconds = 1.0F;

// The ground a body wants to itself: a disc for a man, drawn out along the way it
// faces for a horse. Two bodies are apart when their rooms do not overlap.
struct BodyRoom {
  float radius{0.0F};
  float half_length{0.0F};
};

[[nodiscard]] auto soldier_room(float spacing, bool mounted) -> BodyRoom;

// How long until two who close on each other pass nearest. `along` is their gap times
// the pace they close it at. Whoever hardly moves is taken where he stands: two men
// who shift their weight would otherwise answer each other's every step for ever.
[[nodiscard]] inline auto
seconds_to_passing(float along, float closing_sq, float foresight) -> float {
  constexpr float k_strolling_sq = 0.5F * 0.5F;
  return std::clamp(along / std::max(closing_sq, k_strolling_sq), 0.0F, foresight);
}

// Somebody a man would walk into. The room is this far round a line that reaches
// `spine` out of the middle to either end of a long body.
struct Passerby {
  float x{0.0F};
  float z{0.0F};
  float velocity_x{0.0F};
  float velocity_z{0.0F};
  float room{0.0F};
  float spine_x{0.0F};
  float spine_z{0.0F};
};

// Who might walk into whom this tick.
//
// Friendly companies walk through one another and it is their men who make way. So they
// do for any animal in the field, whether it is somebody's or nobody's.
// Asking every man about every other would cost more than the march itself, so the
// companies are asked first: each has a box round its men, and only where the gap
// between two boxes can close while they look ahead are the men held against each
// other. Companies that march side by side never do, and one with nobody near costs
// its box and nothing else.
class CrowdBoard {
public:
  // Where a body or a company lies along one axis, and how fast it goes along it.
  struct Span {
    float low{0.0F};
    float high{0.0F};
    float slowest{0.0F};
    float fastest{0.0F};

    [[nodiscard]] auto meets(const Span& other, float seconds) const -> bool {
      return low - other.high < std::max(0.0F, other.fastest - slowest) * seconds &&
             other.low - high < std::max(0.0F, fastest - other.slowest) * seconds;
    }
  };

  struct Box {
    Span x;
    Span z;

    [[nodiscard]] auto meets(const Box& other, float seconds) const -> bool {
      return x.meets(other.x, seconds) && z.meets(other.z, seconds);
    }
  };

  struct Company {
    Box box;
    std::uint32_t first_man{0U};
    std::uint32_t man_count{0U};
    std::uint32_t first_meeting{0U};
    std::uint32_t meeting_count{0U};
    int owner_id{0};
    bool animal{false};
    // Another number as soon as one of its men stands visibly elsewhere.
    std::uint64_t places{0U};
    // The same for all it meets and makes way for.
    std::uint64_t others_places{0U};
  };

  struct Look {
    BodyRoom room;
    float seconds{k_make_way_seconds};
    bool enemies_too{false};
  };

  void survey(Engine::Core::World& world);

  // The company as it stands on the board, or nothing while nobody is near it.
  [[nodiscard]] auto
  among_others(const Engine::Core::World& world,
               Engine::Core::EntityID company) const -> const Company*;

  // Everybody a man of this company would walk into, his own rank included.
  void look_ahead(const Engine::Core::FormationSoldierPresentation& man,
                  const Company& company,
                  const Look& look,
                  std::vector<Passerby>& others) const;

private:
  struct Meeting {
    std::uint32_t company{0U};
    bool makes_way{false};
  };
  struct Pair {
    std::uint32_t one{0U};
    std::uint32_t other{0U};
    bool makes_way{false};
  };

  // Everybody on the field, company after company. Column by column, so that a man is
  // held against a whole company in a handful of instructions.
  struct Men {
    std::vector<float> x;
    std::vector<float> z;
    std::vector<float> velocity_x;
    std::vector<float> velocity_z;
    std::vector<float> room;
    std::vector<float> spine_x;
    std::vector<float> spine_z;
    // From the middle to the end of the room.
    std::vector<float> reach;
    std::vector<std::uint16_t> slot;

    void clear();
    void add(const Passerby& man, float half_length, std::uint16_t slot_index);
    [[nodiscard]] auto count() const -> std::uint32_t {
      return static_cast<std::uint32_t>(x.size());
    }
    [[nodiscard]] auto at(std::size_t index) const -> Passerby;
  };

  void
  enlist(const Engine::Core::World& world, Engine::Core::EntityID id, Company& company);
  [[nodiscard]] auto span_of(const Company& company,
                             const std::vector<float>& place,
                             const std::vector<float>& velocity) const -> Span;
  void pair_up(const Engine::Core::World& world);
  void list_meetings();

  // By the company's place in the world's spatial index.
  std::vector<Company> m_companies;
  std::vector<std::uint32_t> m_left_to_right;
  std::vector<Pair> m_pairs;
  std::vector<Meeting> m_meetings;
  Men m_men;
};

} // namespace Game::Systems::Combat
