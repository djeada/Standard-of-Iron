#pragma once
#include <QMatrix4x4>
#include <QVector3D>

#include <cstdint>

#include "render/geom/mesh.h"

namespace Render {
namespace GL {
class FrameSubmitter;
class DrawResources;
} // namespace GL
} // namespace Render

namespace Game::Systems {
struct RenderEffectsFrame;
struct ProjectileView;
struct ProjectileImpactEvent;
struct SpentProjectile;
} // namespace Game::Systems

namespace Render::GL {

void for_each_projectile_mesh(const MeshVisitor& visit);

enum class ProjectileRelation : std::uint8_t {
  Neutral,
  Outgoing,
  Incoming,
};

[[nodiscard]] auto
classify_projectile_relation(int local_owner_id,
                             int attacker_owner_id,
                             int target_owner_id) -> ProjectileRelation;

struct ProjectileViewContext {
  int local_owner_id = 0;
  bool reduced_effects = false;
  // Claim flags and roll arrows belong to the view he commands from above.
  bool command_marks = true;

  [[nodiscard]] auto relation_for_owners(int attacker_owner,
                                         int target_owner) const -> ProjectileRelation;
};

inline constexpr int k_projectile_impact_effect_budget = 40;

[[nodiscard]] auto fireball_impact_envelope(float progress) -> float;

void render_projectiles(FrameSubmitter* renderer,
                        const DrawResources* resources,
                        const Game::Systems::RenderEffectsFrame& effects,
                        const ProjectileViewContext* view = nullptr);

void render_arrow_projectile(FrameSubmitter* renderer,
                             const DrawResources* resources,
                             const Game::Systems::ProjectileView& projectile,
                             const QVector3D& pos,
                             const QMatrix4x4& base_model,
                             ProjectileRelation relation = ProjectileRelation::Neutral,
                             bool reduced_effects = false);

void render_stone_projectile(FrameSubmitter* renderer,
                             const DrawResources* resources,
                             const Game::Systems::ProjectileView& projectile,
                             const QVector3D& pos,
                             const QMatrix4x4& base_model,
                             bool reduced_effects = false);

void render_rafts(FrameSubmitter* renderer,
                  const Game::Systems::RenderEffectsFrame& effects);

void render_rockfall(FrameSubmitter* renderer,
                     const Game::Systems::RenderEffectsFrame& effects,
                     const ProjectileViewContext* view = nullptr);

} // namespace Render::GL
