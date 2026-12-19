# Map editor canvas benchmark

Use the same generated document, build options, Qt platform, screen scale and
fonts for both runs. The benchmark links the editor widgets and drives a
960 × 540 blueprint canvas offscreen. Each run starts a new process so peak
resident memory is comparable.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target map_editor_benchmark tools_tests
python3 scripts/soi-mapgen.py --preset river_crossing --seed 7 --output build/river.json
export QT_QPA_PLATFORM=offscreen
for copies in 1 8 32
do
  build/bin/map_editor_benchmark build/river.json "$copies"
done
build/bin/tools_tests --gtest_filter='MapEditorCanvasGeometryTest.*:MapEditorViewportTest.*'
```

The first run uses the authored curves and crossings as generated. Larger
runs add translated copies of every element to increase density and overlap
without changing the viewport. The copies are an in-memory stress fixture.
The input file stays intact. Any editor map can replace `build/river.json`.

Each CSV record gives the first render (including lazy index construction),
then median and 95th-percentile times in microseconds for 500 hover events,
500 press/release pairs, 32 rendered pan steps, 32 rendered zoom steps and
32 rendered group drag steps. The drag uses props and paths with anchors at
least 16 document units from the edge and cancels before release. Maps with
no eligible group report -1 for drag times.
Input times exclude queued redraws. The pan, zoom and drag columns include the
synchronous paint into a QImage. Peak RSS is in KiB or -1 when unavailable.
Compare the selection checksum and combined zoom/drag frame SHA-256 on the same host.
Run several trials on an idle machine before interpreting small differences.

The index stores document-space extents in 16-cell buckets and includes long
roads by segment. Oversized extents use a bounded fallback list. Pointer
queries visit candidates in the original reverse order within each layer.
The precise distance and intersection checks use the current view. Map edits,
undo, redo and document swaps invalidate the cached geometry. Pan and zoom
refresh projected paths on demand. Layer visibility is checked per query.
Group drags translate saved bounds and defer offscreen edits until release.
Endpoint drags bypass culling so a newly visible line always draws.

## Reference run

These paired samples compare the canvas at `c2e0fe4` with the indexed canvas
using the same benchmark source, generated JSON and support libraries.
The Linux host ran Debian 13 on an AMD EPYC 9V74 with Qt 6.8.2 and GCC 14.2.
The canvas and benchmark used `-O2`, with shared support objects at `-O0`.
A concurrent build added scheduling noise, especially to tail latencies.
These readings describe the offscreen fixture, with no target FPS implied.

| Elements | Canvas   | Hover p50 / p95 (µs) | Selection p50 / p95 (µs) | Pan p50 (ms) | Zoom p50 (ms) | Drag p50 (ms) | Peak RSS (KiB) |
| -------: | :------- | -------------------: | -----------------------: | -----------: | ------------: | ------------: | -------------: |
|      347 | Original |       72.05 / 189.38 |           55.85 / 157.11 |         94.5 |          88.4 |          67.2 |         36,428 |
|      347 | Indexed  |          2.30 / 2.99 |              4.53 / 6.50 |         17.9 |          15.9 |           9.9 |         35,448 |
|    2,776 | Original |    423.89 / 8,574.67 |       558.91 / 14,257.70 |        161.5 |         142.0 |         171.4 |         37,004 |
|    2,776 | Indexed  |          4.11 / 6.50 |              6.78 / 9.27 |         42.9 |          40.3 |          29.7 |         36,332 |
|   11,104 | Original | 6,229.95 / 18,189.10 |     6,330.10 / 17,768.40 |        480.1 |         385.7 |         515.3 |         39,352 |
|   11,104 | Indexed  |        11.44 / 21.97 |            14.13 / 25.31 |        104.6 |         171.6 |          69.3 |         40,352 |

Selection checksums and combined frame hashes matched at all three scales.
The groups contained 208, 1,647 and 6,599 elements respectively. On the
densest map the index cost roughly 1 MiB of peak memory. Fully rendering
that many overlapping items still exceeded an interactive frame budget.
