#pragma once
#include <QVector3D>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "../core/entity.h"
#include "../core/system.h"
#include "../core/world.h"
#include "../game_config.h"
#include "arrow_visual_profile.h"
#include "projectile.h"
#include "projectile_impact_event.h"
#include "spent_projectile.h"

class QJsonObject;

namespace Game::Systems {

class ProjectileSystem : public Engine::Core::System {
public:
  ProjectileSystem();
  void update(Engine::Core::World* world, float delta_time) override;

  void publish_render_views(Engine::Core::World* world);

  void spawn_arrow(const QVector3D& start,
                   const QVector3D& end,
                   const QVector3D& color,
                   float speed = 8.0F,
                   bool is_ballista_bolt = false,
                   ProjectileKind kind = ProjectileKind::Arrow,
                   bool should_apply_damage = false,
                   int damage = 0,
                   Engine::Core::EntityID attacker_id = 0,
                   Engine::Core::EntityID target_id = 0,
                   float impact_radius = 0.0F,
                   float splash_damage_multiplier = 0.6F,
                   bool friendly_fire = false,
                   ArrowVisualStyle visual_style = ArrowVisualStyle::Focused,
                   std::optional<QVector3D> target_origin_at_launch = std::nullopt,

                   float arc_scale = 1.0F,

                   float visual_power = 1.0F);

  void spawn_stone(const QVector3D& start,
                   const QVector3D& end,
                   const QVector3D& color,
                   float speed = 5.0F,
                   float scale = 1.0F,
                   bool should_apply_damage = false,
                   int damage = 0,
                   Engine::Core::EntityID attacker_id = 0,
                   Engine::Core::EntityID target_id = 0,
                   std::optional<QVector3D> target_origin_at_launch = std::nullopt,
                   ProjectileKind kind = ProjectileKind::Stone);

  [[nodiscard]] auto projectiles() const -> const std::vector<ProjectilePtr>& {
    return m_projectiles;
  }
  [[nodiscard]] auto impacts() const -> const std::vector<ProjectileImpactEvent>& {
    return m_impacts;
  }
  [[nodiscard]] auto spent_projectiles() const -> const std::vector<SpentProjectile>& {
    return m_spent;
  }
  [[nodiscard]] auto capture_checkpoint() const -> QJsonObject;
  auto restore_checkpoint(const QJsonObject& state) -> bool;

private:
  struct PendingLaunchCue {
    const char* cue_id{nullptr};
    Engine::Core::EntityID attacker_id{0};
    bool counts_toward_volley{false};
    QVector3D position;
  };

  struct ImpactResolution {
    bool hit_target{false};
    bool damage_applied{false};
    bool shield_contact{false};
  };

  [[nodiscard]] auto resolve_impact(Engine::Core::World* world,
                                    Projectile* projectile) -> ImpactResolution;
  void publish_impact(Engine::Core::World* world,
                      const Projectile& projectile,
                      const ImpactResolution& resolution);
  static void confirm_commander_hit(Engine::Core::World* world,
                                    Engine::Core::EntityID attacker_id,
                                    const Engine::Core::Entity& target);

  void flush_launch_cues(Engine::Core::World* world);

  void record_spent_projectile(Engine::Core::World* world,
                               const Projectile& projectile,
                               const QVector3D& incoming_direction,
                               bool ballista_bolt);

  static constexpr int k_volley_arrow_threshold = 4;

  std::vector<ProjectilePtr> m_projectiles;
  std::vector<ProjectileImpactEvent> m_impacts;
  std::vector<SpentProjectile> m_spent;
  std::vector<PendingLaunchCue> m_pending_launch_cues;
  ArrowConfig m_arrow_config;
  std::uint32_t m_arrow_spawn_sequence{0};
  std::uint64_t m_impact_sequence{0};
};

} // namespace Game::Systems
