#include "cast.h"

#include <QHash>
#include <QJsonObject>

#include <iostream>

#include "animation/clip_manifest.h"
#include "animation/showcase_pose_manifest.h"
#include "game/core/component.h"
#include "game/core/component_economy.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_id.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/units/unit.h"

namespace Miniatures {

namespace {

using Engine::Core::CreaturePresentationComponent;
using Engine::Core::MotionPresentationComponent;
using Engine::Core::MotionPresentationState;
using Engine::Core::ResourceCarryComponent;

struct Pose {
  CreaturePresentationComponent& body;
  MotionPresentationComponent& motion;
  float moment;
};

void walk(Pose& pose, MotionPresentationState state, float speed) {
  pose.motion.snapshot_valid = true;
  pose.motion.initialized = true;
  pose.motion.has_velocity = true;
  pose.motion.has_navigation_intent = true;
  pose.motion.speed = speed;
  pose.motion.state = state;
}

void strike(Pose& pose, Game::Systems::CombatActions::CombatActionId action) {
  pose.body.authored_action_id = static_cast<std::uint8_t>(action);
  pose.body.authored_action_running = true;
  pose.body.authored_action_phase = pose.moment;
  pose.body.authored_action_seen_from_the_ground = true;
  pose.body.is_attacking = true;
  pose.body.is_melee =
      action != Game::Systems::CombatActions::CombatActionId::RpgBowShot;
  pose.body.combat_active = true;
}

void work(Pose& pose, Animation::HumanoidWorkJob job) {
  pose.body.is_constructing = true;
  pose.body.construction_job = static_cast<std::uint8_t>(job);
  pose.body.construction_progress = pose.moment;
}

auto strike_a_pose(const QString& name, Pose pose) -> bool {
  using Action = Game::Systems::CombatActions::CombatActionId;
  using Job = Animation::HumanoidWorkJob;
  static const QHash<QString, Action> strikes{
      {QStringLiteral("cut"), Action::RpgSwordOverhead},
      {QStringLiteral("slash"), Action::RpgSwordSlashRight},
      {QStringLiteral("thrust"), Action::RpgSpearThrust},
      {QStringLiteral("shoot"), Action::RpgBowShot},
      {QStringLiteral("spin"), Action::CommanderSwordSpin},
      {QStringLiteral("rush"), Action::CommanderSwordGapCloser},
      {QStringLiteral("finish"), Action::RpgSwordFinisher}};
  static const QHash<QString, Job> jobs{{QStringLiteral("build"), Job::Build},
                                        {QStringLiteral("chop"), Job::Chop},
                                        {QStringLiteral("quarry"), Job::Quarry},
                                        {QStringLiteral("reap"), Job::Reap},
                                        {QStringLiteral("push"), Job::Push}};
  if (name == QStringLiteral("stand")) {
    return true;
  }
  if (name == QStringLiteral("walk")) {
    walk(pose, MotionPresentationState::Walk, 1.4F);
    return true;
  }
  if (name == QStringLiteral("run")) {
    walk(pose, MotionPresentationState::Run, 3.4F);
    return true;
  }
  if (name == QStringLiteral("kneel")) {
    pose.body.hold_requested = true;
    pose.body.hold_entry_progress = 1.0F;
    return true;
  }
  if (name == QStringLiteral("guard")) {
    pose.body.guard_requested = true;
    return true;
  }
  if (name == QStringLiteral("shell")) {
    pose.body.defensive_layout_locked = true;
    pose.body.defensive_layout_amount = 1.0F;
    pose.body.formation_guard_active = true;
    return true;
  }
  if (name == QStringLiteral("heal")) {
    pose.body.is_healing = true;
    pose.body.healing_target_dz = 1.0F;
    return true;
  }
  if (name == QStringLiteral("plant_flag")) {
    pose.body.flag_rally_planting = true;
    pose.body.flag_rally_animation_timer = pose.moment;
    return true;
  }
  if (const auto it = strikes.constFind(name); it != strikes.cend()) {
    strike(pose, *it);
    return true;
  }
  if (const auto it = jobs.constFind(name); it != jobs.cend()) {
    work(pose, *it);
    return true;
  }
  const auto move = Animation::humanoid_showcase_move_from_name(name.toStdString());
  if (move == Animation::HumanoidShowcaseMove::None) {
    return false;
  }
  pose.body.showcase_active = true;
  pose.body.showcase_move = static_cast<std::uint8_t>(move);
  pose.body.showcase_phase = pose.moment;
  return true;
}

void load(Engine::Core::Entity& entity, const QString& goods) {
  auto* carry = Engine::Core::get_or_add_component<ResourceCarryComponent>(&entity);
  Game::Systems::ResourceType type{};
  if (carry != nullptr && Game::Systems::resource_type_from_key(goods, type)) {
    carry->amounts.set(type, 40);
  }
}

} // namespace

auto dye_of(Game::Systems::NationID nation) -> QVector3D {
  return nation == Game::Systems::NationID::Carthage ? QVector3D(0.30F, 0.09F, 0.40F)
                                                     : QVector3D(0.56F, 0.05F, 0.07F);
}

Cast::Cast()
    : m_world(std::make_unique<Engine::Core::World>()) {
}

Cast::~Cast() = default;

auto Cast::assemble(const QJsonArray& members, Game::Systems::NationID nation) -> bool {
  Game::Units::UnitFactoryRegistry factory;
  Game::Units::register_built_in_units(factory);

  for (const auto& value : members) {
    const auto member = value.toObject();
    const QString type = member.value("unit").toString();
    Game::Units::SpawnParams params;
    if (!Game::Units::try_parse_spawn_type(type, params.spawn_type)) {
      std::cerr << "The game has no unit called " << type.toStdString() << "\n";
      return false;
    }
    const auto place = member.value("at").toArray();
    params.position = QVector3D(static_cast<float>(place.at(0).toDouble()),
                                0.0F,
                                static_cast<float>(place.at(1).toDouble()));
    params.rotation_y = static_cast<float>(member.value("turn").toDouble());
    params.player_id = k_owner;
    params.nation_id =
        Game::Systems::authored_nation_or(member.value("nation").toString(), nation);
    params.enables_production = false;

    auto unit = factory.create(params.spawn_type, *m_world, params);
    if (unit == nullptr) {
      std::cerr << "Cannot place " << type.toStdString() << "\n";
      return false;
    }
    auto* entity = m_world->get_entity(unit->id());
    if (auto* body = m_world->try_get<Engine::Core::UnitComponent>(unit->id())) {
      body->render_individuals_per_unit_override = 1;
    }
    if (auto* transform =
            m_world->try_get<Engine::Core::TransformComponent>(unit->id())) {
      transform->rotation.y = params.rotation_y;
      transform->desired_yaw = params.rotation_y;
      transform->has_desired_yaw = true;
    }
    load(*entity, member.value("carries").toString());

    auto* body = Engine::Core::publish_creature_presentation(entity, m_world.get());
    auto* motion =
        Engine::Core::get_or_add_component<MotionPresentationComponent>(entity);
    const QString pose = member.value("pose").toString(QStringLiteral("stand"));
    if (body != nullptr && motion != nullptr &&
        !strike_a_pose(
            pose,
            {.body = *body,
             .motion = *motion,
             .moment = static_cast<float>(member.value("moment").toDouble())})) {
      std::cerr << "Nobody can " << pose.toStdString() << "\n";
      return false;
    }
    m_units.push_back(std::move(unit));
  }
  return true;
}

} // namespace Miniatures
