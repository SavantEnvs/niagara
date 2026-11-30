#!/usr/bin/env bash
#
# mayhem/test.sh — run niagara's known-answer loader self-test (built by mayhem/build.sh with normal
# flags; upstream ships no tests). mayhem/selftest.cpp loads fixed glTF/OBJ/DDS inputs and a scene
# cache round trip and compares counts, decoded pixels and output checksums with recorded values.
# Emits a CTRF report; exit 0 iff every check passed.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

EXPECTED=12   # checks in mayhem/selftest.cpp
BIN="$SRC/mayhem/out/niagara_selftest"
if [ ! -x "$BIN" ]; then
  echo "test.sh: $BIN missing — mayhem/build.sh did not build it" >&2
  emit_ctrf niagara-selftest 0 "$EXPECTED"
  exit 1
fi

scratch="$(mktemp -d "${TMPDIR:-/tmp}/niagara-selftest.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
out="$("$BIN" "$SRC" "$scratch" 2>&1)"; rc=$?
printf '%s\n' "$out"

passed=$(grep -c '^PASS ' <<<"$out" || true)
failed=$(grep -c '^FAIL ' <<<"$out" || true)
summary=$(grep -E '^SELFTEST passed=[0-9]+ failed=[0-9]+$' <<<"$out" | tail -1)
# A run that printed fewer checks than the suite has (crashed, exited early, did nothing) fails the
# missing ones; a missing/disagreeing summary line or exit status counts as one more failure.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
if [ -z "$summary" ] || [ "$summary" != "SELFTEST passed=$passed failed=$(grep -c '^FAIL ' <<<"$out" || true)" ] \
   || { [ "$rc" -ne 0 ] && [ "$failed" -eq 0 ]; }; then
  echo "test.sh: self-test summary/exit status inconsistent (rc=$rc, summary='$summary')" >&2
  [ "$failed" -gt 0 ] || failed=1
fi
emit_ctrf niagara-selftest "$passed" "$failed"
