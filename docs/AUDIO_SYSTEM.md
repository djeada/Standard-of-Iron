# How the game mixes sound

Three builders reach the stockpile a second apart. The player gets
credit for all three loads but may hear only two deposits. To find out
why, follow `economy.income` from the yard to the speakers.

## Following a delivery

The [delivery system](../game/systems/economy/resource_delivery_system.cpp)
credits the load at the yard and publishes an `AudioCueEvent` for the
owner. The [event handler](../game/audio/audio_event_handler.cpp) checks
the audience. An opponent's delivery stops here with the trace outcome
`audience_filtered`. A spectator can hear both sides.

A cue names something that happened. A resource identifies a particular
recording. The [cue catalogue](../assets/audio/audio_cues.json) gives
`economy.income` four recordings, priority 3, volume 0.78 and a cooldown
of 1,500 ms. The [manifest](../assets/audio/audio_manifest.json) gives
each recording its file path, category, load policy and playback limits.

The [cue registry](../game/audio/audio_cues.cpp) checks the cooldown
before choosing a recording. If the first request goes through at 0 ms,
the request at 1,000 ms is too early. At 2,000 ms another take can play.
Adding a fifth recording would give the sound more variety but leave the
same gap between requests.

When picking a take, the registry prefers recordings outside its recent
history and off their own cooldowns. It falls back to a wider pool if
necessary. The [audio thread](../game/audio/audio_system.cpp) checks the
chosen resource's instance limit, cooldown, volume and priority before
sending it to the [miniaudio backend](../game/audio/miniaudio_backend.cpp).
A cue can pass the registry and still lose its place here.

## Where a sound comes from

The sound of a gate opening, `build.gate_open`, has a position. In the
army view the listener sits at the ground point the camera looks at.
Measuring from the elevated camera would make even a gate in the middle
of the screen sound distant. In direct control the listener follows the
commander.

The [spatial calculation](../game/audio/spatial.h) keeps full volume
through 14 m and reaches silence at 90 m. The falloff is quadratic.
Halfway through that range, at 52 m, the gain is one quarter. Pan uses
the offset along the listener's right axis and reaches its limit of
±0.85 at 26 m to either side.

## What survives a busy battle

The [first-run settings](../game/audio/audio_settings.h) set master
volume to 0.85, effects and voice to 1.0, ambience to 0.54 and music to
0.68. A saved preference overrides its default. Check the settings before
comparing a recording from an existing profile with a fresh installation.

The [channel limits](../game/audio/audio_constants.h) allow 32 active
sound channels overall, with caps of 16 for effects, two for voice and
four for ambience. Music has a separate four-channel setting. When a
sound would exceed a limit, it must outrank the lowest-priority candidate
to replace it. Ties among candidates favour evicting the oldest.

A category controls volume and channel limits. A [mix bus](../game/audio/gameplay_mix.h)
groups sounds whose levels should change together. For example, both
`order.gate_mode` and `build.gate_open` are effects. The button goes to
the Interface bus and the gate itself goes to Economy.

The mixer counts active Combat, Economy and Environment sounds together.
With three or fewer it leaves their density gain at one. With twelve it
halves it. The Night preset applies another factor of 0.70 to those buses.
Voice lowers music, ambience, weather and those three foreground buses to
0.85 of their previous target. A critical voice or alert uses 0.63.
The Interface bus stays clear of that adjustment.

The gains change smoothly, with a 20 ms attack and a 350 ms release.
A [look-ahead limiter](../game/audio/bus_limiter.h) processes the sum.
Headphones, Speakers and Night set how much compression the listener hears.

## Music, ambience and loading

The [audio coordinator](../app/audio/audio_coordinator.cpp) builds
playlists from manifest tags for the current screen, faction and battle
state. The mission states are peaceful, tense, combat, victory and defeat.
When the battle returns to a state within 90 seconds, the event handler
can reuse the previous track if it is still loaded. An incoming enemy
final wave can hold the final assault selection until the wave clears
or the battle ends.

Biome, weather, time of day and nearby features determine the ambience.
In a city, the [soundscape](../app/audio/city_soundscape.cpp) adds
local sounds around places such as markets and harbours.

The [decode worker](../game/audio/decode_worker.cpp) gives short effects
priority over bulk work. The [decoder](../game/audio/track_decoder.cpp)
reads floating-point samples, resamples them to the mixer rate and applies
the [mastering profile](../game/audio/audio_mastering.cpp) for the material.
For music and ambience it also smooths the seam where the track loops.
Doing this at load time keeps analysis out of the mixer callback.

## Diagnosing a missing cue

With a Linux build, start the game from the repository root, play a
mission and return to the menu. The first command logs each request and
writes a summary. The second matches that summary to the catalogue.

```sh
SOI_AUDIO_TRACE=1 SOI_AUDIO_TRACE_SUMMARY=artifacts/audio/mission.json \
  ./build/bin/standard_of_iron
python3 scripts/audio_report.py --runtime artifacts/audio/mission.json --stdout
```

Look for the cue ID in the [trace](../game/audio/cue_trace.cpp). The
outcome tells you where to look next.

- `unbound` points to a missing cue binding. For `no_loaded_resource`,
  check the manifest and the recording's load policy.
- `cue_cooldown` applies to the event. `resource_cooldown` and
  `instance_limit` apply to the selected recording.
- `category_priority` or `global_priority` means the request lost a
  place in the mix. For `muted`, check the listener and volume settings.
- `accepted` means the audio system passed the request to the backend.
  If it still sounds faint, inspect bus gains and competing sounds.

## Working with audio assets

Run `make audio-check` to validate cue bindings, assets and provenance.
`make audio-scan` checks the recordings for silence and boundary clicks.
`make audio-report` writes `artifacts/audio/AUDIO_WISHLIST.md`.
See [the audio targets](../make/audio.mk) for the commands each one runs.

| Material                 | Recipe                                                 | Rebuild                               |
| ------------------------ | ------------------------------------------------------ | ------------------------------------- |
| Synthesised cues         | `tools/audio_synth/cues.py`                            | `make audio-assets`                   |
| Recorded beds            | `tools/audio_field/sources.py`                         | `make audio-field-ambience`           |
| Recorded one-shots       | `tools/audio_field/oneshots.py`                        | `tools/audio_field/build_oneshots.py` |
| Composed battle cues     | `tools/audio_field/battle.py`                          | `make audio-battle`                   |
| Generated cues and music | `tools/audio_import/import_cues.py`, `import_music.py` | `--source DIR`                        |
| New drop-ins             | files in `new sfx/`                                    | `make audio-import`                   |

Use the pipeline named in the manifest for each file. Rebuilding
synthesised cues requires FFmpeg with libvorbis. The field recording
targets download their source material. For new effects, `make audio-import`
prints a proposal by default. Review it before applying changes and keep
the [audio credits](../AUDIO_LICENSES.md) in sync.
