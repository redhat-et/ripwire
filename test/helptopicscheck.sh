#!/usr/bin/env bash
# helptopicscheck.sh — the task help pages (`ripwire --help=TOPIC`, src/helptopics.h) are short and every command they print runs.
#
# The pages are what the lean skill descriptions point to (lane WORKFLOW-TEXT-DIET, 2026-12-06), so a command on them that
# fails, or a page that grows into a manual, costs every agent that follows the pointer. Arms:
#   (L) bare `ripwire --help` lists every topic first, one line each, and `--help=workflow`; the list is read from it and
#       counted (PREMISE: zero topics FAILS).
#   (C) each concise page is at most 15 lines and 1,200 B, and says when to use it, what to run, then what, and when to stop.
#   (R) every command printed on the topic list and on every page, concise and --legend=full, runs on a fixture repo from its
#       root: exit 0 (or the exit its flag documents as an answer: 2 for --quality-delta, 4 or 6 for --test-gate) with
#       non-empty stdout. NAME is the one placeholder, filled with the fixture's `helper`. PREMISE: the commands run are
#       counted, zero FAILS.
#   (S) `ripwire --help TOPIC` (the space form) prints the same bytes as --help=TOPIC, at both levels.
#   (W) `ripwire --help=workflow` prints hooks/ripwire-workflow.md byte for byte.
#
#   test/helptopicscheck.sh [PATH_TO_RIPWIRE]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "helptopicscheck: no ripwire binary at $BIN — build first"; exit 2; }
fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

# The fixture: a committed module and its test, then a working-tree change to `helper` (so the diff verbs have a diff).
FX="$TMP/fx"; mkdir -p "$FX/src" "$FX/tests"
cat >"$FX/src/app.py" <<'SRC'
def helper(x):
    return x + 1

def caller_one():
    return helper(1)

def unused_one():
    return 3
SRC
cat >"$FX/tests/test_app.py" <<'SRC'
from src.app import caller_one

def test_caller_one():
    assert caller_one() == 2
SRC
git -C "$FX" init -q && git -C "$FX" add -A && git -C "$FX" -c user.name=t -c user.email=t@t commit -qm init \
    || { echo "helptopicscheck: fixture repo"; exit 2; }
printf 'def helper(x, y=0):\n    return x + y + 1\n\ndef caller_one():\n    return helper(1)\n\ndef unused_one():\n    return 3\n' >"$FX/src/app.py"

echo "(L) bare --help lists the topics first"
"$BIN" --help >"$TMP/bare" 2>/dev/null
topics="$( sed -n '1,/^$/p' "$TMP/bare" | sed -n 's/^  ripwire --help=\([a-z-]*\) .*/\1/p' | grep -v '^workflow$' )"
ntopics="$( printf '%s\n' "$topics" | grep -c . )"
[ "$ntopics" -gt 0 ] && ok "(L) $ntopics topics listed before the catalog, plus workflow" || no "(L) premise: no topic listed by bare --help"
sed -n '1,/^$/p' "$TMP/bare" | grep -q '^  ripwire --help=workflow ' && ok "(L) the list names --help=workflow" || no "(L) --help=workflow is not listed"

echo "(C) concise pages: at most 15 lines and 1,200 B, each with Use/Run/Then/Stop"
for t in $topics; do
    "$BIN" --help="$t" >"$TMP/c.$t" 2>&1; rc=$?
    "$BIN" --help="$t" --legend=full >"$TMP/f.$t" 2>&1; rcf=$?
    lines="$( wc -l <"$TMP/c.$t" | tr -d ' ' )"; bytes="$( wc -c <"$TMP/c.$t" | tr -d ' ' )"; fbytes="$( wc -c <"$TMP/f.$t" | tr -d ' ' )"
    [ "$rc" = 0 ] && [ "$rcf" = 0 ] || no "(C) $t: exit $rc concise / $rcf full"
    if [ "$lines" -le 15 ] && [ "$bytes" -le 1200 ]; then ok "(C) $t: $lines lines, $bytes B concise; $fbytes B full"
    else no "(C) $t: $lines lines, $bytes B (want <= 15 lines, <= 1,200 B)"; fi
    for w in '^Use ' '^Run' '^Then: ' '^Stop: '; do
        grep -q "$w" "$TMP/c.$t" || no "(C) $t: no line matching $w"
    done
done

echo "(R) every printed command runs on the fixture"
{ sed -n '1,/^$/p' "$TMP/bare"; for t in $topics; do cat "$TMP/c.$t" "$TMP/f.$t"; done; } \
    | grep -E '^ {2}ripwire ' | sed -E 's/^ +//; s/ {2,}.*$//' | sort -u >"$TMP/cmds"
nrun=0
while IFS= read -r cmd; do
    [ -n "$cmd" ] || continue
    run="${cmd//NAME/helper}"
    run="${run/#ripwire /\"\$BIN\" }"
    out="$( cd "$FX" && BIN="$BIN" eval "$run" 2>"$TMP/err" )"; rc=$?
    nrun=$(( nrun + 1 ))
    okrc=0
    case "$rc:$cmd" in
        0:*) okrc=1 ;;
        2:*--quality-delta*|4:*--test-gate*|6:*--test-gate*) okrc=1 ;;
    esac
    if [ "$okrc" = 1 ] && [ -n "$out" ]; then ok "(R) rc $rc, ${#out} B: $cmd"
    else no "(R) rc $rc, ${#out} B: $cmd ($( head -c 160 "$TMP/err" ))"; fi
done <"$TMP/cmds"
[ "$nrun" -gt 0 ] && ok "(R) premise: $nrun commands run" || no "(R) premise: no command found on the pages"

echo "(S) the space form prints the same page"
ns=0
for t in $topics workflow; do
    ns=$(( ns + 1 ))
    cmp -s <( "$BIN" --help "$t" 2>&1 ) <( "$BIN" --help="$t" 2>&1 ) || no "(S) --help $t differs from --help=$t"
    cmp -s <( "$BIN" --help "$t" --legend=full 2>&1 ) <( "$BIN" --help="$t" --legend=full 2>&1 ) || no "(S) --help $t --legend=full differs"
done
[ "$ns" -gt 1 ] && ok "(S) $ns topics compared at both levels" || no "(S) premise: no topic compared"

echo "(W) --help=workflow is the workflow text"
cmp -s <( "$BIN" --help=workflow ) "$ROOT/hooks/ripwire-workflow.md" \
    && ok "(W) --help=workflow == hooks/ripwire-workflow.md ($( wc -c <"$ROOT/hooks/ripwire-workflow.md" | tr -d ' ' ) B)" \
    || no "(W) --help=workflow differs from hooks/ripwire-workflow.md"

[ "$fail" = 0 ] && echo "helptopicscheck: ALL PASS" || echo "helptopicscheck: FAIL"
exit "$fail"
