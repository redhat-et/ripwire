#!/usr/bin/env bash
# lintselectcheck.sh — L7 gate: --lint-select=/--lint-ignore=PREFIX[,...] and the applicable=/inert_rules=
# per-language disclosure on --lint's own tally (src/lintcatalog.h).
#
#   1) --lint-select=cache- emits ONLY the cache-* family and discloses selected="K of N".
#   2) --lint-ignore='*' (ignore everything) emits findings="0" WITH the filter disclosure — a filtered
#      zero, not a bare "no findings".
#   3) an unresolvable PREFIX refuses (exit 1) and names a near-miss.
#   4) a Go-only fixture makes a C-family-only rule (magic-number) report applicable="0" and the root
#      tallies inert_rules >= 1.
#
#   RIPWIRE_BIN=build/ripwire bash test/lintselectcheck.sh
#   RIPWIRE_BIN=asan/ripwire  bash test/lintselectcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" lintselectcheck   # a binary that cannot run fails every arm: stop before them

CORPUS="$ROOT/test/lintfix"
[ -d "$CORPUS" ] || { echo "no test/lintfix dir — fixture missing"; exit 2; }

# 1) --lint-select=cache- selects only the cache-* family, and only that family.
"$BIN" "$CORPUS" --lint --lint-select=cache- --no-cache >"$TMP/select" 2>/dev/null
python3 - "$TMP/select" <<'PY'
import sys
import xml.etree.ElementTree as ET
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)
root = ET.parse(sys.argv[1]).getroot()
# LT1: a rule that found nothing is named in the ONE <zero_rules ran= inert=> row instead of a count="0" row of its own
zr = root.find("zero_rules")
folded = [] if zr is None else [n for k in ("ran", "inert") for n in (zr.get(k) or "").split(",") if n]
names = [r.get("name") for r in root.findall("rule")] + folded
if names and all(n.startswith("cache-") for n in names):
    ok(f"--lint-select=cache- emits ONLY cache-* rows ({len(names)} of them)")
else:
    no(f"--lint-select=cache- emitted non-cache-* rows: {[n for n in names if not n.startswith('cache-')]}")
sel = root.get("selected")
if sel and sel.endswith(" of 39") and sel.split(" of ")[0] == "8":
    ok(f'root discloses selected="{sel}"')
else:
    no(f'root selected= is "{sel}", expected "8 of 39" (cache- names exactly 8 rules)')
if root.get("select") == "cache-":
    ok('root echoes select="cache-"')
else:
    no(f'root select= is "{root.get("select")}", expected "cache-"')
sys.exit(fail)
PY
[ $? -ne 0 ] && fail=1

# 2) --lint-ignore='*' drops everything: findings="0", but the root still carries the filter disclosure
# (a filtered zero must never look like an unfiltered "no findings").
"$BIN" "$CORPUS" --lint --lint-ignore='*' --no-cache >"$TMP/ignoreall" 2>/dev/null
python3 - "$TMP/ignoreall" <<'PY'
import sys
import xml.etree.ElementTree as ET
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)
root = ET.parse(sys.argv[1]).getroot()
if root.get("findings") == "0":
    ok('--lint-ignore=* emits findings="0"')
else:
    no(f'--lint-ignore=* findings= is "{root.get("findings")}", expected "0"')
if len(root.findall("rule")) == 0:
    ok("--lint-ignore=* emits zero <rule> tally rows")
else:
    no(f"--lint-ignore=* still emitted {len(root.findall('rule'))} <rule> rows")
if root.get("selected") == "0 of 39":
    ok('root discloses selected="0 of 39"')
else:
    no(f'root selected= is "{root.get("selected")}", expected "0 of 39"')
if root.get("ignore") == "*":
    ok('root echoes ignore="*"')
else:
    no(f'root ignore= is "{root.get("ignore")}", expected "*"')
sys.exit(fail)
PY
[ $? -ne 0 ] && fail=1

# 3) an unresolvable PREFIX refuses loudly (exit 1) and names a near-miss ('cach-' -> 'cache-').
err="$( "$BIN" "$CORPUS" --lint --lint-select=cach- --no-cache 2>&1 1>/dev/null )"
rc=$?
if [ "$rc" -ne 0 ]; then ok "--lint-select=cach- (unresolvable) refuses (exit $rc)"; else no "--lint-select=cach- (unresolvable) exited 0"; fi
case "$err" in
    *"did you mean"*"cache-"*) ok "refusal names the near-miss family ('cache-')" ;;
    *) no "refusal did not name a near-miss: $err" ;;
esac

for flag in --lint-select --lint-ignore; do
    for pair in "cachevectorofrawptr:cache-vector-of-raw-ptr" "cache_vector:cache-vector"; do
        err="$( "$BIN" "$CORPUS" --lint "$flag=${pair%%:*}" --no-cache 2>&1 >"$TMP/folded.out" )"; rc=$?
        if [ "$rc" = 1 ] &&
            [ ! -s "$TMP/folded.out" ] &&
            [[ "$err" == *"$flag:"*"did you mean '${pair#*:}'"* ]]; then
            ok "$flag: ${pair%%:*} -> ${pair#*:}"
        else
            no "$flag: ${pair%%:*} failed (rc=$rc): $err"
        fi
    done
done

# a prefix that resolves to nothing AND is nowhere near any real rule name still refuses, with no
# near-miss claimed (an honest 'no plausible suggestion' beats a bad guess).
err2="$( "$BIN" "$CORPUS" --lint --lint-select=zzzzznotarule --no-cache 2>&1 1>/dev/null )"
rc2=$?
if [ "$rc2" -ne 0 ]; then ok "--lint-select=zzzzznotarule refuses (exit $rc2)"; else no "--lint-select=zzzzznotarule exited 0"; fi

# 4) a Go-only fixture makes a C-family-only rule (magic-number) structurally inert: applicable="0",
# and the root tallies inert_rules >= 1.
GOFIX="$TMP/gofix"
mkdir -p "$GOFIX"
cat >"$GOFIX/a.go" <<'EOF'
package main

func f(a, b int) int {
	x := a
	y := 12345
	return x + y + b
}
EOF
"$BIN" "$GOFIX" --lint --no-cache >"$TMP/goonly" 2>/dev/null
python3 - "$TMP/goonly" <<'PY'
import sys
import xml.etree.ElementTree as ET
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)
root = ET.parse(sys.argv[1]).getroot()
# LT1: a zero-count rule is named in <zero_rules>: inert= is what a row's applicable="0" said, ran= a measured zero
zr = root.find("zero_rules")
inert_names = [] if zr is None else [n for n in (zr.get("inert") or "").split(",") if n]
ran_names = [] if zr is None else [n for n in (zr.get("ran") or "").split(",") if n]
magic = next((r for r in root.findall("rule") if r.get("name") == "magic-number"), None)
if magic is None and "magic-number" in inert_names:
    ok('a Go-only corpus names magic-number in zero_rules inert= (its applicable="0" reading)')
elif magic is None:
    no("magic-number is neither a rule row nor named in zero_rules inert=")
else:
    no(f'magic-number printed a rule row (count={magic.get("count")}) on a Go-only corpus, expected it folded as inert')
inert = root.get("inert_rules")
if inert and int(inert) >= 1:
    ok(f'root tallies inert_rules="{inert}" (>= 1) on a Go-only corpus')
else:
    no(f'root inert_rules= is "{inert}", expected >= 1 on a Go-only corpus')
# a rule that DOES apply to Go (goto) must NOT carry applicable="0" — the disclosure is per-language,
# not "everything is inert because the corpus is small".
goto = next((r for r in root.findall("rule") if r.get("name") == "goto"), None)
if ( goto is not None and goto.get("applicable") is None ) or ( goto is None and "goto" in ran_names and "goto" not in inert_names ):
    ok('goto (Go IS one of its languages) is not inert on the same Go-only corpus (a row without applicable="0", or zero_rules ran=)')
else:
    no(f'goto is inert or missing: row applicable={goto.get("applicable") if goto is not None else None}, ran={ran_names}, inert={inert_names}')
sys.exit(fail)
PY
[ $? -ne 0 ] && fail=1

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
