# Formation content

Two independent layers live here. They are never mixed.

| Layer | Directory | Scale | Consumed by |
|---|---|---|---|
| Unit layout | `unit_layouts/` | soldiers inside **one** troop entity | `Game::Formation::UnitLayoutSystem`, renderer |
| Army formation | `army/` | placement of **many** troop entities | `Game::Formation::ArmyFormationPlanner`, player commands, AI |

Unit layouts also exist as built-in defaults in `game/formation/`, and a file
in `unit_layouts/` **overlays** the built-in of the same `id`, so a partial file
only has to list the fields it changes. Army doctrines exist only here: each
file is the whole doctrine, and `neutral.json` is the one used for troops whose
nation names no doctrine.

`content_validator` fails the build on unknown role tags, unknown layout ids
referenced by troops, doctrines without a `faction_default` template, and
non-positive spacing scales.

## `unit_layouts/*.json`

Layout ids are resolved as `"<doctrine>.<generic>"` first, then `"<generic>"`.
So `rome.close_order_infantry` overrides `close_order_infantry` for Roman
troops only, and any doctrine without its own variant falls back to the generic
one. Adding a faction means adding `<new_doctrine>.*` files — no code changes.

```json
{
  "id": "rome.close_order_infantry",
  "shape": "ranks",
  "lateral_spacing_scale": 1.10,
  "depth_spacing_scale": 1.12,
  "rank_stagger": 0.15,
  "front_rank_tightening": 0.10,
  "lateral_jitter": 0.035,
  "facing_jitter_degrees": 1.8,
  "min_separation_scale": 0.62
}
```

`shape` is one of `ranks`, `wedge`, `loose_order`, `column`, `cluster`,
`circle`, `shell`, `arc`. Jitter is deterministic: it is a hash of the unit
seed and the soldier index, and it is clamped so two soldiers can never come
closer than `min_separation_scale` of the nominal spacing.

## `army/*.json`

```json
{
  "id": "rome",
  "display_name": "Roman Republic",
  "default_intent": "line",
  "intents": {
    "faction_default": {
      "frontage_scale": 1.0,
      "depth_scale": 1.0,
      "spacing_scale": 1.0,
      "reserve_rows": 1,
      "unit_files_aspect": 2.6,
      "max_frontage": 95,
      "max_depth": 0,
      "default_flank": "balanced",
      "default_ranged": "rear",
      "lines": [
        {
          "role": "screen",
          "match_any": ["spear_infantry"],
          "exclude": ["cavalry"],
          "max_per_row": 8,
          "min_per_row": 2
        },
        {
          "role": "left_flank",
          "match_any": ["cavalry", "mounted"],
          "placement": "split_flanks",
          "right_side_weight": 0.5,
          "max_per_row": 3,
          "min_per_row": 1
        },
        { "role": "reserve", "max_per_row": 6, "min_per_row": 1 }
      ]
    }
  }
}
```

Lines are matched in order; the first rule whose `match_any` / `match_all` /
`exclude` masks accept a troop's role tags claims it, and gives it the line's
`role`. A rule with no masks is a catch-all and must come last — without one,
troops with unusual roles would be appended to whatever the final rule is.

A line only decides who stands where: lines stand front to back in the order
listed, and the intent draws the shape. `split_flanks` sends a line's riders
out to both wings, `right_side_weight` of them to the right. `max_per_row` and
`min_per_row` size the line's ranks, which decides how many troops make up the
rear rank that `reserve_rows` holds back.

Templates never name concrete troop ids. They select on the role tags a troop
declares in its own `formation` block:

```json
"formation": {
  "individuals_per_unit": 15,
  "max_units_per_row": 5,
  "roles": ["line_infantry", "shielded"],
  "unit_layout": "close_order_infantry",
  "defensive_layout": "shield_wall",
  "army_roles": ["centre", "reserve"]
}
```

Intents are `faction_default`, `line`, `column`, `defensive`, `assault`,
`encirclement`, `siege_escort`, and the historical battle orders
`triplex_acies` (Rome), `convex_crescent` and `elephant_screen` (Carthage); a
doctrine without a template for a battle order does not offer it. An intent may declare `requires_roles` plus a
`requirement_hint`; the UI shows that hint as the reason the preset is greyed
out for the current selection.
