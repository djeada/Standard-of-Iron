#pragma once

#include <array>
#include <cstddef>

namespace Game::Audio {

namespace Cue {

inline constexpr const char* k_ui_hover = "ui.hover";
inline constexpr const char* k_ui_click = "ui.click";
inline constexpr const char* k_ui_back = "ui.back";
inline constexpr const char* k_ui_tab_switch = "ui.tab_switch";
inline constexpr const char* k_ui_panel_open = "ui.panel_open";
inline constexpr const char* k_ui_panel_close = "ui.panel_close";
inline constexpr const char* k_ui_toggle = "ui.toggle";
inline constexpr const char* k_ui_error = "ui.error";
inline constexpr const char* k_ui_notification = "ui.notification";
inline constexpr const char* k_ui_confirm = "ui.confirm";
inline constexpr const char* k_command_accept = "command.accept";
inline constexpr const char* k_command_refuse = "command.refuse";
inline constexpr const char* k_ui_select_unit = "ui.select_unit";
inline constexpr const char* k_ui_select_group = "ui.select_group";
inline constexpr const char* k_ui_deselect = "ui.deselect";

inline constexpr const char* k_order_move = "order.move";
inline constexpr const char* k_order_move_mounted = "order.move_mounted";
inline constexpr const char* k_order_attack = "order.attack";
inline constexpr const char* k_order_patrol = "order.patrol";
inline constexpr const char* k_order_stop = "order.stop";
inline constexpr const char* k_order_hold = "order.hold";
inline constexpr const char* k_order_guard = "order.guard";
inline constexpr const char* k_order_run = "order.run";
inline constexpr const char* k_order_formation = "order.formation";
inline constexpr const char* k_order_formation_placed = "order.formation_placed";
inline constexpr const char* k_order_gate_mode = "order.gate_mode";
inline constexpr const char* k_order_rally_set = "order.rally_set";
inline constexpr const char* k_order_commander_rally = "order.commander_rally";

inline constexpr const char* k_build_placement_begin = "build.placement_begin";
inline constexpr const char* k_build_placement_confirmed = "build.placement_confirmed";
inline constexpr const char* k_build_placement_rejected = "build.placement_rejected";
inline constexpr const char* k_build_construction_started =
    "build.construction_started";
inline constexpr const char* k_build_construction_complete =
    "build.construction_complete";
inline constexpr const char* k_build_unit_queued = "build.unit_queued";
inline constexpr const char* k_build_unit_ready = "build.unit_ready";
inline constexpr const char* k_build_building_destroyed = "build.building_destroyed";
inline constexpr const char* k_build_gate_open = "build.gate_open";
inline constexpr const char* k_build_gate_close = "build.gate_close";

inline constexpr const char* k_alert_low_resources = "alert.low_resources";
inline constexpr const char* k_alert_population_limit = "alert.population_limit";
inline constexpr const char* k_alert_base_under_attack = "alert.base_under_attack";
inline constexpr const char* k_alert_reinforcements = "alert.reinforcements";
inline constexpr const char* k_alert_enemy_reinforcements =
    "alert.enemy_reinforcements";
inline constexpr const char* k_alert_objective_complete = "alert.objective_complete";
inline constexpr const char* k_alert_objective_failed = "alert.objective_failed";
inline constexpr const char* k_alert_unit_lost = "alert.unit_lost";
inline constexpr const char* k_alert_commander_message = "alert.commander_message";

inline constexpr const char* k_arena_challenge = "arena.challenge";
inline constexpr const char* k_arena_gate_open = "arena.gate_open";
inline constexpr const char* k_arena_gate_close = "arena.gate_close";
inline constexpr const char* k_arena_entrance = "arena.entrance";
inline constexpr const char* k_arena_first_blood = "arena.first_blood";
inline constexpr const char* k_arena_cheer = "arena.cheer";
inline constexpr const char* k_arena_gasp = "arena.gasp";
inline constexpr const char* k_arena_parry = "arena.parry";
inline constexpr const char* k_arena_panic = "arena.panic";
inline constexpr const char* k_arena_last_stand = "arena.last_stand";
inline constexpr const char* k_arena_bout_won = "arena.bout_won";
inline constexpr const char* k_arena_defeat = "arena.defeat";

inline constexpr const char* k_combat_hit_sword = "combat.hit.sword";
inline constexpr const char* k_combat_hit_spear = "combat.hit.spear";
inline constexpr const char* k_combat_hit_arrow = "combat.hit.arrow";
inline constexpr const char* k_combat_hit_cavalry = "combat.hit.cavalry";
inline constexpr const char* k_combat_hit_elephant = "combat.hit.elephant";
inline constexpr const char* k_combat_hit_siege = "combat.hit.siege";
inline constexpr const char* k_combat_hit_generic = "combat.hit.generic";
inline constexpr const char* k_combat_hit_structure = "combat.hit.structure";
inline constexpr const char* k_combat_hit_shield = "combat.hit.shield";

// The controlled commander's own blows. The crowd's are paced against each
// other so that a battle is not one long clatter; his always answer the button.
inline constexpr const char* k_combat_strike_sword = "combat.strike.sword";
inline constexpr const char* k_combat_strike_spear = "combat.strike.spear";
inline constexpr const char* k_combat_strike_arrow = "combat.strike.arrow";
inline constexpr const char* k_combat_strike_bone = "combat.strike.bone";
inline constexpr const char* k_combat_strike_iron = "combat.strike.iron";
inline constexpr const char* k_combat_strike_blade = "combat.strike.blade";
inline constexpr const char* k_combat_strike_shield = "combat.strike.shield";
inline constexpr const char* k_combat_strike_structure = "combat.strike.structure";
inline constexpr const char* k_combat_strike_heavy = "combat.strike.heavy";
inline constexpr const char* k_combat_struck = "combat.struck";
inline constexpr const char* k_combat_trample = "combat.trample";
inline constexpr const char* k_combat_distant_battle = "combat.distant_battle";
inline constexpr const char* k_combat_death = "combat.death";
inline constexpr const char* k_combat_arrow_launch = "combat.arrow_launch";
inline constexpr const char* k_combat_bow_draw = "combat.bow_draw";
inline constexpr const char* k_combat_bow_full_draw = "combat.bow_full_draw";
inline constexpr const char* k_combat_bow_strain = "combat.bow_strain";
inline constexpr const char* k_combat_bow_loose_heavy = "combat.bow_loose_heavy";
inline constexpr const char* k_combat_arrow_flyby = "combat.arrow_flyby";
inline constexpr const char* k_combat_arrow_volley = "combat.arrow_volley";
inline constexpr const char* k_combat_siege_launch = "combat.siege_launch";
inline constexpr const char* k_combat_siege_impact = "combat.siege_impact";
inline constexpr const char* k_hazard_rockfall = "hazard.rockfall";
inline constexpr const char* k_combat_spell_cast = "combat.spell_cast";
inline constexpr const char* k_combat_fireball_impact = "combat.fireball_impact";
inline constexpr const char* k_combat_dragon_rouse = "combat.dragon_rouse";
inline constexpr const char* k_move_dragon_wing = "move.dragon_wing";
inline constexpr const char* k_combat_dragon_inhale = "combat.dragon_inhale";
inline constexpr const char* k_combat_dragon_fire = "combat.dragon_fire";
inline constexpr const char* k_combat_dragon_fall = "combat.dragon_fall";
inline constexpr const char* k_combat_thunderbolt_cast = "combat.thunderbolt_cast";
inline constexpr const char* k_combat_thunderbolt_strike = "combat.thunderbolt_strike";
inline constexpr const char* k_combat_javelin_throw = "combat.javelin_throw";
inline constexpr const char* k_combat_sling_throw = "combat.sling_throw";
inline constexpr const char* k_combat_skirmisher_ground_impact =
    "combat.skirmisher_ground_impact";
inline constexpr const char* k_combat_charge = "combat.charge";
inline constexpr const char* k_combat_charge_cavalry = "combat.charge_cavalry";
inline constexpr const char* k_combat_charge_elephant = "combat.charge_elephant";
inline constexpr const char* k_combat_heal = "combat.heal";
inline constexpr const char* k_combat_heal_bind = "combat.heal_bind";
inline constexpr const char* k_combat_guard_raise = "combat.guard_raise";
inline constexpr const char* k_combat_block = "combat.block";
inline constexpr const char* k_combat_perfect_guard = "combat.perfect_guard";
inline constexpr const char* k_combat_guard_break = "combat.guard_break";
inline constexpr const char* k_combat_dodge = "combat.dodge";
inline constexpr const char* k_combat_jump = "combat.jump";
inline constexpr const char* k_combat_land = "combat.land";
inline constexpr const char* k_combat_shield_bash = "combat.shield_bash";
inline constexpr const char* k_combat_vanguard_rush = "combat.vanguard_rush";
inline constexpr const char* k_combat_second_wind = "combat.second_wind";
inline constexpr const char* k_combat_ability_refused = "combat.ability_refused";
inline constexpr const char* k_combat_lock_on = "combat.lock_on";
inline constexpr const char* k_combat_melee_swing = "combat.melee_swing";
inline constexpr const char* k_combat_melee_swing_heavy = "combat.melee_swing_heavy";
// A blow on its way to the controlled commander, heard from where it comes.
inline constexpr const char* k_combat_rival_swing = "combat.rival_swing";
inline constexpr const char* k_combat_rival_swing_heavy = "combat.rival_swing_heavy";
inline constexpr const char* k_combat_rival_gathers = "combat.rival_gathers";
inline constexpr const char* k_combat_rival_draws = "combat.rival_draws";

inline constexpr const char* k_move_footstep = "move.footstep";
inline constexpr const char* k_move_footstep_hard = "move.footstep_hard";
inline constexpr const char* k_move_grip = "move.grip";
inline constexpr const char* k_move_hoof = "move.hoof";
inline constexpr const char* k_move_hoof_hard = "move.hoof_hard";
inline constexpr const char* k_move_elephant_step = "move.elephant_step";
inline constexpr const char* k_move_oar_stroke = "move.oar_stroke";
inline constexpr const char* k_move_footstep_run = "move.footstep_run";
inline constexpr const char* k_move_footstep_gravel = "move.footstep_gravel";
inline constexpr const char* k_move_footstep_stone_interior =
    "move.footstep_stone_interior";

inline constexpr const char* k_city_hawker_call = "city.hawker_call";
inline constexpr const char* k_city_dog_bark_distant = "city.dog_bark_distant";
inline constexpr const char* k_city_door_close = "city.door_close";
inline constexpr const char* k_city_cart_wheels = "city.cart_wheels";
inline constexpr const char* k_city_forge_hammer = "city.forge_hammer";
inline constexpr const char* k_city_temple_bell = "city.temple_bell";
inline constexpr const char* k_city_water_splash = "city.water_splash";

inline constexpr const char* k_alert_undead_awakening = "alert.undead_awakening";
inline constexpr const char* k_build_building_burning = "build.building_burning";
inline constexpr const char* k_combat_stagger = "combat.stagger";
inline constexpr const char* k_combat_elephant_panic = "combat.elephant_panic";
inline constexpr const char* k_economy_income = "economy.income";
inline constexpr const char* k_economy_gather_success = "economy.gather_success";

inline constexpr const char* k_wildlife_wolf_hunt = "wildlife.wolf_hunt";
inline constexpr const char* k_wildlife_wolf_bite = "wildlife.wolf_bite";
inline constexpr const char* k_wildlife_sheep_alarm = "wildlife.sheep_alarm";
inline constexpr const char* k_wildlife_birds_flush = "wildlife.birds_flush";
inline constexpr const char* k_wildlife_sheep_bleat_calm = "wildlife.sheep_bleat_calm";
inline constexpr const char* k_wildlife_lamb_bleat = "wildlife.lamb_bleat";
inline constexpr const char* k_wildlife_cattle_low = "wildlife.cattle_low";
inline constexpr const char* k_wildlife_elephant_rumble = "wildlife.elephant_rumble";
inline constexpr const char* k_wildlife_elephant_trunk = "wildlife.elephant_trunk";
inline constexpr const char* k_wildlife_gull = "wildlife.gull";
inline constexpr const char* k_wildlife_pigeon_flutter = "wildlife.pigeon_flutter";
inline constexpr const char* k_wildlife_cricket = "wildlife.cricket";

inline constexpr const char* k_state_victory = "state.victory";
inline constexpr const char* k_state_defeat = "state.defeat";
inline constexpr const char* k_state_speed_change = "state.speed_change";
inline constexpr const char* k_state_save_complete = "state.save_complete";
inline constexpr const char* k_state_load_complete = "state.load_complete";
inline constexpr const char* k_state_commander_enter = "state.commander_enter";
inline constexpr const char* k_state_commander_exit = "state.commander_exit";

// A commander takes up a weapon from the ground.
inline constexpr const char* k_loot_weapon_taken = "loot.weapon_taken";

// Spatialized living army movement beds emitted as columns pass near the camera.
inline constexpr const char* k_move_army_march = "move.army_march";
inline constexpr const char* k_move_cavalry_march = "move.cavalry_march";

inline constexpr std::array<const char*, 171> k_all = {
    k_ui_hover,
    k_ui_click,
    k_ui_back,
    k_ui_tab_switch,
    k_ui_panel_open,
    k_ui_panel_close,
    k_ui_toggle,
    k_ui_error,
    k_ui_notification,
    k_ui_confirm,
    k_command_accept,
    k_command_refuse,
    k_ui_select_unit,
    k_ui_select_group,
    k_ui_deselect,
    k_order_move,
    k_order_move_mounted,
    k_order_attack,
    k_order_patrol,
    k_order_stop,
    k_order_hold,
    k_order_guard,
    k_order_run,
    k_order_formation,
    k_order_formation_placed,
    k_order_gate_mode,
    k_order_rally_set,
    k_order_commander_rally,
    k_build_placement_begin,
    k_build_placement_confirmed,
    k_build_placement_rejected,
    k_build_construction_started,
    k_build_construction_complete,
    k_build_unit_queued,
    k_build_unit_ready,
    k_build_building_destroyed,
    k_build_gate_open,
    k_build_gate_close,
    k_alert_low_resources,
    k_alert_population_limit,
    k_alert_base_under_attack,
    k_alert_reinforcements,
    k_alert_enemy_reinforcements,
    k_alert_objective_complete,
    k_alert_objective_failed,
    k_alert_unit_lost,
    k_alert_commander_message,
    k_arena_challenge,
    k_arena_gate_open,
    k_arena_gate_close,
    k_arena_entrance,
    k_arena_first_blood,
    k_arena_cheer,
    k_arena_gasp,
    k_arena_parry,
    k_arena_panic,
    k_arena_last_stand,
    k_arena_bout_won,
    k_arena_defeat,
    k_combat_hit_sword,
    k_combat_hit_spear,
    k_combat_hit_arrow,
    k_combat_hit_cavalry,
    k_combat_hit_elephant,
    k_combat_hit_siege,
    k_combat_hit_generic,
    k_combat_hit_structure,
    k_combat_hit_shield,
    k_combat_strike_sword,
    k_combat_strike_spear,
    k_combat_strike_arrow,
    k_combat_strike_bone,
    k_combat_strike_iron,
    k_combat_strike_blade,
    k_combat_strike_shield,
    k_combat_strike_structure,
    k_combat_strike_heavy,
    k_combat_struck,
    k_combat_trample,
    k_combat_distant_battle,
    k_combat_death,
    k_combat_arrow_launch,
    k_combat_bow_draw,
    k_combat_bow_full_draw,
    k_combat_bow_strain,
    k_combat_bow_loose_heavy,
    k_combat_arrow_flyby,
    k_combat_arrow_volley,
    k_combat_siege_launch,
    k_combat_siege_impact,
    k_hazard_rockfall,
    k_combat_spell_cast,
    k_combat_fireball_impact,
    k_combat_dragon_rouse,
    k_move_dragon_wing,
    k_combat_dragon_inhale,
    k_combat_dragon_fire,
    k_combat_dragon_fall,
    k_combat_thunderbolt_cast,
    k_combat_thunderbolt_strike,
    k_combat_javelin_throw,
    k_combat_sling_throw,
    k_combat_skirmisher_ground_impact,
    k_combat_charge,
    k_combat_charge_cavalry,
    k_combat_charge_elephant,
    k_combat_heal,
    k_combat_heal_bind,
    k_combat_guard_raise,
    k_combat_block,
    k_combat_perfect_guard,
    k_combat_guard_break,
    k_combat_dodge,
    k_combat_jump,
    k_combat_land,
    k_combat_shield_bash,
    k_combat_vanguard_rush,
    k_combat_second_wind,
    k_combat_ability_refused,
    k_combat_lock_on,
    k_move_footstep,
    k_move_footstep_hard,
    k_move_grip,
    k_move_hoof,
    k_move_hoof_hard,
    k_move_elephant_step,
    k_move_oar_stroke,
    k_move_footstep_run,
    k_alert_undead_awakening,
    k_build_building_burning,
    k_combat_stagger,
    k_combat_elephant_panic,
    k_economy_income,
    k_economy_gather_success,
    k_wildlife_wolf_hunt,
    k_wildlife_wolf_bite,
    k_wildlife_sheep_alarm,
    k_wildlife_birds_flush,
    k_state_victory,
    k_state_defeat,
    k_state_speed_change,
    k_state_save_complete,
    k_state_load_complete,
    k_state_commander_enter,
    k_state_commander_exit,
    k_combat_melee_swing,
    k_combat_melee_swing_heavy,
    k_combat_rival_swing,
    k_combat_rival_swing_heavy,
    k_combat_rival_gathers,
    k_combat_rival_draws,
    k_move_footstep_gravel,
    k_move_footstep_stone_interior,
    k_city_hawker_call,
    k_city_dog_bark_distant,
    k_city_door_close,
    k_city_cart_wheels,
    k_city_forge_hammer,
    k_city_temple_bell,
    k_city_water_splash,
    k_wildlife_sheep_bleat_calm,
    k_wildlife_lamb_bleat,
    k_wildlife_cattle_low,
    k_wildlife_elephant_rumble,
    k_wildlife_elephant_trunk,
    k_wildlife_gull,
    k_wildlife_pigeon_flutter,
    k_wildlife_cricket,
    k_loot_weapon_taken,
    k_move_army_march,
    k_move_cavalry_march,
};

struct SelectionMounts {
  std::size_t foot{0};
  std::size_t cavalry{0};
  std::size_t elephants{0};
};

} // namespace Cue

} // namespace Game::Audio
