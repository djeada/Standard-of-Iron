#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "../systems/nation_id.h"
#include "animation/clip_manifest.h"
#include "commander_ability.h"
#include "entity_id.h"

namespace Engine::Core {

class CommanderComponent;
class Entity;
class Registry;

enum class MountKind : std::uint8_t {
  Horse,
  Elephant,
  Boat
};

// What an animal or a boat can do under a man. Its lengths are those at scale one.
struct MountBuild {
  // Its pace at a loose rein and flat out.
  float pace{0.0F};
  float full_pace{0.0F};
  float acceleration{0.0F};
  float braking{0.0F};
  // Degrees a second, on the spot and flat out.
  float turn_standing{0.0F};
  float turn_running{0.0F};
  // How fast it leaves the ground, or nothing if it keeps its feet on it.
  float jump_speed{0.0F};
  // From this pace on it goes over a man in its way, and he costs it so much of it.
  float tramples_from{0.0F};
  float pace_per_man{0.0F};
  // How hard it throws him aside, an elephant's toss being 1.
  float throws{0.0F};
  // What its weight does to a body that takes more than that.
  int weight_damage{0};
  float half_width{0.0F};
  float half_length{0.0F};
  // The seat a man sits astride or the floor he stands on, and how far behind the
  // middle of the animal that is.
  bool astride{false};
  float saddle_height{0.0F};
  float saddle_behind{0.0F};
  // It goes on the water, and he steps aboard over its side.
  bool afloat{false};
  // The rail round the floor that he has to climb over.
  float rail_height{0.0F};
  float rail_aside{0.0F};

  // It breaks into its run as it gathers pace.
  [[nodiscard]] auto runs_at(float speed) const -> bool;
};

[[nodiscard]] auto mount_build(MountKind kind) -> const MountBuild&;

// A horse that stands ready for a rider. It is no unit: nobody selects it, hunts it
// or counts it, and the only one who can take it out is a led commander.
struct SaddleHorseComponent {
  static constexpr float k_scale = 0.66F;
  static constexpr int k_health = 900;

  // Whose coat and whose saddle it has.
  Game::Systems::NationID nation{Game::Systems::NationID::RomanRepublic};
  int health{k_health};
  // What it still runs at once its rider has left it at speed.
  float pace{0.0F};
  // Recomputed for the riderless pose. A raised floor is not a leap.
  float air_clearance{0.0F};
};

// Present from the moment a led commander goes to get on an animal until he is off it
// again. Whatever else there is to know about the ride follows from it.
struct CommanderRideComponent {
  enum class Stage : std::uint8_t {
    WalkingUp,
    GettingOn,
    Riding,
    GettingOff
  };

  EntityID mount{0};
  Stage stage{Stage::WalkingUp};
  // Where he stands beside it: he gets on from here, or comes down to it.
  QVector3D ground;
  float elapsed{0.0F};
};

// An animal or a boat a man can ride, as it stands or lies there.
struct Mount {
  EntityID id{0};
  MountKind kind{MountKind::Horse};
  float scale{1.0F};
  QVector3D stands;
  // The way it faces, in degrees.
  float yaw{0.0F};

  [[nodiscard]] auto build() const -> const MountBuild& { return mount_build(kind); }
  [[nodiscard]] auto half_width() const -> float { return build().half_width * scale; }
  [[nodiscard]] auto half_length() const -> float {
    return build().half_length * scale;
  }
  // How much higher than on foot it carries a man who is drawn at this scale.
  [[nodiscard]] auto lift(float man) const -> float;
  [[nodiscard]] auto ahead() const -> QVector3D;
  // The way its x axis points: its right flank is on this side, 1, its left one on -1.
  // Whoever is on neither gets on and off on the left, as men do.
  [[nodiscard]] auto aside() const -> QVector3D;
  [[nodiscard]] auto flank_of(const QVector3D& spot) const -> float;
  // The ground straight under whoever sits on it, and where it has to stand for him to
  // be over a given spot.
  [[nodiscard]] auto under_saddle() const -> QVector3D;
  [[nodiscard]] auto stands_under(const QVector3D& rider) const -> QVector3D;
};

[[nodiscard]] auto mount_at(const Registry& registry,
                            EntityID animal) -> std::optional<Mount>;

// How much of its health is left, 1 when it is unhurt.
[[nodiscard]] auto mount_health(const Registry& registry, EntityID animal) -> float;

// What carries him now: nothing while he still gets on or already gets off.
[[nodiscard]] auto mount_under(const Registry& registry,
                               EntityID rider) -> std::optional<Mount>;
[[nodiscard]] auto mount_under(const Entity& rider) -> std::optional<Mount>;

// Whether what carries him leaves him the room for it. On foot he has it always.
[[nodiscard]] auto has_room_for(const CommanderAbility& ability,
                                const std::optional<Mount>& mount) -> bool;

// How much higher than on foot he is up there, and nothing on foot.
[[nodiscard]] auto rider_lift(const Registry& registry, EntityID rider) -> float;

// Whoever rides the animal or is about to, or 0.
[[nodiscard]] auto rider_of(const Registry& registry, EntityID animal) -> EntityID;

// The commander a player leads this body by: himself, or whoever sits on its back.
[[nodiscard]] auto leader_of(const Registry& registry,
                             EntityID body) -> const CommanderComponent*;

// A troop that always is, or a man who has taken a horse.
[[nodiscard]] auto is_on_horseback(const Registry& registry, EntityID id) -> bool;
[[nodiscard]] auto is_on_horseback(const Entity& body) -> bool;

// One moment of getting on or off a horse: the move he is in, how much of the way over
// and up into the saddle is behind him, and how many degrees he is turned from the way
// the horse faces.
struct SwingMoment {
  Animation::TraversalMove move{Animation::TraversalMove::None};
  float phase{0.0F};
  float across{0.0F};
  float up{0.0F};
  float turned{0.0F};
  float seconds_left{0.0F};
};
[[nodiscard]] auto swing_moment(const CommanderRideComponent& ride,
                                const Mount& horse) -> SwingMoment;

// The one he is in now, and nothing when both his hands are his own.
[[nodiscard]] auto swing_of(const Registry& registry,
                            EntityID rider) -> std::optional<SwingMoment>;

// How far from the middle of the horse a man of this size gets on from.
[[nodiscard]] auto swing_reach(float man) -> float;

} // namespace Engine::Core
