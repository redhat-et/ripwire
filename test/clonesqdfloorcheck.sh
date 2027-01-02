#!/usr/bin/env bash
# clonesqdfloorcheck.sh — CLONES-QD-FLOOR-AGREE gate: --clones and --quality-delta must agree on the exact-clone size floor
# (clones.h kCloneExactMinTokens, the ONE definition both verbs read).
#
# The bug (nearclone probe, 2026-12-03, pattern 7): a 23-24 token exact copy of a small helper gated in --quality-delta as a
# duplication row (its floor was 18 tokens), while --clones said groups="0" (it passed a literal 40). An agent told
# "duplicate" by qd could not find the pair with --clones.
#
#   (a) C++ and TS small exact pair: qd gives a gating duplication row naming both members (PREMISE: qd saw the pair) AND
#       --clones lists one type=2 group holding both members (the fix: red on base, groups="0").
#   (b) the same pair's tokens= agree across the two verbs.
#   (c) CONTROL below the floor: a tiny exact pair (~10 tokens) — both verbs silent. PREMISE: --defs finds both symbols,
#       so silence is the floor and not a missed parse.
#
# Usage: test/clonesqdfloorcheck.sh [BIN]   (default build/ripwire). Red before the fix: (a) --clones half and (b).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" clonesqdfloorcheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "clonesqdfloorcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

# mkpair DIR EXT BASEBODY HEADBODY — base commit holds src/util.EXT, head adds src/helpers.EXT
mkpair(){
    mkdir -p "$1/src"; ( cd "$1" && git init -q . )
    printf '%s\n' "$3" >"$1/src/util.$2"
    ( cd "$1" && git add -A && "${G[@]}" commit -q -m base )
    printf '%s\n' "$4" >"$1/src/helpers.$2"
    ( cd "$1" && git add -A && "${G[@]}" commit -q -m head )
}

CPP_A='int clampPort(int port) {
    if (port < 1) {
        return 1;
    }
    return std::min(port, 65535);
}'
CPP_B='int limitNumber(int value) {
    if (value < 1) {
        return 1;
    }
    return std::min(value, 65535);
}'
TS_A='export function clampPort(port: number): number {
  if (port < 1) {
    return 1;
  }
  return Math.min(port, 65535);
}'
TS_B='export function limitNumber(value: number): number {
  if (value < 1) {
    return 1;
  }
  return Math.min(value, 65535);
}'
mkpair "$TMP/cpp" cpp "$CPP_A" "$CPP_B"
mkpair "$TMP/ts"  ts  "$TS_A"  "$TS_B"

attr(){ grep -o "<$2 [^>]*>" "$1" | head -1 | grep -o " $3=\"[^\"]*\"" | head -1 | sed 's/.*="\(.*\)"/\1/'; }

for L in cpp ts; do
    d="$TMP/$L"
    "$BIN" "$d" --quality-delta=HEAD~1..HEAD --legend=compact >"$TMP/$L.qd" 2>"$TMP/$L.qd.err"; qrc=$?
    "$BIN" "$d" --clones >"$TMP/$L.cl" 2>"$TMP/$L.cl.err"
    qrow="$( grep -o '<r kind="duplication"[^>]*>' "$TMP/$L.qd" | head -1 )"
    # (a) premise: qd saw the pair and gates on it
    if [ -n "$qrow" ] && printf '%s' "$qrow" | grep -q 'clampPort' && printf '%s' "$qrow" | grep -q 'limitNumber' \
       && printf '%s' "$qrow" | grep -q 'gating="1"' && [ "$qrc" = 2 ]; then
        ok "($L) premise: qd gates duplication clampPort | limitNumber (exit $qrc)"
    else
        no "($L) premise: qd duplication row for clampPort | limitNumber missing or not gating (exit $qrc): ${qrow:-none}"
    fi
    # (a) --clones lists the same pair
    groups="$( attr "$TMP/$L.cl" clones groups )"
    grp="$( tr '\n' ' ' <"$TMP/$L.cl" | grep -o '<group type="2"[^>]*>.*</group>' | head -1 )"
    if [ "${groups:-0}" -ge 1 ] && printf '%s' "$grp" | grep -q 'n="clampPort"' && printf '%s' "$grp" | grep -q 'n="limitNumber"'; then
        ok "($L) --clones lists the type=2 group clampPort + limitNumber (groups=$groups)"
    else
        no "($L) --clones groups=\"${groups:-?}\" — the pair qd gates on is missing"
    fi
    # (b) both verbs measure the pair the same way
    qt="$( printf '%s' "$qrow" | sed -n 's/.*tokens="\([0-9]*\)".*/\1/p' )"
    ct="$( printf '%s' "$grp" | sed -n 's/^<group [^>]*tokens="\([0-9]*\)".*/\1/p' )"
    if [ -n "$qt" ] && [ "$qt" = "$ct" ]; then ok "($L) tokens agree: qd=$qt --clones=$ct"
    else no "($L) tokens differ: qd=${qt:-none} --clones=${ct:-none}"; fi
done

# (c) control below the floor: both verbs silent
TINY_A='int halfOf(int x) {
    return x / 2;
}'
TINY_B='int splitTwo(int y) {
    return y / 2;
}'
mkpair "$TMP/tiny" cpp "$TINY_A" "$TINY_B"
d="$TMP/tiny"
"$BIN" "$d" --quality-delta=HEAD~1..HEAD --legend=compact >"$TMP/tiny.qd" 2>/dev/null; trc=$?
"$BIN" "$d" --clones >"$TMP/tiny.cl" 2>/dev/null
seen=0
for s in halfOf splitTwo; do
    "$BIN" "$d" --defs="$s" 2>/dev/null | grep -q "$s" && seen=$(( seen + 1 ))
done
if [ "$seen" = 2 ]; then ok "(c) premise: --defs sees both tiny symbols ($seen/2)"; else no "(c) premise: --defs saw $seen/2 tiny symbols"; fi
if grep -q '<r kind="duplication"' "$TMP/tiny.qd" || [ "$trc" != 0 ]; then no "(c) qd flags a below-floor pair or did not answer (exit $trc)"
else ok "(c) qd silent below the floor (exit $trc)"; fi
tg="$( attr "$TMP/tiny.cl" clones groups )"
if [ "${tg:-x}" = 0 ]; then ok "(c) --clones silent below the floor (groups=0)"; else no "(c) --clones groups=\"${tg:-?}\" below the floor"; fi

[ "$fail" = 0 ] && { echo "clonesqdfloorcheck: PASS"; exit 0; }
echo "clonesqdfloorcheck: FAIL"; exit 1
