# Running the tests

Run tests from the repository root. Several suites load maps, registries
and expected results by relative path. The default [build](../README.md#building-from-source)
enables testing and fetches GoogleTest during configuration.

```sh
make test
```

This configures the build, compiles the `soi_test_binaries` target and
runs the full profile. Use `make test-build` to stop after compilation
or `make test-only` to rerun the existing binaries.

## Running one test

Suppose you changed how the game loads a save. To build just the persistence
suite and run its save service tests, use the following commands.

```sh
make configure
cmake --build build --target persistence_tests
SOI_TEST_SUITES=persistence_tests make test-only TEST_ARGS='--gtest_filter=SaveLoadServiceTest.*'
```

`SOI_TEST_SUITES` selects which binaries run. `--gtest_filter` selects
cases inside each binary. Using both avoids starting unrelated suites
and running the full acceptance scenarios. To see the names available in a
binary, run `./build/bin/persistence_tests --gtest_list_tests`.

The [runner](../scripts/run-tests.sh) uses `python3` to select suites and
read filters. Set `PYTHON` to use another Python interpreter. The runner
defaults `QT_QPA_PLATFORM` to
`offscreen`. Set it yourself when starting a graphical test directly
without a display.

```sh
QT_QPA_PLATFORM=offscreen ./build/bin/render_tests --gtest_filter='CarthageArmorBoundsTest.*'
```

## Choosing a suite

[suites.txt](suites.txt) lists the default GoogleTest binaries in launch
order. Keep the longest suites near the top so parallel runs start them
early. To add a binary, add one name to the list and its matching CMake
file under [suites](suites/). CMake, the runner and the timing checker all
read this list. The optional model and Qt Quick targets stay separate.

Choose the smallest binary with the production dependencies your test needs.

| Suite                                                     | What it exercises                                                                         |
| --------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| [simulation_tests](suites/simulation_tests.cmake)         | Entities, sessions, commands, maps, terrain, production, wildlife and architecture checks |
| [combat_balance_tests](suites/combat_balance_tests.cmake) | Combat, formations and battles using the runtime system registry                          |
| [ai_tests](suites/ai_tests.cmake)                         | AI decisions, coordination and battles with computer opponents                            |
| [campaign_tests](suites/campaign_tests.cmake)             | Mission setup, campaign content, waves and victory rules                                  |
| [persistence_tests](suites/persistence_tests.cmake)       | Snapshot contracts, serialization, SQLite saves and campaign progress                     |
| [render_tests](suites/render_tests.cmake)                 | Rendering, creature models, equipment and the software rasterizer                         |
| [app_tests](suites/app_tests.cmake)                       | View models, controls and services that need the client or camera                         |
| [arena_tests](suites/arena_tests.cmake)                   | Scenarios, playback, capture and Arena panels                                             |
| [tools_tests](suites/tools_tests.cmake)                   | The map editor and balance simulator without a renderer                                   |

A separate [Qt QuickTest suite](suites/design_system_qml_tests.cmake)
exercises QML when Qt QuickTest is installed. Its binary is
`design_system_qml_tests` and its CTest name is `design_system_qml`.
The [horse and elephant targets](suites/model_tests.cmake) let you build
one model test in isolation. Their tests also run in `render_tests`.

## Full and pull request profiles

Both profiles run all default GoogleTest binaries unless you select specific
suites. A missing required binary is an error.

The default `full` profile runs every case, the battlefield verifier, the
QML suite when available, and [headless replay checks](../scripts/check-headless-replay.sh)
on a bot skirmish and two maps. The replay checks also resume from
checkpoints and compare the final state with the original match.

The `pr` profile skips expensive cases listed in
[extended_tests.txt](extended_tests.txt). It still records and verifies
a short bot skirmish. It skips the separate battlefield verifier and QML
suite. To reproduce the [pull request run](../.github/workflows/pr.yml)
with an existing build, use the following.

```sh
SOI_TEST_PROFILE=pr SOI_TEST_JOBS=3 SOI_TEST_REPORT_DIR=artifacts/test-reports \
  bash scripts/run-tests.sh build --gtest_brief=1
python3 scripts/check-test-speed.py --build-dir build \
  --report-dir artifacts/test-reports
```

`SOI_TEST_JOBS` controls how many suites can run concurrently. The speed
check expects a fresh JSON report for each suite. To measure a subset,
export the same space-separated `SOI_TEST_SUITES` list for both commands.
The manifest check still lists all default binaries so it can flag patterns
that no longer match a test. Measure the cost before adding a pattern to
the extended list and record why the test needs a longer run. Each line
of [extended_tests.txt](extended_tests.txt) holds one GoogleTest pattern.
The runner and checker share the parser in [test_profile.py](../scripts/test_profile.py).

## Adding a test

Put the source beside similar tests and add it to the relevant
`tests/suites/*.cmake` file. Link the production target. Compiling a
second copy of a production source can let the test pass against different
build settings from the game.

When a fixture covers several behaviours, group its cases in a directory
and give each behaviour its own `*_test.cpp`. For example, the
[commander motor tests](core/commander_motor/) separate steering, obstacles,
actions and jumps. Keep a shared GoogleTest fixture in a header in a named
namespace so every translation unit uses the same fixture type. Put
helpers used by only one file in that file. Compile shared non-inline
helpers once in the same suite.

List each GoogleTest source once in a default suite. The
[module boundary tests](architecture/module_boundary_test.cpp) check
the lists for missing or duplicate entries. When moving a case, keep its
suite and case names so filters and the extended profile still find it.

Some simulation and combat tests round-trip state through a save, so both
binaries link `soi_persistence`. The simulation library itself still has
to build without that dependency. The [module checker](../scripts/check-modules.py)
enforces this boundary. The [suite definitions](CMakeLists.txt) collect
the executables in `soi_test_binaries`.

Give the fixture its own `SessionContext` and bind it with `ScopedSession`.
Keep it independent of test order. Tie signal connections to objects with
the fixture's lifetime. If a fixture owns a world and clears registries in
`TearDown`, call [`TestSupport::quiesce_ai(world)`](support/ai_quiesce.h)
first. A pending AI job can still be reading a nation's troop list after
the test body returns.

Name the case for the behaviour it protects. Use `ASSERT_*` before a
step that requires a valid result, such as dereferencing an entity. Use
`EXPECT_*` for independent observations so one run can report several
failures. Rerun the focused test and then its suite without a filter.
