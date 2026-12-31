#pragma once

namespace Engine::Core {

// Present while a fighter goes on foot where no road leads: up the stands of an arena
// after the man he fights, over a wall, across a roof. He goes by what is drawn there
// and by hand and foot, as a commander in person does. Whoever leads him says where to,
// and goes on saying it; left to himself he soon comes down.
struct ScramblerComponent {
  static constexpr float k_remembers_seconds = 1.0F;

  float goal_x{0.0F};
  float goal_z{0.0F};
  // Within this distance of it he stops.
  float close_enough{0.0F};
  // How long he goes on without being told again.
  float sent_for{0.0F};
  // How high a troop's feet are over the ground and how fast they fall. A commander
  // keeps both himself.
  float height{0.0F};
  float fall_speed{0.0F};
  // How long something he cannot climb has been in his way. Then he goes along it, now
  // to the one side and now to the other, and farther every time.
  float held_up{0.0F};
  float detour{0.0F};
  int detours{0};

  void send_to(float x, float z, float stop) noexcept {
    goal_x = x;
    goal_z = z;
    close_enough = stop;
    sent_for = k_remembers_seconds;
  }
  [[nodiscard]] auto wanted() const noexcept -> bool { return sent_for > 0.0F; }
};

} // namespace Engine::Core
