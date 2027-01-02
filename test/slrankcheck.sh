#!/usr/bin/env bash
# slrankcheck.sh — SL-RANK stage 1: the super-linear kind lists its rows by a rank key (src/order.h rankLess: a byte-buffer
# operation first, then T1 before T2, then the size band, then the order; then path and line) instead of by sym. Reorder
# only: no row is dropped or reworded, and the other thirteen kinds still list by sym.
#
# The answer: the whole tree of 66e3d5fe7 (third_party/ removed) committed on top of a one-file seed, so every site is new,
# read with --quality-delta=HEAD~1..HEAD --quality-kinds=super-linear (the S1 discovery construction). Labels: test/slrank/
# labels.tsv, 93 blind labels of rows of that answer (real / small / false; from the stage-0 blind passes, labels_all.tsv
# sha256 943b4120170dba81…); seeds: test/slrank/seeds.tsv, the row each of the 19 found seed defects printed on its own tree.
#
# Arms (test/slrank/judge.py):
#   premise  >= 13 labelled real and >= 60 labelled small/false rows are in the answer (a gate that read nothing fails).
#   G4       order only: 374 rows, and the multiset of why= texts equals the base answer's (pinned hash).
#   G0       the binary's order equals the key re-stated from each row's own why= and p= (so G3 may place seed rows by it).
#   G1       labelled real rows: >= 5 in the top 10 and >= 9 in the top 30.
#   G2       every labelled real row ranks <= 100.
#   G3       the median place a seed row would take, inserted by the key, is <= 160 (meaningful only with G0).
# Red on base: the S1 binary lists by sym, so G0, G1 and G2 fail there.
#
# usage: bash test/slrankcheck.sh [path/to/ripwire]     needs the full history (66e3d5fe7; CI checks out with fetch-depth 0)
set -u
ROOT=$( cd "$( dirname "$0" )/.." && pwd )
. "$ROOT/test/lib/clean-env.sh"
BIN=${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
SHA=66e3d5fe7
TMP=$( mktemp -d "${TMPDIR:-/tmp}/slrankcheck.XXXXXX" )
trap 'rm -rf "$TMP"' EXIT
fails=0
ok() { echo "PASS $*"; }
no() { echo "FAIL $*"; fails=$(( fails + 1 )); }
[ -x "$BIN" ] || { echo "FAIL slrankcheck: no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" slrankcheck   # a binary that cannot run fails every arm: stop before them
if ! git -C "$ROOT" cat-file -e "$SHA^{commit}" 2>/dev/null; then
    echo "FAIL slrankcheck: commit $SHA is not in this clone (a shallow checkout; fetch the full history)"
    exit 1
fi

# ── the answer ───────────────────────────────────────────────────────────────────────────────────────────────────
mkdir -p "$TMP/full" "$TMP/repo" "$TMP/home/tmp"
if ! git -C "$ROOT" archive -o "$TMP/tree.tar" "$SHA" || ! tar -x -f "$TMP/tree.tar" -C "$TMP/full"; then
    echo "FAIL slrankcheck: could not unpack $SHA"
    exit 1
fi
rm -rf "$TMP/full/third_party"
git -C "$TMP/repo" init -q
echo seed >"$TMP/repo/SEED.md"
git -C "$TMP/repo" add SEED.md
git -C "$TMP/repo" -c user.name=t -c user.email=t@t -c commit.gpgsign=false commit -q -m seed
cp -R "$TMP/full/." "$TMP/repo/"
git -C "$TMP/repo" add -A
git -C "$TMP/repo" -c user.name=t -c user.email=t@t -c commit.gpgsign=false commit -q -m tree
( cd "$TMP/repo" && env -u RIPWIRE_QUALITY_OFF HOME="$TMP/home" TMPDIR="$TMP/home/tmp" "$BIN" . --quality-delta=HEAD~1..HEAD --quality-kinds=super-linear --no-cache --legend=compact ) >"$TMP/answer.xml" 2>"$TMP/answer.err"   # status: rc_answer, compared next
rc_answer=$?
if [ "$rc_answer" = 0 ] && [ -s "$TMP/answer.xml" ]; then
    ok "the discovery answer: exit 0, $( grep -o '<r kind="super-linear"' "$TMP/answer.xml" | grep -c . ) super-linear rows"
else
    no "the discovery answer: exit $rc_answer"; head -5 "$TMP/answer.err"
fi

# ── the arms ─────────────────────────────────────────────────────────────────────────────────────────────────────
python3 -I "$ROOT/test/slrank/judge.py" "$TMP/answer.xml" "$ROOT/test/slrank/labels.tsv" "$ROOT/test/slrank/seeds.tsv" >"$TMP/judge.txt" 2>&1   # status: rc_judge, compared next
rc_judge=$?
cat "$TMP/judge.txt"
n_judged=$( grep -cE '^(PASS|FAIL) ' "$TMP/judge.txt" )
n_failed=$( grep -c '^FAIL ' "$TMP/judge.txt" )
fails=$(( fails + n_failed ))
if [ "$n_judged" -lt 6 ] || { [ "$rc_judge" != 0 ] && [ "$n_failed" = 0 ]; }; then
    no "judge.py: rc $rc_judge with $n_judged verdicts (want the six arms)"
fi

if [ "$fails" -gt 0 ]; then
    echo "slrankcheck: $fails FAILED"
    exit 1
fi
echo "slrankcheck: all arms passed"
