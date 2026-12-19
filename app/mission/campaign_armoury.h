#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace Engine::Core {
class World;
}

namespace Game::Mission {
struct MissionContext;
struct MissionDefinition;
} // namespace Game::Mission

namespace Game::Systems {
class SaveLoadService;
}

// Weapons and training carry between campaign missions. A skirmish
// and a mission played on its own start each commander
// with signature weapons and no experience.
namespace App::Mission::CampaignArmoury {

// Training stays with the campaign even when a mission issues its own weapons.
// Playback uses only the starting profile captured in the replay header.
void restore_training(Engine::Core::World& world,
                      int local_owner_id,
                      const Game::Mission::MissionContext& context,
                      const Game::Systems::SaveLoadService* saves,
                      const QJsonObject* replay_launch);

[[nodiscard]] auto describe_training(Engine::Core::World& world,
                                     int local_owner_id) -> QJsonObject;

// What this match should start with: the campaign's banked weapons for a
// campaign mission, nothing for anything else, and nothing for a mission that
// issues its own kit. Each entry is {key, item, slot}.
[[nodiscard]] auto load(const Game::Mission::MissionContext& context,
                        const Game::Mission::MissionDefinition* mission,
                        const Game::Systems::SaveLoadService* saves) -> QJsonArray;

// The name the match gives the weapons it mints: the mission id, so that
// winning a mission twice mints the same keys twice and banks them once.
[[nodiscard]] auto origin_for(const Game::Mission::MissionContext& context) -> QString;

// Puts the carried weapons into the local side's pack and its commander's
// hands. Weapons the commander's body cannot use stay in the pack; so does
// whatever does not fit beside the room kept free for new finds.
void bring(Engine::Core::World& world,
           int local_owner_id,
           const QString& origin,
           const QJsonArray& carried);

// What the local side holds right now, in the shape `bring` reads. Written
// into a replay's header so the replay starts armed the same way.
[[nodiscard]] auto describe(Engine::Core::World& world,
                            int local_owner_id) -> QJsonArray;

// A campaign victory banks the commander's training, weapons and selected gear.
auto bank(Engine::Core::World& world,
          int local_owner_id,
          const Game::Mission::MissionContext& context,
          Game::Systems::SaveLoadService* saves) -> bool;

} // namespace App::Mission::CampaignArmoury
