#!/usr/bin/env bash
#
# mayhem/test.sh — RUNS the known-answer suite (mayhem/oracle_test.cpp, built by build.sh) and maps
# its PASS/FAIL lines to CTRF. Upstream's own suite (test/) needs a node server + npm `ws`, which an
# offline image does not have, so this suite scripts the server side in-process.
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

EXPECTED=10   # number of cases in oracle_test.cpp
RUNNER=build/test/oracle_test
[ -x "$RUNNER" ] || { echo "missing $RUNNER: mayhem/build.sh did not build it" >&2; exit 1; }

out=$("$RUNNER" 2>/dev/null)
rc=$?
echo "$out"
passed=$(printf '%s\n' "$out" | grep -c '^PASS ')
failed=$(printf '%s\n' "$out" | grep -c '^FAIL ')
# A runner that exits early, crashes or prints fewer cases than expected counts the missing ones as failed.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
[ "$rc" -ne 0 ] && [ "$failed" -eq 0 ] && failed=1
emit_ctrf "easywsclient-known-answer" "$passed" "$failed" 0
