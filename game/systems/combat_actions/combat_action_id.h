#pragma once

#include <cstdint>

namespace Game::Systems::CombatActions {

enum class CombatActionId : std::uint8_t {
  None = 0,
  RpgSwordSlashLeft,
  RpgSwordSlashRight,
  RpgSwordOverhead,
  RpgSwordThrust,
  RpgSwordFinisher,
  CommanderSwordSpin,
  CommanderSwordLauncher,
  CommanderSwordGapCloser,
  CommanderSwordAirLight,
  CommanderSwordAirReverse,
  CommanderSwordDive,
  RpgSpearThrust,
  CommanderSpearStepThrust,
  RpgSpearSweep,
  RpgSpearFinisher,
  CommanderSpearLauncher,
  CommanderSpearGapCloser,
  CommanderSpearAirThrust,
  CommanderSpearDive,
  RpgBowShot,
  CommanderBowPowerShot,
  CommanderBowEvasiveShot,
  MountedSwordSlash,
  MountedSpearThrust,
  MountedChargeImpact,
  RtsSwordStrike,
  RtsSpearThrust,
  RtsBowShot,
  RtsElephantStomp,

  RtsCommanderThrust,
  RtsCommanderCut,
  RtsCommanderShot,

  RtsHeavyOverhead,
};

[[nodiscard]] constexpr auto is_army_weapon_action(CombatActionId id) -> bool {
  return id == CombatActionId::RtsSwordStrike || id == CombatActionId::RtsSpearThrust ||
         id == CombatActionId::RtsHeavyOverhead;
}

// Only the action timeline owns the current strike. Recovery, cancellation
// and player handoff all end the effect without a separate timer or flag.
[[nodiscard]] constexpr auto is_commander_signature(CombatActionId id) -> bool {
  return id == CombatActionId::RtsCommanderThrust ||
         id == CombatActionId::RtsCommanderCut ||
         id == CombatActionId::RtsCommanderShot;
}

} // namespace Game::Systems::CombatActions
