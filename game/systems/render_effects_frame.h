#pragma once
#include <QQuaternion>
#include <QVector3D>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "arrow_instance.h"
#include "arrow_visual_style.h"
#include "projectile_impact_event.h"
#include "projectile_kind.h"
#include "spent_projectile.h"

namespace Game::Systems {

struct HealingBeamView {
  QVector3D start;
  QVector3D end;
  QVector3D color;
  float progress{};
  float beam_width{};
  float intensity{};
};

enum class ProjectileShape : std::uint8_t {
  Arrow,
  Stone
};

struct ProjectileView {
  ProjectileShape shape{ProjectileShape::Arrow};
  QVector3D start;
  QVector3D end;
  QVector3D color;
  float progress{};
  float arc_height{};
  float scale{1.0F};
  float length_scale{1.0F};
  float roll_deg{};
  float spin_rate_deg{};
  float trail_alpha{};
  float trail_length{};
  float brightness{1.0F};
  ProjectileKind kind{ProjectileKind::Arrow};
  ArrowVisualStyle visual_style{ArrowVisualStyle::Focused};
  bool ballista_bolt{false};
  int attacker_owner{0};
  int target_owner{0};
  // The magic of the bow it left: 0 none, 1 fire, 2 ice, 3 poison.
  std::uint8_t magic{0};
};

struct RockfallBoulderView {
  QVector3D position;
  QQuaternion orientation;
  float radius{1.0F};

  float sink{0.0F};
  std::uint32_t seed{0};
};

struct RockfallCacheView {
  QVector3D position;

  QVector3D downhill;
  QVector3D zone_target;
  float zone_radius{0.0F};
  float boulder_radius{0.55F};
  int boulders_left{0};
  int owner_id{-1};

  float push_progress{-1.0F};

  bool threatened{false};

  bool armed{true};
  std::uint32_t seed{0};
};

struct RockfallDustView {
  QVector3D position;
  float scale{1.0F};
  float age{0.0F};
};

struct RaftRenderView {
  QVector3D position;

  QVector3D across;
  std::array<QVector3D, 2> docks;
  float half_length{1.9F};
  float half_width{2.7F};
  bool moving{false};
  std::uint32_t seed{0};
};

// A commander's weapon lying on the field, waiting to be taken.
struct WeaponDropView {
  QVector3D position;
  // The colour of its magic; white for a plain weapon.
  QVector3D tint{1.0F, 1.0F, 1.0F};
  float age{0.0F};
  // 0 sword, 1 spear, 2 bow.
  std::uint8_t family{0};
  // 0 ordinary, 1 improved, 2 rare.
  std::uint8_t tier{0};
  bool enchanted{false};
  std::uint32_t seed{0};
  // The weapon's render id, enchantment included ("sword_falcata+fire").
  std::string visual;
};

// The burst of light where a commander has just taken up a weapon.
struct WeaponPickupView {
  // Where the commander who took it stands.
  QVector3D position;
  // Where the weapon lay; it flies from here into his hand.
  QVector3D from;
  QVector3D tint{1.0F, 1.0F, 1.0F};
  // 0 as it is taken, 1 when the light has gone.
  float progress{0.0F};
  std::uint32_t seed{0};
  std::string visual;
};

struct ShrineCorruptionView {
  QVector3D position;
  float radius{16.0F};
  std::uint32_t seed{0};
};

struct ShrinePulseView {
  QVector3D position;
  float radius{16.0F};
  float progress{0.0F};
  bool purifying{true};
  std::uint32_t seed{0};
};

struct CaptureRingView {
  QVector3D position;
  float radius{0.0F};
  bool contested{false};
};

struct RenderEffectsFrame {
  std::vector<ArrowInstance> arrows;
  std::vector<HealingBeamView> healing_beams;
  std::vector<ProjectileView> projectiles;
  std::vector<SpentProjectile> spent_projectiles;
  std::vector<ProjectileImpactEvent> projectile_impacts;
  std::vector<int> impact_attacker_owners;
  std::vector<int> impact_target_owners;
  std::vector<RockfallBoulderView> rockfall_boulders;
  std::vector<RockfallCacheView> rockfall_caches;
  std::vector<RockfallDustView> rockfall_dust;
  std::vector<RaftRenderView> rafts;
  std::vector<WeaponDropView> weapon_drops;
  std::vector<WeaponPickupView> weapon_pickups;
  std::vector<ShrineCorruptionView> shrine_corruptions;
  std::vector<ShrinePulseView> shrine_pulses;
  std::vector<CaptureRingView> capture_rings;
  bool has_sepulcher_shrines{false};
};

} // namespace Game::Systems
