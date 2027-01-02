#!/usr/bin/env bash
# tanglelangcheck.sh — the tangle kind per language: its gate state (tanglelang.h TangleLang::gate; qdkind_tangle.h tangle_kind::judge)
# and what the walk reads there (tanglelang.h kTangleLangs), as a precision / recall matrix.
#
# Owner 12-15: the 12-15 tangle coverage audit measured flat switch / if-chain dispatch and independent loop pockets rating over the
# bar (and gating) in eleven languages whose walk does not yet read dispatch arms or top-level blocks. Until each language's fix
# lands, a tangle row that would gate there prints as sev="minor" with the reason in why=, and never exits 2. Fixtures:
# test/lib/tanglelangfixtures.py (the audit's generator: tangled / dispatchIf / dispatchSwitch / pockets, a steer pair and a cross
# pair, the same shape in every language), added in one commit over a base commit and judged with
# --quality-delta=HEAD~1..HEAD --quality-kinds=tangle.
#   (p)  PREMISE: in --metrics every language's `tangled` scores tangle= at or over the bar 6 (counted; FAILS on a zero or short count).
#   (m1) MINOR: in the Minor languages (src/tanglelang.h: the rows with gate Minor) the `tangled` row
#        prints, sev="minor", no gating="1", and why= carries "minor: tangle does not gate for lang=<tag> yet, <the row's reason>".
#   (m2) EVERY ROW MINOR: no tangle row in that repo gates (the audit's dispatch / pockets false rows included), the header says
#        gating="0", and the answer exits 0. Counts the rows it saw and FAILS on fewer than one positive per Minor language.
#   (g1) GATING CONTROLS: in a repo of C++, Python, Go and Swift fixtures the C++, Python and Go `tangled` rows gate (gating="1",
#        no "minor:" reason), the Swift row is minor with its reason, and the answer exits 2 naming as many tangled new functions as
#        rows gate. Go returned to Gates in lane 1 (TANGLE-DISPATCH-DATA): red on the lane's previous commit (Go minor).
#   (j)  --json (all kinds: --json takes no --quality-kinds) carries the same: the Swift tangled row "sev":"minor" with the reason, the
#        C++ one "gating":true.
#   (x)  THE MATRIX (test/lib/tanglelangmatrix.py): every language x seven arms over the same fixtures — the tangled positive
#        (P, and PS: its why= names the steering and the crossing local), the three negatives with their premise (N1 dispatchIf,
#        N2 dispatchSwitch: nest>=4 and deep>0 really measured; N3 pockets: deep>0), the steer pair (S) and the cross pair (X).
#        A cell is green, not applicable, or EXPECTED-RED with the number of the coverage-plan step that closes it. An expected-red
#        cell that turns green FAILS until its mark is flipped, so each step proves its own flips. Counts the cells it judged.
#   (v)  VARIANTS: dispatchSwitch's arms under Go's type switch and select and Ruby's case / in score 0 with no row (premise:
#        nest>=4 and deep>0). Red before lane 1 (no Go or Ruby switch kind was listed).
#   (s)  SCOPE: a local declared inside an inner block closes with that block, in each language whose blocks scope: a later
#        write and read of the same name are the outer local's, which still crosses blocks (tangle=2.0 through the cap).
#   (w)  WIDE CONDITION: an `if` on a call of 70 arguments reads every one of them: the flag as argument 1 steers (steer=1), as it
#        does as the last argument (the control); so does the flag as the first of 65 operands of an `and` / `&&` chain. Red
#        before the fix: the reader kept 64 pending nodes and dropped the rest.
#   (t)  THE ROWS (src/tanglelang.h): every kind a row lists is a NAMED, VISIBLE node kind of that language's vendored grammar (a
#        keyword token of the same spelling is not), and every kind list is one this arm can read.
#   (d)  ONE LIST: the Minor languages and their reasons are read from the table (this gate keeps no list of its own), and the
#        prose that names them — the --quality-delta help, the steer= legend row, the changelog fragment — names the same set.
# Red before the lane (main 3648c0b57): m1 m2 (every row gates, exit 2) and g1 (the Go row gates: 3 tangled new functions).
# Usage: test/tanglelangcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" tanglelangcheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "tanglelangcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

# The Minor languages and each one's reason come from the table (src/tanglelang.h), never from a list kept here.
MINOR_TSV="$( python3 -I "$ROOT/test/lib/tanglelangmatrix.py" minor "$ROOT" )"
MINOR_LANGS="$( printf '%s\n' "$MINOR_TSV" | cut -f1 | tr '\n' ' ' )"
[ -n "${MINOR_LANGS// /}" ] || { echo "src/tanglelang.h lists no Minor language: nothing to judge"; exit 2; }
whyof(){ printf '%s\n' "$MINOR_TSV" | awk -F'\t' -v l="$1" '$1 == l { print $2 }'; }

# mkrepo DIR LANG... — a base commit (one Python helper: a base tree with no source ingests empty), then the fixtures of LANG...
mkrepo(){
    local r="$1"; shift
    mkdir -p "$r" || return 1
    "${G[@]}" -C "$r" init -q || return 1
    printf 'base\n' >"$r/README" && printf 'def base():\n    return 1\n' >"$r/base.py" || return 1
    "${G[@]}" -C "$r" add -A && "${G[@]}" -C "$r" commit -qm base || return 1
    python3 "$ROOT/test/lib/tanglelangfixtures.py" "$r" "$@" || return 1
    "${G[@]}" -C "$r" add -A && "${G[@]}" -C "$r" commit -qm fixtures
}

# rows FILE — one line per tangle row: dir<TAB>fn<TAB>gating<TAB>sev<TAB>why (dir/fn from p= and sym=)
rows(){
    python3 -I - "$1" <<'PY'
import re, sys, html
text = open(sys.argv[1], encoding="utf-8").read()
for m in re.finditer(r'<r kind="tangle"([^>]*)/?>', text):
    a = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
    p = a.get("p", "")
    sym = a.get("sym", "")
    fn = re.sub(r'/\d+$', '', sym.split("::")[-1])
    print("\t".join([p.split("/")[0], fn, a.get("gating", "0"), a.get("sev", "major"), html.unescape(a.get("why", ""))]))
PY
}

tagof(){ case "$1" in Go) echo go;; Swift) echo swift;; Kotlin) echo kt;; Dart) echo dart;; Php) echo php;; Ruby) echo rb;;
                      Bash) echo sh;; GDScript) echo gd;; Elixir) echo ex;; Clojure) echo clj;; Lua) echo lua;; Zig) echo zig;; Cpp) echo cpp;; Python) echo py;; *) echo "?";; esac; }

# premise FILE LANG... — each language's `tangled` at or over the bar in --metrics; prints the count found
premise(){
    local m="$1"; shift
    python3 -I - "$m" "$@" <<'PY'
import re, sys
text = open(sys.argv[1], encoding="utf-8").read()
n = 0
for lang in sys.argv[2:]:
    f = re.search(r'<f p="' + re.escape(lang) + r'/[^"]*">(.*?)</f>', text, re.S)
    if not f:
        continue
    s = re.search(r'<s [^>]*n="(?:[^"]*::)?tangled(?:/\d+)?"[^>]*tangle="([0-9.]+)"', f.group(1))
    if s and float(s.group(1)) >= 6.0:
        n += 1
print(n)
PY
}

# ── the Minor languages ─────────────────────────────────────────────────────────────────────────────────────────────────────
R="$TMP/minor"
mkrepo "$R" $MINOR_LANGS || { echo "fixture repo failed"; exit 2; }
"$BIN" "$R" --metrics --top-k=10000000 --no-cache >"$TMP/m.xml" 2>/dev/null; mrc=$?
[ "$mrc" = 0 ] || no "(p) --metrics on the Minor fixture exited $mrc, want 0"
"$BIN" "$R" --quality-delta=HEAD~1..HEAD --quality-kinds=tangle --no-cache >"$TMP/qd.xml" 2>"$TMP/qd.err"; rc=$?
rows "$TMP/qd.xml" >"$TMP/rows.tsv"
nlang=$( set -- $MINOR_LANGS; echo $# )

seen=$( premise "$TMP/m.xml" $MINOR_LANGS )
[ "$seen" = "$nlang" ] && ok "(p) premise: tangled at or over the bar in --metrics in $seen of $nlang Minor languages" \
                       || no "(p) premise: tangled at or over the bar in only ${seen:-0} of $nlang Minor languages"

good=0
for L in $MINOR_LANGS; do
    t=$( tagof "$L" )
    line=$( awk -F'\t' -v d="$L" '$1 == d && $2 == "tangled"' "$TMP/rows.tsv" )
    if [ -z "$line" ]; then no "(m1) $L: no tangled row"; continue; fi
    IFS=$'\t' read -r _ _ gat sev why <<<"$line"
    want="minor: tangle does not gate for lang=$t yet, $( whyof "$L" )"
    if [ "$gat" != "1" ] && [ "$sev" = "minor" ] && [ "${why#*"$want"}" != "$why" ]; then   # a substring: the ratchet may append after it
        good=$(( good + 1 ))
    else
        no "(m1) $L: tangled row gating=$gat sev=$sev why=\"$why\""
    fi
done
[ "$good" = "$nlang" ] && ok "(m1) the tangled row is sev=minor with its reason in $good of $nlang Minor languages"

total=$( wc -l <"$TMP/rows.tsv" | tr -d ' ' )
gating=$( awk -F'\t' '$3 == "1"' "$TMP/rows.tsv" | wc -l | tr -d ' ' )
hdr=$( grep -o '<quality-delta [^>]*' "$TMP/qd.xml" | grep -o ' gating="[0-9]*"' | head -1 )
if [ "$total" -ge "$nlang" ] && [ "$gating" = "0" ] && [ "$hdr" = ' gating="0"' ] && [ "$rc" = "0" ]; then
    ok "(m2) $total tangle rows (the $nlang positives and the dispatch / pockets rows), 0 gating, header$hdr, exit $rc"
else
    no "(m2) rows=$total gating rows=$gating header=${hdr:-none} exit=$rc (want >= $nlang rows, 0 gating, exit 0)"; sed -n 1,3p "$TMP/qd.err"
fi

# ── gating controls: C++, Python and Go gate; Swift (Minor) beside them does not ───────────────────────────────────────────────────────
C="$TMP/ctl"
mkrepo "$C" Cpp Python Go Swift || { echo "fixture repo failed"; exit 2; }
"$BIN" "$C" --metrics --top-k=10000000 --no-cache >"$TMP/cm.xml" 2>/dev/null; cmrc=$?
[ "$cmrc" = 0 ] || no "(p) --metrics on the control fixture exited $cmrc, want 0"
"$BIN" "$C" --quality-delta=HEAD~1..HEAD --quality-kinds=tangle --no-cache >"$TMP/cqd.xml" 2>"$TMP/cqd.err"; crc=$?
"$BIN" "$C" --quality-delta=HEAD~1..HEAD --no-cache --json >"$TMP/cqd.json" 2>/dev/null; cjrc=$?   # --json takes no --quality-kinds
[ "$cjrc" = 2 ] || no "(j) --json exited $cjrc, want 2 (the C++ row gates, as the XML run does)"
rows "$TMP/cqd.xml" >"$TMP/crows.tsv"
seen=$( premise "$TMP/cm.xml" Cpp Python Go Swift )
[ "$seen" = "4" ] && ok "(p) premise: tangled at or over the bar in --metrics in C++, Python, Go and Swift" \
                  || no "(p) premise: tangled at or over the bar in only ${seen:-0} of C++, Python, Go, Swift"
gated=0
for L in Cpp Python Go; do
    line=$( awk -F'\t' -v d="$L" '$1 == d && $2 == "tangled"' "$TMP/crows.tsv" )
    IFS=$'\t' read -r _ _ gat sev why <<<"$line"
    if [ -n "$line" ] && [ "$gat" = "1" ] && [ "$sev" != "minor" ] && [ "${why#*minor:}" = "$why" ]; then gated=$(( gated + 1 ))
    else no "(g1) $L tangled row: gating=${gat:-none} sev=${sev:-none} why=\"${why:-}\""; fi
done
line=$( awk -F'\t' '$1 == "Swift" && $2 == "tangled"' "$TMP/crows.tsv" )
IFS=$'\t' read -r _ _ ggat gsev gwhy <<<"$line"
ngate=$( awk -F'\t' '$3 == "1"' "$TMP/crows.tsv" | wc -l | tr -d ' ' )
if [ "$gated" = "3" ] && [ -n "$line" ] && [ "$ggat" != "1" ] && [ "$gsev" = "minor" ] && [ "$crc" = "2" ] && [ "$ngate" -ge 3 ] \
   && grep -q "$ngate of them a tangled new function" "$TMP/cqd.err"; then
    ok "(g1) C++, Python and Go tangled rows gate, the Swift row is minor (why=\"$gwhy\"), exit $crc: $( head -1 "$TMP/cqd.err" | cut -c1-110 )"
else
    no "(g1) gating C++/Python/Go=$gated of 3, Swift gating=${ggat:-none} sev=${gsev:-none}, exit $crc"; sed -n 1,2p "$TMP/cqd.err"
fi

if python3 -I - "$TMP/cqd.json" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1], encoding="utf-8"))
def walk(o):
    if isinstance(o, dict):
        if o.get("kind") == "tangle":
            yield o
        for v in o.values():
            yield from walk(v)
    elif isinstance(o, list):
        for v in o:
            yield from walk(v)
rs = [r for r in walk(doc) if str(r.get("sym", "")).split("::")[-1] == "tangled"]
go = [r for r in rs if str(r.get("p", "")).startswith("Swift/")]
cpp = [r for r in rs if str(r.get("p", "")).startswith("Cpp/")]
ok = len(go) == 1 and go[0].get("sev") == "minor" and "lang=swift yet" in go[0].get("why", "") and not go[0].get("gating") \
     and len(cpp) == 1 and go[0] is not cpp[0] and cpp[0].get("gating") is True
if not ok:
    print("go:", go, "cpp:", cpp, file=sys.stderr)
sys.exit(0 if ok else 1)
PY
then
    ok "(j) --json: the Swift tangled row is sev minor with its reason, the C++ one gates"
else
    no "(j) --json disagrees with the XML rows"
fi

# ── the matrix: every language, every arm; then the rows against the grammars ──────────────────────────────────────────────────────
A="$TMP/all"
mkrepo "$A" || { echo "fixture repo failed"; exit 2; }
"$BIN" "$A" --metrics --top-k=10000000 --no-cache >"$TMP/am.xml" 2>/dev/null; amrc=$?
"$BIN" "$A" --quality-delta=HEAD~1..HEAD --quality-kinds=tangle --no-cache >"$TMP/aqd.xml" 2>/dev/null; aqrc=$?
{ [ "$amrc" = 0 ] && [ "$aqrc" = 2 ]; } || no "(a) all-language runs exited metrics=$amrc quality-delta=$aqrc, want 0 and 2"
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" matrix "$TMP/am.xml" "$TMP/aqd.xml" || fail=1
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" variants "$TMP/am.xml" "$TMP/aqd.xml" || fail=1
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" scope "$TMP/am.xml" || fail=1
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" wide "$TMP/am.xml" || fail=1
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" table "$ROOT" || fail=1
python3 -I "$ROOT/test/lib/tanglelangmatrix.py" drift "$ROOT" || fail=1

[ "$fail" = 0 ] && echo "tanglelangcheck: PASS" || echo "tanglelangcheck: FAIL"
exit "$fail"
