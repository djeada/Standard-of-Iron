#!/usr/bin/env bash
# Runs the project's C++ test binaries.
#
# Both profiles build and run every binary listed in tests/suites.txt.
# The profiles differ only in which individual tests they execute:
#
#   full  everything. Extended validation and release verification use this,
#         plus the acceptance binaries that are not GoogleTest suites (the
#         gameplay verifier, the QML suite and the headless replay round trip).
#         The weekly sanitizer and coverage lanes use pr: under instrumentation
#         the full profile does not fit their two-hour budget.
#   pr    everything except the tests named in tests/extended_tests.txt: the
#         headless battles and the sweeps over every shipped asset. Those spend
#         seconds each and had grown to over ninety minutes, which is longer
#         than a pull-request lane is allowed to take. Every test binary is
#         still built and still run.
#
# Set SOI_TEST_REPORT_DIR to collect GoogleTest JSON reports, one per suite;
# scripts/check-test-speed.py reads them to keep the fast profile fast.
#
# Set SOI_TEST_JOBS=N (N > 1) to run the suites N at a time. Each suite is its
# own process with its own report, so nothing is shared between them; the
# acceptance binaries and the short replay run as one more concurrent task, so
# they still run exactly once. The default, 1, is the plain sequential run.
#
# usage: scripts/run-tests.sh [build-dir] [extra gtest args...]

set -uo pipefail

build_dir=${1:-build}
if [ $# -gt 0 ]; then
  shift
fi
bin_dir="${build_dir}/bin"
repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)

# tests/suites.txt lists the default binaries in scheduling order.
profile_tool="${repo_root}/scripts/test_profile.py"
python=${PYTHON:-python3}
selected_suites=${SOI_TEST_SUITES:-}
if [ -n "${selected_suites}" ] && [ "${SOI_REPLAY_ONLY:-0}" = "1" ]; then
  echo "error: SOI_REPLAY_ONLY cannot be combined with SOI_TEST_SUITES" >&2
  exit 2
fi
suite_names=$("${python}" "${profile_tool}") || exit 2
read -r -a suites <<<"${suite_names}"

gtest_filter=()
profile=${SOI_TEST_PROFILE:-full}
case "${profile}" in
  full)
    run_extended=1
    ;;
  pr)
    run_extended=0
    filter=$("${python}" "${profile_tool}" --pr-filter) || exit 2
    gtest_filter=("${filter}")
    ;;
  *)
    echo "error: unknown SOI_TEST_PROFILE '${profile}' (expected 'pr' or 'full')" >&2
    exit 2
    ;;
esac

export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen}

report_dir=${SOI_TEST_REPORT_DIR:-}
if [ -n "${report_dir}" ]; then
  mkdir -p -- "${report_dir}" || exit 1
fi

resolve() {
  if [ -x "${bin_dir}/$1" ]; then
    echo "${bin_dir}/$1"
  elif [ -x "${bin_dir}/$1.exe" ]; then
    echo "${bin_dir}/$1.exe"
  fi
}

# Concurrent mode: this process becomes a coordinator that starts one copy of
# itself per suite (SOI_TEST_SUITES narrows each copy to its suite, which also
# keeps the acceptance block below out of it) and, when nothing narrowed the
# run, one copy for the acceptance binaries and the short replay
# (SOI_REPLAY_ONLY runs those and no suite). The heaviest suites start first so
# the run ends when the longest one does rather than a long one after the rest.
test_jobs=${SOI_TEST_JOBS:-1}
case "${test_jobs}" in
  '' | *[!0-9]* | 0*)
    echo "error: SOI_TEST_JOBS must be a positive integer, got '${test_jobs}'" >&2
    exit 2
    ;;
esac
if [ "${test_jobs}" -gt 1 ] && [ "${SOI_REPLAY_ONLY:-0}" != "1" ] &&
  [ -z "${SOI_TEST_CHILD:-}" ] && [ "${#suites[@]}" -gt 0 ] &&
  { [ -z "${selected_suites}" ] || [ "${SOI_RUN_ACCEPTANCE:-0}" != "1" ]; }; then
  extra_args=""
  if [ $# -gt 0 ]; then
    extra_args=$(printf ' %q' "$@")
  fi
  parallel_tasks=()
  if [ -z "${selected_suites}" ]; then
    parallel_tasks+=("acceptance and replay::SOI_TEST_CHILD=1 SOI_REPLAY_ONLY=1 bash $(printf '%q' "${BASH_SOURCE[0]}") $(printf '%q' "${build_dir}")${extra_args}")
  fi
  for suite in "${suites[@]}"; do
    parallel_tasks+=("${suite}::SOI_TEST_CHILD=1 SOI_RUN_ACCEPTANCE=0 SOI_TEST_SUITES=${suite} bash $(printf '%q' "${BASH_SOURCE[0]}") $(printf '%q' "${build_dir}")${extra_args}")
  done
  exec bash "${repo_root}/scripts/run-parallel.sh" --jobs "${test_jobs}" \
    --title "Test suites (${profile})" -- "${parallel_tasks[@]}"
fi

if [ "${SOI_REPLAY_ONLY:-0}" = "1" ]; then
  suites=()
fi

status=0
failed=()

for suite in "${suites[@]+"${suites[@]}"}"; do
  binary=$(resolve "${suite}")
  if [ -z "${binary}" ]; then
    echo "error: ${bin_dir}/${suite} not built." >&2
    status=1
    failed+=("${suite} (not built)")
    continue
  fi

  report=()
  if [ -n "${report_dir}" ]; then
    # Only a report produced by this invocation can satisfy the reporting
    # contract. Preserve the previous file if the new process exits early.
    if ! pending=$(mktemp "${report_dir}/.${suite}.XXXXXX"); then
      status=1
      failed+=("${suite} (report setup)")
      continue
    fi
    report=("--gtest_output=json:${pending}")
  fi

  echo "--- ${suite} (${profile}) ---"
  # The profile filter goes first so an explicit --gtest_filter in "$@" -- the
  # way a developer narrows a run by hand -- still wins.
  if ! "${binary}" "${gtest_filter[@]+"${gtest_filter[@]}"}" \
    "${report[@]+"${report[@]}"}" "$@"; then
    status=1
    failed+=("${suite}")
  fi
  if [ -n "${report_dir}" ]; then
    if [ ! -s "${pending}" ] || ! mv -f -- "${pending}" "${report_dir}/${suite}.json"; then
      echo "error: ${suite} did not produce a new JSON report in ${report_dir}" >&2
      rm -f -- "${pending}"
      status=1
      failed+=("${suite} (report)")
    fi
  fi
done

# The acceptance and presentation binaries below are not GoogleTest suites, so
# there is nothing in them for a test-level filter to subtract. They are whole
# scenarios measured in minutes and belong to the full profile only. A run that
# narrowed the suites skips them, so that splitting the suites across jobs runs
# them once rather than once per job; SOI_RUN_ACCEPTANCE=1 is how exactly one of
# those jobs asks for them anyway.
run_acceptance=0
if [ "${run_extended}" -eq 1 ]; then
  if [ -z "${selected_suites}" ] || [ "${SOI_RUN_ACCEPTANCE:-0}" = "1" ]; then
    run_acceptance=1
  fi
fi
if [ "${run_acceptance}" -eq 1 ]; then
  verifier=$(resolve battlefield_gameplay_verifier)
  if [ -n "${verifier}" ]; then
    echo "--- battlefield_gameplay_verifier ---"
    if ! "${verifier}" --all --seconds "${SOI_VERIFIER_SECONDS:-15}" \
      --determinism-runs 2; then
      status=1
      failed+=("battlefield_gameplay_verifier")
    fi
  else
    echo "error: ${bin_dir}/battlefield_gameplay_verifier not built." >&2
    status=1
    failed+=("battlefield_gameplay_verifier (not built)")
  fi

  qml_binary=$(resolve design_system_qml_tests)
  if [ -n "${qml_binary}" ]; then
    echo "--- design_system_qml_tests ---"
    if ! "${qml_binary}" -input tests/ui/qml; then
      status=1
      failed+=("design_system_qml_tests")
    fi
  else
    echo "--- design_system_qml_tests skipped (Qt QuickTest not available) ---"
  fi

  headless=$(resolve soi_headless)
  if [ -n "${headless}" ]; then
    echo "--- headless_replay_round_trip ---"
    if ! SOI_HEADLESS="${headless}" bash scripts/check-headless-replay.sh; then
      status=1
      failed+=("headless_replay_round_trip")
    fi
    echo "--- headless_replay_map_checkpoint ---"
    if ! SOI_HEADLESS="${headless}" bash scripts/check-headless-replay.sh \
      assets/maps/map_forest.json 120 7; then
      status=1
      failed+=("headless_replay_map_checkpoint")
    fi
    echo "--- headless_replay_wall_checkpoint ---"
    if ! SOI_HEADLESS="${headless}" bash scripts/check-headless-replay.sh \
      assets/maps/map_sepulcher_bridge.json 20 7; then
      status=1
      failed+=("headless_replay_wall_checkpoint")
    fi
  else
    echo "error: ${bin_dir}/soi_headless not built." >&2
    status=1
    failed+=("headless_replay_round_trip (not built)")
  fi
fi

# The fast profile still proves one behavioural invariant end to end: a short
# recorded bot skirmish replays to the same subsystem digests. The full
# profile runs the skirmish through elimination.
if [ "${run_extended}" -eq 0 ] && [ -z "${selected_suites}" ]; then
  headless=$(resolve soi_headless)
  if [ -n "${headless}" ]; then
    echo "--- headless_replay_round_trip (short) ---"
    if ! SOI_HEADLESS="${headless}" bash scripts/check-headless-replay.sh \
      bot_skirmish "${SOI_PR_REPLAY_SECONDS:-8}" 7; then
      status=1
      failed+=("headless_replay_round_trip")
    fi
  else
    echo "error: ${bin_dir}/soi_headless not built." >&2
    status=1
    failed+=("headless_replay_round_trip (not built)")
  fi
fi

if [ ${status} -ne 0 ]; then
  echo ""
  echo "failing suites: ${failed[*]}" >&2
fi

exit ${status}
