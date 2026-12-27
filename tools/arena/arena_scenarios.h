#pragma once

#include <QString>

#include <vector>

#include "arena_scenario.h"

namespace Arena::Scenarios {

inline constexpr char k_sword_duel_id[] = "sword_duel";
inline constexpr char k_spear_duel_id[] = "spear_duel";
inline constexpr char k_bow_exchange_id[] = "bow_exchange";
inline constexpr char k_held_weapon_stances_id[] = "held_weapon_stances";
inline constexpr char k_mounted_charge_id[] = "mounted_charge";
inline constexpr char k_braced_spear_charge_id[] = "braced_spear_charge";
inline constexpr char k_elephant_trample_id[] = "elephant_trample";
inline constexpr char k_catapult_impact_id[] = "catapult_impact";
inline constexpr char k_ballista_impact_id[] = "ballista_impact";
inline constexpr char k_structure_melee_assault_id[] = "structure_melee_assault";
inline constexpr char k_structure_projectile_assault_id[] =
    "structure_projectile_assault";
inline constexpr char k_structure_flaming_siege_id[] = "structure_flaming_siege";
inline constexpr char k_structure_melee_destruction_id[] =
    "structure_melee_destruction";
inline constexpr char k_catapult_ammunition_retarget_id[] =
    "catapult_ammunition_retarget";
inline constexpr char k_mounted_sword_duel_id[] = "mounted_sword_duel";
inline constexpr char k_mounted_spear_duel_id[] = "mounted_spear_duel";
inline constexpr char k_mounted_spear_grip_id[] = "mounted_spear_grip";
inline constexpr char k_mounted_bow_exchange_id[] = "mounted_bow_exchange";
inline constexpr char k_infantry_locomotion_matrix_id[] = "infantry_locomotion_matrix";
inline constexpr char k_mounted_locomotion_matrix_id[] = "mounted_locomotion_matrix";
inline constexpr char k_elephant_locomotion_matrix_id[] = "elephant_locomotion_matrix";
inline constexpr char k_infantry_damage_matrix_id[] = "infantry_damage_matrix";
inline constexpr char k_mounted_damage_matrix_id[] = "mounted_damage_matrix";
inline constexpr char k_archer_action_transition_id[] = "archer_action_transition";
inline constexpr char k_swordsman_action_transition_id[] =
    "swordsman_action_transition";
inline constexpr char k_spearman_action_transition_id[] = "spearman_action_transition";
inline constexpr char k_horse_archer_action_transition_id[] =
    "horse_archer_action_transition";
inline constexpr char k_mounted_swordsman_action_transition_id[] =
    "mounted_swordsman_action_transition";
inline constexpr char k_horse_spearman_action_transition_id[] =
    "horse_spearman_action_transition";
inline constexpr char k_melee_lock_id[] = "melee_lock";
inline constexpr char k_chase_to_attack_id[] = "chase_to_attack";
inline constexpr char k_attack_to_chase_id[] = "attack_to_chase";
inline constexpr char k_target_death_id[] = "target_death";
inline constexpr char k_combat_feedback_capture_id[] = "combat_feedback_capture";
inline constexpr char k_retargeting_id[] = "retargeting";
inline constexpr char k_hold_guard_exit_id[] = "hold_guard_exit";
inline constexpr char k_testudo_missile_defense_id[] = "testudo_missile_defense";
inline constexpr char k_shield_wall_cavalry_impact_id[] = "shield_wall_cavalry_impact";
inline constexpr char k_hold_stance_review_id[] = "hold_stance_review";
inline constexpr char k_hold_toggle_cycle_id[] = "hold_toggle_cycle";
inline constexpr char k_hold_transition_interrupts_id[] = "hold_transition_interrupts";
inline constexpr char k_lod_switch_id[] = "lod_switch";
inline constexpr char k_transition_gauntlet_infantry_id[] =
    "transition_gauntlet_infantry";
inline constexpr char k_transition_gauntlet_archers_id[] =
    "transition_gauntlet_archers";
inline constexpr char k_transition_gauntlet_cavalry_id[] =
    "transition_gauntlet_cavalry";
inline constexpr char k_transition_gauntlet_elephants_id[] =
    "transition_gauntlet_elephants";
inline constexpr char k_transition_gauntlet_builders_id[] =
    "transition_gauntlet_builders";
inline constexpr char k_transition_gauntlet_civilians_id[] =
    "transition_gauntlet_civilians";
inline constexpr char k_transition_gauntlet_commander_id[] =
    "transition_gauntlet_commander";
inline constexpr char k_transition_gauntlet_flanked_id[] =
    "transition_gauntlet_flanked";
inline constexpr char k_commander_aura_pulse_id[] = "commander_aura_pulse";
inline constexpr char k_rpg_melee_contact_id[] = "rpg_melee_contact";
inline constexpr char k_rpg_shield_turn_id[] = "rpg_shield_turn";
inline constexpr char k_rpg_defense_contact_id[] = "rpg_defense_contact";
inline constexpr char k_rpg_projectile_block_id[] = "rpg_projectile_block";
inline constexpr char k_rpg_escort_crowd_id[] = "rpg_escort_crowd";
inline constexpr char k_rpg_moving_strike_id[] = "rpg_moving_strike";
inline constexpr char k_rpg_locomotion_id[] = "rpg_locomotion";
inline constexpr char k_rpg_motor_start_stop_id[] = "rpg_motor_start_stop";
inline constexpr char k_rpg_motor_diagonal_id[] = "rpg_motor_diagonal";
inline constexpr char k_rpg_motor_figure_eight_id[] = "rpg_motor_figure_eight";
inline constexpr char k_rpg_locomotion_hitch_id[] = "rpg_locomotion_hitch";
inline constexpr char k_rpg_close_quarters_id[] = "rpg_close_quarters";
inline constexpr char k_rpg_obstacle_slide_id[] = "rpg_obstacle_slide";
inline constexpr char k_rpg_jump_into_facade_id[] = "rpg_jump_into_facade";
inline constexpr char k_rpg_camera_prop_gauntlet_id[] = "rpg_camera_prop_gauntlet";
inline constexpr char k_rpg_camera_wall_pocket_id[] = "rpg_camera_wall_pocket";
inline constexpr char k_rpg_camera_hill_bank_id[] = "rpg_camera_hill_bank";
inline constexpr char k_rpg_one_press_one_attack_id[] = "rpg_one_press_one_attack";
inline constexpr char k_rpg_attack_buffer_window_id[] = "rpg_attack_buffer_window";
inline constexpr char k_rpg_attack_whiff_recovery_id[] = "rpg_attack_whiff_recovery";
inline constexpr char k_rpg_thrust_beside_its_man_id[] = "rpg_thrust_beside_its_man";
inline constexpr char k_rpg_attack_wall_contact_id[] = "rpg_attack_wall_contact";
inline constexpr char k_rpg_stamina_refusal_id[] = "rpg_stamina_refusal_and_recovery";
inline constexpr char k_rpg_skirmish_three_attackers_id[] =
    "rpg_skirmish_three_attackers";
inline constexpr char k_rpg_lock_cycle_id[] = "rpg_lock_occlusion_death_cycle";
inline constexpr char k_rpg_pass_ranks_id[] = "rpg_pass_ranks";

inline constexpr char k_rpg_friendly_ranks_id[] = "rpg_friendly_ranks";
inline constexpr char k_rpg_friendly_workers_id[] = "rpg_friendly_workers";
inline constexpr char k_rpg_friendly_livestock_id[] = "rpg_friendly_livestock";
inline constexpr char k_rpg_friendly_stream_id[] = "rpg_friendly_stream";
inline constexpr char k_rpg_friendly_gauntlet_id[] = "rpg_friendly_gauntlet";
inline constexpr char k_rts_friendly_ranks_id[] = "rts_friendly_ranks";
inline constexpr char k_rpg_strike_lunge_id[] = "rpg_strike_lunge";
inline constexpr char k_rpg_bow_volley_id[] = "rpg_bow_volley";
inline constexpr char k_rpg_commander_sword_grammar_id[] =
    "rpg_commander_sword_grammar";
inline constexpr char k_rpg_commander_duel_standoff_id[] =
    "rpg_commander_duel_standoff";
inline constexpr char k_rpg_commander_spear_grammar_id[] =
    "rpg_commander_spear_grammar";
inline constexpr char k_rpg_commander_bow_grammar_id[] = "rpg_commander_bow_grammar";
inline constexpr char k_commander_identity_lineup_id[] = "commander_identity_lineup";
inline constexpr char k_veteran_identity_lineup_id[] = "veteran_identity_lineup";
inline constexpr char k_healer_identity_lineup_id[] = "healer_identity_lineup";
inline constexpr char k_healer_lod_probe_id[] = "healer_lod_probe";
inline constexpr char k_troop_identity_lineup_id[] = "troop_identity_lineup";
inline constexpr char k_allied_identity_lineup_id[] = "allied_identity_lineup";
inline constexpr char k_cannae_allied_clash_id[] = "cannae_allied_clash";
inline constexpr char k_skirmisher_lineup_id[] = "skirmisher_lineup";
inline constexpr char k_skirmisher_screen_id[] = "skirmisher_screen";
inline constexpr char k_slinger_cast_id[] = "slinger_cast";
inline constexpr char k_forest_ambush_id[] = "forest_ambush";
inline constexpr char k_worker_identity_lineup_id[] = "worker_identity_lineup";
inline constexpr char k_unarmed_support_brawl_id[] = "unarmed_support_brawl";
inline constexpr char k_helmet_identity_review_id[] = "helmet_identity_review";
inline constexpr char k_commander_helmet_review_id[] = "commander_helmet_review";
inline constexpr char k_historical_commander_lineup_id[] =
    "historical_commander_lineup";
inline constexpr char k_historical_commander_closeups_id[] =
    "historical_commander_closeups";
inline constexpr char k_roman_settlement_works_id[] = "roman_settlement_works";
inline constexpr char k_carthage_settlement_works_id[] = "carthage_settlement_works";
inline constexpr char k_commander_sword_duel_id[] = "commander_sword_commanders_duel";
inline constexpr char k_commander_bow_duel_id[] = "commander_bow_commanders_duel";
inline constexpr char k_commander_spear_duel_id[] = "commander_spear_commanders_duel";
inline constexpr char k_commander_signature_spear_vs_sword_id[] =
    "commander_signature_spear_vs_sword";
inline constexpr char k_commander_signature_sword_vs_bow_id[] =
    "commander_signature_sword_vs_bow";
inline constexpr char k_commander_signature_bow_vs_spear_id[] =
    "commander_signature_bow_vs_spear";
inline constexpr char k_commander_press_sword_id[] = "commander_press_sword";
inline constexpr char k_commander_press_spear_id[] = "commander_press_spear";
inline constexpr char k_commander_press_bow_id[] = "commander_press_bow";
inline constexpr char k_path_bridge_crossing_id[] = "path_bridge_crossing";
inline constexpr char k_path_uphill_advance_id[] = "path_uphill_advance";
inline constexpr char k_path_wall_detour_id[] = "path_wall_detour";
inline constexpr char k_path_wall_breach_id[] = "path_wall_breach";
inline constexpr char k_path_narrow_gap_column_id[] = "path_narrow_gap_column";
inline constexpr char k_traversal_city_street_id[] = "traversal_city_street";
inline constexpr char k_traversal_city_alley_id[] = "traversal_city_alley";
inline constexpr char k_traversal_wide_street_id[] = "traversal_wide_street";
inline constexpr char k_traversal_wall_gate_id[] = "traversal_wall_gate";
inline constexpr char k_traversal_forest_path_id[] = "traversal_forest_path";
inline constexpr char k_traversal_hill_gap_id[] = "traversal_hill_gap";
inline constexpr char k_traversal_rock_cluster_id[] = "traversal_rock_cluster";
inline constexpr char k_traversal_ruins_field_id[] = "traversal_ruins_field";
inline constexpr char k_traversal_open_ground_id[] = "traversal_open_ground";
inline constexpr char k_rockfall_alpine_pass_id[] = "rockfall_alpine_pass";
inline constexpr char k_rockfall_ai_defenders_id[] = "rockfall_ai_defenders";
inline constexpr char k_rockfall_hill_ramp_id[] = "rockfall_hill_ramp";
inline constexpr char k_rockfall_hill_ai_id[] = "rockfall_hill_ai";
inline constexpr char k_raft_crossing_id[] = "raft_crossing";
inline constexpr char k_raft_contested_crossing_id[] = "raft_contested_crossing";
inline constexpr char k_ford_legion_crossing_id[] = "ford_legion_crossing";
inline constexpr char k_ford_mounted_crossing_id[] = "ford_mounted_crossing";
inline constexpr char k_path_building_alley_id[] = "path_building_alley";
inline constexpr char k_path_diagonal_wall_seal_id[] = "path_diagonal_wall_seal";
inline constexpr char k_path_bridge_column_id[] = "path_bridge_column";
inline constexpr char k_path_hill_entrance_column_id[] = "path_hill_entrance_column";
inline constexpr char k_road_junction_showcase_id[] = "road_junction_showcase";
inline constexpr char k_road_slope_showcase_id[] = "road_slope_showcase";
inline constexpr char k_road_bridge_approach_id[] = "road_bridge_approach";
inline constexpr char k_gate_friendly_passage_id[] = "gate_friendly_passage";
inline constexpr char k_gate_allied_access_id[] = "gate_allied_access";
inline constexpr char k_gate_enemy_blocked_id[] = "gate_enemy_blocked";
inline constexpr char k_gate_destroyed_breach_id[] = "gate_destroyed_breach";
inline constexpr char k_gate_consecutive_transit_id[] = "gate_consecutive_transit";
inline constexpr char k_siege_ram_gate_breach_id[] = "siege_ram_gate_breach";
inline constexpr char k_siege_tower_wall_assault_id[] = "siege_tower_wall_assault";
inline constexpr char k_siege_tower_balcony_assault_id[] =
    "siege_tower_balcony_assault";
inline constexpr char k_wall_walk_garrison_id[] = "wall_walk_garrison";
inline constexpr char k_wall_walk_ladder_climb_id[] = "wall_walk_ladder_climb";

inline constexpr char k_three_swords_vs_two_spears_id[] = "three_swords_vs_two_spears";
inline constexpr char k_multi_front_melee_id[] = "multi_front_melee";
inline constexpr char k_survivor_compaction_id[] = "survivor_compaction";
inline constexpr char k_spear_walk_contact_id[] = "spear_walk_contact";
inline constexpr char k_archer_stability_id[] = "archer_stability";
inline constexpr char k_infantry_idle_ambient_id[] = "infantry_idle_ambient";
inline constexpr char k_mounted_idle_ambient_id[] = "mounted_idle_ambient";
inline constexpr char k_idle_ambient_interrupt_id[] = "idle_ambient_interrupt";
inline constexpr char k_idle_infantry_review_id[] = "idle_infantry_review";
inline constexpr char k_idle_mounted_review_id[] = "idle_mounted_review";
inline constexpr char k_idle_support_review_id[] = "idle_support_review";
inline constexpr char k_idle_order_review_id[] = "idle_order_review";
inline constexpr char k_idle_village_review_id[] = "idle_village_review";
inline constexpr char k_archer_melee_lock_id[] = "archer_melee_lock";
inline constexpr char k_infantry_charge_id[] = "infantry_charge";
inline constexpr char k_flank_ambush_id[] = "flank_ambush";
inline constexpr char k_reserve_release_id[] = "reserve_release";
inline constexpr char k_mixed_roles_id[] = "mixed_roles";
inline constexpr char k_bot_skirmish_id[] = "bot_skirmish";
inline constexpr char k_crossing_formations_id[] = "crossing_formations";
inline constexpr char k_sustained_battle_id[] = "sustained_battle";
inline constexpr char k_fog_of_war_recon_id[] = "fog_of_war_recon";
inline constexpr char k_render_continuity_id[] = "render_continuity";
inline constexpr char k_performance_20v20_id[] = "performance_20v20";
inline constexpr char k_performance_30v30_id[] = "performance_30v30";
inline constexpr char k_campaign_scale_battle_id[] = "campaign_scale_battle";
inline constexpr char k_massed_battle_250_id[] = "massed_battle_250";
inline constexpr char k_massed_battle_500_id[] = "massed_battle_500";
inline constexpr char k_massed_battle_1000_id[] = "massed_battle_1000";
inline constexpr char k_massed_battle_2000_id[] = "massed_battle_2000";
inline constexpr char k_roman_marching_camp_id[] = "roman_marching_camp";
inline constexpr char k_carthage_trade_town_id[] = "carthage_trade_town";
inline constexpr char k_architecture_and_props_showcase_id[] =
    "architecture_and_props_showcase";
inline constexpr char k_world_prop_lineup_id[] = "world_prop_lineup";
inline constexpr char k_grounding_flat_id[] = "grounding_flat";
inline constexpr char k_grounding_hill_id[] = "grounding_hill";
inline constexpr char k_grounding_ridge_id[] = "grounding_ridge";
inline constexpr char k_grounding_riverbank_id[] = "grounding_riverbank";
inline constexpr char k_grounding_road_id[] = "grounding_road";
inline constexpr char k_grounding_scatter_id[] = "grounding_scatter";
inline constexpr char k_humanoid_gait_review_id[] = "humanoid_gait_review";
inline constexpr char k_humanoid_gait_review_carthage_id[] =
    "humanoid_gait_review_carthage";
inline constexpr char k_humanoid_gait_review_leaders_id[] =
    "humanoid_gait_review_leaders";
inline constexpr char k_idle_weapon_grip_review_id[] = "idle_weapon_grip_review";
inline constexpr char k_sanctuary_precinct_day_id[] = "sanctuary_precinct_day";
inline constexpr char k_sanctuary_precinct_night_id[] = "sanctuary_precinct_night";
inline constexpr char k_sanctuary_precinct_storm_id[] = "sanctuary_precinct_storm";
inline constexpr char k_roman_fortification_showcase_id[] =
    "roman_fortification_showcase";
inline constexpr char k_carthage_fortification_showcase_id[] =
    "carthage_fortification_showcase";
inline constexpr char k_rival_economies_id[] = "rival_economies";
inline constexpr char k_ai_duel_scipio_vs_fabius_id[] = "ai_duel_scipio_vs_fabius";
inline constexpr char k_ai_duel_marcellus_vs_hanno_id[] = "ai_duel_marcellus_vs_hanno";
inline constexpr char k_ai_war_of_towns_id[] = "ai_war_of_towns";
inline constexpr char k_ai_duel_hannibal_vs_hasdrubal_id[] =
    "ai_duel_hannibal_vs_hasdrubal";
inline constexpr char k_ai_duel_hannibal_vs_hannibal_id[] =
    "ai_duel_hannibal_vs_hannibal";
inline constexpr char k_ai_kingdom_rise_id[] = "ai_kingdom_rise";
inline constexpr char k_seven_ai_scale_id[] = "seven_ai_scale";
inline constexpr char k_village_harvest_cycle_id[] = "village_harvest_cycle";
inline constexpr char k_village_day_life_id[] = "village_day_life";
inline constexpr char k_colony_founding_id[] = "colony_founding";
inline constexpr char k_village_raid_id[] = "village_raid";
inline constexpr char k_frontier_outpost_id[] = "frontier_outpost";
inline constexpr char k_riverside_mill_town_id[] = "riverside_mill_town";
inline constexpr char k_quarry_camp_id[] = "quarry_camp";
inline constexpr char k_trade_road_convoy_id[] = "trade_road_convoy";
inline constexpr char k_sepulcher_roster_lineup_id[] = "sepulcher_roster_lineup";
inline constexpr char k_sepulcher_spell_fx_showcase_id[] =
    "sepulcher_spell_fx_showcase";
inline constexpr char k_sepulcher_vs_rome_infantry_id[] = "sepulcher_vs_rome_infantry";
inline constexpr char k_sepulcher_vs_rome_ranged_id[] = "sepulcher_vs_rome_ranged";
inline constexpr char k_sepulcher_vs_carthage_infantry_id[] =
    "sepulcher_vs_carthage_infantry";
inline constexpr char k_sepulcher_vs_carthage_cavalry_id[] =
    "sepulcher_vs_carthage_cavalry";
inline constexpr char k_sepulcher_shrine_awakening_id[] = "sepulcher_shrine_awakening";
inline constexpr char k_sepulcher_ruins_awakening_waves_id[] =
    "sepulcher_ruins_awakening_waves";
inline constexpr char k_sepulcher_wave_flare_review_id[] =
    "sepulcher_wave_flare_review";
inline constexpr char k_sepulcher_shrine_siege_id[] = "sepulcher_shrine_siege";
inline constexpr char k_sepulcher_fireball_review_id[] = "sepulcher_fireball_review";
inline constexpr char k_sepulcher_zone_shrine_spawn_id[] =
    "sepulcher_zone_shrine_spawn";
inline constexpr char k_sepulcher_twin_zone_shrines_id[] =
    "sepulcher_twin_zone_shrines";
inline constexpr char k_sepulcher_shrine_demolition_id[] =
    "sepulcher_shrine_demolition";
inline constexpr char k_sepulcher_shrine_state_reload_id[] =
    "sepulcher_shrine_state_reload";

inline constexpr char k_water_showcase_id[] = "water_showcase";
inline constexpr char k_wall_corner_showcase_id[] = "wall_corner_showcase";
inline constexpr char k_lighting_sunrise_sunset_id[] = "lighting_sunrise_sunset";
inline constexpr char k_lighting_sunset_id[] = "lighting_sunset";
inline constexpr char k_lighting_moonlit_night_id[] = "lighting_moonlit_night";
inline constexpr char k_lighting_heavy_rain_id[] = "lighting_heavy_rain";
inline constexpr char k_lighting_dense_battle_id[] = "lighting_dense_battle";
inline constexpr char k_lighting_world_materials_id[] = "lighting_world_materials";
inline constexpr char k_lighting_midday_id[] = "lighting_midday";
inline constexpr char k_lighting_dawn_to_day_id[] = "lighting_dawn_to_day";
inline constexpr char k_lighting_afternoon_to_night_id[] =
    "lighting_afternoon_to_night";
inline constexpr char k_lighting_structure_shadows_id[] = "lighting_structure_shadows";
inline constexpr char k_lighting_sepulcher_readability_id[] =
    "lighting_sepulcher_readability";
inline constexpr char k_lighting_parity_instanced_id[] = "lighting_parity_instanced";
inline constexpr char k_lighting_parity_single_id[] = "lighting_parity_single";
inline constexpr char k_lighting_commander_closeup_id[] = "lighting_commander_closeup";
inline constexpr char k_lighting_shadow_quality_low_id[] =
    "lighting_shadow_quality_low";
inline constexpr char k_lighting_shadow_quality_medium_id[] =
    "lighting_shadow_quality_medium";
inline constexpr char k_lighting_shadow_quality_high_id[] =
    "lighting_shadow_quality_high";
inline constexpr char k_lighting_shadow_quality_ultra_id[] =
    "lighting_shadow_quality_ultra";

inline constexpr char k_promo_last_stand_id[] = "promo_last_stand";
inline constexpr char k_promo_night_of_the_dead_id[] = "promo_night_of_the_dead";
inline constexpr char k_promo_storm_charge_id[] = "promo_storm_charge";
inline constexpr char k_promo_commander_duel_id[] = "promo_commander_duel";
inline constexpr char k_promo_commander_rally_id[] = "promo_commander_rally";
inline constexpr char k_promo_wolf_attack_id[] = "promo_wolf_attack";

inline constexpr char k_ambience_night_watch_id[] = "ambience_night_watch";

inline constexpr char k_imperial_capital_id[] = "promo_imperial_capital";

inline constexpr char k_trailer_dawn_id[] = "trailer_dawn";
inline constexpr char k_trailer_muster_id[] = "trailer_muster";
inline constexpr char k_trailer_clash_id[] = "trailer_clash";
inline constexpr char k_trailer_pov_id[] = "trailer_pov";
inline constexpr char k_trailer_night_id[] = "trailer_barrow_night";
inline constexpr char k_trailer_flame_card_id[] = "trailer_flame_card";
inline constexpr char k_trailer_works_id[] = "trailer_works";
inline constexpr char k_trailer_sanctuary_id[] = "trailer_sanctuary";
inline constexpr char k_trailer_gate_march_id[] = "trailer_gate_march";
inline constexpr char k_trailer_highland_id[] = "trailer_highland";
inline constexpr char k_trailer_forest_ambush_id[] = "trailer_forest_ambush";
inline constexpr char k_trailer_bridge_defense_id[] = "trailer_bridge_defense";
inline constexpr char k_trailer_siege_walls_id[] = "trailer_siege_walls";
inline constexpr char k_trailer_night_snow_id[] = "trailer_night_snow";
inline constexpr char k_trailer_last_breath_id[] = "trailer_last_breath";
inline constexpr char k_trailer_wolf_rain_id[] = "trailer_wolf_rain";
inline constexpr char k_trailer_open_id[] = "trailer_open";
inline constexpr char k_trailer_city_battle_id[] = "trailer_city_battle";
inline constexpr char k_trailer_trade_city_id[] = "trailer_trade_city";
inline constexpr char k_trailer_sepulcher_winter_id[] = "trailer_sepulcher_winter";

inline constexpr char k_weather_rain_light_id[] = "weather_rain_light";
inline constexpr char k_weather_rain_medium_id[] = "weather_rain_medium";
inline constexpr char k_weather_rain_heavy_id[] = "weather_rain_heavy";
inline constexpr char k_weather_snow_light_id[] = "weather_snow_light";
inline constexpr char k_weather_snow_medium_id[] = "weather_snow_medium";
inline constexpr char k_weather_snow_heavy_id[] = "weather_snow_heavy";
inline constexpr char k_weather_snow_crosswind_id[] = "weather_snow_crosswind";
inline constexpr char k_weather_rain_budget_low_id[] = "weather_rain_budget_low";
inline constexpr char k_weather_rain_budget_ultra_id[] = "weather_rain_budget_ultra";

inline constexpr char k_wildlife_grazing_herd_id[] = "wildlife_grazing_herd";
inline constexpr char k_wildlife_herd_flees_troops_id[] = "wildlife_herd_flees_troops";
inline constexpr char k_wildlife_wolf_hunt_id[] = "wildlife_wolf_hunt";
inline constexpr char k_engagement_wolves_maul_an_ally_id[] =
    "engagement_wolves_maul_an_ally";
inline constexpr char k_engagement_infantry_under_fire_id[] =
    "engagement_infantry_under_fire";
inline constexpr char k_engagement_village_defense_id[] = "engagement_village_defense";
inline constexpr char k_engagement_melee_assist_id[] = "engagement_melee_assist";
inline constexpr char k_engagement_ranged_awareness_id[] =
    "engagement_ranged_awareness";
inline constexpr char k_engagement_order_overrides_id[] = "engagement_order_overrides";
inline constexpr char k_wildlife_wolf_pack_id[] = "wildlife_wolf_pack";
inline constexpr char k_wildlife_monkey_troop_id[] = "wildlife_monkey_troop";
inline constexpr char k_wildlife_menagerie_id[] = "wildlife_menagerie";
inline constexpr char k_wildlife_wolf_ambush_id[] = "wildlife_wolf_ambush";
inline constexpr char k_wildlife_pack_takedown_id[] = "wildlife_pack_takedown";
inline constexpr char k_wildlife_sheep_slaughter_id[] = "wildlife_sheep_slaughter";
inline constexpr char k_wildlife_bird_scatter_id[] = "wildlife_bird_scatter";
inline constexpr char k_wildlife_bird_flyover_id[] = "wildlife_bird_flyover";
inline constexpr char k_wildlife_mixed_pasture_id[] = "wildlife_mixed_pasture";
inline constexpr char k_wildlife_firelight_id[] = "wildlife_firelight";
inline constexpr char k_wildlife_storm_pasture_id[] = "wildlife_storm_pasture";
inline constexpr char k_wildlife_dense_population_id[] = "wildlife_dense_population";

inline constexpr char k_range_indicator_archers_id[] = "range_indicator_archers";
inline constexpr char k_range_indicator_siege_minimum_id[] =
    "range_indicator_siege_minimum";
inline constexpr char k_range_indicator_mage_id[] = "range_indicator_mage";
inline constexpr char k_range_indicator_elevation_id[] = "range_indicator_elevation";
inline constexpr char k_range_indicator_hold_bonus_id[] = "range_indicator_hold_bonus";
inline constexpr char k_range_indicator_mixed_selection_id[] =
    "range_indicator_mixed_selection";

struct ScenarioOption {
  QString id;
  QString label;
  QString description;
};

[[nodiscard]] auto options() -> const std::vector<ScenarioOption>&;
[[nodiscard]] auto find_option(const QString& scenario_id) -> const ScenarioOption*;

} // namespace Arena::Scenarios
