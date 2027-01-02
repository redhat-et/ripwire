#!/usr/bin/env bash
# expandwindowcheck.sh — gate for EXPAND-WINDOW (src/expandwindow.h): the default window on a long --expand body.
#
# A one-definition --expand whose body is over 80 lines serves its WINDOW: lines 1-40, then every structural line
# (branch / loop / return / throw / raise / yield, nested definition heads), each elided run as ONE
# "... lines A-B elided" line; <b win="K/T" next="FILE:LINE:NAME:41-T"> and a root full_next= say so and name the
# rest. Everything else is served exactly as before: a body of at most 80 lines, an ambiguous name's bodies, a range
# slice, an explicit --pack-budget-bytes and --page-bytes=0 (the explicit whole answer). (--expand refuses --json.)
#
#   (A) long C++ body: windowed — win=, truncated="1", next=, full_next=, capped="1", markers, head 1-40 verbatim, every decision line
#   (B) next= pasted verbatim prints body lines 41..T exactly (against the --page-bytes=0 whole body)
#   (C) full_next= pasted prints the whole body, unwindowed
#   (D) short body (<= 80 lines): no window, the CDATA is the source text exactly
#   (E) ambiguous name with one long definition: no body windowed
#   (F) the opt-outs: a range slice, an explicit --pack-budget-bytes, --page-bytes=0
#   (G) long Python body: windowed, the marker indented like the line it replaces
#   (H) determinism and well-formedness
#   (I) class-like bodies (TS class, C++ struct, Python class): every method/member head the index holds is kept,
#       keyword or not (fix round 1 HIGH — a keyword-only test elided `public async handle0(…)` and `int member0( … ) const`)
#   (J) Rust `let r = match x {` and its `=>` arms; C/C++ `#if/#else/#endif` kept as structure (fix round 1 MED)
#   (K) past the 80-line structural cap the LAST structural line (the tail return) is still kept (fix round 1 MED)
#   (L) marker coordinates: every windowed body rebuilt from its kept lines + markers equals the --page-bytes=0 body
#       line for line, and one marker's NAME:A-B slice prints exactly source lines A-B
#   (M)/(N)/(O) CodeRabbit #1009: --compress serves the body unwindowed (#2); a windowed body's compact legend gives the win= reading,
#       not the byte-cut truncated= one (#3); an --offset continuation's full_next= keeps --offset (#5)
# Every arm counts what it saw and FAILs on zero. Red on the pre-window binary: (A), (B), (C), (G) fail there; red on
# d1b69baa2 (the first window): (I), (J), (K).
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" expandwindowcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$CORPUS" ] || { echo "no test/expandwindowfix directory"; exit 2; }
command -v python3 >/dev/null || { echo "  FAIL  python3 not found: every arm here needs it (a SKIP would be a vacuous green)"; exit 1; }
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
# the window speaks the one cut vocabulary: <b truncated="1" next=> beside win= (truncvocabcheck (E): capped="1" with shown == total
# is honest only when a <b> says it was cut; outputceilingcheck (E3) walks a cut body's next=)
grep -q '^<b [^>]* win="[0-9]*/[0-9]*" truncated="1" next="' "$TMP/long/tags.txt" \
    && ok "(A) the windowed <b> says truncated=\"1\" beside win= and next=" \
    || no "(A) the windowed <b> carries no truncated=\"1\": $( head -c 200 "$TMP/long/tags.txt" )"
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
    python3 -I -c 'import sys, xml.dom.minidom as m; [m.parse(f) for f in sys.argv[1:]]' "$TMP/long.xml" "$TMP/py.xml" 2>"$TMP/xl" \
        && ok "(H) windowed answers are well-formed XML (python3 minidom; xmllint not found)" || { no "(H) a windowed answer is not well-formed XML"; head -3 "$TMP/xl"; }
fi

# ── (I) class-like bodies: every indexed member head is kept ─────────────────────────────────────────────────────
# heads(): the window lines equal to a member head of the source (the lines matching $2), and how many the source has.
heads(){ local want got=0 have=0
    while IFS= read -r line; do have=$(( have + 1 )); grep -qxF -- "$line" "$1" && got=$(( got + 1 )); done < <( grep -E "$2" "$3" )
    echo "$got/$have"; }
for spec in "ServiceDesk|desk.ts|^  public async handle[0-9]+\(" "Gadget|gadget.h|^    int member[0-9]+\( int x \) const$" "Pipeline|pipeline.py|^    def step[0-9]+\("; do
    IFS='|' read -r sym file re <<<"$spec"
    run --expand="$sym" >"$TMP/cls.xml"
    cn=$( bodies "$TMP/cls.xml" cls )
    cw=$( attr "$TMP/cls/tags.txt" win )
    if [ "$cn" = 1 ] && [ -n "$cw" ]; then
        h=$( heads "$TMP/cls/body0.txt" "$re" "$CORPUS/$file" )
        # every head past line 40 of the class counts; the ones inside the head are kept as the head anyway
        [ "${h%/*}" = "${h#*/}" ] && [ "${h#*/}" -ge 8 ] \
            && ok "(I) $sym ($file) win=\"$cw\": all $h member heads kept" \
            || no "(I) $sym ($file): only $h member heads kept"
        cp "$TMP/cls.xml" "$TMP/win_$sym.xml"
    else
        no "(I) $sym ($file) not windowed (bodies=$cn win='$cw')"
    fi
done

# ── (J) Rust match-as-expression and preprocessor conditionals ───────────────────────────────────────────────────
run --expand=rust_long >"$TMP/rs.xml"
rn=$( bodies "$TMP/rs.xml" rs )
rlet=$( grep -cE '^    let r[0-9]+ = match x \{$' "$TMP/rs/body0.txt" ); rarm=$( grep -cE '^        (Some[0-9]+\(y\)|[0-9]+) => ' "$TMP/rs/body0.txt" )
[ "$rn" = 1 ] && grep -q ' win="' "$TMP/rs.xml" && [ "$rlet" -ge 7 ] && [ "$rarm" -ge 14 ] && ok "(J) rust_long: $rlet 'let r = match' heads and $rarm '=>' arms kept" \
    || no "(J) rust_long: bodies=$rn, $rlet 'let r = match' heads, $rarm arms kept (want >= 7, >= 14)"
cp "$TMP/rs.xml" "$TMP/win_rust_long.xml"
run --expand=ppLong >"$TMP/pp.xml"
pn=$( bodies "$TMP/pp.xml" pp )
ppk=$( grep -cE '^#(if defined|else|endif)' "$TMP/pp/body0.txt" ); pps=$( sed -n '/^int ppLong/,/^}/p' "$CORPUS/ppcap.cpp" | tail -n +41 | grep -cE '^#(if|else|endif)' )
[ "$pn" = 1 ] && grep -q ' win="' "$TMP/pp.xml" && [ "$pps" -gt 0 ] && [ "$ppk" -ge "$pps" ] && ok "(J) ppLong: every #if/#else/#endif past the head kept ($pps)" \
    || no "(J) ppLong: bodies=$pn, $ppk of $pps preprocessor conditionals past the head kept"
cp "$TMP/pp.xml" "$TMP/win_ppLong.xml"

# ── (K) the tail return survives the structural cap ──────────────────────────────────────────────────────────────
run --expand=capLong >"$TMP/cap.xml"
kn=$( bodies "$TMP/cap.xml" cap )
kst=$( sed -n '/^int capLong/,/^}/p' "$CORPUS/ppcap.cpp" | tail -n +41 | grep -cE '^ *(if|return)\b' )
[ "$kn" = 1 ] && grep -q ' win="' "$TMP/cap.xml" && [ "$kst" -gt 80 ] && [ "$( tail -2 "$TMP/cap/body0.txt" | head -1 )" = "        return a;" ] && ok "(K) capLong: $kst structural lines past the head (> 80), the tail return still kept" \
    || no "(K) capLong: bodies=$kn win=$( attr "$TMP/cap/tags.txt" win ) structural=$kst; second-last window line is '$( tail -2 "$TMP/cap/body0.txt" | head -1 )'"
cp "$TMP/cap.xml" "$TMP/win_capLong.xml"

# ── (L) marker coordinates against the source ────────────────────────────────────────────────────────────────────
cat >"$TMP/recon.py" <<'PY'
import re, sys
win = re.findall(r'<!\[CDATA\[(.*?)\]\]>', open(sys.argv[1], encoding="utf-8").read(), re.S)[0].split("\n")
whole = re.findall(r'<!\[CDATA\[(.*?)\]\]>', open(sys.argv[2], encoding="utf-8").read(), re.S)[0].split("\n")
j, markers, first = 0, 0, ""
for ln in win:
    m = re.fullmatch(r'\s*\.\.\. lines (\d+)-(\d+) elided', ln)
    if m:
        a, b = int(m.group(1)), int(m.group(2))
        if a != j + 1 or b < a or b > len(whole): sys.exit(f"marker {a}-{b} after body line {j} (of {len(whole)})")
        markers += 1; first = first or f"{a}-{b}"; j = b; continue
    if j >= len(whole) or whole[j] != ln: sys.exit(f"kept line {j + 1} differs from the source: {ln[:60]!r}")
    j += 1
if j != len(whole) or markers == 0: sys.exit(f"rebuilt {j} of {len(whole)} lines with {markers} markers")
print(markers, first)
PY
lsyms=0
for sym in longRouter long_planner ServiceDesk Gadget Pipeline rust_long ppLong capLong; do
    w="$TMP/win_$sym.xml"; [ -f "$w" ] || run --expand="$sym" >"$w"
    run --expand="$sym" --page-bytes=0 >"$TMP/whole_$sym.xml"
    if r=$( python3 -I "$TMP/recon.py" "$w" "$TMP/whole_$sym.xml" 2>&1 ); then
        lsyms=$(( lsyms + 1 )); ab=${r#* }
        run --expand="$sym:$ab" >"$TMP/slice.xml"; bodies "$TMP/slice.xml" slice >/dev/null
        python3 -I - "$TMP/slice/body0.txt" "$TMP/whole_$sym.xml" "$ab" <<'PY' \
            && ok "(L) $sym: ${r% *} markers rebuild the body exactly; slice $sym:$ab = source lines $ab" \
            || no "(L) $sym: slice $sym:$ab is not source lines $ab"
import re, sys
whole = re.findall(r'<!\[CDATA\[(.*?)\]\]>', open(sys.argv[2], encoding="utf-8").read(), re.S)[0].split("\n")
a, b = map(int, sys.argv[3].split("-"))
sys.exit(open(sys.argv[1], encoding="utf-8").read() != "\n".join(whole[a - 1:b]))
PY
    else
        no "(L) $sym: $r"
    fi
done
[ "$lsyms" = 8 ] \
    && ok "(L) 8 windowed bodies rebuilt from their markers" \
    || no "(L) only $lsyms of 8 windowed bodies rebuilt"

# ── CodeRabbit #1009 (red on d0d7aabfa): (M) #2 --compress, (N) #3 the compact legend, (O) #5 full_next= keeps --offset ──
# The fixture: a long C body whose block comment opens in the head (line 34) and closes inside an elided gap, a short `twin`
# and a long `twin` (the --offset=1 continuation windows the second).
FX="$TMP/cr1009"; mkdir -p "$FX"
python3 -I - "$FX" <<'PY'
import sys
d = sys.argv[1]
a = ["int longfn(int x)", "{", "    int a = 0;"] + ["    a += x * %d;" % i for i in range(30)]
a += ["    /* start of a long comment"] + ["       comment line %d" % i for i in range(20)] + ["       end of comment */"]
a += ["    a -= %d;" % i for i in range(40)] + ["    if( a > 3 ) {", "        a = 3;", "    }", "    return a;", "}"]
open(d + "/a.c", "w").write("\n".join(a) + "\n")
open(d + "/b.c", "w").write("int twin(int x)\n{\n    return x;\n}\n")
c = ["int twin(int y)", "{"] + ["    y += %d;" % i for i in range(120)] + ["    if( y > 3 ) { y--; }", "    return y;", "}"]
open(d + "/c.c", "w").write("\n".join(c) + "\n")
PY
fx(){ ( cd "$FX" && "$BIN" . --no-cache --top-k=0 "$@" ) 2>"$TMP/err"; }
fx --expand=longfn --compress >"$TMP/cmp.xml"; rc=$?
if [ "$rc" = 0 ] && grep -q '<b [^>]*n="longfn"' "$TMP/cmp.xml" && ! grep -q '<b [^>]*win="' "$TMP/cmp.xml" && grep -qF 'return a;' "$TMP/cmp.xml" \
   && grep -qF 'if( a > 3 )' "$TMP/cmp.xml"; then ok "(M) --compress serves longfn unwindowed: no win=, its if/return kept"
else no "(M) --compress (rc=$rc): win=$( attr "$TMP/cmp.xml" win ), 'return a;' $( grep -cF 'return a;' "$TMP/cmp.xml" )x"; fi
fx --expand=longfn >"$TMP/cl.xml"; rc=$?
if [ "$rc" = 0 ] && grep -q '<b [^>]*win="' "$TMP/cl.xml" && grep -qF '<b win=K/T truncated=1 next=>' "$TMP/cl.xml" \
   && ! grep -qF '<b truncated=1 lines=lo-hi/T>' "$TMP/cl.xml"; then ok "(N) a windowed body's compact legend reads win= alone, not the byte-cut truncated= clause"
else no "(N) windowed compact legend (rc=$rc): win clause $( grep -cF '<b win=K/T' "$TMP/cl.xml" ), byte-cut clause $( grep -cF '<b truncated=1 lines=lo-hi/T>' "$TMP/cl.xml" )"; fi
fx --expand=twin --offset=1 >"$TMP/off.xml"; rc=$?; fnx="$( attr "$TMP/off.xml" full_next )"
if [ "$rc" = 0 ] && [ -n "$fnx" ]; then
    eval "set -- $fnx"; fx "$@" >"$TMP/offw.xml"; orc=$?
    nb="$( grep -o '<b [^>]*n="twin"' "$TMP/offw.xml" | grep -c . )"
    # whole: no win= on the body, and every line of c.c's definition in it (CR #1030: a windowed twin passed as whole)
    whole="$( python3 -I - "$FX/c.c" "$TMP/offw.xml" <<'PYW'
import re, sys
want = [l.strip() for l in open(sys.argv[1]).read().splitlines() if l.strip()]
doc = open(sys.argv[2]).read()
m = re.search(r'<b [^>]*p="c\.c[^"]*"[^>]*>(.*?)</b>', doc, re.S)
if not m or ' win="' in m.group(0)[:m.group(0).index(">")]:
    print("no-or-windowed"); sys.exit()
text = m.group(1).replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
got = [l.strip() for l in re.sub(r"<!\[CDATA\[|\]\]>", "", text).splitlines() if l.strip()]
print("whole" if all(w in got for w in want) else "partial:%d/%d" % (sum(w in got for w in want), len(want)))
PYW
)"
    if [ "$orc" = 0 ] && printf '%s' "$fnx" | grep -q -- '--offset=1' && [ "$nb" = 1 ] && grep -q '<b [^>]*p="c.c"' "$TMP/offw.xml" && [ "$whole" = whole ]; then
        ok "(O) full_next=\"$fnx\" keeps --offset=1 and serves the one skipped-past definition (c.c) whole"
    else no "(O) full_next=\"$fnx\" (exit $orc, body $whole) served $nb twin bodies ($( grep -o '<b [^>]*p="[^"]*"' "$TMP/offw.xml" | tr '\n' ' ' ))"; fi
else no "(O) --expand=twin --offset=1 (rc=$rc): no full_next= (the long twin was not windowed)"; fi

if [ "$fail" -eq 0 ]; then echo "ALL PASS"; else echo "SOME FAILED"; fi
exit "$fail"
