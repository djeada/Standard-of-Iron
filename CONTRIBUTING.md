# Contributing to Standard of Iron

## Your first contribution

Start with [a short task or a battle challenge](docs/COMMUNITY.md). A report from one playthrough, a clearer mission order or a sketch can go straight into an issue comment. You can use the [free demo](https://store.steampowered.com/app/5345900/Standard_of_Iron_Demo/) without compiling the game.

For a patch, [pick an open starter issue](https://github.com/djeada/Standard-of-Iron/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22good%20first%20issue%22), check the latest comments and leave a note about the part you want to take. If someone has a patch in progress, offer to test it. Link the issue in your pull request and explain how you checked the change. See the [contribution terms](#contributor-license-agreement) before submitting work.

## Finding your way around the code

For a first read, [follow a move order](docs/ARCHITECTURE.md) from a
right-click to a simulation tick. The [client guide](app/README.md)
covers input, drawing and the match lifecycle. The
[simulation guide](game/README.md) covers the command log, systems and
saved state. To change a battlefield, start with the
[map editor](docs/MAP_EDITOR.md) and [mission format](docs/WORLD_AND_MISSIONS.md).

## Development setup

Follow the [build instructions](README.md#building-from-source) for the
compiler and Qt dependencies. The build requires Qt 6. Run commands from
the repository root so the tools can find the content and test fixtures.

```sh
make build-app
```

`make build-app` builds the game and its runtime assets. Use `make build`
for all default targets or `make debug` for a separate debug tree in
`build-debug/`. To limit parallel compilation on a machine with less
memory, try `make build-app BUILD_JOBS=4`.

On Linux, run `./build/bin/standard_of_iron`. On macOS, run
`open build/bin/standard_of_iron.app`. The Linux shortcut `make run`
also runs the [stale save cleanup](scripts/purge-stale-saves.py)
before launching. If you edit a map and want to load an older save for
comparison, run the executable directly.

Use `make editor` to open the map editor and `make arena` to stage a
repeatable [Arena scenario](tools/arena/README.md). On Linux,
`make run-headless` launches the graphical game under Xvfb. To run just
the simulation, build `soi_headless` and try the
[replay check](docs/ARCHITECTURE.md#why-a-replay-can-reproduce-a-battle).

### Diagnosing a missing resource

On Linux, launch the game with resource diagnostics enabled.

```sh
SOI_RESOURCE_DIAGNOSTICS=1 ./build/bin/standard_of_iron
```

For a path beginning with `:/`, the [resource resolver](utils/resource_utils.h)
checks files on disk above the application and working directories before
trying the embedded Qt resources. A local file can therefore hide an
embedded copy. The diagnostic prints every location tried for a failed
lookup. Some callers deliberately probe for optional resources.

## Formatting and linting

The [formatting driver](scripts/format.py) reads tool versions from
[tools/versions.env](tools/versions.env). Run `make format-bootstrap` to
install the Python and Node tools, then `make format-doctor` to check the
versions and identify missing system tools. On Debian and Ubuntu the Qt
formatting and lint tools are in `qt6-declarative-dev-tools`. Set
`QMLFORMAT` or `QMLLINT` to point to a specific binary.

To check the files changed against `origin/main`, run the following.

```sh
make format-check-changed
make lint-changed
```

Set `FORMAT_BASE` to compare against another branch. Use `make format-changed`
to apply formatting to those files, or `make format-staged` for the staged
selection. Review the diff before committing. To check a single document,
run `python3 scripts/format.py --files docs/ARCHITECTURE.md --check`.

**Some Make targets rewrite source files.** The [Makefile](Makefile)
passes `--strip-comments` to `make format` and enables automatic lint fixes,
including Ruff's unsafe fixes. Plain `make lint` also strips comments by
default, which affects `make quality` and `make validate` through their
dependencies. For a full check that leaves source comments in place, use
`make quality LINT_STRIP=`. The equivalent formatting and lint checks in
[CI](.github/workflows/quality.yml) call the driver directly.

```sh
python3 scripts/format.py --all --check --strict
python3 scripts/format.py --all --lint --strict
```

C++ follows [.clang-format](.clang-format) with two-space indentation,
attached braces and an 88-column limit. The project also uses clang-format
for GLSL, qmlformat for QML, Black for Python, shfmt for shell, gersemi for
CMake and Prettier for Markdown, YAML and eligible JSON. The
[map formatter](scripts/canonical_json.py) keeps short records together
in map and campaign map JSON. Run `make format-changed` after hand edits.

### Checking other platforms from Linux

`make portability-lint` runs the [portability checks](scripts/check-portability.py).
The Apple pass uses Clang and libc++ against a configured build. The GLSL
pass checks shaders with glslang. The Windows pass catches incompatible
paths and compiler assumptions. The include pass finds dependencies on
indirect includes, such as code that uses `std::array` without including
`<array>`.

Install `clang`, `libc++-dev` and `glslang-tools` for all passes.
Local checks can skip a missing tool. CI uses `--require-all` for the
passes it selects. `make portability-build` compiles a separate Ninja
build in `build-strict/` with `SOI_STRICT_WARNINGS=ON`.
`make portability` runs both targets.

## Testing

Run `make test` to build and run the [test suites](tests/README.md).
For a documentation change, these checks verify the architecture counts
and the file and function names in the two source guides.

```sh
python3 scripts/check-architecture-doc.py
python3 scripts/check-navigation-guides.py
```

For a gameplay fix, start with a test that reproduces the behaviour. If
it depends on the timing of several systems, include a replay or an Arena
scenario that another contributor can run. When changing a component,
check what should survive saving and loading.

## Opening a pull request

Create a branch for one change. Run the relevant tests and review the diff,
including changes to generated files. For the full local checks, use
`make validate LINT_STRIP=`. The target runs quality checks, builds the
project, runs the test suites and validates content.

In the [pull request](.github/pull_request_template.md), explain what
changed, why it matters and how you verified it. Include a short way to
reproduce a gameplay issue and a screenshot for a visible change when
useful. For third-party material, include the source and licence.

## Continuous integration

The [pull request workflow](.github/workflows/pr.yml) runs quality checks
and a Linux Debug build in parallel. The build exercises all nine GoogleTest
suites using the fast profile, a short replay and graphics and startup
checks. For a failure, start with the job summary. The `diagnostics-*`
artifacts contain logs and test reports.

[Weekly checks](.github/workflows/weekly.yml) cover the Apple portability
pass, sanitizers, coverage and packaging. [Extended validation](.github/workflows/extended-validation.yml)
runs the longer scenarios. The [release workflow](.github/workflows/release.yml)
builds and verifies packages for Linux, macOS and Windows. Use its dry run
to check a candidate without publishing.

## Contributor License Agreement

By submitting a contribution (including code, assets, documentation, shaders, maps, audio, or other content) to Standard of Iron, you agree that:

- Your contribution is your original work, or you have the legal right to submit it
- You grant the project and its maintainers the right to use, modify, distribute, sublicense, and commercially distribute your contribution under the project's license
- Your contribution will be licensed under the same license as the project unless explicitly stated otherwise

This includes distribution through commercial platforms such as Steam or other marketplaces.

## Third-Party Content

Do not submit assets, code, music, fonts, textures, models, or other content unless:

- You created them yourself, or
- They are compatible with the project's license and permit commercial redistribution

If you use third-party resources, clearly document their source and license in your Pull Request.

## Code of Conduct

Please be respectful and constructive in discussions, reviews, and contributions.

Harassment, abusive behavior, or intentionally disruptive conduct will not be tolerated.

## Questions or Issues?

If you have questions or encounter issues:

- Open an issue on GitHub
- Check existing issues and discussions
- Review the README.md for additional information

## License

Standard of Iron is licensed under the MIT License.

By contributing to this project, you agree that your contributions will be licensed under the MIT License unless explicitly stated otherwise.
