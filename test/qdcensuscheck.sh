#!/usr/bin/env bash
# qdcensuscheck.sh -- the quality-delta census ratchet (full-suite-only gate, ~30 s).
#
# quality-delta judges one diff, so slow creep slipped past every per-PR gate: 2026-11-04 -> 2026-11-30 the
# functions with >= 10 parameters went 31 -> 45 and src/'s duplicated lines 3103 -> 3283, while buildGraph and
# renderForLiteral kept growing. This counts six whole-tree figures over src/ with the binary under test and holds
# each at or under its ceiling in test/qdcensus/ratchet.tsv:
#   functions over 1000 lines, tangle S >= 6, cognitive complexity >= 90 and >= 60, parameters >= 10, dup_loc.
# The rule is test/langidentity/ratchet.tsv's: a count may fall (lower the ceiling in the same commit; the line says
# so) and never rises without an owner-approved "raise" row; a change of the measurement rule re-pins (the "rule" row
# and a RE-PIN LOG "repin" row). After the counts it prints the top-10 worklist, ranked by lines x tangle S x
# (1 + commits touching the file in 30 days), for a refactor lane to pick from.
#   (P)  premise: the tree read functions, and so did a fixture; a root that reads none is never green.
#   (M)  mutation: a synthetic fixture gains a 10-parameter function and params_ge_10 turns red; an owner-approved raise row
#        lifts it, an unapproved one does not; a stale rule pin and a missing metric row are red.
#   (T)  negative twin on the real tree: ceilings one lower than the counts are red.
# Usage: test/qdcensuscheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "qdcensuscheck: no ripwire binary at $BIN -- build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "qdcensuscheck: python3 is required"; exit 2; }
[ -d "$ROOT/src" ] || { echo "qdcensuscheck: no src/ under $ROOT"; exit 2; }
echo "qdcensuscheck: BIN=$BIN"
fail=0
python3 -I "$ROOT/test/qdcensus/census.py" --bin "$BIN" --selftest || fail=1
python3 -I "$ROOT/test/qdcensus/census.py" --bin "$BIN" --root "$ROOT/src" --tsv "$ROOT/test/qdcensus/ratchet.tsv" \
    --git "$ROOT" --worklist 10 --twin || fail=1
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
