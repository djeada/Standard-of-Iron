#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/component_presentation.h"
#include "core/wall_walk_way.h"

namespace Game::Systems {
class WallWalkNetwork;
}

namespace Game::Systems::WallWalk {

// How a way over a wall takes hold of a man of the company it was laid for.
enum class Hold : std::uint8_t {
  // Down on the ground, and it leads him no further.
  Free,
  // Stands on the ground before it until his turn comes.
  Waiting,
  // Goes to his place in the line before it.
  Queueing,
  // On it, or on the boards beside it.
  Led,
  // There is nothing under his feet any more.
  Falling
};

struct FileMan {
  std::uint16_t slot{0};
  // Where his feet are, how high that is over the ground, and which way he looks. For
  // one who queues, his place in the line.
  WaySpot feet;
  float elevation{0.0F};
  float yaw{0.0F};
  // Nobody has seen him yet, so he may as well stand at his post.
  bool fresh{false};
  // He holds his ground on the walk.
  bool fights{false};

  Hold hold{Hold::Free};
  // How far along the way he has come. Whoever is not on it yet is as far behind the
  // spot where he gets on as he has to go there.
  float along{0.0F};
  float gets_on{0.0F};
  // Where he goes next to get there.
  WaySpot steps_to;
  // Goes up or down with hands and feet.
  bool climbs{false};
};

[[nodiscard]] auto
file_man(const Engine::Core::FormationSoldierPresentation& soldier) -> FileMan;

// The men of a company one behind the other on their way, the foremost first.
class File {
public:
  // Shoulder to shoulder, facing out over the wall.
  static constexpr float k_shoulders = 0.27F;
  [[nodiscard]] static auto length_of(std::size_t men) -> float {
    return men > 1U ? k_shoulders * static_cast<float>(men - 1U) : 0.0F;
  }

  File(const Way& way, const WallWalkNetwork& walks, std::vector<FileMan> men);

  [[nodiscard]] auto men() const -> const std::vector<FileMan>& { return m_men; }
  // Where the man in the middle is, there is the company.
  [[nodiscard]] auto middle() const -> const FileMan& {
    return m_men[m_men.size() / 2U];
  }
  [[nodiscard]] auto leads_anybody() const -> bool;
  // The last ranks have also reached their posts and cleared the landing.
  [[nodiscard]] auto has_arrived() const -> bool;

  // Lets everybody go on for so long.
  void advance(float seconds);

private:
  void take_hold_of(FileMan& man, const WallWalkNetwork& walks) const;
  void
  lead(FileMan& man, std::size_t index, float post, float room, float seconds) const;

  const Way& m_way;
  // It leads up from the ground.
  bool m_leads_up{false};
  // It leads down from the wall. All go to its end, and nobody stands on it.
  bool m_leads_down{false};
  float m_spacing{k_shoulders};
  std::vector<FileMan> m_men;
};

// A way that begins on the ground, or ends there.
[[nodiscard]] auto begins_on_the_ground(const Way& way) -> bool;
[[nodiscard]] auto ends_on_the_ground(const Way& way) -> bool;

} // namespace Game::Systems::WallWalk
