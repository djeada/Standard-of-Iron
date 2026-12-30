#include "projectile_system.h"

#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string_view>

#include "../audio/cue_ids.h"
#include "../core/ambient_session.h"
#include "../core/component_gameplay.h"
#include "../core/duellist.h"
#include "../core/event_manager.h"
#include "../core/world.h"
#include "../map/terrain_service.h"
#include "arrow_projectile.h"
#include "combat_rules.h"
#include "combat_system/combat_hit_resolver.h"
#include "defensive_unit_layout_service.h"
#include "formation_combat_geometry.h"
#include "stone_projectile.h"

namespace Game::Systems {

namespace {

constexpr float k_min_progress_for_impact = 1.0F - 1.0e-5F;

auto launch_cue_for_kind(ProjectileKind kind,
                         bool is_ballista_bolt,
                         ArrowVisualStyle style = ArrowVisualStyle::Focused) -> const
    char* {
  if (is_ballista_bolt) {
    return "combat.siege_launch";
  }
  switch (kind) {
  case ProjectileKind::SlingStone:
    return "combat.sling_throw";
  case ProjectileKind::Javelin:
    return "combat.javelin_throw";
  case ProjectileKind::Stone:
  case ProjectileKind::FlamingStone:
    return "combat.siege_launch";
  case ProjectileKind::Fireball:
    return Game::Audio::Cue::k_combat_spell_cast;
  case ProjectileKind::Thunderbolt:
    return "combat.thunderbolt_cast";
  default:
    if (style == ArrowVisualStyle::Javelin) {
      return "combat.javelin_throw";
    }
    return style == ArrowVisualStyle::Aimed ||
                   style == ArrowVisualStyle::CommanderSignature
               ? "combat.bow_loose_heavy"
               : "combat.arrow_launch";
  }
}

auto impact_cue_for(ProjectileKind kind,
                    bool is_ballista_bolt,
                    bool aimed_shot,
                    bool hit_target,
                    bool damage_applied) -> const char* {
  if (kind == ProjectileKind::SlingStone || kind == ProjectileKind::Javelin) {
    return hit_target ? "combat.hit.arrow" : "combat.skirmisher_ground_impact";
  }
  if (kind == ProjectileKind::Fireball) {
    return "combat.fireball_impact";
  }
  if (kind == ProjectileKind::Thunderbolt) {
    return "combat.thunderbolt_strike";
  }
  bool const siege = is_ballista_bolt || kind == ProjectileKind::Stone ||
                     kind == ProjectileKind::FlamingStone;
  if (siege) {
    return damage_applied ? nullptr : "combat.siege_impact";
  }
  if (aimed_shot) {
    return hit_target ? "combat.hit.arrow" : nullptr;
  }
  return "combat.arrow_flyby";
}
// A company stands all round the spot its enemy aims at. A man in a duel stands alone,
// and one who has left the spot is missed.
constexpr float k_projectile_escape_radius = 1.5F;
constexpr float k_duel_escape_radius = 0.55F;
constexpr QVector3D k_burst_fire{1.0F, 0.42F, 0.10F};

// How far the target has gone from the spot the missile was meant for.
auto gone_since_it_was_loosed(const Engine::Core::Entity& target,
                              const Projectile& projectile) -> QVector3D {
  auto const* body = target.get_component<Engine::Core::TransformComponent>();
  if (body == nullptr) {
    return {};
  }
  auto const meant_for = projectile.get_target_locked_position();
  return {body->position.x - meant_for.x(), 0.0F, body->position.z - meant_for.z()};
}

// It strikes a commander where he is, not where he was, or his shield would never be
// in its way.
auto where_it_strikes(const Engine::Core::Entity& target,
                      const Projectile& projectile) -> QVector3D {
  return CombatRules::uses_rpg_combat_rules(&target)
             ? projectile.get_end() + gone_since_it_was_loosed(target, projectile)
             : projectile.get_end();
}

auto target_escaped_impact(Engine::Core::World& world,
                           const Engine::Core::Entity& target,
                           const Projectile& projectile) -> bool {
  bool const duel =
      world.has<Engine::Core::DuellistComponent>(projectile.get_attacker_id());
  float const radius = duel ? k_duel_escape_radius : k_projectile_escape_radius;
  return gone_since_it_was_loosed(target, projectile).length() > radius;
}

void confirm_commander_hit(Engine::Core::World& world,
                           const Combat::CombatHitResult& hit) {
  auto const* commander =
      world.try_get<Engine::Core::CommanderComponent>(hit.contact.attacker_id);
  if (commander == nullptr || !commander->fpv_controlled) {
    return;
  }
  auto* attacker = world.get_entity(hit.contact.attacker_id);
  auto* targets =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderTargetComponent>(
          attacker);
  if (targets != nullptr) {
    targets->confirm_contact(hit.contact.target_id,
                             hit.contact.target_soldier_slot,
                             hit.damage.killed_body(),
                             hit.damage.blocked(),
                             hit.damage.critical);
  }
}

[[nodiscard]] auto apply_projectile_damage(Engine::Core::World* world,
                                           Engine::Core::Entity* target,
                                           int damage,
                                           Engine::Core::EntityID attacker_id,
                                           const QVector3D& start,
                                           const QVector3D& contact_point,
                                           ProjectileKind projectile_kind,
                                           float speed,
                                           bool aimed_shot) -> Combat::CombatHitResult {
  if (world == nullptr || target == nullptr || damage <= 0) {
    return {};
  }

  auto const hit = Game::Systems::Combat::resolve_projectile_impact_hit(
      world,
      {.contact = {.attacker_id = attacker_id,
                   .target_id = target->get_id(),
                   .action_id = aimed_shot ? CombatActions::CombatActionId::RpgBowShot
                                           : CombatActions::CombatActionId::None,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = Engine::Core::CombatAttackFamily::Bow,
                   .attack_direction = Engine::Core::AttackDirection::Thrust,
                   .contact_point = contact_point,
                   .relative_speed = speed,
                   .from_projectile = true,
                   .projectile_kind = projectile_kind,
                   .projectile_origin = start},
       .explicit_raw_damage = damage});
  // An arrow from an enchanted bow carries the bow's magic into the wound.
  if (hit.applied() && projectile_kind == ProjectileKind::Arrow) {
    if (auto const* bow =
            Engine::Core::ranged_weapon_effect(world->get_entity(attacker_id))) {
      Game::Systems::Combat::apply_weapon_magic(
          *target, *bow, hit.damage.effective_damage, attacker_id);
    }
  }
  return hit;
}

[[nodiscard]] auto impact_lifetime(ProjectileKind kind, bool ballista_bolt) -> float {
  if (ballista_bolt) {
    return 0.90F;
  }
  switch (kind) {
  case ProjectileKind::Fireball:
    return 1.10F;
  case ProjectileKind::Thunderbolt:
    return 0.95F;
  case ProjectileKind::Stone:
    return 1.25F;
  case ProjectileKind::FlamingStone:
    return 1.45F;
  case ProjectileKind::CursedArrow:
    return 0.80F;
  case ProjectileKind::Arrow:
  default:
    return 0.65F;
  }
}

[[nodiscard]] auto leaves_a_shaft(ProjectileKind kind) -> bool {
  switch (kind) {
  case ProjectileKind::Javelin:
  case ProjectileKind::Arrow:
  case ProjectileKind::CursedArrow:
    return true;
  case ProjectileKind::Fireball:
  case ProjectileKind::Thunderbolt:
  case ProjectileKind::SlingStone:
  case ProjectileKind::Stone:
  case ProjectileKind::FlamingStone:
    return false;
  }
  return false;
}

[[nodiscard]] auto scatter_unit(std::uint64_t seed) -> float {
  std::uint64_t value = seed * 0x9e3779b97f4a7c15ULL;
  value ^= value >> 29;
  value *= 0xbf58476d1ce4e5b9ULL;
  value ^= value >> 32;
  return static_cast<float>(value & 0xffffffULL) / 16777215.0F;
}

[[nodiscard]] auto planted_direction(const QVector3D& incoming,
                                     std::uint64_t seed) -> QVector3D {
  QVector3D flat(incoming.x(), 0.0F, incoming.z());
  if (flat.lengthSquared() < 1.0e-6F) {
    float const angle = scatter_unit(seed) * 6.2831853F;
    flat = QVector3D(std::cos(angle), 0.0F, std::sin(angle));
  }
  flat.normalize();
  float const yaw_jitter = (scatter_unit(seed ^ 0x5bf03635ULL) - 0.5F) * 0.9F;
  QVector3D const jittered(
      flat.x() * std::cos(yaw_jitter) - flat.z() * std::sin(yaw_jitter),
      0.0F,
      flat.x() * std::sin(yaw_jitter) + flat.z() * std::cos(yaw_jitter));

  constexpr float k_min_plant_slope = 0.80F;
  constexpr float k_max_plant_slope = 1.90F;
  float const slope = k_min_plant_slope + (k_max_plant_slope - k_min_plant_slope) *
                                              scatter_unit(seed ^ 0x27d4eb2fULL);
  return QVector3D(jittered.x(), -slope, jittered.z()).normalized();
}

[[nodiscard]] auto
valid_direct_target(Engine::Core::World* world,
                    const Projectile* projectile) -> Engine::Core::Entity* {
  if (world == nullptr || projectile == nullptr || projectile->get_target_id() == 0) {
    return nullptr;
  }
  auto* target = world->get_entity(projectile->get_target_id());
  if (target == nullptr ||
      target->has_component<Engine::Core::PendingRemovalComponent>() ||
      target_escaped_impact(*world, *target, *projectile)) {
    return nullptr;
  }
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  if (target_unit == nullptr || target_unit->health <= 0) {
    return nullptr;
  }
  return target;
}

} // namespace

ProjectileSystem::ProjectileSystem()
    : m_arrow_config(GameConfig::instance().arrow()) {
}

void ProjectileSystem::discard_effects() {
  m_impacts.clear();
  m_spent.clear();
  m_pending_launch_cues.clear();
}

void ProjectileSystem::clear_for_world(Engine::Core::World& world) {
  auto* system = world.get_system<ProjectileSystem>();
  if (system == nullptr) {
    return;
  }
  system->m_projectiles.clear();
  system->m_arrow_spawn_sequence = 0;
  system->m_impact_sequence = 0;
  system->discard_effects();
  system->publish_render_views(&world);
}

void ProjectileSystem::spawn_arrow(const QVector3D& start,
                                   const QVector3D& end,
                                   const QVector3D& color,
                                   float speed,
                                   bool is_ballista_bolt,
                                   ProjectileKind kind,
                                   bool should_apply_damage,
                                   int damage,
                                   Engine::Core::EntityID attacker_id,
                                   Engine::Core::EntityID target_id,
                                   float impact_radius,
                                   float splash_damage_multiplier,
                                   bool friendly_fire,
                                   ArrowVisualStyle visual_style,
                                   std::optional<QVector3D> target_origin_at_launch,
                                   float arc_scale,
                                   float visual_power) {
  QVector3D const delta = end - start;
  float const dist = delta.length();

  float arc_height = NAN;
  if (is_ballista_bolt) {
    arc_height = std::clamp(m_arrow_config.arc_height_multiplier * dist * 0.4F,
                            m_arrow_config.arc_height_min * 0.5F,
                            m_arrow_config.arc_height_max * 0.6F);
  } else {
    arc_height = std::clamp(m_arrow_config.arc_height_multiplier * dist,
                            m_arrow_config.arc_height_min,
                            m_arrow_config.arc_height_max);
  }
  arc_height *= std::max(0.0F, arc_scale);
  float const inv_dist = (dist > 0.001F) ? (1.0F / dist) : 1.0F;
  auto visual_profile =
      make_arrow_visual_profile(visual_style, ++m_arrow_spawn_sequence);

  float const power = std::clamp(visual_power, 0.0F, 1.5F);
  visual_profile.scale *= 0.74F + (0.26F * power);
  visual_profile.brightness *= 0.80F + (0.20F * power);
  visual_profile.trail_alpha *= 0.56F + (0.44F * power);
  // Heavy fire (dragon breath) carries its actual blast radius through both
  // the flight and impact views. Ordinary spells retain their compact scale.
  if (kind == ProjectileKind::Fireball && power > 1.0F && impact_radius > 0.0F) {
    visual_profile.scale = impact_radius;
  }

  m_projectiles.push_back(
      std::make_unique<ArrowProjectile>(start,
                                        end,
                                        color,
                                        speed,
                                        arc_height,
                                        inv_dist,
                                        is_ballista_bolt,
                                        kind,
                                        should_apply_damage,
                                        damage,
                                        attacker_id,
                                        target_id,
                                        impact_radius,
                                        splash_damage_multiplier,
                                        friendly_fire,
                                        visual_style,
                                        visual_profile,
                                        target_origin_at_launch.value_or(end)));

  bool const counts_toward_volley =
      !is_ballista_bolt && kind != ProjectileKind::SlingStone &&
      kind != ProjectileKind::Javelin && kind != ProjectileKind::Stone &&
      kind != ProjectileKind::FlamingStone && kind != ProjectileKind::Fireball;
  m_pending_launch_cues.push_back(
      {.cue_id = launch_cue_for_kind(kind, is_ballista_bolt, visual_style),
       .attacker_id = attacker_id,
       .counts_toward_volley = counts_toward_volley,
       .position = start});
}

void ProjectileSystem::spawn_stone(const QVector3D& start,
                                   const QVector3D& end,
                                   const QVector3D& color,
                                   float speed,
                                   float scale,
                                   bool should_apply_damage,
                                   int damage,
                                   Engine::Core::EntityID attacker_id,
                                   Engine::Core::EntityID target_id,
                                   std::optional<QVector3D> target_origin_at_launch,
                                   ProjectileKind kind) {
  QVector3D const delta = end - start;
  float const dist = delta.length();

  constexpr float k_stone_arc_multiplier = 0.35F;
  constexpr float k_stone_arc_min = 1.0F;
  constexpr float k_stone_arc_max = 4.0F;
  float const arc_height =
      std::clamp(k_stone_arc_multiplier * dist, k_stone_arc_min, k_stone_arc_max);
  float const inv_dist = (dist > 0.001F) ? (1.0F / dist) : 1.0F;

  m_projectiles.push_back(
      std::make_unique<StoneProjectile>(start,
                                        end,
                                        color,
                                        speed,
                                        arc_height,
                                        inv_dist,
                                        scale,
                                        should_apply_damage,
                                        damage,
                                        attacker_id,
                                        target_id,
                                        target_origin_at_launch.value_or(end),
                                        kind));

  m_pending_launch_cues.push_back({.cue_id = launch_cue_for_kind(kind, false),
                                   .attacker_id = attacker_id,
                                   .counts_toward_volley = false,
                                   .position = start});
}

void ProjectileSystem::flush_launch_cues(Engine::Core::World* world) {

  struct Volley {
    int launched{0};
    QVector3D position_sum;
  };
  std::map<int, Volley> volleys_by_owner;
  for (const auto& pending : m_pending_launch_cues) {
    const auto* attacker =
        world != nullptr
            ? world->try_get<Engine::Core::UnitComponent>(pending.attacker_id)
            : nullptr;
    int const owner_id = attacker != nullptr ? attacker->owner_id : 0;

    auto const* cue_id = pending.cue_id;
    if (attacker != nullptr &&
        attacker->spawn_type == Game::Units::SpawnType::IronDragon &&
        std::string_view(cue_id) == Game::Audio::Cue::k_combat_spell_cast) {
      cue_id = Game::Audio::Cue::k_combat_dragon_fire;
    }
    bool const personal = std::string_view(cue_id) == "combat.bow_loose_heavy";
    Engine::Core::AudioCueEvent cue =
        personal ? Engine::Core::AudioCueEvent::for_owner(owner_id, cue_id)
                 : Engine::Core::AudioCueEvent(cue_id);
    cue.at(pending.position.x(), pending.position.y(), pending.position.z());
    Engine::Core::EventManager::instance().publish(cue);
    if (pending.counts_toward_volley) {
      auto& volley = volleys_by_owner[owner_id];
      ++volley.launched;
      volley.position_sum += pending.position;
    }
  }
  m_pending_launch_cues.clear();

  for (const auto& [owner_id, volley] : volleys_by_owner) {
    if (volley.launched >= k_volley_arrow_threshold) {
      QVector3D const centre =
          volley.position_sum / static_cast<float>(volley.launched);
      Engine::Core::AudioCueEvent cue("combat.arrow_volley");
      cue.at(centre.x(), centre.y(), centre.z());
      Engine::Core::EventManager::instance().publish(cue);
    }
  }
}

namespace {

// Lightning finds its target where it stands now, not where it stood when the
// spell was thrown, and it comes down on a man, not on the middle of a troop
// whose men have run ahead to the fight.
void lead_lightning_to_target(Engine::Core::World* world, Projectile& projectile) {
  auto* bolt = projectile.get_kind() == ProjectileKind::Thunderbolt
                   ? dynamic_cast<ArrowProjectile*>(&projectile)
                   : nullptr;
  if (bolt == nullptr || world == nullptr) {
    return;
  }
  auto const* target = world->get_entity(bolt->get_target_id());
  auto const* transform =
      world->try_get<Engine::Core::TransformComponent>(bolt->get_target_id());
  if (target == nullptr || transform == nullptr) {
    return;
  }
  QVector3D const origin(
      transform->position.x, transform->position.y, transform->position.z);
  QVector3D end = bolt->get_end() + (origin - bolt->get_target_locked_position());

  if (auto const man = FormationCombat::man_in_the_middle(*target, origin.y())) {
    end.setX(man->x());
    end.setZ(man->z());
  }
  bolt->redirect(end, origin);
}

} // namespace

void ProjectileSystem::update(Engine::Core::World* world, float delta_time) {
  flush_launch_cues(world);

  for (auto& impact : m_impacts) {
    impact.age += std::max(0.0F, delta_time);
  }
  std::erase_if(m_impacts,
                [](auto const& impact) { return impact.age >= impact.lifetime; });

  for (auto& spent : m_spent) {
    spent.age += std::max(0.0F, delta_time);
  }
  std::erase_if(m_spent, [](auto const& spent) { return spent.age >= spent.lifetime; });

  for (auto& projectile : m_projectiles) {
    if (projectile == nullptr || !projectile->is_active()) {
      continue;
    }
    projectile->update(delta_time);
    if (projectile->get_progress() >= k_min_progress_for_impact) {
      lead_lightning_to_target(world, *projectile);
      publish_impact(world, *projectile);
      projectile->deactivate();
    }
  }

  m_projectiles.erase(
      std::remove_if(m_projectiles.begin(),
                     m_projectiles.end(),
                     [](const ProjectilePtr& p) { return !p->is_active(); }),
      m_projectiles.end());

  publish_render_views(world);
}

void ProjectileSystem::publish_render_views(Engine::Core::World* world) {
  if (world == nullptr) {
    return;
  }

  auto owner_of = [world](Engine::Core::EntityID id) -> int {
    auto* entity = world->get_entity(id);
    const auto* unit = entity != nullptr
                           ? entity->get_component<Engine::Core::UnitComponent>()
                           : nullptr;
    return unit != nullptr ? unit->owner_id : 0;
  };

  auto& frame = world->render_effects_frame();

  frame.projectiles.clear();
  frame.projectiles.reserve(m_projectiles.size());
  for (const auto& projectile : m_projectiles) {
    if (!projectile || !projectile->is_active() || projectile->get_progress() < 0.0F) {
      continue;
    }

    ProjectileView view;
    view.start = projectile->get_start();
    view.end = projectile->get_end();
    view.color = projectile->get_color();
    view.progress = projectile->get_progress();
    view.arc_height = projectile->get_arc_height();
    view.scale = projectile->get_scale();
    view.kind = projectile->get_kind();

    if (const auto* arrow = dynamic_cast<const ArrowProjectile*>(projectile.get())) {
      view.shape = ProjectileShape::Arrow;
      view.length_scale = arrow->length_scale();
      view.roll_deg = arrow->roll_deg();
      view.spin_rate_deg = arrow->spin_rate_deg();
      view.trail_alpha = arrow->trail_alpha();
      view.trail_length = arrow->trail_length();
      view.brightness = arrow->brightness();
      view.visual_style = arrow->visual_style();
      view.ballista_bolt = arrow->is_ballista_bolt();
      view.attacker_owner = owner_of(arrow->get_attacker_id());
      view.target_owner = owner_of(arrow->get_target_id());
      if (auto const* bow = Engine::Core::ranged_weapon_effect(
              world->get_entity(arrow->get_attacker_id()));
          bow != nullptr && arrow->get_kind() == ProjectileKind::Arrow) {
        view.magic = static_cast<std::uint8_t>(bow->magic);
      }
    } else if (dynamic_cast<const StoneProjectile*>(projectile.get()) != nullptr) {
      view.shape = ProjectileShape::Stone;
    } else {
      continue;
    }

    frame.projectiles.push_back(view);
  }

  frame.spent_projectiles = m_spent;

  frame.projectile_impacts.clear();
  frame.projectile_impacts.reserve(m_impacts.size());
  frame.impact_attacker_owners.clear();
  frame.impact_target_owners.clear();
  frame.impact_attacker_owners.reserve(m_impacts.size());
  frame.impact_target_owners.reserve(m_impacts.size());
  for (const auto& impact : m_impacts) {
    // The combat contact already supplies the flash at the shield.
    if (impact.shield_contact) {
      continue;
    }
    frame.projectile_impacts.push_back(impact);
    frame.impact_attacker_owners.push_back(owner_of(impact.attacker_id));
    frame.impact_target_owners.push_back(owner_of(impact.target_id));
  }
}

namespace {
// Reach is measured between units, and lightning always reaches the unit it was
// called on, however far its men have strayed from the middle.
auto blast_centre(const ArrowProjectile& projectile) -> QVector3D {
  return projectile.get_kind() == ProjectileKind::Thunderbolt
             ? projectile.get_target_locked_position()
             : projectile.get_end();
}

void resolve_impact(Engine::Core::World* world,
                    const Projectile& projectile,
                    const ArrowProjectile* arrow_projectile,
                    ProjectileImpactEvent& impact) {
  if (world == nullptr) {
    return;
  }
  if (arrow_projectile != nullptr && is_area_spell_kind(arrow_projectile->get_kind())) {
    impact.hit_target = valid_direct_target(world, &projectile) != nullptr;
    if (projectile.should_apply_damage()) {
      auto const area_result =
          Game::Systems::Combat::resolve_projectile_area_impact_hit(
              world,
              {.attacker_id = projectile.get_attacker_id(),
               .primary_target_id = projectile.get_target_id(),
               .impact_point = blast_centre(*arrow_projectile),
               .projectile_kind = arrow_projectile->get_kind(),
               .explicit_raw_damage = projectile.get_damage(),
               .radius = arrow_projectile->impact_radius(),
               .splash_damage_multiplier = arrow_projectile->splash_damage_multiplier(),
               .friendly_fire = arrow_projectile->friendly_fire()});
      impact.damage_applied =
          area_result.applied_hits > 0 || area_result.fire_patch_spawned;
    }
    return;
  }

  auto* target = valid_direct_target(world, &projectile);
  impact.hit_target = target != nullptr;
  if (target == nullptr) {
    return;
  }
  if (!projectile.should_apply_damage()) {
    // The other arrows in a volley are visual companions to one hit.
    // They, too, should stop at the roof instead of sticking in the ground.
    impact.shield_contact =
        is_shieldable_missile(projectile.get_kind()) &&
        DefensiveUnitLayoutService::damage_multiplier(
            *target, {.is_missile = true, .attack_origin = projectile.get_start()}) <
            1.0F;
    return;
  }
  auto const hit = apply_projectile_damage(world,
                                           target,
                                           projectile.get_damage(),
                                           projectile.get_attacker_id(),
                                           projectile.get_start(),
                                           where_it_strikes(*target, projectile),
                                           projectile.get_kind(),
                                           projectile.get_speed(),
                                           impact.aimed_shot);
  impact.damage_applied = hit.applied();
  impact.hit_target = !hit.damage.dodged();
  impact.shield_contact = hit.damage.blocked();
  if (impact.shield_contact) {
    impact.position = hit.contact.contact_point;
  }
  if (impact.damage_applied || impact.shield_contact) {
    confirm_commander_hit(*world, hit);
  }
}

} // namespace

void ProjectileSystem::publish_impact(Engine::Core::World* world,
                                      const Projectile& projectile) {
  auto const* arrow = dynamic_cast<const ArrowProjectile*>(&projectile);
  bool const ballista_bolt = arrow != nullptr && arrow->is_ballista_bolt();
  bool const aimed_shot =
      arrow != nullptr && arrow->visual_style() == ArrowVisualStyle::Aimed;
  QVector3D incoming_direction = projectile.get_end() - projectile.get_start();
  // Tangent to the rendered parabola at t=1.
  incoming_direction.setY(incoming_direction.y() - 4.0F * projectile.get_arc_height());
  if (incoming_direction.lengthSquared() > 1.0e-6F) {
    incoming_direction.normalize();
  } else {
    incoming_direction = QVector3D(0.0F, -1.0F, 0.0F);
  }
  ProjectileImpactEvent impact{
      .sequence = ++m_impact_sequence,
      .position = projectile.get_end(),
      .incoming_direction = incoming_direction,
      .color = projectile.get_color(),
      .kind = projectile.get_kind(),
      .age = 0.0F,
      .lifetime =
          aimed_shot ? 0.95F : impact_lifetime(projectile.get_kind(), ballista_bolt),
      .scale = projectile.get_scale(),
      .ballista_bolt = ballista_bolt,
      .aimed_shot = aimed_shot,
      .attacker_id = projectile.get_attacker_id(),
      .target_id = projectile.get_target_id(),
  };

  resolve_impact(world, projectile, arrow, impact);
  m_impacts.push_back(impact);
  if (impact.shield_contact) {
    return;
  }

  if (const char* impact_cue = impact_cue_for(projectile.get_kind(),
                                              ballista_bolt,
                                              aimed_shot,
                                              impact.hit_target,
                                              impact.damage_applied)) {
    Engine::Core::AudioCueEvent cue(impact_cue);
    QVector3D const where = projectile.get_end();
    cue.at(where.x(), where.y(), where.z());
    Engine::Core::EventManager::instance().publish(cue);
  }

  record_spent_projectile(world, projectile, incoming_direction, ballista_bolt);
}

void ProjectileSystem::add_burst(ProjectileKind look,
                                 const QVector3D& at,
                                 float scale,
                                 bool on_a_man) {
  m_impacts.push_back({.sequence = ++m_impact_sequence,
                       .position = at,
                       .incoming_direction = QVector3D(0.0F, -1.0F, 0.0F),
                       .color = k_burst_fire,
                       .kind = look,
                       .lifetime = impact_lifetime(look, false),
                       .scale = scale,
                       .hit_target = on_a_man,
                       .damage_applied = on_a_man});
}

void ProjectileSystem::record_spent_projectile(Engine::Core::World* world,
                                               const Projectile& projectile,
                                               const QVector3D& incoming_direction,
                                               bool ballista_bolt) {
  if (!leaves_a_shaft(projectile.get_kind())) {
    return;
  }

  std::uint64_t const seed = m_impact_sequence;
  QVector3D const impact = projectile.get_end();
  float const ground_y =
      world != nullptr
          ? Game::Session::services_for(*world).terrain->get_terrain_height(impact.x(),
                                                                            impact.z())
          : 0.0F;

  constexpr float k_scatter_radius = 0.34F;
  float const scatter_angle = scatter_unit(seed ^ 0x94d049bbULL) * 6.2831853F;
  float const scatter_dist = k_scatter_radius * scatter_unit(seed ^ 0x1b873593ULL);

  SpentProjectile spent;
  spent.position = QVector3D(impact.x() + std::cos(scatter_angle) * scatter_dist,
                             ground_y,
                             impact.z() + std::sin(scatter_angle) * scatter_dist);
  spent.direction = planted_direction(incoming_direction, seed);
  spent.color = projectile.get_color();
  spent.kind = projectile.get_kind();
  spent.roll_deg = scatter_unit(seed ^ 0x85ebca6bULL) * 360.0F;
  spent.scale = projectile.get_scale();
  spent.embed = ballista_bolt ? 0.34F : 0.24F;
  spent.lifetime = m_arrow_config.spent_lifetime_seconds *
                   (0.82F + 0.36F * scatter_unit(seed ^ 0xc2b2ae35ULL));
  spent.ballista_bolt = ballista_bolt;

  if (m_spent.size() >= k_max_spent_projectiles) {
    m_spent.erase(m_spent.begin());
  }
  m_spent.push_back(spent);
}

} // namespace Game::Systems
