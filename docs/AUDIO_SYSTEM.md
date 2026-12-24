# Sound

A battle of a thousand men is loud, and the hard part of its sound is not making
noise but keeping it readable: you should hear your own gate open but not the
enemy's, a war horn over a melee, and a quiet market under the clash of shields.
This document explains how a sound gets from the game to your speakers, and the
decisions that keep the mix clear.

## The path of one sound

Everything you hear follows one path:

```text
gameplay event or QML
      │  "play cue combat.sword_hit at (x, z)"
      ▼
AudioEventHandler ── not your business? (another player's gate) ──► dropped
      │
CueRegistry ── picks one recording of that cue from the manifest
      │
AudioSystem ── cooldowns, priority, channel caps ──► dropped if it loses
      │
miniaudio backend ── buses, ducking, limiter ──► speakers
```

A **cue** is a gameplay meaning ("a sword hit", "construction finished", "the
base is under attack"). A **resource** is a recording. Two catalogues connect
them:

- `assets/audio/audio_manifest.json` lists every shipped file: its id, path,
  category, when to load it, its tags and its playback limits.
- `assets/audio/audio_cues.json` lists every cue: which resources answer it, at
  what volume and priority, how often it may repeat, and whether it is heard in
  space. Cue ids used from C++ are constants in `game/audio/cue_ids.h`.

When a cue has several takes, the registry avoids the last half of its picks and
prefers takes that are off cooldown, so a two-take cue never repeats back to
back. Every request ends in exactly one recorded outcome (played, or dropped for
a named reason), so "why didn't I hear that?" always has an answer.

**You hear your own side.** An event that belongs to another player is filtered
out before it is even considered: you do not hear an AI open its own gate. A
spectator (watching an AI match, or an Arena capture) hears every side, but owns
no base, so is never told it is under attack.

## Music and ambience are chosen by tags

No music or ambience track is named in code. They are chosen by tags in the
manifest, so the sound set can change without touching C++ or QML:

- **Menu music** rotates through the tracks tagged for each screen.
- **Mission music** follows the battle's mood (`peaceful`, `tense`, `combat`,
  `victory`, `defeat`), picked from the tracks tagged for that mood (for combat
  and the verdict, your own faction's first). A mood change rotates the track and
  may play a short stinger. Returning to a mood within 90 seconds resumes its last
  track, so a lull does not turn the score over twice. Combat is entered at once
  and released only after 20 seconds of quiet, and a wave still marching on you
  keeps it. When a mission announces its final wave, the densest combat track
  plays and holds until the wave is broken. Slow, melancholic pieces are tagged
  for defeat, never combat, so a battle never gets a dirge.
- **Ambience beds** come from the map's biome, weather and time of day. A city
  map adds beds per zone (market, harbour, temple), and only the beds a map uses
  are loaded.

Composed music is ElevenLabs-generated. Most effects are recorded or composed
from field recordings, some are synthesised, and a few are generated; every
file's origin and licence is listed in `AUDIO_LICENSES.md` at the repository
root, which `scripts/audio_provenance.py` keeps in step with the manifest.

## Space

A cue marked spatial is heard relative to a listener, and the listener is the
**ground point the camera looks at**, not the camera itself. The RTS camera
hangs tens of metres up, and measuring from the lens put everything on screen
30–70% of the way into the fade. Volume falls off with distance from that point
and pan follows the sound's offset along the camera's right-hand side. When you
are fighting as the commander, the listener moves to his position. An animal
he rides is heard hoof by hoof: `MountStride` beats out its walk, canter or
gallop at the pace it is drawn with, and grass sounds softer than a street.

## The mix

Sounds are limited at two levels. At most 32 play at once, with per-category
caps:

| Category | First-run volume | At once       |
| -------- | ---------------- | ------------- |
| master   | 0.70             | 32            |
| sfx      | 1.00             | 16            |
| voice    | 1.00             | 2             |
| ambience | 0.30             | 4             |
| music    | 0.45             | 4, crossfaded |

A new sound over a cap replaces the lowest-priority, oldest sound only if it
outranks it; otherwise it is dropped.

Every playing sound also sits on a **bus**, chosen from its cue id: Music,
Ambience, Combat, Voice, Interface or Economy. The bus gains move every few
milliseconds:

- **Density.** Combat, economy and environment sounds are scaled down as more of
  them play (by one over the square root of a third of the count), so a large
  melee does not sum into a wall of noise.
- **Ducking.** While a voice plays, everything else drops to 0.85×, and a
  high-priority voice or alert drops it to 0.63×, so an order acknowledgement or
  "the base is under attack" always cuts through.

The sum passes through a look-ahead limiter with a soft knee and a hard
ceiling. The listening preset in the settings chooses how hard it works below that
ceiling: _Headphones_ only limits, _Speakers_ (the default) compresses gently,
and _Night_ compresses hard and turns battle noise down further.
Volumes and the preset are saved in the settings file.

## Mastered once, at load

Every file is processed once, on a background decode worker, when it is loaded:
decoded to float stereo, resampled to the device rate with a clean polyphase
filter, analysed (loudness, presence, resonances), corrected with its category's
profile (loudness, spectral tilt, notches for harsh resonances, a limiter), and,
for music and ambience, given a seamless loop with a short crossfade.

Loudness is matched _within_ a category, never across categories. The chain
never lifts a quiet effect, so the level baked into an effect is the design
decision: a replacement must land at the level of the file it replaces, or the
mix changes. The import tools match it automatically.

**Loading.** Short effects load with the mission, because a one-shot that is not
ready when it is needed is simply lost. Ambience beds are lazy, so a map pays
only for its own. There is one decode worker with two queues, effects first,
then long tracks. The loading screen waits for the effects and for any long track
something has already asked to play; everything else decodes behind the battle,
and asking for a track moves it to the front.

**Packaging.** Effects, voices and both catalogues are embedded in the
executable. Music and ambience are installed beside it. A file on disk wins over
the embedded copy, so audio can be patched without a rebuild.

## Making sounds

| Material                 | Recipe                                                 | Rebuild                               |
| ------------------------ | ------------------------------------------------------ | ------------------------------------- |
| Synthesised cues         | `tools/audio_synth/cues.py`                            | `make audio-assets`                   |
| Recorded beds            | `tools/audio_field/sources.py`                         | `make audio-field-ambience`           |
| Recorded one-shots       | `tools/audio_field/oneshots.py`                        | `tools/audio_field/build_oneshots.py` |
| Composed battle cues     | `tools/audio_field/battle.py`                          | `make audio-battle`                   |
| Generated cues and music | `tools/audio_import/import_cues.py`, `import_music.py` | `--source DIR`                        |
| New drop-ins             | files in `new sfx/`                                    | `make audio-import`                   |

Each file in the manifest is tagged with the pipeline that owns it, and the
other pipelines leave it alone. When a recorded or generated file replaces a
synthesised one, delete its recipe too.

## Listening for problems

- `SOI_AUDIO_TRACE=1` prints one line per cue request: the time, the listener,
  the cue, the take chosen, the outcome and the call site.
- `SOI_AUDIO_TRACE_SUMMARY=<path>` writes a JSON summary per mission, including
  the cues the mission asked for that you never heard.
- `scripts/audio_report.py` checks every link between a cue and the ear:
  declared in the catalogue, fired by code, backed by files that exist, and heard
  in a real run (from a summary). It writes the list of audio still missing.
- To test levels without hearing anything, record through the game's null sink
  (`SOI_AUDIO_OFFLINE=1`) and measure the file.

Tests cover the registry, the backend, mastering, ambience beds (every bed at
the mixer rate, with harsh frequencies held down), weather sound, and whole
gameplay scenarios through the production paths.
