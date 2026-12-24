"""Generate reproducible local match inputs without modifying the shipped maps."""

from __future__ import annotations

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BATTLE = ROOT / "tools/arena/promos/film/steam"
CITY = ROOT / "assets/missions/siege_of_aurelia_magna.json"
# The commander's walk through a shipped city: its mission, and a spot in the thick of
# the crowd on its main square.
STREETS = {
    "rpg_carthage": ("hannibal_comes_home", 90.0, 104.0),
    "rpg_rome": ("hannibal_ad_portas", -34.0, 12.0),
}
SCENARIOS = (
    "control",
    "clash",
    "army",
    "city",
    "players",
    "observer",
    "rpg_army",
    "rpg_city",
    *STREETS,
)


def save(path: Path, obj: dict) -> Path:
    path.write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8")
    return path


def eight_seats() -> dict:
    """Four pairs of opposing lines between two rows of four bases."""
    level = json.loads((BATTLE / "battle.map.json").read_text())
    level.update(
        name="Eight economies",
        description="Four pairs of armies on open ground.",
        spawns=[],
        structures=[],
        forests=[],
        world_props=[],
        firecamps=[],
        starting_resources=dict(gold=2000, food=1200, wood=1200, stone=900, iron=600),
    )

    def add_owner(owner):
        lane = (owner - 1) // 2
        base = 43.5 + 56 * lane
        front = 73.5 + 36 * lane
        sign = 1 if owner % 2 else -1
        team = 1 if sign == 1 else 2

        def add(group, kind, offset, depth):
            entries = level[group]
            x = base if depth > 50 else front
            entries.append(
                dict(
                    id=f"p{owner}_{kind}_{len(entries)}",
                    type=kind,
                    x=x + offset,
                    z=127.5 + sign * depth,
                    player_id=owner,
                    team_id=team,
                )
            )

        add("structures", "barracks", 0, 76)
        level["structures"][-1]["max_population"] = 600
        for offset in (-16, -8, 0, 8, 16):
            add("structures", "home", offset, 90)
        add("structures", "marketplace", -16, 76)
        add("structures", "farm", 16, 76)
        add("structures", "defense_tower", 0, 64)
        for offset in (-12, 12):
            add("spawns", "builder", offset, 66)
        for depth, kind in enumerate(("spearman", "swordsman", "archer")):
            for offset in range(-15, 16, 5):
                add("spawns", kind, offset, 2.5 + depth * 6)
        add("spawns", "healer", 0, 21)

    for owner in range(1, 9):
        add_owner(owner)
    return level


def battle(directory: Path) -> Path:
    # Same world in both views. The player starts in the gap between the
    # centre files, close enough to walk into contact during a short run.
    level = json.loads((BATTLE / "battle.map.json").read_text())
    commander = next(s for s in level["spawns"] if s["id"] == "rome_consul")
    commander["z"] = 136
    # Match the two-healer limit for each owner. Extra authored healers
    # would fail to spawn and pollute the diagnostics with warnings.
    healers = {}

    def accepted(spawn):
        if spawn["type"] != "healer":
            return True
        owner = spawn["player_id"]
        healers[owner] = healers.get(owner, 0) + 1
        return healers[owner] <= 2

    level["spawns"] = list(filter(accepted, level["spawns"]))
    level["name"] = "Field battle"
    path = save(directory / "battle.map.json", level)
    mission = json.loads((BATTLE / "battle.mission.json").read_text())
    mission.update(id="profile_battle", map_path=path.name)
    return save(directory / "battle.mission.json", mission)


def clash(directory: Path) -> Path:
    """A thousand men a side, close enough to be fighting within seconds."""
    level = json.loads((BATTLE / "battle.map.json").read_text())
    ranks = (
        ("spearman", 16, 5.0),
        ("swordsman", 22, 11.0),
        ("archer", 10, 18.0),
        ("horse_swordsman", 9, 25.0),
    )
    spawns = [
        s for s in level["spawns"] if "consul" in s["type"] or "commander" in s["type"]
    ]
    for commander in spawns:
        commander["z"] = 127.5 + (32 if commander["player_id"] == 1 else -32)
    for owner, sign in ((1, 1), (2, -1)):
        for kind, companies, depth in ranks:
            for index in range(companies):
                spawns.append(
                    dict(
                        id=f"clash_{owner}_{kind}_{index}",
                        type=kind,
                        x=127.5 + (index - (companies - 1) / 2) * 5.0,
                        z=127.5 + sign * depth,
                        player_id=owner,
                        team_id=owner,
                    )
                )
    level.update(name="A thousand a side", spawns=spawns)
    path = save(directory / "clash.map.json", level)
    mission = json.loads((BATTLE / "battle.mission.json").read_text())
    mission.update(id="profile_clash", map_path=path.name)
    return save(directory / "clash.mission.json", mission)


def streets(name: str, directory: Path) -> Path:
    source, x, z = STREETS[name]
    mission = json.loads((ROOT / f"assets/missions/{source}.json").read_text())
    level = json.loads((ROOT / mission["map_path"].removeprefix(":/")).read_text())
    commander = next(s for s in level["spawns"] if s.get("id") == "p1_commander")
    commander.update(x=x, z=z)
    path = save(directory / f"{name}.map.json", level)
    mission.update(id=f"profile_{name}", map_path=path.name)
    return save(directory / f"{name}.mission.json", mission)


def street_walk(step) -> None:
    """Walk, look about and jump on a busy square, in commander view throughout."""
    step(0.1, "select_all")
    step(0.5, "commander_enter")
    for base in range(2, 30, 6):
        step(base, "commander_key_down", "W")
        step(base + 1.0, "commander_look", "160,0")
        step(base + 2.0, "commander_look", "160,0")
        step(base + 3.0, "commander_key_up", "W")
        step(base + 3.4, "commander_jump")
        step(base + 4.4, "commander_look", "420,0")


def fixture(name: str, directory: Path) -> list[str]:
    directory.mkdir(exist_ok=True, parents=True)
    if name == "control":
        return ["--campaign-mission", "second_punic_war/battle_of_ticino"]
    if name not in SCENARIOS:
        raise ValueError(f"unknown scenario {name}")

    actions = []

    def step(t, command, argument=""):
        actions.append(dict(at=t, action=command, argument=argument))

    if name in ("observer", "players"):
        # In a network game the host sees only its own front. Keep the
        # action and camera in sight of the first owner's troops.
        observer = name == "observer"
        # A spectator has no local player's damage feedback. The projectile
        # counter is recorded directly by the simulation for all owners.
        required = ["projectile_volley" if observer else "melee_contact"]
        step(0.70, "camera_look_at", "0,0" if observer else "-54,0")
        step(1.0, "camera_zoom", "-25")
        if not observer:
            step(1.2, "select_all")
            step(1.6, "attack_at_world", "-54,-7")
            required.append("selection_change")
        pans = ("-36,0", "36,0", "0,0") if observer else ("-50,0", "-59,0", "-44,0")
        for t, pos in zip((8, 16, 24), pans, strict=True):
            step(t, "camera_look_at", pos)
        level = save(directory / "eight.json", eight_seats())
        path = save(
            directory / f"{name}.action.json",
            dict(version=1, name=name, actions=actions, required_coverage=required),
        )
        return [
            "--observe" if observer else "--play-skirmish",
            str(level),
            "--action-fixture",
            str(path),
        ]

    army = name.endswith("army") or name == "clash"
    if name in STREETS:
        mission = streets(name, directory)
    elif name == "clash":
        mission = clash(directory)
    else:
        mission = battle(directory) if army else CITY
    required = ["selection_change"]
    if name in STREETS:
        street_walk(step)
    elif army:
        step(0.1, "camera_look_at", "0,0")
        step(0.3, "select_all")
        step(0.7, "attack_at_world", "0,-15")
        required.append("melee_contact")
    else:
        step(0.25, "select_owned_type", "spearman")
        step(0.6, "camera_look_at", "0,-46")
    if name in STREETS:
        pass
    elif name.startswith("rpg_"):
        step(4, "commander_enter")
        if army:
            step(5, "commander_aim_enemy")
            step(5.2, "commander_key_down", "W")
            step(6.6, "commander_key_up", "W")
            step(6.7, "commander_lock_on")
            for base in (7, 11, 15, 19, 23):
                step(base, "commander_attack")
                step(base + 0.8, "commander_attack")
                step(base + 1.6, "commander_guard_down")
                step(base + 2.8, "commander_guard_up")
                step(base + 3, "commander_dodge")
        else:
            for base in (5, 11, 17, 23):
                step(base, "commander_key_down", "W")
                step(base + 3, "commander_key_up", "W")
                step(base + 3.2, "commander_look", "485,0")
                step(base + 4, "commander_jump")
        step(12.5, "commander_toggle_camera")
        step(20.5, "commander_toggle_camera")
        step(28, "commander_exit")
    else:
        # Exercise the normal 85 m RTS zoom limit, then pan and zoom back in.
        step(1, "camera_zoom", "-25")
        for t, pos in zip(
            (8, 16, 24),
            ("-55,0", "55,0", "0,0") if army else ("-76,-72", "68,-6", "0,-46"),
            strict=True,
        ):
            step(t, "camera_look_at", pos)
        step(24.5, "camera_zoom", "3")
    path = save(
        directory / f"{name}.action.json",
        dict(
            version=1,
            name=name,
            required_coverage=required,
            actions=sorted(actions, key=lambda a: a["at"]),
        ),
    )
    return ["--mission-file", str(mission), "--action-fixture", str(path)]
