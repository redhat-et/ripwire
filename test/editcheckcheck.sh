#!/usr/bin/env bash
# editcheckcheck.sh — gate for --edit-check=SYM (B11/L5): the fast per-symbol
# post-edit contract check. "Did MY edit change a contract someone depends on" at edit time (--quality-delta
# answers the same question per-DIFF at commit time — this is the targeted, single-symbol entry point).
#
# Covers, per the plan's gate spec:
#   (a) body-only edit                       -> status="unchanged"
#   (b) param added                          -> status="contract-change" with correct was/now + the
#                                                incompatible caller flagged
#   (c) brand-new symbol                     -> status="new-symbol"
#   (d) unknown SYM                          -> refuses loudly (nonzero exit, stderr message)
#   determinism x3, clean-tree -> "unchanged", and a WARM-TIME LEDGER line (measured against a 100 ms reference on ripwire's own src/,
#   after the qheadsnap/qsnap HEAD-snapshot cache is primed).
#
# Operates on a private temp git repo (never touches the real repo). Needs git.
# Usage:  RIPWIRE_BIN=build/ripwire bash test/editcheckcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash …

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"   # BOTH seams: `bash test/editcheckcheck.sh asan/ripwire` and RIPWIRE_BIN=
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # make BIN absolute BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }

WORK="$( mktemp -d )"; SHRINK="$( mktemp -d )"; trap 'rm -rf "$WORK" "$SHRINK"' EXIT
mkdir -p "$WORK/src"
cat > "$WORK/src/a.cpp" <<'EOF'
int helper( int x ) { return x + 1; }
int useit( int a ) { return helper( a ); }
EOF
( cd "$WORK" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )

echo "editcheckcheck: BIN=$BIN  (temp git repo)"

# L1 (2026-09-19): the CLI default legend is compact (its root also carries schema= before sym=); these arms read the FULL
# legend's prose and pin the full-default <edit-check sym= spelling, so ec()/sec() ask for the full legend.
ec(){ _s="$1"; shift; ( cd "$WORK" && "$BIN" . --edit-check="$_s" --no-cache --legend=full "$@" 2>/dev/null ); }
ecrc(){ ( cd "$WORK" && "$BIN" . --edit-check="$1" --no-cache >/dev/null 2>&1; echo $? ); }

# ── (1) clean tree -> unchanged, exit 0, and lists the one known caller ────────────────────────────────
OUT1="$( ec helper )"
{ printf '%s' "$OUT1" | grep -q 'status="unchanged"' && [ "$( ecrc helper )" = 0 ]; } \
    && ok "clean tree: helper() -> status=unchanged, exit 0" \
    || { no "clean tree should report unchanged (exit $( ecrc helper ))"; printf '%s\n' "$OUT1"; }
# pull just the <c .../> caller rows out of the ELEMENT (not the leading <!-- comment -->, which itself
# prose-describes the incompatible="1" attribute and would false-positive a naive whole-output grep).
rows(){ printf '%s' "$1" | grep -oE '<c [^>]*/>'; }
# PAGE1-SITES (2026-12-23): the clean-tree verdict answer lists the callers' CALL SITES, <s l= in=> rows under <f p=>
srows(){ printf '%s' "$1" | grep -oE '<s l="[0-9]+" in="[^"]*">'; }
roothas(){ printf '%s' "$1" | grep -oE '<edit-check [^>]*>' | grep -q "$2"; }   # an attribute on the ROOT (the full legend names them in prose)
# PAGE1-SITES (2026-12-23; replaces lean-trio's foldPays ruling): on a clean tree the verdict answer lists the call SITE of
# every caller — useit()'s call on line 2 with its call line — in EVERY posture (L1), and nothing is left behind rows_next=.
OUT1C="$( cd "$WORK" && "$BIN" . --edit-check=helper --no-cache 2>/dev/null )"
OUT1L="$( ec helper --limit=1 )"
printf '%s' "$OUT1" | grep -q '<edit-check sym="helper"' && printf '%s' "$OUT1" | grep -q 'callers="1"' \
    && srows "$OUT1" | grep -q 'in="useit"' && printf '%s' "$OUT1" | grep -qF '<s l="2" in="useit"><![CDATA[int useit( int a ) { return helper( a ); }]]></s>' \
    && ! roothas "$OUT1" 'rows_next=' \
    && ok "clean tree: 1-hop caller useit() listed as its call site (line 2, call line), not flagged incompatible" \
    || { no "clean tree: caller listing wrong"; printf '%s\n' "$OUT1"; }
if srows "$OUT1C" | grep -q 'in="useit"' && ! roothas "$OUT1C" 'rows_next='; then
    ok "(1c) default (compact): the same site listed — the legend dial never moves the payload"
else
    no "(1c) default (compact): the one caller row was folded"; printf '%s\n' "$OUT1C"
fi
if rows "$OUT1L" | grep -q 'n="useit"' && printf '%s' "$OUT1L" | grep -q 'callers="1"' && ! roothas "$OUT1L" 'rows_next='; then
    ok "(1d) an explicit --limit is the full document: it lists the 1-hop caller useit()"
else
    no "(1d) the --limit call does not list useit()"; printf '%s\n' "$OUT1L"
fi
# (1f) the negative: a symbol with NO caller has no row to leave out, so it is the full document — no rows_next=, the
# full legend's fold sentence — in every posture.
OUT1Z="$( ec useit )"
if printf '%s' "$OUT1Z" | grep -q 'status="unchanged" defs="1" callers="0"' && ! roothas "$OUT1Z" 'rows_next=' \
   && printf '%s' "$OUT1Z" | grep -q 'defs_was=/defs_now='; then
    ok "(1f) a caller-less unchanged contract is the full document (no rows_next=)"
else
    no "(1f) a caller-less unchanged contract took the verdict-only shape"; printf '%s\n' "$OUT1Z"
fi

# ── (1v) idea #11's VERDICT-ONLY fold: only on a tree that IS its HEAD, only when it pays ─────────────────
# A private repo of its own (the (a)-(k) arms below edit $WORK). blend (TS) and compute (C) have 16 callers each, so the
# verdict line pays on a clean tree; mix has 3, so it does not. main.ts imports blend; calc.h prototypes compute.
FOLD="$( mktemp -d )"; trap 'rm -rf "$WORK" "$SHRINK" "$FOLD"' EXIT
mkdir -p "$FOLD/src"
{
    echo 'export function blend(a: number, b: number): number { return a + b; }'
    echo 'export function mix(a: number): number { return a * 2; }'
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do echo "export function t$i(): number { return blend($i, 1); }"; done
    for i in 1 2 3; do echo "export function m$i(): number { return mix($i); }"; done
} > "$FOLD/src/util.ts"
printf '%s\n' 'import { blend } from "./util";' 'export function go(): number { return blend(5, 6); }' > "$FOLD/src/main.ts"
echo 'int compute(int a, int b);' > "$FOLD/src/calc.h"
{
    echo '#include "calc.h"'
    echo 'int compute(int a, int b) { return a + b; }'
    echo 'int use1(void) { return compute(1, 2); }'
    for i in 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16; do echo "int use$i(void) { return compute($i, 1); }"; done
} > "$FOLD/src/calc.c"
( cd "$FOLD" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm init >/dev/null 2>&1 )
fec(){ _s="$1"; shift; ( cd "$FOLD" && "$BIN" . --edit-check="$_s" --no-cache "$@" 2>/dev/null ); }
fold_verdict(){   # LABEL OUT CALLERS — PAGE1-SITES: the verdict with every caller's site: callers= counted, CALLERS <s> rows, no <c> row, no rows_next=
    if printf '%s' "$2" | grep -q "status=\"unchanged\" defs=\"1\" callers=\"$3\"" && [ -z "$( rows "$2" )" ] \
       && [ "$( srows "$2" | wc -l | tr -d ' ' )" = "$3" ] && printf '%s' "$2" | grep -q "sites=\"$3\"" \
       && ! roothas "$2" 'rows_next=' && ! roothas "$2" 'callers_shown='; then ok "$1"; else no "$1"; printf '%s\n' "$2"; fi
}
fold_sites(){     # LABEL OUT IN — the sites answer: the caller IN listed as a site, no rows_next=
    if srows "$2" | grep -qF "in=\"$3\"" && ! roothas "$2" 'rows_next='; then ok "$1"; else no "$1"; printf '%s\n' "$2"; fi
}
fold_rows(){      # LABEL OUT ROW — the full document: the named row listed, no rows_next=
    if rows "$2" | grep -qF "$3" && ! roothas "$2" 'rows_next='; then ok "$1"; else no "$1"; printf '%s\n' "$2"; fi
}
F_TS="$( fec blend --legend=full )"; F_TSC="$( fec blend )"; F_C="$( fec compute )"
fold_verdict "(1v-a) clean tree, 16 callers, --legend=full: the unchanged verdict with all 16 sites" "$F_TS" 16
fold_verdict "(1v-a) clean tree, 16 callers, default (compact): the same 16 sites" "$F_TSC" 16
fold_verdict "(1v-a) clean tree, C compute (16 callers): the 16 sites" "$F_C" 16
printf '%s' "$F_TSC" | grep -qF '<f p="src/main.ts"><s l="2" in="go"><![CDATA[export function go(): number { return blend(5, 6); }]]></s></f>' \
    && ok "(1v-a) the main.ts:go site carries file, line, enclosing function and the call line" \
    || { no "(1v-a) the main.ts:go site row is not file + line + in= + call line"; printf '%s\n' "$F_TSC"; }
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$F_TSC" | xmllint --noout - 2>/dev/null && printf '%s' "$F_TS" | xmllint --noout - 2>/dev/null; then
        ok "(1e) the verdict-only answer is well-formed XML in both postures"
    else
        no "(1e) the verdict-only answer is not well-formed XML"
    fi
fi
F_TSL="$( fec blend --limit=16 )"
[ "$( rows "$F_TSL" | wc -l | tr -d ' ' )" = 16 ] && rows "$F_TSL" | grep -qF '<c n="go" p="src/main.ts:2"/>' \
    && ok "(1v-b) the --limit=16 full document lists all 16 caller rows, main.ts:go among them" \
    || { no "(1v-b) the --limit=16 call does not list the 16 callers"; printf '%s\n' "$F_TSL"; }
# (1v-m) lane lean2b (card #9 MCP-FOLD): the MCP edit_check verb takes the SAME verdict fold. Default: the verdict alone with
# rows_next= naming --limit=16 (= the verb's limit argument); limit=16: the 16 rows, byte-identical to the CLI --limit=16
# rows; 3 callers: the fold does not pay and the rows ride. RED on ffbec708: the MCP default lists all 16 rows.
mec(){ printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"edit_check","arguments":{"path":"%s","symbol":"%s"%s}}}\n' "$FOLD" "$1" "$2" \
       | "$BIN" --mcp --no-cache 2>/dev/null \
       | python3 -c 'import sys,json
for line in sys.stdin:
    try: d=json.loads(line)
    except Exception: continue
    c=(d.get("result") or {}).get("content")
    if c: print(c[0].get("text","")); break'; }
if command -v python3 >/dev/null 2>&1; then
    M_TS="$( mec blend '' )"; M_TSL="$( mec blend ',"limit":16' )"
    fold_verdict "(1v-m) MCP edit_check, clean tree, 16 callers: the same 16 sites" "$M_TS" 16
    [ "$( rows "$M_TSL" | wc -l | tr -d ' ' )" = 16 ] && [ "$( rows "$M_TSL" )" = "$( rows "$F_TSL" )" ] \
        && ok "(1v-m) MCP limit=16 lists the 16 caller rows, identical to the CLI --limit=16 rows" \
        || { no "(1v-m) MCP limit=16 does not reproduce the CLI rows"; printf '%s\n' "$M_TSL"; }
    fold_sites "(1v-m) MCP edit_check, 3 callers: m1's site listed" "$( mec mix '' )" m1
else
    printf '  SKIP  (1v-m) MCP fold (no python3)\n'
fi
# 3 callers: their sites ride in both postures
fold_sites "(1v-c) clean tree, 3 callers (default): m1's site listed" "$( fec mix )" m1
fold_sites "(1v-c) clean tree, 3 callers (--legend=full): the same there (L1)" "$( fec mix --legend=full )" m1
# ruling 1 (rv-lean-trio item 1): on a DIRTY tree every caller row rides. RED on 33873861 (folded into rows_next=):
#   TS — `export` dropped from blend: main.ts:go, the importer the edit breaks, is a row. (Was blind to TS publicness,
#        status "unchanged"; since api-surface-langs the check reads a TS export, so it is a public flip, change="public".)
#   C  — use1 edited to pass a wrong-type argument beside an unchanged prototype: never flagged, and use1 is a row.
#        (Was a wrong-ARITY edit; since EDIT-CHECK-ARITY a C call at the wrong count is flagged, so the unseen edit is a type.)
( cd "$FOLD" && sed 's/^export function blend/function blend/' src/util.ts > src/util.ts.new && mv src/util.ts.new src/util.ts )
F_D="$( fec blend )"
printf '%s' "$F_D" | grep -q 'status="contract-change"' && printf '%s' "$F_D" | grep -q 'public_was="1" public_now="0"' \
    && printf '%s' "$F_D" | grep -q 'at="[0-9a-f]*+dirty' \
    && fold_rows "(1v-d) dirty tree (TS export dropped, a public flip): every caller rides, main.ts:go listed" "$F_D" '<c n="go" p="src/main.ts:2"/>' \
    || { no "(1v-d) premise: the TS export drop should read as a public flip (public_was=1 public_now=0) on a +dirty tree"; printf '%s\n' "$F_D"; }
( cd "$FOLD" && git checkout -q src/util.ts \
  && sed 's/^int use1(void) { return compute(1, 2); }/int use1(void) { return compute("1", 2); }/' src/calc.c > src/calc.c.new && mv src/calc.c.new src/calc.c )
F_D="$( fec compute )"
printf '%s' "$F_D" | grep -q 'status="unchanged"' && ! printf '%s' "$F_D" | grep -q 'incompatible="1"' \
    && fold_rows "(1v-e) dirty tree (C caller with a wrong-type argument, unflagged): use1 listed" "$F_D" '<c n="use1" p="src/calc.c:3"/>' \
    || { no "(1v-e) premise: the wrong-type caller should be unflagged under unchanged"; printf '%s\n' "$F_D"; }
( cd "$FOLD" && git checkout -q src/calc.c && echo 'int stray;' > src/stray.c )
# the near miss: an UNTRACKED file alone is a working-tree change too (at= says +dirty), so the rows ride
fold_rows "(1v-f) an untracked file alone (+dirty): the rows ride" "$( fec compute )" '<c n="use1" p="src/calc.c:3"/>'
rm -f "$FOLD/src/stray.c"
# (1v-h) fix round 2 (rv-lean-trio2 nit b): an edit git status cannot see — the caller's file marked skip-worktree, or
# assume-unchanged, then edited to a wrong-type argument — leaves at= clean, so the stamp alone would fold the unflagged use1 row.
# The fold also refuses on any such index bit (quality.h indexHidesTrackedContent, the probe the qd identity basis uses).
# RED on 9bd8528a: the verdict alone, use1 folded into rows_next=.
for bit in skip-worktree assume-unchanged; do
    ( cd "$FOLD" && git update-index --"$bit" src/calc.c \
      && sed 's/^int use1(void) { return compute(1, 2); }/int use1(void) { return compute("1", 2); }/' src/calc.c > src/calc.c.new \
      && cat src/calc.c.new > src/calc.c && rm -f src/calc.c.new )
    F_H="$( fec compute )"
    if [ -n "$( cd "$FOLD" && git status --porcelain )" ] || ! printf '%s' "$F_H" | grep -q 'status="unchanged"' \
       || printf '%s' "$F_H" | grep -q 'at="[0-9a-f]*+dirty' || ! grep -q 'compute("1", 2)' "$FOLD/src/calc.c"; then
        no "(1v-h) premise ($bit): git status should be silent, at= clean and the edit on disk"; printf '%s\n' "$F_H"
    else
        fold_rows "(1v-h) $bit + an edited caller (git status silent): the rows ride, use1 listed" "$F_H" '<c n="use1" p="src/calc.c:3"/>'
    fi
    ( cd "$FOLD" && git update-index --no-"$bit" src/calc.c && git checkout -q src/calc.c )
done
fold_verdict "(1v-g) back at HEAD: the sites answer again" "$( fec compute )" 16
# ── (1v-p) PAGE1-SITES (lane page1-editcheck, 2026-12-23): page 1 carries the caller SITES, or K of N in words + the call ──
# A repo of 90 callers whose call lines are long, so their sites pass the 6000-byte site budget. Page 1 must list whole callers
# only, say "K of 90 callers shown" with the exact --offset call in rows_next= and in the <more> line, and the chain of those
# calls must list every caller exactly once and every site of --uses. RED on b9ee05807: the verdict alone (no site row) with
# rows_next= naming --limit=90. Premise: the chain saw sites at all and page 1 was cut (each FAILs on zero).
PAGEP="$( mktemp -d )"; trap 'rm -rf "$WORK" "$SHRINK" "$FOLD" "$PAGEP"' EXIT
mkdir -p "$PAGEP/src"
{
    echo 'def target(value, label=None):'
    echo '    return value'
    for i in $( seq 1 90 ); do
        printf 'def caller_%02d():\n    return target("a fairly long literal argument so the call line carries real bytes %02d", label="x")\n' "$i" "$i"
    done
} > "$PAGEP/src/m.py"
( cd "$PAGEP" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm init >/dev/null 2>&1 )
pec(){ ( cd "$PAGEP" && "$BIN" . --edit-check=target --no-cache "$@" 2>/dev/null ); }
P1="$( pec )"; P1B="$( printf '%s' "$P1" | wc -c | tr -d ' ' )"
K1="$( printf '%s' "$P1" | grep -o 'callers_shown="[0-9]*"' | grep -o '[0-9]*' )"
if [ -n "$K1" ] && [ "$K1" -gt 0 ] && [ "$K1" -lt 90 ] && [ "$( srows "$P1" | wc -l | tr -d ' ' )" = "$K1" ] \
   && printf '%s' "$P1" | grep -qF "rows_next=\"--edit-check=target --offset=$K1\"" \
   && printf '%s' "$P1" | grep -qF "<more>$K1 of 90 callers shown (callers 1-$K1); the remaining $(( 90 - K1 )): --edit-check=target --offset=$K1</more>" \
   && [ "$P1B" -le 8000 ]; then
    ok "(1v-p) 90 long callers: page 1 lists $K1 whole callers' sites ($P1B B <= 8000) and says K of N with the --offset call"
else
    no "(1v-p) page 1 is not K whole callers + 'K of 90 callers shown' + the --offset call (callers_shown=${K1:-none}, $P1B B)"; printf '%s\n' "$P1" | head -c 3000; echo
fi
# walk rows_next= to the end: every caller once, every site of --uses once
PAGES=0; CHAIN="$P1"; ALL_IN=""; NEXT="x"
while [ -n "$NEXT" ] && [ "$PAGES" -lt 40 ]; do
    PAGES=$(( PAGES + 1 ))
    ALL_IN="$ALL_IN$( srows "$CHAIN" | sed 's/.*in="\([^"]*\)".*/\1/' )
"
    NEXT="$( printf '%s' "$CHAIN" | grep -o 'rows_next="[^"]*"' | sed 's/rows_next="--edit-check=target //; s/"$//' )"
    [ -n "$NEXT" ] && CHAIN="$( pec $NEXT )"
done
GOT="$( printf '%s' "$ALL_IN" | grep -c . )"; UNIQ="$( printf '%s' "$ALL_IN" | grep . | sort -u | wc -l | tr -d ' ' )"
USES="$( cd "$PAGEP" && "$BIN" . --uses=target --no-cache 2>/dev/null | grep -o '<u role="call"' | wc -l | tr -d ' ' )"
if [ "$GOT" -eq 0 ] || [ "$PAGES" -lt 2 ]; then
    no "(1v-p) premise: the chain saw $GOT sites over $PAGES pages (want > 0 sites and a cut page 1)"
elif [ "$GOT" = 90 ] && [ "$UNIQ" = 90 ] && [ "$USES" = 90 ]; then
    ok "(1v-p) the rows_next= chain ($PAGES pages) lists all 90 callers once, = the 90 call sites of --uses"
else
    no "(1v-p) the chain lists $GOT sites / $UNIQ distinct callers over $PAGES pages; --uses has $USES call sites (want 90/90/90)"
fi
# fix round 2 (rv-lean-trio2 nit d, checklist 14): an ABSENCE is read only off a run that answered — rc 0, the helper root,
# and its useit row — never off an empty or refused OUT1.
if [ "$( ecrc helper )" != 0 ] || ! printf '%s' "$OUT1" | grep -q '<edit-check sym="helper"' || ! srows "$OUT1" | grep -q 'in="useit"'; then
    no "clean tree: precision premise — helper should answer (rc 0) with its useit site"; printf '%s\n' "$OUT1"
elif printf '%s' "$OUT1" | grep -oE '<(c|s) [^>]*>' | grep -q 'incompatible="1"'; then
    no "clean tree: caller wrongly flagged incompatible (precision)"
else
    ok "clean tree: no false-positive incompatible flag"
fi

# ── (a) body-only edit -> unchanged (the contract is params+publicness, NOT the body) ──────────────────
cat > "$WORK/src/a.cpp" <<'EOF'
int helper( int x ) { return x + 2; }
int useit( int a ) { return helper( a ); }
EOF
OUTA="$( ec helper )"
{ printf '%s' "$OUTA" | grep -q 'status="unchanged"' && [ "$( ecrc helper )" = 0 ]; } \
    && ok "(a) body-only edit -> status=unchanged" \
    || { no "(a) body-only edit should stay unchanged"; printf '%s\n' "$OUTA"; }

# ── (b) param added -> contract-change, correct was/now, incompatible caller flagged ────────────────────
cat > "$WORK/src/a.cpp" <<'EOF'
int helper( int x, int y ) { return x + y; }
int useit( int a ) { return helper( a ); }
EOF
OUTB="$( ec helper )"
printf '%s' "$OUTB" | grep -q 'status="contract-change"' \
    && ok "(b) param added -> status=contract-change" || { no "(b) expected contract-change"; printf '%s\n' "$OUTB"; }
printf '%s' "$OUTB" | grep -q 'params_was="1" params_now="2"' \
    && ok "(b) correct params was/now (1 -> 2)" || { no "(b) wrong params was/now"; printf '%s\n' "$OUTB"; }
printf '%s' "$OUTB" | grep -q 'public_was="0" public_now="0"' \
    && ok "(b) publicness reported, unchanged (0 -> 0)" || { no "(b) publicness was/now missing/wrong"; printf '%s\n' "$OUTB"; }
rows "$OUTB" | grep -q 'n="useit".*incompatible="1"' \
    && ok "(b) the now-incompatible caller useit() is flagged" || { no "(b) incompatible caller not flagged"; printf '%s\n' "$OUTB"; }
if [ "$( ecrc helper )" = 0 ]; then ok "(b) contract-change still exits 0 (a report, not a gate)"; else no "(b) unexpected nonzero exit"; fi

# ── (c) brand-new symbol -> new-symbol, zero callers ─────────────────────────────────────────────────
cat >> "$WORK/src/a.cpp" <<'EOF'
int brandnew( int z ) { return z; }
EOF
OUTC="$( ec brandnew )"
printf '%s' "$OUTC" | grep -q 'status="new-symbol"' \
    && ok "(c) brand-new symbol -> status=new-symbol" || { no "(c) expected new-symbol"; printf '%s\n' "$OUTC"; }
printf '%s' "$OUTC" | grep -q 'callers="0"' \
    && ok "(c) brand-new symbol has zero callers" || { no "(c) unexpected callers on a brand-new symbol"; printf '%s\n' "$OUTC"; }
# train 27 (checklist 14, the (e) sibling): the absence is read only off the brandnew root, never off an empty answer.
if ! printf '%s' "$OUTC" | grep -qE '<edit-check [^>]*sym="brandnew"'; then
    no "(c) premise: no <edit-check sym=\"brandnew\"> answer (an empty answer must not read as 'omits was/now')"
elif printf '%s' "$OUTC" | grep -q 'params_was='; then
    no "(c) new-symbol should not report was/now (nothing to compare against)"
else
    ok "(c) new-symbol correctly omits was/now"
fi

# ── (d) unknown SYM -> refuses loudly (nonzero exit, a stderr message, never a crash / empty map) ──────
ERR_OUT="$( cd "$WORK" && "$BIN" . --edit-check=totallyNoSuchSymbol --no-cache 2>&1 >/dev/null )"
ERR_RC="$( ecrc totallyNoSuchSymbol )"
{ [ "$ERR_RC" -ne 0 ] && printf '%s' "$ERR_OUT" | grep -qi 'not found'; } \
    && ok "(d) unknown SYM refuses loudly (exit $ERR_RC, stderr names it)" \
    || { no "(d) unknown SYM should refuse loudly"; printf 'rc=%s err=%s\n' "$ERR_RC" "$ERR_OUT"; }

# ── determinism x3 (fixed tree state = the current (b) edit) ────────────────────────────────────────────
D1="$( ec helper )"; D2="$( ec helper )"; D3="$( ec helper )"
{ [ "$D1" = "$D2" ] && [ "$D2" = "$D3" ]; } \
    && ok "deterministic (byte-identical x3)" || no "non-deterministic --edit-check output"

# ── xml well-formed ──────────────────────────────────────────────────────────────────────────────────
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$D1" | xmllint --noout - 2>/dev/null; then ok "xml well-formed"; else no "xml malformed"; fi
else
    printf '  SKIP  xml well-formed (no xmllint)\n'
fi

# ── file:name disambiguation (reuse of the --around/--lego resolveFocus path) ───────────────────────────
mkdir -p "$WORK/src2"
cat > "$WORK/src2/dup.cpp" <<'EOF'
int shared_name( int q ) { return q; }
EOF
( cd "$WORK" && git add -A && git commit -qm "add src2" >/dev/null 2>&1 )
OUTF="$( cd "$WORK" && "$BIN" . --edit-check="src2/dup.cpp:shared_name" --no-cache 2>/dev/null )"
printf '%s' "$OUTF" | grep -q 'sym="shared_name"' \
    && ok "file:name disambiguation resolves the qualified symbol" \
    || { no "file:name disambiguation failed"; printf '%s\n' "$OUTF"; }

# ── (e) §B11.3 THE OVERLOAD FOLD IS DISCLOSED ──────────────────────────────────────────────────────────
# This verb collapses every same-(file,scope,name) definition into ONE contract and reports params_was/
# params_now as the MAX over that set. The failure this arm pins: a purely ADDITIVE overload — a new, WIDER
# definition beside an unchanged one, where no existing call site breaks — used to read exactly like a
# widened single definition (status="contract-change") while carrying zero incompatible rows, p= naming the
# definition that did NOT change, and no defs= at all. The two shapes must be tellable apart from the output.
defs_of(){ printf '%s' "$1" | sed 's/.*-->//' | grep -oE '<edit-check [^>]*' | grep -oE 'defs="[0-9]+"'; }
defrows(){ printf '%s' "$1" | sed 's/.*-->//' | grep -oE '<def [^>]*/>'; }
incompat_attr(){ printf '%s' "$1" | sed 's/.*-->//' | grep -oE '<edit-check [^>]*' | grep -oE 'incompatible="[0-9]+"'; }

mkdir -p "$WORK/ovl"
cat > "$WORK/ovl/o.cpp" <<'EOF'
int folded( int x ) { return x; }
int callsit( int a ) { return folded( a ); }
EOF
( cd "$WORK" && git add -A && git commit -qm "ovl base" >/dev/null 2>&1 )
# ADDITIVE: the 1-param definition is untouched; a 3-param sibling appears beside it.
cat > "$WORK/ovl/o.cpp" <<'EOF'
int folded( int x ) { return x; }
int folded( int x, int y, int z ) { return x + y + z; }
int callsit( int a ) { return folded( a ); }
EOF
OUTE="$( ec folded )"
[ "$( defs_of "$OUTE" )" = 'defs="2"' ] \
    && ok "(e) additive overload: the fold is disclosed as defs=\"2\"" \
    || { no "(e) additive overload must disclose defs=\"2\" (the MAX over a 2-definition set)"; printf '%s\n' "$OUTE"; }
[ "$( incompat_attr "$OUTE" )" = 'incompatible="0"' ] \
    && ok "(e) additive overload: root incompatible=\"0\" — the zero is a NUMBER, not an absence" \
    || { no "(e) root incompatible= count missing or wrong on the additive shape"; printf '%s\n' "$OUTE"; }
printf '%s' "$OUTE" | grep -q 'params_was="1" params_now="3"' \
    && ok "(e) additive overload: was/now still the MAX pair (1 -> 3)" || { no "(e) wrong was/now"; printf '%s\n' "$OUTE"; }
# the DISAMBIGUATOR: a def row still carrying the baseline's own parameter count proves nothing existing
# widened. Without the rows, this shape is byte-shaped like a real break.
{ [ "$( defrows "$OUTE" | wc -l | tr -d ' ' )" = 2 ] \
  && defrows "$OUTE" | grep -q 'params="1"' && defrows "$OUTE" | grep -q 'params="3"'; } \
    && ok "(e) additive overload: both folded definitions listed, one still at params=\"1\"" \
    || { no "(e) def rows missing — an additive overload is indistinguishable from a widened definition"; printf '%s\n' "$OUTE"; }
# train 27 (lean-trio signoff, checklist 14): the ABSENCE is read only off a run that answered — rc 0, the folded root and its
# callsit row — never off an empty or refused OUTE (a refusing binary printed nothing here and this arm said ok).
if [ "$( ecrc folded )" != 0 ] || ! printf '%s' "$OUTE" | grep -qE '<edit-check [^>]*sym="folded"' || ! rows "$OUTE" | grep -q 'n="callsit"'; then
    no "(e) additive overload: precision premise — folded should answer (rc 0) with its callsit row"; printf '%s\n' "$OUTE"
elif rows "$OUTE" | grep -q 'incompatible="1"'; then
    no "(e) additive overload wrongly flags a caller (no existing definition changed)"
else
    ok "(e) additive overload: no caller flagged (precision)"
fi

# the CONTRAST shape: one definition genuinely widened. Same status, and everything else must differ.
cat > "$WORK/ovl/o.cpp" <<'EOF'
int folded( int x, int y ) { return x + y; }
int callsit( int a ) { return folded( a ); }
EOF
OUTW="$( ec folded )"
{ [ "$( defs_of "$OUTW" )" = 'defs="1"' ] && [ "$( incompat_attr "$OUTW" )" = 'incompatible="1"' ] \
  && [ -z "$( defrows "$OUTW" )" ]; } \
    && ok "(e) widened single definition: defs=\"1\", incompatible=\"1\", no def rows" \
    || { no "(e) the widened-definition contrast shape is wrong"; printf '%s\n' "$OUTW"; }
{ printf '%s' "$OUTE" | grep -q 'status="contract-change"' && printf '%s' "$OUTW" | grep -q 'status="contract-change"'; } \
    && ok "(e) both shapes report status=contract-change — which is WHY the fold has to be disclosed" \
    || no "(e) expected contract-change on both shapes"

# defs= is UNCONDITIONAL: absent-at-1 would mean a reader never learns the attribute exists.
{ defs_of "$OUT1" | grep -q 'defs="1"' && defs_of "$OUTC" | grep -q 'defs="1"'; } \
    && ok "(e) defs= present on status=unchanged AND status=new-symbol, not only on contract-change" \
    || { no "(e) defs= must be emitted unconditionally"; printf 'unchanged=%s new=%s\n' "$( defs_of "$OUT1" )" "$( defs_of "$OUTC" )"; }

# ARITHMETIC, not prose: root incompatible= == the number of flagged <c> rows, on every shape seen so far.
arith_ok=1
for _o in "$OUT1" "$OUTA" "$OUTB" "$OUTC" "$OUTE" "$OUTW"; do
    _claim="$( incompat_attr "$_o" | grep -oE '[0-9]+' )"
    _real="$( rows "$_o" | grep -c 'incompatible="1"' )"
    [ "${_claim:-x}" = "$_real" ] || { arith_ok=0; printf '    claim=%s real=%s in: %s\n' "$_claim" "$_real" "$_o"; }
done
[ "$arith_ok" = 1 ] && ok "(e) root incompatible= equals the flagged <c> row count on all 6 shapes" \
                     || no "(e) root incompatible= disagrees with its own rows"

# the LEGEND must define both new attributes and the def row — an undefined attribute is the §A10.11 class.
LEG="$( printf '%s' "$OUTE" | grep -oE '<!--.*-->' )"
{ printf '%s' "$LEG" | grep -q 'defs=' && printf '%s' "$LEG" | grep -q 'incompatible=' \
  && printf '%s' "$LEG" | grep -qi 'def row'; } \
    && ok "(e) legend defines defs=, incompatible= and the def row" \
    || { no "(e) legend does not define the disclosure vocabulary it emits"; printf '%s\n' "$LEG"; }

# (f) MCP PARITY — the MCP edit_check verb and the CLI share editCheckBundleText, so the disclosure must
# arrive on both surfaces without a second implementation. Compare the ELEMENT (roots differ by spelling).
if command -v python3 >/dev/null 2>&1; then
    cat > "$WORK/ovl/o.cpp" <<'EOF'
int folded( int x ) { return x; }
int folded( int x, int y, int z ) { return x + y + z; }
int callsit( int a ) { return folded( a ); }
EOF
    MCP_OUT="$( printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"edit_check","arguments":{"path":"%s","symbol":"folded"}}}\n' "$WORK" \
                | "$BIN" --mcp 2>/dev/null \
                | python3 -c 'import sys,json
for line in sys.stdin:
    line=line.strip()
    if not line: continue
    try: d=json.loads(line)
    except Exception: continue
    c=d.get("result",{}).get("content")
    if c: print(c[0].get("text",""))' )"
    { [ "$( defs_of "$MCP_OUT" )" = 'defs="2"' ] && [ "$( incompat_attr "$MCP_OUT" )" = 'incompatible="0"' ] \
      && [ "$( defrows "$MCP_OUT" | wc -l | tr -d ' ' )" = 2 ]; } \
        && ok "(f) MCP edit_check carries the SAME fold disclosure (defs, incompatible, def rows)" \
        || { no "(f) MCP arm drifted from the CLI on the fold disclosure"; printf '%s\n' "$MCP_OUT"; }
else
    printf '  SKIP  (f) MCP parity (no python3)\n'
fi

# ── (g) THE FOLD'S OTHER DIRECTION — an overload REMOVED below the MAX ─────────────────────────────────
# Arm (e) covers the fold's FALSE ALARM: an added wider overload raises params_now and nothing broke. The
# same MAX has a second consequence, opposite in direction and strictly more dangerous — a FALSE
# REASSURANCE. Deleting an overload whose parameter count is BELOW the max leaves params_was == params_now
# on both sides of the comparison, so the folded pair reports no movement at all, while the call site that
# used the deleted definition no longer compiles. The verb's whole value is the headline word, and
# status="unchanged" printed beside incompatible="1" is a document contradicting itself.
#
# Its own git repo, so no other arm's committed baseline is disturbed and this one cannot inherit theirs.
mkdir -p "$SHRINK/s"
cat > "$SHRINK/s/s.cpp" <<'EOF'
int widget( int a ) { return a; }
int widget( int a, int b ) { return a + b; }
int callerOne( void ) { return widget( 1 ); }
int callerTwo( void ) { return widget( 1, 2 ); }
EOF
( cd "$SHRINK" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )
sec(){ ( cd "$SHRINK" && "$BIN" . --edit-check="$1" --no-cache --legend=full 2>/dev/null ); }

OUTG0="$( sec widget )"
{ printf '%s' "$OUTG0" | grep -q 'status="unchanged"' && [ "$( defs_of "$OUTG0" )" = 'defs="2"' ] \
  && [ "$( incompat_attr "$OUTG0" )" = 'incompatible="0"' ]; } \
    && ok "(g) shrink baseline: two overloads, both call sites fine -> unchanged, defs=\"2\", incompatible=\"0\"" \
    || { no "(g) the shrink arm's committed baseline is not the shape it needs"; printf '%s\n' "$OUTG0"; }

# working tree: delete ONLY the 1-arg overload. callerOne no longer compiles; the MAX is still 2.
cat > "$SHRINK/s/s.cpp" <<'EOF'
int widget( int a, int b ) { return a + b; }
int callerOne( void ) { return widget( 1 ); }
int callerTwo( void ) { return widget( 1, 2 ); }
EOF
OUTG="$( sec widget )"

# the EVIDENCE half: the break really is proven and named, so the arm below is about the HEADLINE only.
{ [ "$( incompat_attr "$OUTG" )" = 'incompatible="1"' ] && rows "$OUTG" | grep -q 'n="callerOne".*incompatible="1"'; } \
    && ok "(g) overload removed: callerOne is flagged incompatible=\"1\"" \
    || { no "(g) the removal did not produce the proven-incompatible caller this arm is built on"; printf '%s\n' "$OUTG"; }
# the arm would pass for the wrong reason if the folded MAX pair had MOVED — then ANY status would be honest
# and the shape would prove nothing. Pin that it did not: both sides are the surviving max.
printf '%s' "$OUTG" | grep -q 'params_was="2" params_now="2"' \
    && ok "(g) the folded MAX pair is blind to the removal (params_was=\"2\" params_now=\"2\") — which is the point" \
    || { no "(g) params_was/params_now moved, so this shape no longer isolates the MAX's blind spot"; printf '%s\n' "$OUTG"; }
# THE ARM.
printf '%s' "$OUTG" | grep -q 'status="unchanged"' \
    && { no "(g) status=\"unchanged\" on a shrunk definition set — the MAX's blind spot is still the verdict's"; printf '%s\n' "$OUTG"; } \
    || ok "(g) a shrunk definition set is not reported as unchanged"
# defs_was is the WAS-VS-NOW fact that carries it, and the root's defs= is its now half.
{ printf '%s' "$OUTG" | grep -q 'defs_was="2" defs_now="1"' && [ "$( defs_of "$OUTG" )" = 'defs="1"' ]; } \
    && ok "(g) defs_was=\"2\" defs_now=\"1\" against defs=\"1\" — the cardinality the MAX cannot express" \
    || { no "(g) defs_was= missing or not the baseline cardinality"; printf '%s\n' "$OUTG"; }
printf '%s' "$OUTG" | grep -q 'change="defs,broken-callers"' \
    && ok "(g) change= names the fact that carried the verdict, with the flagged caller as corroboration" \
    || { no "(g) change= must name defs first and broken-callers as corroboration"; printf '%s\n' "$OUTG"; }

# THE COROLLARY, and the reason broken-callers is not a verdict-carrier of its own: incompatible= is measured
# against the CURRENT definitions from NAME-BASED call edges, so it is nonzero on this repo's own clean tree
# (a `find` method: 151 flagged of 169 callers, nothing edited). If that count alone moved the headline, an
# untouched checkout would report contract-change. Asserted live on the repo, and it FAILS rather than skips
# if the selector stops resolving — a pin that quietly stops measuring is trap #20.
#
# The extraction must come from the ROOT ELEMENT, not from the whole document. incompatible= appears twice
# over: once on <edit-check> as the COUNT, and once per flagged <c> row as the per-caller flag. A whole-
# document `grep -oE` therefore returned 152 lines here ("151" followed by 151 "1"s), `[ -gt ]` failed with
# "integer expression expected", and the arm fell into its own else branch and printed
# `PASS … reports incompatible="0"` — the exact opposite of the measured 151, on every run since it was
# written, and only ever in the case the arm exists to cover (a document with flagged rows in it). Anchored
# to the root element, which is also the only place the COUNT lives.
if [ -d "$ROOT/src" ] && [ -e "$ROOT/.git" ]; then
    # rc and stderr are PRESERVED (the P4 lesson): a sanitizer abort, a refusal and a genuinely
    # unresolvable pin are three different failures, and 2>/dev/null once collapsed them into the
    # misleading "no longer resolves" message below (CI round 3, asan/x86-64).
    _gerr="$WORK/arm_g_stderr"
    OUTR="$( cd "$ROOT" && "$BIN" . --edit-check=src/graph.h:find 2>"$_gerr" | sed 's/.*-->//' )"; _grc=$?
    if ! printf '%s' "$OUTR" | grep -q '<edit-check '; then
        no "(g) the clean-tree pin produced no <edit-check element (rc=$_grc, stdout bytes=${#OUTR}) — crash, refusal, or the pin src/graph.h:find no longer resolves"
        printf '    [arm-g] stderr follows (first 15 lines):\n'; head -15 "$_gerr" | sed 's/^/    [arm-g] /'
    else
        _ric="$( printf '%s' "$OUTR" | grep -oE '<edit-check [^>]*' | grep -oE 'incompatible="[0-9]+"' | grep -oE '[0-9]+' )"
        if ! printf '%s' "${_ric:-}" | grep -qE '^[0-9]+$'; then
            no "(g) the clean-tree pin could not read ONE incompatible= count off the root element (got: ${_ric:-<empty>})"
        elif [ "$_ric" -gt 0 ]; then
            printf '%s' "$OUTR" | grep -q 'change="broken-callers"' \
                && { no "(g) a flagged-caller count alone moved the headline on an unedited definition (incompatible=$_ric)"; printf '%s\n' "$OUTR"; } \
                || ok "(g) incompatible=\"$_ric\" on an unedited definition does NOT carry the headline by itself"
        else
            ok "(g) the repo pin resolves and reports incompatible=\"0\" (nothing to corroborate)"
        fi
    fi
else
    printf '  SKIP  (g) clean-tree pin (not running inside the ripwire repo checkout)\n'
fi

# change= is defined in the legend and is emitted ONLY where it means something.
{ printf '%s' "$OUTG" | grep -oE '<!--.*-->' | grep -q 'change='; } \
    && ok "(g) legend defines change=" || { no "(g) change= is emitted but never defined"; }
{ printf '%s' "$OUTG" | grep -oE '<!--.*-->' | grep -q 'defs_was='; } \
    && ok "(g) legend defines defs_was=" || { no "(g) defs_was= is emitted but never defined"; }
for _u in "$OUT1" "$OUTA" "$OUTG0"; do
    printf '%s' "$_u" | sed 's/.*-->//' | grep -qE 'change=|defs_was=|defs_now=' \
        && { no "(g) change=/defs_was= leaked onto an unchanged document (they describe a contract-change only)"; break; }
done
printf '%s' "$OUT1$OUTA$OUTG0" | sed 's/<!--[^>]*-->//g' | grep -qE 'change=|defs_was=' \
    || ok "(g) change=/defs_was= absent on every status=unchanged document"

# (h) MCP PARITY on the shrink shape — both surfaces call the one bundle assembler, so the escalated
# verdict must arrive on both without a second implementation. Structural, and gated rather than assumed.
if command -v python3 >/dev/null 2>&1; then
    MCPG="$( printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"edit_check","arguments":{"path":"%s","symbol":"widget"}}}\n' "$SHRINK" \
             | "$BIN" --mcp 2>/dev/null \
             | python3 -c 'import sys,json
for line in sys.stdin:
    line=line.strip()
    if not line: continue
    try: d=json.loads(line)
    except Exception: continue
    c=d.get("result",{}).get("content")
    if c: print(c[0].get("text",""))' )"
    { printf '%s' "$MCPG" | grep -q 'incompatible="1"' && ! printf '%s' "$MCPG" | sed 's/.*-->//' | grep -q 'status="unchanged"' \
      && printf '%s' "$MCPG" | grep -q 'defs_was="2" defs_now="1"' && printf '%s' "$MCPG" | grep -q 'change="defs,broken-callers"'; } \
        && ok "(h) MCP edit_check reports the same escalated verdict on the shrink shape" \
        || { no "(h) MCP arm drifted from the CLI on the removed-overload shape"; printf '%s\n' "$MCPG"; }
else
    printf '  SKIP  (h) MCP parity on the shrink shape (no python3)\n'
fi

# ── (i) THE IMPLICIT-RECEIVER EXEMPTION THE LEGEND PROMISES MUST ACTUALLY FIRE ─────────────────────────
# The legend says a variadic, defaulted or implicit-receiver definition is never flagged. For Python that
# promise was unreachable: the exemption keys on kind==Method, and Python's tags.scm captures every `def` —
# including one nested in a class — as @definition.function, so a method arrived with a FIXED arity whose
# `params` counts the `self` the call site never writes. `self.bump( 2 )` was measured against `def bump(
# self, k )` and came back one argument short. Measured before the fix: 12 of the 19 nonzero incompatible=
# counts across this repo's 1378 function/method definitions on an untouched, compiling tree were this shape.
#
# Two arms, and the SECOND is the one that stops the fix from being a delete-the-feature: the exemption is
# scoped to definitions that really carry an implicit receiver, so a module-level Python function called with
# the wrong number of arguments must STILL be flagged. An exemption that silences both would pass arm 1 while
# destroying the signal.
#
# Own temp corpus, written by the gate: adding a fixture FILE to test/ would move the repo's own files=/
# symbols= counts, and a corpus the gate controls is also the only kind that cannot drift out from under the
# assertion as the repo grows (trap #31). Non-git root -> status="new-symbol"; the caller flags this arm reads
# are computed from the working tree either way, so no commit is needed.
PYFIX="$( mktemp -d )"
cat > "$PYFIX/mod.py" <<'EOF'
class Widget:
    def __init__( self ):
        self.n = 0

    def bump( self, k ):
        self.n = self.n + k

    def run( self ):
        self.bump( 2 )


def freefn( a, b ):
    return a + b


def caller():
    return freefn( 1 )
EOF
pyec(){ "$BIN" "$PYFIX" --edit-check="$1" --no-cache 2>/dev/null; }

OUTI_M="$( pyec mod.py:bump )"
OUTI_F="$( pyec mod.py:freefn )"
# (h2) 2026-09-06 (stranger audit): $PYFIX is not a git repository, and until today that answered
# status="new-symbol" for a symbol that plainly exists — a false contract claim on any tarball or export.
# No HEAD means no comparison: status="no-baseline", no was/now, and never "new-symbol".
if printf '%s' "$OUTI_F" | grep -q 'status="no-baseline"'; then
    ok "(h2) non-git root -> status=\"no-baseline\" (nothing compared, nothing claimed)"
else
    no "(h2) non-git root did not answer no-baseline: $( printf '%s' "$OUTI_F" | grep -o 'status="[^"]*"' )"
fi
# train 27 (checklist 14, the (e) sibling): the absence is read only off the freefn root, never off an empty answer.
if ! printf '%s' "$OUTI_F" | grep -qE '<edit-check [^>]*sym="freefn"'; then
    no "(h2) premise: no <edit-check sym=\"freefn\"> answer (an empty answer must not read as 'never says new-symbol')"
elif printf '%s' "$OUTI_F" | grep -q 'status="new-symbol"'; then
    no "(h2) non-git root still calls an existing symbol new-symbol"
else
    ok "(h2) non-git root never says new-symbol"
fi
# both selectors must resolve, or the two arms below assert nothing (trap #20: a pin that stops measuring).
if ! printf '%s%s' "$OUTI_M" "$OUTI_F" | grep -q '<edit-check '; then
    no "(i) the Python fixture did not resolve — the implicit-receiver arms measured nothing"
else
    { [ "$( incompat_attr "$OUTI_M" )" = 'incompatible="0"' ] && printf '%s' "$OUTI_M" | grep -q 'callers="1"'; } \
        && ok "(i) self.bump( 2 ) against def bump( self, k ) is NOT flagged — the implicit receiver is exempt, and the caller is still seen" \
        || { no "(i) an implicit-self call is flagged incompatible — the exemption the legend promises does not fire"; printf '%s\n' "$OUTI_M"; }
    { [ "$( incompat_attr "$OUTI_F" )" = 'incompatible="1"' ] && rows "$OUTI_F" | grep -q 'n="caller".*incompatible="1"'; } \
        && ok "(i) freefn( 1 ) against a module-level def freefn( a, b ) IS still flagged — the exemption is scoped, not an off-switch" \
        || { no "(i) the exemption silenced a genuinely wrong arity on a module-level function"; printf '%s\n' "$OUTI_F"; }
fi
rm -rf "$PYFIX"

# ── (j) A SAME-NAMED DEFINITION IN ANOTHER FILE IS ANOTHER CONTRACT — defs_now MUST NOT COUNT IT ────────
# The invariant the (g) arm's comment states and no fixture proved: "on a clean tree defs_was == defs_now
# everywhere". It was FALSE for the commonest shape in any repo — one bare name (`init`, `run`, `dup`)
# defined independently in two files. `defs_was` is looked up under quality::qualityKey, which is
# PATH-QUALIFIED (file + scope + name); `defs_now` used to be counted over `g.canonId[i] == g.canonId[focus]`
# across the WHOLE CORPUS, and canonicalId degrades a scope-less name to the bare name — so the two sides
# bucketed differently and an UNTOUCHED tree reported status="contract-change" change="defs" defs_was="1"
# defs_now="2". Every arm above uses one file per name, which is exactly why none of them saw it.
#
# Two halves, and the second is what stops "count only the focus" from being the fix: on a clean tree BOTH
# spellings must read unchanged, and after a REAL edit to one of them the contract-change must land on that
# file's contract and NOT on its same-named neighbour. Python and C++ both, because the degrade is the
# scope-less case and both languages reach it (a module-level def, a free function).
XFIX="$( mktemp -d )"
mkdir -p "$XFIX/pkg"
cat > "$XFIX/pkg/x.py" <<'EOF'
def dup( a ):
    return a + 1
EOF
cat > "$XFIX/pkg/y.py" <<'EOF'
def dup( a, b ):
    return a + b
EOF
cat > "$XFIX/pkg/one.cpp" <<'EOF'
int dupc( int x ) { return x + 1; }
EOF
cat > "$XFIX/pkg/two.cpp" <<'EOF'
int dupc( int x, int y ) { return x + y; }
EOF
( cd "$XFIX" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )
xec(){ ( cd "$XFIX" && "$BIN" . --edit-check="$1" --no-cache 2>/dev/null ); }

OUTJ_PX="$( xec pkg/x.py:dup )"; OUTJ_PY="$( xec pkg/y.py:dup )"
OUTJ_C1="$( xec pkg/one.cpp:dupc )"; OUTJ_C2="$( xec pkg/two.cpp:dupc )"
if ! printf '%s%s%s%s' "$OUTJ_PX" "$OUTJ_PY" "$OUTJ_C1" "$OUTJ_C2" | grep -q '<edit-check '; then
    no "(j) the two-file same-name fixture did not resolve — this arm measured nothing"
else
    _j_clean=1
    for _o in "$OUTJ_PX" "$OUTJ_PY" "$OUTJ_C1" "$OUTJ_C2"; do
        printf '%s' "$_o" | sed 's/.*-->//' | grep -q 'status="unchanged"' || _j_clean=0
    done
    [ "$_j_clean" = 1 ] \
        && ok "(j) clean tree, same bare name in two files: all four contracts report status=\"unchanged\"" \
        || { no "(j) an UNTOUCHED tree reported a contract-change because a same-named definition lives in another file"
             printf '%s\n' "$OUTJ_PX"; printf '%s\n' "$OUTJ_C1"; }
    # the invariant stated in editcheck.h, asserted directly: defs_was/defs_now are emitted only on a
    # contract-change, so on a clean tree the ONLY honest reading is that neither attribute appears at all.
    printf '%s%s%s%s' "$OUTJ_PX" "$OUTJ_PY" "$OUTJ_C1" "$OUTJ_C2" | sed 's/<!--[^>]*-->//g' | grep -q 'defs_now=' \
        && { no "(j) defs_now= leaked onto a clean-tree document — defs_was != defs_now on an unedited tree"; printf '%s\n' "$OUTJ_PX"; } \
        || ok "(j) no defs_was=/defs_now= anywhere on the clean two-file tree (defs_was == defs_now)"
fi

# the real edit: widen ONLY pkg/y.py's dup. Its own contract must move; its same-named neighbour must not.
cat > "$XFIX/pkg/y.py" <<'EOF'
def dup( a, b, c ):
    return a + b + c
EOF
OUTJ_PY2="$( xec pkg/y.py:dup )"; OUTJ_PX2="$( xec pkg/x.py:dup )"; OUTJ_C12="$( xec pkg/one.cpp:dupc )"
{ printf '%s' "$OUTJ_PY2" | sed 's/.*-->//' | grep -q 'status="contract-change"' \
  && printf '%s' "$OUTJ_PY2" | grep -q 'params_was="2" params_now="3"' \
  && printf '%s' "$OUTJ_PY2" | grep -q 'defs_was="1" defs_now="1"' \
  && printf '%s' "$OUTJ_PY2" | grep -q 'change="params"'; } \
    && ok "(j) the edited file's own contract still reports the widening (params 2 -> 3, defs unmoved)" \
    || { no "(j) the real edit is no longer reported on the file that carries it"; printf '%s\n' "$OUTJ_PY2"; }
{ printf '%s' "$OUTJ_PX2" | sed 's/.*-->//' | grep -q 'status="unchanged"' \
  && printf '%s' "$OUTJ_C12" | sed 's/.*-->//' | grep -q 'status="unchanged"'; } \
    && ok "(j) the untouched same-named neighbour (and the C++ pair) stay unchanged through that edit" \
    || { no "(j) an edit in one file moved a same-named contract in another file"; printf '%s\n' "$OUTJ_PX2"; }
rm -rf "$XFIX"

# ── (k) EVERY INCOMPATIBLE ROW NAMES ITS CALL SITES — sites= == the --uses role="call" lines ────────────
# capture-audit 2026-09-04, finding P3/M21. A <c> row's p= is the CALLER'S DEFINITION line; the lines the
# agent has to open and edit are the CALL SITES, which only --uses printed. This arm is the PROPERTY, not
# one row's literal: for every row the document flags incompatible="1", sites= must equal — as a set, in
# ascending order — the lines of the --uses role="call" rows whose in_id names that same caller. The two
# verbs must agree because they are one question asked twice; a hand-written literal here would go stale
# the moment the fixture moved a line.
# The attribute is sites_l=, not sites=: `sites` is already the tool's spelling for a COUNT of reference
# sites (--context-ratio's <s>/<f> rows, --uses' amb_sites=/call_sites_of_name=), and §P8's rule — the one
# attrvocabcheck.sh enforces — is that a new meaning never takes an established spelling. `_l` is the
# tool's line-number suffix (--hotspots' top_l=).
SFIX="$( mktemp -d )"
mkdir -p "$SFIX/src"
cat > "$SFIX/src/sites.cpp" <<'EOF'
int scored( int a ) { return a * 2; }

int twice( int n )
{
    int p = scored( n );
    int q = scored( n + 1 );
    return p + q;
}

int once( int n )
{
    return scored( n );
}

int fine( int n )
{
    return n;
}
EOF
( cd "$SFIX" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )
# the arity widening: both callers become provably incompatible, one at two sites and one at a single site.
# train 27: `fine` is a NEW caller written to the widened arity, so the document carries one UNFLAGGED row — the row the
# (k) counterpart arm below reads its absence off (before it, every row was flagged and that arm could not fail).
cat > "$SFIX/src/sites.cpp" <<'EOF'
int scored( int a, int b ) { return a * b; }

int twice( int n )
{
    int p = scored( n );
    int q = scored( n + 1 );
    return p + q;
}

int once( int n )
{
    return scored( n );
}

int fine( int n )
{
    return scored( n, 1 );
}
EOF
OUTK="$( cd "$SFIX" && "$BIN" . --edit-check=scored --no-cache 2>/dev/null )"
USESK="$( cd "$SFIX" && "$BIN" . --uses=scored --no-cache 2>/dev/null )"
# the expectation, DERIVED from --uses: the call-role lines enclosed by caller $1, ascending, comma-joined.
# `sort -nu`, not `sort -n`: sites= is the set of LINES TO OPEN, so two calls on one line are one site while
# --uses (which counts occurrences, one row per site) prints that line twice.
uses_call_lines(){ printf '%s' "$USESK" | grep -oE '<u role="call" p="[^"]+:[0-9]+" in_id="'"$1"'"( in_at="[0-9]+-[0-9]+")?/>' \
                   | sed -E 's/^.*:([0-9]+)" in_id.*$/\1/' | sort -nu | paste -sd, - | tr -d '\n'; }
K_ROWS="$( printf '%s' "$OUTK" | grep -oE '<c [^>]*incompatible="1"[^>]*/>' )"
if [ -z "$K_ROWS" ]; then
    no "(k) fixture produced no incompatible rows — the arm cannot bite"; printf '%s\n' "$OUTK"
else
    k_fail=0; k_seen=0
    while IFS= read -r row; do
        [ -n "$row" ] || continue
        k_seen=$(( k_seen + 1 ))
        cname="$( printf '%s' "$row" | sed -E 's/^<c n="([^"]*)".*$/\1/' )"
        got="$( printf '%s' "$row" | sed -nE 's/^.* sites_l="([^"]*)".*$/\1/p' )"
        want="$( uses_call_lines "$cname" )"
        if [ "$got" != "$want" ]; then
            k_fail=1
            printf '        caller %s: sites_l="%s" but --uses role=call lines are "%s"\n' "$cname" "$got" "$want"
        fi
    done <<EOF
$K_ROWS
EOF
    # non-vacuous by construction: the fixture must exercise BOTH the multi-site and the single-site shape.
    K_MULTI="$( uses_call_lines twice )"; K_ONE="$( uses_call_lines once )"
    case "$K_MULTI" in *,*) ;; *) k_fail=1; printf '        fixture degenerate: twice() has no multi-site call set (%s)\n' "$K_MULTI" ;; esac
    [ -n "$K_ONE" ] || { k_fail=1; printf '        fixture degenerate: once() has no call site\n'; }
    [ "$k_seen" = 2 ] || { k_fail=1; printf '        expected 2 incompatible rows, saw %s\n' "$k_seen"; }
    [ "$k_fail" = 0 ] \
        && ok "(k) every incompatible row's sites_l= equals its --uses role=call lines ($k_seen rows, multi- and single-site)" \
        || { no "(k) incompatible rows do not carry the call sites --uses prints"; printf '%s\n%s\n' "$OUTK" "$USESK"; }
fi
# the counterpart rule: a row NOT flagged incompatible carries no sites= — the attribute is the flagged
# row's own evidence, not a fourth spelling of the caller list (grep the ELEMENT, never the legend prose).
# train 27 (checklist 14, the (e) sibling): the absence is read only off an answer that HAS unflagged rows to read.
if ! printf '%s' "$OUTK" | grep -qE '<edit-check [^>]*sym="scored"' || ! printf '%s' "$OUTK" | grep -oE '<c [^>]*/>' | grep -qv 'incompatible="1"'; then
    no "(k) premise: no <edit-check sym=\"scored\"> answer with an unflagged <c> row (nothing to read the absence off)"; printf '%s\n' "$OUTK"
elif printf '%s' "$OUTK" | grep -oE '<c [^>]*/>' | grep -v 'incompatible="1"' | grep -q 'sites_l="'; then
    no "(k) sites_l= leaked onto a row that is not flagged incompatible"
else
    ok "(k) sites_l= rides only on the flagged rows"
fi
rm -rf "$SFIX"

# ── WARM-TIME budget: <= 100 ms on ripwire's OWN src/, after the qheadsnap/qsnap cache is primed ────────
# The 100 ms figure is a PLAIN-build budget. A sanitizer build runs this same path at 120-130 ms on the same
# machine — measured on the pre-change BASE asan binary too, so it is the instrumentation, not a regression —
# which made the whole gate permanently red under RIPWIRE_BIN=asan/ripwire and hid every real arm behind
# expected noise. Detected by ASKING THE BINARY (ASan prints its own flag help on any ASan-linked program)
# rather than by matching "asan" in the path, which a differently-named build directory defeats silently.
# This is a SKIP, not a FAIL: unlike a degrade-path assertion (trap #3), a perf budget on an instrumented
# binary is not an assertion that cannot be OBSERVED, it is one that is not being MADE.
SANITIZED=0
ASAN_OPTIONS=help=1 "$BIN" --version 2>&1 | grep -q 'AddressSanitizer' && SANITIZED=1
if [ "$SANITIZED" = 1 ]; then
    printf '  SKIP  warm-time budget (sanitizer build: the 100 ms figure is a plain-build budget)\n'
elif [ -d "$ROOT/src" ] && [ -e "$ROOT/.git" ]; then   # .git is a FILE (gitlink) inside a worktree, a DIR in a normal clone
    ( cd "$ROOT" && "$BIN" src --edit-check=resolveFocus >/dev/null 2>&1 )   # cold — primes the auto-cache + qsnap
    ( cd "$ROOT" && "$BIN" src --edit-check=resolveFocus >/dev/null 2>&1 )   # warm once more before timing
    # single warm-timed sample, in ms, or "" if this platform has no nanosecond-resolution date
    warm_edit_check_ms()
    {
        local s e
        s=$( date +%s%N 2>/dev/null || echo 0 )
        ( cd "$ROOT" && "$BIN" src --edit-check=resolveFocus >/dev/null 2>&1 )
        e=$( date +%s%N 2>/dev/null || echo 0 )
        if [ "$s" != "0" ] && [ "$e" != "0" ]; then echo $(( (e - s) / 1000000 )); else echo ""; fi
    }
    MS="$( warm_edit_check_ms )"
    if [ -z "$MS" ]; then
        printf '  SKIP  warm-time budget (no nanosecond-resolution date on this platform)\n'
    elif [ "$MS" -le 100 ]; then
        ok "warm --edit-check on ripwire's own src/ within the 100 ms reference (${MS} ms)"
    else
        # LEDGER, not a gate. This arm asserted `no` above 100 ms on both of two samples until CI run
        # 33769062149 (2026-09-03): the ubuntu plain gcc leg measured 110/109 ms with three gates sharing
        # four vCPUs, the same binary measures 74-85 ms quiet, and the red hid nothing about --edit-check.
        # House rule: performance is measured as a ledger and never as a red gate (a shared runner's load
        # is not a property of the code). Both samples stay visible; the 100 ms reference stays in the
        # text so a real regression is still legible in the log — it is read by a person, not by exit code.
        MS2="$( warm_edit_check_ms )"
        printf '  LEDGER  warm --edit-check on ripwire'"'"'s own src/ measured %s ms then %s ms against the 100 ms plain-build reference (informational: not a gate)\n' "$MS" "${MS2:-n/a}"
    fi
else
    printf '  SKIP  warm-time budget (not running inside the ripwire repo checkout)\n'
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
# CA4 §B15 / trap #27: this file used to stop at the line above and return 0 — `||`'s echo succeeds, so
# every FAIL printed above rode along green, because regression.sh's verdict is the EXIT CODE. Proven by
# forced-fail mutant (exit 0 before, exit 1 after). test/gateexitcheck.sh is the sweep that keeps it true.
exit "$fail"
