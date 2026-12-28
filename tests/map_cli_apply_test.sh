#!/usr/bin/env bash
# Run from the repository root after building map_cli.
set -euo pipefail

cli="${1:-build/bin/map_cli}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
map="$tmp/map.json"
ops="$tmp/ops.json"
"$cli" new "$map" 32 32
cp "$map" "$tmp/original.json"

check_error() {
  printf '%s\n' "$1" > "$ops"
  local status=0
  "$cli" apply "$map" "$ops" --dry-run 2>"$tmp/error" || status=$?
  if [[ $status != 1 ]] || ! grep -Fq "$ops" "$tmp/error" || ! grep -Fq "$2" "$tmp/error"; then
    echo "Expected exit 1 and '$2' for $1, got exit $status:" >&2
    cat "$tmp/error" >&2
    exit 1
  fi
}

edit='{"op":"map","name":"Ford"}'
check_error "$edit" 'wrap the object in [...]'
check_error '[' 'unterminated array'

printf '[%s]\n' "$edit" > "$ops"
output="$("$cli" apply "$map" "$ops" --dry-run)"
grep -Fq '1 operation(s) would apply' <<< "$output"
cmp "$tmp/original.json" "$map"
