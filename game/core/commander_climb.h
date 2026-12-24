#pragma once

#include <QVector3D>

#include <cmath>

#include "animation/traversal_manifest.h"
#include "entity_id.h"

namespace Engine::Core {

// Present only while a led commander goes over, up or across to something by
// hand. It says where and how he took hold. What he is doing at any moment
// follows from that alone, see `climb_moment`. Points are where his feet are.
struct CommanderClimbComponent {
  // Any face he can scale: a jump takes the first hold and the hands do the
  // rest, so the tallest tenement in a city is still a way up, not a wall.
  static constexpr float k_max_climb = 7.40F;
  // He swings himself over anything up to his chest.
  static constexpr float k_vault_height = 0.90F;
  static constexpr float k_max_span = 2.20F;
  // From one wall he can leap to another this far away. In an alley he goes from
  // face to face whichever way he steers.
  static constexpr float k_max_leap = 6.00F;
  static constexpr float k_alley = 3.40F;

  QVector3D from;
  // How fast he was going when he took hold.
  QVector3D arrival;
  // The edge his hands go for, and the way into the face below it.
  QVector3D lip;
  QVector3D into{0.0F, 0.0F, 1.0F};
  QVector3D to;
  float elapsed{0.0F};
  EntityID wall_id{0};

  // The same way on the level. Only a hillside leans back from him.
  [[nodiscard]] auto inward() const -> QVector3D {
    return QVector3D(into.x(), 0.0F, into.z()).normalized();
  }
  // How far in front of him the face was, at the height of his feet.
  [[nodiscard]] auto distance() const -> float {
    float const level = std::hypot(into.x(), into.z());
    return QVector3D::dotProduct(lip - from, inward()) +
           ((lip.y() - from.y()) * into.y() / level);
  }
  [[nodiscard]] auto is_vault() const -> bool {
    return wall_id == 0 && to.y() < lip.y() - 0.2F &&
           lip.y() - from.y() <= k_vault_height;
  }
};

// One moment of a climb: which move he is in, where that has his feet, and how
// long it is until he stands.
struct ClimbMoment {
  Animation::TraversalMove move{Animation::TraversalMove::None};
  float phase{0.0F};
  QVector3D feet;
  // Degrees he leans forward with a hillside.
  float lean{0.0F};
  // How long the wall has had his weight, and how far up it the edge still is
  // out of his reach.
  float seconds_on{0.0F};
  float out_of_reach{0.0F};
  float seconds_left{0.0F};

  // Until his chest is over the edge his hands can still let go of it.
  [[nodiscard]] auto can_let_go() const -> bool;
  // It takes a foot planted on the wall to leap from it.
  [[nodiscard]] auto can_push_off() const -> bool {
    return Animation::traversal_is_on_wall(move) && can_let_go() && seconds_on > 0.10F;
  }
  // His hands are on the edge or will be with the next pull.
  [[nodiscard]] auto edge_at_hand() const -> bool { return out_of_reach < 0.30F; }
  // With wall left above his reach he can kick himself on up it, once a stride.
  [[nodiscard]] auto can_bound() const -> bool {
    return (move == Animation::TraversalMove::WallRun ||
            move == Animation::TraversalMove::Climb) &&
           seconds_on > 0.35F && !edge_at_hand();
  }
};

// `scale` is the size the man is drawn at: a small one takes shorter pulls.
[[nodiscard]] auto climb_moment(const CommanderClimbComponent& climb,
                                float scale) -> ClimbMoment;

// How fast that is taking him, for when he lets go or comes off the end of it.
[[nodiscard]] auto climb_velocity(const CommanderClimbComponent& climb,
                                  float scale) -> QVector3D;

// How far in front of the edge a move ends for a man of this size.
[[nodiscard]] auto climb_reach(Animation::TraversalMove move, float scale) -> float;

} // namespace Engine::Core
