#!/usr/bin/env bash
# expandwindowcheck.sh — gate for EXPAND-WINDOW (src/expandwindow.h): the default window on a long --expand body.
#
# A one-definition --expand whose body is over 80 lines serves its WINDOW: lines 1-40, then every structural line
# (branch / loop / return / throw / raise / yield, nested definition heads), each elided run as ONE
# "... lines A-B elided" line; <b win="K/T" next="FILE:LINE:NAME:41-T"> and a root full_next= say so and name the
# rest. Everything else is served exactly as before: a body of at most 80 lines, an ambiguous name's bodies, a range
# slice, an explicit --pack-budget-bytes and --page-bytes=0 (the explicit whole answer). (--expand refuses --json.)
#
#   (A) long C++ body: windowed — win=, next=, full_next=, capped="1", markers, head 1-40 verbatim, every decision line
#   (B) next= pasted verbatim prints body lines 41..T exactly (against the --page-bytes=0 whole body)
#   (C) full_next= pasted prints the whole body, unwindowed
#   (D) short body (<= 80 lines): no window, the CDATA is the source text exactly
#   (E) ambiguous name with one long definition: no body windowed
#   (F) the opt-outs: a range slice, an explicit --pack-budget-bytes, --page-bytes=0
#   (G) long Python body: windowed, the marker indented like the line it replaces
#   (H) determinism and well-formedness
# Every arm counts what it saw and FAILs on zero. Red on the pre-window binary: (A), (B), (C), (G) fail there.
#
# Usage: test/expandwindowcheck.sh [BIN]    (default build/ripwire)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
CORPUS="$ROOT/test/expandwindowfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for  %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
[ -d "$CORPUS" ] || { echo "no test/expandwindowfix directory"; exit 2; }
command -v python3 >/dev/null || { echo "SKIP: python3 not found"; exit 0; }
echo "expandwindowcheck: BIN=$BIN  CORPUS=$CORPUS"

run(){ ( cd "$CORPUS" && "$BIN" . --no-cache "$@" ) 2>"$TMP/err"; }

# The CDATA of every <b> in a document (one file per body, bodyN.txt), and the <b> start tags (tags.txt).
cat >"$TMP/bodies.py" <<'PY'
import re, sys
doc = open(sys.argv[1], encoding="utf-8").read()
out = sys.argv[2]
bs = re.findall(r'(<b [^>]*>)<!\[CDATA\[(.*?)\]\]>', doc, re.S)
with open(out + "/tags.txt", "w") as t:
    for i, (tag, body) in enumerate(bs):
        t.write(tag + "\n")
        open(f"{out}/body{i}.txt", "w", encoding="utf-8").write(body)
print(len(bs))
PY
bodies(){ rm -rf "$TMP/$2"; mkdir -p "$TMP/$2"; python3 -I "$TMP/bodies.py" "$1" "$TMP/$2"; }
attr(){ grep -o " $2=\"[^\"]*\"" "$1" | head -1 | sed "s/^ $2=\"//; s/\"\$//; s/&quot;/\"/g; s/&apos;/'/g; s/&amp;/\\&/g"; }

# ── (A) the long C++ body ────────────────────────────────────────────────────────────────────────────────────────
run --expand=longRouter >"$TMP/long.xml"
n=$( bodies "$TMP/long.xml" long )
[ "$n" = 1 ] \
    && ok "(A) one body served for longRouter" \
    || no "(A) expected 1 body, saw $n"
WHOLE_T=$( awk '/^int longRouter/{s=NR} s&&/^}/{print NR-s+1; exit}' "$CORPUS/router.cpp" )
[ "${WHOLE_T:-0}" -gt 80 ] \
    && ok "(A) premise: longRouter is $WHOLE_T lines (> 80)" \
    || no "(A) premise: longRouter is ${WHOLE_T:-?} lines, not > 80"
win=$( attr "$TMP/long/tags.txt" win )
case "$win" in
    */"$WHOLE_T") ok "(A) <b win=\"$win\">: the shown count of all $WHOLE_T lines" ;;
    *) no "(A) <b win=> is '$win', want K/$WHOLE_T" ;;
esac
next=$( attr "$TMP/long/tags.txt" next )
case "$next" in
    "--expand=router.cpp:"*":longRouter:41-$WHOLE_T") ok "(A) next=$next" ;;
    *) no "(A) next= is '$next', want --expand=router.cpp:L:longRouter:41-$WHOLE_T" ;;
esac
grep -q ' full_next="' "$TMP/long.xml" \
    && ok "(A) the root carries full_next=" \
    || no "(A) no full_next= on the root"
grep -q '<bodies shown="1" total="1" capped="1"' "$TMP/long.xml" \
    && ok "(A) <bodies capped=\"1\">: a window is a cut" \
    || no "(A) <bodies> not capped=\"1\""
markers=$( grep -c '^ *\.\.\. lines [0-9]*-[0-9]* elided$' "$TMP/long/body0.txt" )
[ "$markers" -gt 0 ] \
    && ok "(A) $markers elided-run marker lines" \
    || no "(A) no '... lines A-B elided' marker"
sed -n "/^int longRouter/,/^}/p" "$CORPUS/router.cpp" >"$TMP/longsrc.txt"
head -40 "$TMP/longsrc.txt" >"$TMP/longhead.want"; head -40 "$TMP/long/body0.txt" >"$TMP/longhead.got"
cmp -s "$TMP/longhead.want" "$TMP/longhead.got" \
    && ok "(A) lines 1-40 (signature first) verbatim" \
    || no "(A) the head differs from source lines 1-40"
dec=0; miss=0
while IFS= read -r line; do
    dec=$(( dec + 1 ))
    grep -qxF -- "$line" "$TMP/long/body0.txt" || { miss=$(( miss + 1 )); echo "        missing: $line"; }
done < <( tail -n +41 "$TMP/longsrc.txt" | grep -E '^ *(if|for|return)\b' )
[ "$dec" -gt 0 ] && [ "$miss" = 0 ] \
    && ok "(A) all $dec decision lines past the head kept" \
    || no "(A) decision lines past the head: $miss of $dec missing"
shown=$(( $( wc -l <"$TMP/long/body0.txt" ) + 1 - markers ))
[ "$win" = "$shown/$WHOLE_T" ] \
    && ok "(A) win= counts the lines shown ($shown)" \
    || no "(A) win=$win but $shown body lines are shown"

# ── (B) next= prints the rest ───────────────────────────────────────────────────────────────────────────────────
run --expand=longRouter --page-bytes=0 >"$TMP/whole.xml"
bodies "$TMP/whole.xml" whole >/dev/null
printf '%s' "$( cat "$TMP/longsrc.txt" )" >"$TMP/longsrc.noeol"
cmp -s "$TMP/whole/body0.txt" "$TMP/longsrc.noeol" \
    && ok "(B) premise: --page-bytes=0 serves the whole body" \
    || no "(B) premise: the --page-bytes=0 body is not the source"
if [ -n "$next" ]; then
    eval "run $next" >"$TMP/rest.xml"
    rn=$( bodies "$TMP/rest.xml" rest )
    tail -n +41 "$TMP/longsrc.txt" >"$TMP/rest.want"; printf '%s' "$( cat "$TMP/rest.want" )" >"$TMP/rest.want.noeol"
    rl=$( wc -l <"$TMP/rest.want" )
    [ "$rn" = 1 ] && [ "$rl" -gt 0 ] && cmp -s "$TMP/rest/body0.txt" "$TMP/rest.want.noeol" && ok "(B) next= prints lines 41-$WHOLE_T exactly ($rl lines)" \
        || no "(B) next= did not print lines 41-$WHOLE_T exactly (bodies=$rn)"
    grep -q ' win="' "$TMP/rest.xml" && no "(B) the next= slice was windowed again" || ok "(B) the next= slice is not windowed"
else
    no "(B) no next= to paste"
fi

# ── (C) full_next= prints the whole body ───────────────────────────────────────────────────────────────────────────
full=$( attr "$TMP/long.xml" full_next )
if [ -n "$full" ]; then
    eval "run $full" >"$TMP/full.xml"
    fnb=$( bodies "$TMP/full.xml" full )
    [ "$fnb" = 1 ] && cmp -s "$TMP/full/body0.txt" "$TMP/longsrc.noeol" \
        && ok "(C) full_next=\"$full\" prints the whole body" \
        || no "(C) full_next= did not print the whole body"
    grep -q ' win="' "$TMP/full.xml" && no "(C) the full_next= answer is windowed" || ok "(C) the full_next= answer carries no win="
else
    no "(C) no full_next= to paste"
fi

# ── (D) a short body is untouched ─────────────────────────────────────────────────────────────────────────────────
run --expand=shortHelper >"$TMP/short.xml"
sn=$( bodies "$TMP/short.xml" short )
printf '%s' "$( sed -n "/^int shortHelper/,/^}/p" "$CORPUS/router.cpp" )" >"$TMP/short.want"
[ "$sn" = 1 ] && cmp -s "$TMP/short/body0.txt" "$TMP/short.want" \
    && ok "(D) the short body is the source text exactly" \
    || no "(D) the short body differs from its source (bodies=$sn)"
grep -qE ' (win|full_next)="' "$TMP/short.xml" && no "(D) a short body carries win=/full_next=" || ok "(D) no win=/full_next= on a short body"
grep -q 'elided' "$TMP/short/body0.txt" && no "(D) a marker inside a short body" || ok "(D) no marker inside a short body"

# ── (E) an ambiguous name: no body windowed ───────────────────────────────────────────────────────────────────────
run --expand=twinName >"$TMP/twin.xml"
tn=$( bodies "$TMP/twin.xml" twin )
twinLong=$( awk '/^int twinName/{s=NR} s&&/^}/{print NR-s+1; exit}' "$CORPUS/twin_a.cpp" )
[ "$tn" = 2 ] && [ "${twinLong:-0}" -gt 80 ] \
    && ok "(E) premise: 2 twinName bodies, one $twinLong lines" \
    || no "(E) premise: bodies=$tn, long twin=${twinLong:-?} lines"
grep -qE ' (win|full_next)="' "$TMP/twin.xml" && no "(E) an ambiguous name's body was windowed" || ok "(E) no body of the ambiguous name windowed"
grep -q 'elided' "$TMP/twin/body0.txt" "$TMP/twin/body1.txt" 2>/dev/null && no "(E) a marker inside an ambiguous name's body" || ok "(E) both bodies whole"

# ── (F) the opt-outs ──────────────────────────────────────────────────────────────────────────────────────────────
optouts=0
for argv in "--expand=longRouter:1-$WHOLE_T" "--expand=longRouter --pack-budget-bytes=64000" "--expand=longRouter --page-bytes=0"; do
    # shellcheck disable=SC2086
    run $argv >"$TMP/opt.out"
    if [ -s "$TMP/opt.out" ] && grep -q 'helperStep( seed + 1 )' "$TMP/opt.out"; then
        optouts=$(( optouts + 1 ))
        if grep -qE 'win=|full_next=|\.\.\. lines [0-9]+-[0-9]+ elided' "$TMP/opt.out"; then no "(F) '$argv' was windowed"; else ok "(F) '$argv' is not windowed"; fi
    else
        no "(F) '$argv' served no longRouter body"
    fi
done
[ "$optouts" = 3 ] \
    && ok "(F) 3 opt-out runs checked" \
    || no "(F) only $optouts of 3 opt-out runs served a body"

# ── (G) the long Python body ──────────────────────────────────────────────────────────────────────────────────────
run --expand=long_planner >"$TMP/py.xml"
pn=$( bodies "$TMP/py.xml" py )
pwin=$( attr "$TMP/py/tags.txt" win )
[ "$pn" = 1 ] && [ -n "$pwin" ] \
    && ok "(G) long_planner windowed: win=\"$pwin\"" \
    || no "(G) long_planner not windowed (bodies=$pn win='$pwin')"
pm=$( grep -c '^        \.\.\. lines [0-9]*-[0-9]* elided$' "$TMP/py/body0.txt" )
[ "$pm" -gt 0 ] \
    && ok "(G) $pm markers indented like the block they replace" \
    || no "(G) no indented marker in the Python window"
pret=$( grep -c '^        return total + ' "$TMP/py/body0.txt" )
[ "$pret" -gt 0 ] \
    && ok "(G) $pret nested returns past the head kept" \
    || no "(G) the nested returns past the head were elided"

# ── (H) determinism and well-formedness ───────────────────────────────────────────────────────────────────────────
run --expand=longRouter >"$TMP/long2.xml"
cmp -s "$TMP/long.xml" "$TMP/long2.xml" \
    && ok "(H) the windowed answer is byte-identical run to run" \
    || no "(H) the windowed answer differs between runs"
if command -v xmllint >/dev/null; then
    xmllint --noout "$TMP/long.xml" "$TMP/py.xml" 2>"$TMP/xl" \
        && ok "(H) windowed answers are well-formed XML" \
        || { no "(H) xmllint rejects a windowed answer"; head -3 "$TMP/xl"; }
else
    ok "(H) SKIP well-formedness: xmllint not found"
fi

if [ "$fail" -eq 0 ]; then echo "ALL PASS"; else echo "SOME FAILED"; fi
exit "$fail"
