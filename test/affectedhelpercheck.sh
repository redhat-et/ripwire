#!/usr/bin/env bash
# affectedhelpercheck.sh — E9 (r1204 sweep C): a changed HELPER inside a test tree seeds the --affected walk.
#
# THE DEFECT. isTestPath reads every file under test/ or tests/ as a test. For a language whose toolchain finds tests
# by FILE NAME that is wrong for the helpers those trees hold: `go test` compiles only *_test.go, so kubernetes'
# test/e2e/framework/cgroups/cgroups.go is plain package code with its own cgroups_test.go beside it. --affected put
# the changed helper in seed_test_files (listed, never walked), so on sha 6bfa7f0074's parent it answered
# seed_test_files="7" reached="0" and never named cgroups_test.go.
#
# THE CONTRACT (post-fix):
#   G  Go: --affected=test/helper/h.go lists h_test.go (its partner, and the direct caller) and the other package's
#      e2e test that calls it; seed_test_helpers="1"; the helper itself is still listed (seed_kind="test").
#   P  Python: --affected=tests/helpers/util.py (not test*.py) lists tests/helpers/test_util.py and tests/test_flow.py.
#   J  Java: src/test/java/.../Fixtures.java is a helper (listed + walked); FixturesTest.java is reached.
#   S  JS: web/tests/helpers.js (not a jest name) is a helper: seed_test_helpers="1".
#   N  negatives — the classification never fires on: a test by its language's own name (h_test.go, test_util.py,
#      FixturesTest.java, jest's bare test.js / spec.ts); a C++ file under test/ (C++ has no name convention: the tree IS the convention); a JS file
#      under __tests__/ (jest's directory half); a plain source file. None carries seed_test_helpers=, and the legend
#      clause is absent with it.
#   L  the legend defines seed_test_helpers= exactly when the root carries it.
#   D  determinism (two runs byte-identical) and well-formedness (xmllint, when present).
#   B  with BASE_BIN set (a pre-change binary): every negative-arm answer is byte-identical to BASE_BIN's.
#
# RED-FIRST: on 89c597dd4 (installed 9407cf4fc) arms G, P, J and L(present) fail — the helper is listed, nothing is
# walked (reached="0") and no seed_test_helpers= exists; N, D and B pass on both binaries (they pin that nothing else moved).
#
# Usage:  bash test/affectedhelpercheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire BASE_BIN=/path/old/ripwire bash test/affectedhelpercheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" affectedhelpercheck   # a binary that cannot run fails every arm: stop before them
echo "affectedhelpercheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
R="$TMP/repo"
mkdir -p "$R/test/helper" "$R/test/e2e" "$R/pkg" "$R/tests/helpers" "$R/src/test/java/com/acme" "$R/cpp/test" "$R/web/__tests__" "$R/web/tests"

# Go: a helper package under test/, its own unit test, and an e2e test in another package that calls it
printf 'package helper\n\nfunc CgroupPath(name string) string {\n\treturn "/sys/fs/cgroup/" + name\n}\n'                         > "$R/test/helper/h.go"
printf 'package helper\n\nimport "testing"\n\nfunc TestCgroupPath(t *testing.T) {\n\tif CgroupPath("a") == "" {\n\t\tt.Fatal("empty")\n\t}\n}\n' > "$R/test/helper/h_test.go"
printf 'package e2e\n\nimport (\n\t"testing"\n\t"example.com/m/test/helper"\n)\n\nfunc TestPodCgroup(t *testing.T) {\n\t_ = helper.CgroupPath("pod")\n}\n' > "$R/test/e2e/pod_test.go"
printf 'package pkg\n\nfunc Leaf() int {\n\treturn 1\n}\n'                                                                    > "$R/pkg/leaf.go"
printf 'package pkg\n\nimport "testing"\n\nfunc TestLeaf(t *testing.T) {\n\t_ = Leaf()\n}\n'                                   > "$R/pkg/leaf_test.go"

# Python: a helper module under tests/ (not test*.py), its unit test, and a flow test in another directory
printf 'def make_widget_fixture(n):\n    return [n] * 3\n'                                                                      > "$R/tests/helpers/util.py"
printf 'from tests.helpers.util import make_widget_fixture\n\ndef test_make_widget_fixture():\n    assert make_widget_fixture(1)\n' > "$R/tests/helpers/test_util.py"
printf 'from tests.helpers.util import make_widget_fixture\n\ndef test_flow():\n    assert len(make_widget_fixture(2)) == 3\n'   > "$R/tests/test_flow.py"

# Java: Surefire's names — Fixtures.java is a helper, FixturesTest.java a test
printf 'package com.acme;\n\npublic class Fixtures {\n    public static int sampleOrderCount() { return 7; }\n}\n'             > "$R/src/test/java/com/acme/Fixtures.java"
printf 'package com.acme;\n\npublic class FixturesTest {\n    public void testCount() { Fixtures.sampleOrderCount(); }\n}\n'       > "$R/src/test/java/com/acme/FixturesTest.java"

# JS/TS under tests/: jest's bare-name half (?(*.)+(spec|test).[tj]s?(x)) — test.js / spec.ts ARE tests; helpers.js is not
printf 'export function seedUser() { return { id: 1 }; }\n'                                                                > "$R/web/tests/helpers.js"
printf 'import { seedUser } from "./helpers";\ntest("user", () => { seedUser(); });\n'                                    > "$R/web/tests/test.js"
printf 'import { seedUser } from "./helpers";\ndescribe("spec", () => { it("seeds", () => { seedUser(); }); });\n'      > "$R/web/tests/spec.ts"

# C++: no naming convention — every file under test/ stays a test
printf 'int support_value() { return 3; }\n'                                                                                  > "$R/cpp/test/support.cpp"
printf 'int support_value();\nvoid run_support() { support_value(); }\n'                                                      > "$R/cpp/test/runner.cpp"

# JS: jest's __tests__/ directory half — a file there stays a test
printf 'export function buildMockStore() { return {}; }\n'                                                                    > "$R/web/__tests__/mockstore.js"
printf 'import { buildMockStore } from "./mockstore";\ntest("store", () => { buildMockStore(); });\n'                         > "$R/web/__tests__/store.test.js"

run(){ perl -e 'alarm 30; exec @ARGV' "$1" "$R" "--affected=$2" --legend=compact --no-cache 2>/dev/null; }
body(){ printf '%s' "$1" | perl -pe 's/<!--.*?-->//gs'; }
root(){ body "$1" | grep -oE '<affected [^>]*>' | head -1; }
attr(){ root "$2" | grep -oE " $1=\"[^\"]*\"" | head -1 | sed 's/.*="//; s/"$//'; }
# every listed test path, <test p=> rows and <g p=/pf=> rows (a pf= list is checked by substring below)
lists(){ body "$1" | grep -qE "(<test p=\"$2\"|<g [^>]*p=\"[^\"]*$2)" || body "$1" | grep -oE 'pf="[^"]*"' | grep -q "$( basename "$2" )"; }

# ── G: Go ───────────────────────────────────────────────────────────────────────────────────────────────
G="$( run "$BIN" test/helper/h.go )"
[ "$( attr seed_test_helpers "$G" )" = "1" ] && ok "G seed_test_helpers=\"1\" on --affected=test/helper/h.go" \
    || no "G seed_test_helpers=\"$( attr seed_test_helpers "$G" )\" (want 1): $( root "$G" )"
lists "$G" "test/helper/h_test.go" && ok "G lists test/helper/h_test.go (the helper's own unit test)" \
    || no "G h_test.go not listed: $( body "$G" | head -c 600 )"
lists "$G" "test/e2e/pod_test.go" && ok "G lists test/e2e/pod_test.go (another package's caller)" \
    || no "G pod_test.go not listed: $( body "$G" | head -c 600 )"
lists "$G" "test/helper/h.go" && ok "G the changed helper itself is still listed" \
    || no "G the helper itself vanished from the rows"
[ "$( attr reached "$G" )" != "0" ] && ok "G reached=\"$( attr reached "$G" )\" (the helper was walked)" \
    || no "G reached=\"0\": the helper was not walked"

# ── P: Python ───────────────────────────────────────────────────────────────────────────────────────────
P="$( run "$BIN" tests/helpers/util.py )"
[ "$( attr seed_test_helpers "$P" )" = "1" ] && ok "P seed_test_helpers=\"1\" on --affected=tests/helpers/util.py" \
    || no "P seed_test_helpers=\"$( attr seed_test_helpers "$P" )\" (want 1): $( root "$P" )"
lists "$P" "tests/helpers/test_util.py" && ok "P lists tests/helpers/test_util.py" \
    || no "P test_util.py not listed: $( body "$P" | head -c 600 )"
lists "$P" "tests/test_flow.py" && ok "P lists tests/test_flow.py" \
    || no "P test_flow.py not listed: $( body "$P" | head -c 600 )"

# ── J: Java ─────────────────────────────────────────────────────────────────────────────────────────────
J="$( run "$BIN" src/test/java/com/acme/Fixtures.java )"
[ "$( attr seed_test_helpers "$J" )" = "1" ] && ok "J seed_test_helpers=\"1\" on Fixtures.java" \
    || no "J seed_test_helpers=\"$( attr seed_test_helpers "$J" )\" (want 1): $( root "$J" )"
lists "$J" "src/test/java/com/acme/FixturesTest.java" && ok "J lists FixturesTest.java" \
    || no "J FixturesTest.java not listed: $( body "$J" | head -c 600 )"

# ── S: JS helper under tests/ — helpers.js seeds the walk ───────────────────────────────────────────────
S="$( run "$BIN" web/tests/helpers.js )"
[ "$( attr seed_test_helpers "$S" )" = "1" ] && ok "S seed_test_helpers=\"1\" on --affected=web/tests/helpers.js" \
    || no "S seed_test_helpers=\"$( attr seed_test_helpers "$S" )\" (want 1): $( root "$S" )"

# ── L: the legend clause rides with the attribute ──────────────────────────────────────────────────────
printf '%s' "$G" | grep -q 'seed_test_helpers=N' && ok "L the legend defines seed_test_helpers= when the root carries it" \
    || no "L seed_test_helpers= on the root, undefined in the legend"

# ── N: negatives — none carries the attribute or its clause ─────────────────────────────────────────────
for spec in test/helper/h_test.go tests/helpers/test_util.py src/test/java/com/acme/FixturesTest.java cpp/test/support.cpp \
            web/__tests__/mockstore.js web/tests/test.js web/tests/spec.ts pkg/leaf.go; do
    A="$( run "$BIN" "$spec" )"
    if [ -z "$( root "$A" )" ]; then no "N $spec: no <affected> root"; continue; fi
    if printf '%s' "$A" | grep -q 'seed_test_helpers'; then no "N $spec carries seed_test_helpers: $( root "$A" )"
    else ok "N $spec: no seed_test_helpers= (seed_test_files=\"$( attr seed_test_files "$A" )\" reached=\"$( attr reached "$A" )\")"; fi
done

# ── D: determinism + well-formedness ───────────────────────────────────────────────────────────────────
[ "$G" = "$( run "$BIN" test/helper/h.go )" ] && ok "D two runs byte-identical" \
    || no "D two runs differ"
if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$G" | xmllint --noout - 2>/dev/null && ok "D xmllint well-formed" \
        || no "D xmllint rejects the answer"
fi

# ── B: negative arms byte-identical to a pre-change binary (optional) ───────────────────────────────────
if [ -n "${BASE_BIN:-}" ] && [ -x "$BASE_BIN" ]; then
    for spec in test/helper/h_test.go tests/helpers/test_util.py cpp/test/support.cpp web/__tests__/mockstore.js web/tests/test.js \
                web/tests/spec.ts pkg/leaf.go; do
        [ "$( run "$BIN" "$spec" )" = "$( run "$BASE_BIN" "$spec" )" ] && ok "B $spec ≡ BASE_BIN" \
            || no "B $spec differs from BASE_BIN"
    done
else
    echo "  SKIP  B (set BASE_BIN to a pre-change binary)"
fi

[ "$fail" = 0 ] && echo "affectedhelpercheck: PASS" || echo "affectedhelpercheck: FAIL"
exit "$fail"
