#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

# EDIT: RUN the test runner that mayhem/build.sh produced, then map its output to counts.
#   ctest:        (cd build-tests && ctest) ; parse "<P> tests passed, <F> failed out of <T>"
#   gtest binary: ./build-tests/<prog> ; parse "[==========] N ... ran." / "[  PASSED  ] P" / "[ SKIPPED ] S"
#   make/minunit: ./out/<runner> ; parse its pass/fail/total
# Do NOT compile here — if the runner is absent, fail (build.sh should have produced it).

# Upstream's whole meson test suite (build.sh built every test target with normal flags
# and shared libraries under build/tests): the history and its storage backends (XML,
# encrypted, SQLite, migrations, storage failures, ordering), the clipboard content and
# clipboard suites, the daemon, client, settings, UI and tooling suites. meson runs each
# with its own env, args and timeout on the private dbus-daemon the test env starts.
#
# Excluded, one by one:
#  * test-ui-daemon-presence: its /header cases build GTK windows with no display guard
#    and the binary dies with SIGSEGV when there is no private Xvfb (the image ships none;
#    every display case in the other UI suites skips itself through TAP instead).
# Not registered by this configuration (meson.build conditions): the gnome-shell node
# suites (no node), clipboard-meta and extension-locale (-Dgnome-shell=false, libmutter),
# gir-finish-funcs (-Dintrospection=false); gi-constants is registered and skips (77).
EXCLUDE="test-ui-daemon-presence"
BUILD="$SRC/build/tests"
if [ ! -f "$BUILD/build.ninja" ]; then
  echo "missing $BUILD (run mayhem/build.sh first)" >&2
  emit_ctrf "meson-glib-tap" 0 1; exit 1
fi
mapfile -t tests < <(meson test -C "$BUILD" --list --no-rebuild 2>/dev/null \
  | sed 's/^.* - //' | grep -v -x -F -f <(tr ' ' '\n' <<<"$EXCLUDE" | sed 's/^/GPaste:/'))
if [ "${#tests[@]}" -lt 40 ]; then
  echo "only ${#tests[@]} meson tests listed (expected >= 40)" >&2
  emit_ctrf "meson-glib-tap" 0 1; exit 1
fi
rm -f "$BUILD/meson-logs/testlog.json"
meson test -C "$BUILD" --no-rebuild --num-processes "$MAYHEM_JOBS" --print-errorlogs "${tests[@]}" \
  >"$BUILD/meson-test.out" 2>&1
tail -60 "$BUILD/meson-test.out"

# Count from meson's per-test log. A GLib test binary built in the tree must print a TAP
# plan and run every case it plans: each `ok` is a pass, `ok ... # SKIP` a skip, `not ok`
# a failure, and a binary that dies, exits non-zero with no `not ok`, or runs fewer cases
# than planned is a failure on top. A script test (python) counts once by its result.
read -r passed failed skipped < <(python3 -I - "$BUILD" <<'PY'
import json, os, re, sys
build = os.path.realpath(sys.argv[1])
# Compile-time checks of the installed headers: a plain main () with no GLib test
# cases, counted by its exit status like a script.
NO_TAP = {"c-headers", "cxx-headers"}
p = f = s = 0
seen = 0
for line in open(os.path.join(build, "meson-logs", "testlog.json")):
    t = json.loads(line)
    seen += 1
    name, res, out = t["name"], t["result"], t.get("stdout") or ""
    cmd0 = os.path.realpath(t["command"][0]) if t.get("command") else ""
    native = cmd0.startswith(build + os.sep)
    # A case line can follow a subprocess's output with no newline between them
    # (test-client-reexec prints the client's, `valueok 36 ...`), so cases are matched anywhere on a
    # line and counted once per case number.
    cases = {int(n) for n in re.findall(r"ok (\d+)(?= |$)", out, re.M)}
    nok = len(set(re.findall(r"not ok (\d+)(?= |$)", out, re.M)))
    sk = len(set(re.findall(r"(?<!not )ok (\d+) [^\n]*# SKIP", out)))
    ok = len(cases) - nok
    plans = re.findall(r"^1\.\.(\d+)", out, re.M)
    if native and name.split(":")[-1] not in NO_TAP:
        plan = int(plans[-1]) if plans else 0
        p += ok - sk; s += sk; f += nok
        extra = 0
        if plan == 0:
            extra = 1; why = "no TAP plan"
        elif ok + nok < plan:
            extra = plan - ok - nok; why = f"ran {ok + nok} of {plan} cases"
        elif res not in ("OK", "SKIP") and nok == 0:
            extra = 1; why = f"result {res}"
        if extra:
            f += extra
            print(f"{name}: {why}", file=sys.stderr)
        print(f"{name}: {res} plan={plan} ok={ok} (skip={sk}) not-ok={nok}", file=sys.stderr)
    else:
        if res == "OK": p += 1
        elif res == "SKIP": s += 1
        else: f += 1; print(f"{name}: {res}", file=sys.stderr)
        print(f"{name}: {res} (script)", file=sys.stderr)
print(p, f, s)
PY
)
[ -n "${passed:-}" ] || { passed=0; failed=1; skipped=0; echo "no meson test log" >&2; }

emit_ctrf "meson-glib-tap" "$passed" "$failed" "$skipped"
