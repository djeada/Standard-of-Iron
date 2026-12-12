#pragma once

namespace Game::Map::JsonKeys {

inline constexpr const char* NAME = "name";
inline constexpr const char* DESCRIPTION = "description";
inline constexpr const char* COORD_SYSTEM = "coord_system";
inline constexpr const char* MAX_TROOPS_PER_PLAYER = "max_troops_per_player";
inline constexpr const char* GRID = "grid";
inline constexpr const char* BIOME = "biome";
inline constexpr const char* GROUND_TYPE = "ground_type";
inline constexpr const char* CAMERA = "camera";
inline constexpr const char* SPAWNS = "spawns";
inline constexpr const char* STRUCTURES = "structures";
inline constexpr const char* UNDEAD_ZONES = "undead_zones";
inline constexpr const char* ROCKFALL_TRAPS = "rockfall_traps";
inline constexpr const char* RAFTS = "rafts";
inline constexpr const char* FORDS = "fords";
inline constexpr const char* FORD = "ford";
inline constexpr const char* FORESTS = "forests";
inline constexpr const char* FARMLAND = "farmland";
inline constexpr const char* LANDMARKS = "landmarks";
inline constexpr const char* FIRECAMPS = "firecamps";
inline constexpr const char* TERRAIN = "terrain";
inline constexpr const char* RIVERS = "rivers";
inline constexpr const char* LAKES = "lakes";
inline constexpr const char* ROADS = "roads";
inline constexpr const char* BRIDGES = "bridges";
inline constexpr const char* VICTORY = "victory";
inline constexpr const char* THUMBNAIL = "thumbnail";
inline constexpr const char* SKIRMISH_HIDDEN = "skirmish_hidden";

inline constexpr const char* WIDTH = "width";
inline constexpr const char* HEIGHT = "height";
inline constexpr const char* TILE_SIZE = "tile_size";

inline constexpr const char* CENTER = "center";
inline constexpr const char* DISTANCE = "distance";
inline constexpr const char* TILT_DEG = "tilt_deg";
inline constexpr const char* YAW = "yaw";
inline constexpr const char* FOV_Y = "fov_y";
inline constexpr const char* NEAR = "near";
inline constexpr const char* FAR = "far";

inline constexpr const char* SEED = "seed";
inline constexpr const char* PATCH_DENSITY = "patch_density";
inline constexpr const char* PATCH_JITTER = "patch_jitter";
inline constexpr const char* BLADE_HEIGHT = "blade_height";
inline constexpr const char* BLADE_WIDTH = "blade_width";
inline constexpr const char* SWAY_STRENGTH = "sway_strength";
inline constexpr const char* SWAY_SPEED = "sway_speed";
inline constexpr const char* HEIGHT_NOISE = "height_noise";
inline constexpr const char* GRASS_PRIMARY = "grass_primary";
inline constexpr const char* GRASS_SECONDARY = "grass_secondary";
inline constexpr const char* GRASS_DRY = "grass_dry";
inline constexpr const char* SOIL_COLOR = "soil_color";
inline constexpr const char* ROCK_LOW = "rock_low";
inline constexpr const char* ROCK_HIGH = "rock_high";
inline constexpr const char* PLANT_DENSITY = "plant_density";
inline constexpr const char* TREE_MIX = "tree_mix";
inline constexpr const char* FOREST_DENSITY = "forest_density";
inline constexpr const char* SPAWN_EDGE_PADDING = "spawn_edge_padding";
inline constexpr const char* BACKGROUND_BLADE_DENSITY = "background_blade_density";
inline constexpr const char* TERRAIN_MACRO_NOISE_SCALE = "terrain_macro_noise_scale";
inline constexpr const char* TERRAIN_DETAIL_NOISE_SCALE = "terrain_detail_noise_scale";
inline constexpr const char* TERRAIN_SOIL_HEIGHT = "terrain_soil_height";
inline constexpr const char* TERRAIN_SOIL_SHARPNESS = "terrain_soil_sharpness";
inline constexpr const char* TERRAIN_ROCK_THRESHOLD = "terrain_rock_threshold";
inline constexpr const char* TERRAIN_ROCK_SHARPNESS = "terrain_rock_sharpness";
inline constexpr const char* TERRAIN_AMBIENT_BOOST = "terrain_ambient_boost";
inline constexpr const char* TERRAIN_ROCK_DETAIL_STRENGTH =
    "terrain_rock_detail_strength";
inline constexpr const char* BACKGROUND_SWAY_VARIANCE = "background_sway_variance";
inline constexpr const char* BACKGROUND_SCATTER_RADIUS = "background_scatter_radius";
inline constexpr const char* SNOW_COVERAGE = "snow_coverage";
inline constexpr const char* MOISTURE_LEVEL = "moisture_level";
inline constexpr const char* CRACK_INTENSITY = "crack_intensity";
inline constexpr const char* ROCK_EXPOSURE = "rock_exposure";
inline constexpr const char* GRASS_SATURATION = "grass_saturation";
inline constexpr const char* SOIL_ROUGHNESS = "soil_roughness";
inline constexpr const char* SNOW_COLOR = "snow_color";
inline constexpr const char* GROUND_IRREGULARITY_ENABLED =
    "ground_irregularity_enabled";
inline constexpr const char* PROCEDURAL_BOULDERS_ENABLED =
    "procedural_boulders_enabled";
inline constexpr const char* PROCEDURAL_IRON_ORE_ENABLED =
    "procedural_iron_ore_enabled";
inline constexpr const char* PROCEDURAL_TREES_ENABLED = "procedural_trees_enabled";
inline constexpr const char* IRREGULARITY_SCALE = "irregularity_scale";
inline constexpr const char* IRREGULARITY_AMPLITUDE = "irregularity_amplitude";

inline constexpr const char* TYPE = "type";
inline constexpr const char* X = "x";
inline constexpr const char* Z = "z";
inline constexpr const char* PLAYER_ID = "player_id";
inline constexpr const char* OWNER_ID = "owner_id";
inline constexpr const char* TEAM_ID = "team_id";
inline constexpr const char* MAX_POPULATION = "max_population";
inline constexpr const char* NATION = "nation";
inline constexpr const char* ID = "id";
inline constexpr const char* GROUP = "group";
inline constexpr const char* ANCHOR_TYPE = "anchor_type";
inline constexpr const char* FOG_DENSITY = "fog_density";
inline constexpr const char* CLOUD_COVER = "cloud_cover";
inline constexpr const char* WAVE_TIMEOUT = "wave_timeout";
inline constexpr const char* WAVE_DELAY = "wave_delay";
inline constexpr const char* CLEAR_REWARD = "clear_reward";
inline constexpr const char* LEASH_RADIUS = "leash_radius";
inline constexpr const char* AWAKEN_ON = "awaken_on";
inline constexpr const char* WAVES = "waves";
inline constexpr const char* UNITS = "units";
inline constexpr const char* TRIGGER = "trigger";

inline constexpr const char* VICTORY_TYPE = "type";
inline constexpr const char* KEY_STRUCTURES = "key_structures";
inline constexpr const char* DEFEAT_CONDITIONS = "defeat_conditions";
inline constexpr const char* SURVIVE_TIME_DURATION = "survive_time_duration";

inline constexpr const char* RADIUS = "radius";
inline constexpr const char* INTENSITY = "intensity";

inline constexpr const char* TERRAIN_TYPE = "terrain_type";
inline constexpr const char* POSITION = "position";
inline constexpr const char* SCALE = "scale";
inline constexpr const char* ROTATION = "rotation";

inline constexpr const char* POINTS = "points";
inline constexpr const char* RIVER_WIDTH = "width";
inline constexpr const char* FLOW_SPEED = "flow_speed";

inline constexpr const char* START = "start";
inline constexpr const char* END = "end";
inline constexpr const char* BRIDGE_WIDTH = "width";

inline constexpr const char* ROAD_STYLE = "style";
inline constexpr const char* STRUCTURE_STYLE = "style";
inline constexpr const char* ROAD_WAYPOINTS = "waypoints";

inline constexpr const char* RAIN = "rain";
inline constexpr const char* RAIN_ENABLED = "enabled";
inline constexpr const char* RAIN_TYPE = "type";
inline constexpr const char* RAIN_CYCLE_DURATION = "cycle_duration";
inline constexpr const char* RAIN_ACTIVE_DURATION = "active_duration";
inline constexpr const char* RAIN_INTENSITY = "intensity";
inline constexpr const char* RAIN_FADE_DURATION = "fade_duration";
inline constexpr const char* RAIN_WIND_STRENGTH = "wind_strength";
inline constexpr const char* RAIN_WIND_DIRECTION = "wind_direction";

inline constexpr const char* WILDLIFE = "wildlife";
inline constexpr const char* WILDLIFE_ENABLED = "enabled";
inline constexpr const char* WILDLIFE_SEED = "seed";
inline constexpr const char* WILDLIFE_NEAR_RADIUS = "near_simulation_radius";
inline constexpr const char* WILDLIFE_FAR_RADIUS = "far_simulation_radius";
inline constexpr const char* WILDLIFE_SHEEP = "sheep";
inline constexpr const char* WILDLIFE_WOLVES = "wolves";
inline constexpr const char* WILDLIFE_BIRDS = "birds";
inline constexpr const char* WILDLIFE_GROUPS = "groups";
inline constexpr const char* WILDLIFE_GROUP_SIZE_MIN = "group_size_min";
inline constexpr const char* WILDLIFE_GROUP_SIZE_MAX = "group_size_max";
inline constexpr const char* WILDLIFE_ROAM_RADIUS = "roam_radius";
inline constexpr const char* WILDLIFE_MOVE_SPEED = "move_speed";
inline constexpr const char* WILDLIFE_FLEE_SPEED = "flee_speed";
inline constexpr const char* WILDLIFE_ALERT_RADIUS = "alert_radius";
inline constexpr const char* WILDLIFE_AGGRESSION = "aggression";
inline constexpr const char* WILDLIFE_RESPAWN = "respawn";
inline constexpr const char* WILDLIFE_RESPAWN_DELAY = "respawn_delay";
inline constexpr const char* WILDLIFE_FLIGHT_HEIGHT = "flight_height";
inline constexpr const char* WILDLIFE_FLYOVER_INTERVAL_MIN = "flyover_interval_min";
inline constexpr const char* WILDLIFE_FLYOVER_INTERVAL_MAX = "flyover_interval_max";
inline constexpr const char* WILDLIFE_SPAWN_AREAS = "spawn_areas";
inline constexpr const char* WILDLIFE_RADIUS = "radius";
inline constexpr const char* WILDLIFE_WAVES = "waves";
inline constexpr const char* WILDLIFE_WAVE_TIMING = "timing";
inline constexpr const char* WILDLIFE_WAVE_PACK_SIZE = "pack_size";
inline constexpr const char* WILDLIFE_WAVE_LABEL = "label";

inline constexpr const char* WORLD_PROPS = "world_props";
inline constexpr const char* FOG_ZONES = "fog_zones";
inline constexpr const char* AMBIENCE_ZONES = "ambience_zones";
inline constexpr const char* SCOUTED_AREAS = "scouted_areas";
inline constexpr const char* PERSISTENT = "persistent";
inline constexpr const char* TIME_OF_DAY = "time_of_day";
inline constexpr const char* ENVIRONMENT = "environment";
inline constexpr const char* START_TIME = "start_time";
inline constexpr const char* TIME_MODE = "time_mode";
inline constexpr const char* DAY_LENGTH_SECONDS = "day_length_seconds";
inline constexpr const char* LIGHTING_PROFILE = "lighting_profile";
inline constexpr const char* EXPOSURE = "exposure";
inline constexpr const char* SHADOW_QUALITY = "shadow_quality";
inline constexpr const char* STARTING_RESOURCES = "starting_resources";
inline constexpr const char* DENSITY = "density";

} // namespace Game::Map::JsonKeys
