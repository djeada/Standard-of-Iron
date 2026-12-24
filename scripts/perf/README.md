# Profile a live match

Use this harness to find a hitch and inspect the CPU and GPU work around it. The game runs at normal simulation speed in an unfocused window with a small exposed corner. It needs a hardware-accelerated display. Use Linux, Python 3.10 or later, the project's build prerequisites and Linux `perf` for the CPU passes. Close other games and heavy workloads while measuring. Keep the desktop active. On Linux the runner checks the active virtual terminal against `XDG_VTNR` when available. A desktop switch can stall swaps while the GPU sits idle.

## Capture a baseline

Build one executable for release timings and another for call stacks. Run these commands from the repository root. Choose a new output directory for each series.

```bash
cmake -S . -B build-timing -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSOI_KEEP_SYMBOLS=ON -DSOI_ENABLE_LTO=ON
cmake --build build-timing --target standard_of_iron sim_benchmark
cmake -S . -B build-profile -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSOI_KEEP_SYMBOLS=ON -DSOI_ENABLE_LTO=OFF \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -g1 -fno-omit-frame-pointer -DNDEBUG"
cmake --build build-profile --target standard_of_iron sim_benchmark arena_app
```

The first run also warms a private Qt and NVIDIA shader cache. Use an empty cache directory for first-use tests and the same cache for steady play. Keep the two results separate. A driver may still specialize additional pipelines on later visits.

```bash
out=artifacts/perf/live
python3 scripts/perf/run.py --binary build-timing/bin/standard_of_iron \
  --cache "$out/cache" --output "$out/first"
python3 scripts/perf/run.py --binary build-timing/bin/standard_of_iron \
  --cache "$out/cache" --output "$out/warm" --repeats 3
for pass in record stat gpu
do
  python3 scripts/perf/run.py --binary build-profile/bin/standard_of_iron \
    --cache "$out/cache" --output "$out/$pass" --mode "$pass"
done
```

Defaults are Ultra, 1920×1080, VSync off, offline audio, two seconds of warm-up and 32 measured seconds. Use `--vsync` to request swap interval one. Use `--size 1280x720` and `--preset medium` in different runs to separate pixel cost from preset changes. Repeat `--scenario NAME` to select a subset. Generated maps, missions and actions stay in the output directory.

| Scenario   | What it exercises                                                                                       |
| ---------- | ------------------------------------------------------------------------------------------------------- |
| `control`  | Battle of Ticino, opening view                                                                          |
| `army`     | Massed ranks, selection, attack, wide view at 1 s, pans at 8, 16 and 24 s, zoom at 24.5 s               |
| `city`     | Siege of Aurelia Magna, garrison selection and the same pan schedule across the city                    |
| `players`  | Four fronts, one local seat and seven AI seats, selection and attack                                    |
| `observer` | Eight AI seats on the same map with a spectator camera. Projectile events verify combat                 |
| `clash`    | A thousand against a thousand in the open, all of them in view and fighting from the first seconds      |
| `rpg_army` | Enter at 4 s, approach, lock on, attack, guard and dodge, change views at 12.5 and 20.5 s, exit at 28 s |
| `rpg_city` | Enter at 4 s, walk, turn, jump, change views and exit on the same schedule                              |

`rpg_carthage` and `rpg_rome` lead the commander down the busiest street of each city, so that crowds, houses and shops are close by and the whole town lies ahead. `clash`, `players` and these two are the scenes every change to the renderer is measured in. Each of them has to keep a hundred pictures a second.

The two eight-seat fixtures measure local simulation and rendering. They open no network connections. Each RPG run also contains RTS frames. Use the nested `rpg` results for the time actually spent in commander view.

## Test an integrated GPU

Use `--preset low --preset-scale --size 1280x720` to measure the resolution used in normal play. The game keeps the interface at the window resolution and renders the 3D view at the preset’s internal resolution. The summary line shows that internal resolution. Check `window_pixels` and `render_target_pixels` in `report.json`. Without `--preset-scale` the benchmark forces a one-to-one render target at every quality level. Compare both modes to separate geometry and shader costs from pixel count.

## Read the evidence

Each trial has its own directory, such as `army.1`.

- `validation.json` reports capture validity. A rejected measurement still has diagnostic value. `run.json` records the game hash, command, overrides and observed competing processes. The Linux process check runs every half second and can miss brief loads. A valid capture may still fail the performance budgets in `report.json`.
- `timeline.csv` shows each second of play, including warm-up. `summary.json` contains nearest-rank percentiles, misses of the 16.67 ms target, intervals over 33.34 ms, the longest cluster and the ten worst swaps. FPS is the reciprocal of the mean interval. Time starts at the first playable frame.
- `frames.csv` links monotonic render starts and Qt swap notifications to the original GPU submission. The last swap and pending GPU queries may be unavailable. Empty query fields mean unknown. An interval needs two consecutive swaps. The swap signal measures application presentation cadence, without measuring physical scanout or input-to-photon latency.
- `pre_ms` is the gap between the previous swap and this render starting. `tail_ms` covers the time from the end of scene rendering to the swap notification, including Qt and driver work. A driver may spin on the render thread. GPU timestamps include queue stalls. CPU, GPU and simulation can overlap. Compare their intervals instead of adding them.
- `soldiers` counts submitted color-pass bodies including mounts. `commands` counts queued commands. Use `rigged_draws_average` in `report.json` for actual instanced and individual rigged draws. `triangles` estimates submitted geometry for tracked types. GPU culling can reject some of it.
- `sim_us` accumulates simulation work between render samples. Per-tick timings live in `report.json` under `simulation_profile`. `ticks_per_second` uses simulation clock progress between observations. Commander counters are deltas, and preparation times may include parallel work.
- The `record` pass samples user CPU at 399 Hz with frame pointers. Inspect `hotspots.txt` for the measured window and `worst-frame.txt` for the worst interval above 33.34 ms. The latter can contain very few samples. The `stat` pass records half-second intervals including startup. Use the matching monotonic window and account for hybrid CPU counters. The `gpu` pass adds GL timestamp markers and logs `SOI_GPU_BREAKDOWN` in `game.log`. The names are those of `DrawCmdType` and of the stages before it: `sky`, `prepare`, `send_creatures`, `send_resources` and `shadows_1` to `shadows_4`. Portrait renderers can emit their own small groups.

To inspect a particular swap, divide its `previous_swap_ns` and `swap_ns` by one billion and pass those absolute seconds to `perf report --time`. Replace the trial or the offset in `worst` as needed.

```bash
trial=artifacts/perf/live/record/army.1
window=$(python3 - "$trial/summary.json" <<'PY'
import json, sys
with open(sys.argv[1]) as stream:
    frame = json.load(stream)["worst"][0]
print("%.9f,%.9f" % (frame["previous_swap_ns"] / 1e9, frame["swap_ns"] / 1e9))
PY
)
perf report -i "$trial/perf.data" --stdio --time "$window" --sort comm,dso,symbol
```

## Isolate simulation

```bash
build-timing/bin/sim_benchmark --units 2000 --ticks 600 --json "$out/sim.json"
perf record -e cpu-clock:u --clockid mono -F 399 --call-graph fp \
  -o "$out/sim.data" -- build-profile/bin/sim_benchmark --units 2000 --ticks 600
perf report -i "$out/sim.data" --stdio --children
python3 -m unittest discover -s tests/scripts -p test_perf_frames.py
```

The unit count here is the number of ECS units across both sides. One unit can represent many soldiers. `orders_ms` covers both synchronous group orders before the tick loop. Compare final digests using matching compiler and build options. The fixed-step Arena scenarios measure renderer work at their actual viewport size. Use the live game for swap intervals.
