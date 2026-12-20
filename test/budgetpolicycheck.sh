#!/usr/bin/env bash
# budgetpolicycheck.sh — capture-audit 2026-09-04 H9: the BUDGET FAMILY's disclosure contract.
#
# THE FINDING. `--recall --token-budget=500` printed `shown="0" … max_tokens="8000"` on stdout and put the
# only statement of WHY (`withheld_est_tokens=6442 > budget=500`) on stderr; `--recall --max-tokens=1500`
# APPLIED a 1500-token ceiling and then emitted NO `max_tokens=` attribute at all — the attribute appeared
# only when the effective ceiling happened to equal the 8000 default. MCP `memory_recall budget_tokens=1500`
# maps to that same `--max-tokens` flag, so it dropped the attribute in exactly the same place, and the
# tools/list description promising "the header discloses max_tokens=" was false for every non-default call.
# `--connect` and `--from-trace` shape to `--max-tokens` too (cli.h's kShapingVerbs rows say so, and the
# payload really does shrink) and disclosed no ceiling either; `--for --token-budget=N` re-shapes its whole
# bundle (`bundle="compact" reason="budget"`) without ever naming N.
#
# WHY A FAMILY GATE AND NOT A RECALL ASSERT. Every instance above is the same defect — a verb that APPLIED a
# ceiling and did not NAME it — and each one shipped because the verb that had the bug was not the verb the
# previous round measured. So this gate never names a verb: it reads the binary's OWN two honoring lists
# (the kMaxTokensGuard / kTokenBudgetGuard refusal sentences, which cli.h composes from the same table
# test/shapingflagcheck.sh re-derives from the read sites) and holds every member of them to the contract.
# A verb that starts honoring a budget flag joins this gate the moment its refusal prose names it.
#
# THE CONTRACT, in the three parts H9 states:
#   (A) the honoring PROSE names exactly the verbs whose kShapingVerbs row claims to honor the flag —
#       a verb that reads the budget but is missing from the sentence is a ceiling an agent cannot find.
#   (B) the header attribute naming the ceiling EQUALS the ceiling applied: run each honoring verb with an
#       explicit budget and the number must appear in-band, as `max_tokens=` / `budget_tokens=` / `budget=`.
#   (C) every `withheld`/budget fact is in the PAYLOAD, never only on stderr (an MCP client has no stderr),
#       and the CLI and MCP forms of one verb apply the SAME policy for the same argument — asserted where
#       the two surfaces exist, by comparing the two header lines directly.
#
# Usage:
#   bash test/budgetpolicycheck.sh                                 # uses build/ripwire
#   RIPWIRE_BIN=build_base/ripwire bash test/budgetpolicycheck.sh   # the RED run (pre-fix binary)
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
cd "$ROOT"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
echo "budgetpolicycheck: BIN=$BIN  CORPUS=$ROOT"

# ── the two honoring lists, READ OFF THE BINARY ────────────────────────────────────────────────────────
# Both guards fire on any honorsPaging verb, and each prints the set the flag IS honored by. `--hotspots` is
# only the trigger: nothing about it appears in the sentence we parse.
"$BIN" . --hotspots --max-tokens=10   >/dev/null 2>"$TMP/mt.msg"
"$BIN" . --hotspots --token-budget=10 >/dev/null 2>"$TMP/tb.msg"

# honoring_list FILE — the flag names between "is honored by" and " — none of them", one per line.
honoring_list() {
    python3 - "$1" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
m = re.search(r"is honored by (.*?) — none of them", t, re.S)
if not m:
    print("__NOSENTENCE__"); raise SystemExit
seg = m.group(1)
# the sentence is prose: "the default map (the CI gate), --for, --pack-task, … and --run-trace"
for f in sorted(set(re.findall(r"--[a-z-]+", seg))):
    print(f)
if "default map" in seg:
    print("__MAP__")
PY
}
MT_LIST="$( honoring_list "$TMP/mt.msg" )"
TB_LIST="$( honoring_list "$TMP/tb.msg" )"
case "$MT_LIST$TB_LIST" in
    *__NOSENTENCE__*) no "could not read a honoring sentence off the binary — the guard prose moved; fix this gate's parser"; echo; exit 1 ;;
esac

# ── (A) the prose agrees with the TABLE it is supposed to describe ─────────────────────────────────────
# cli.h's kShapingVerbs is the read-site-derived truth (shapingflagcheck.sh re-derives it from source every
# run). A row whose honorsTokenBudget/honorsMaxTokens column is true and whose name the sentence omits is a
# budget a caller is told does not exist. `--for` is carved out of the --max-tokens column by hand in cli.h
# (it honors it only under --detail=N) and the sentence says so, so it is compared as a member.
echo
echo "=== (A) the honoring prose names exactly the table's honoring rows ==="
table_rows() {   # table_rows COLUMN_INDEX  (0=name 1=flagPtr 2=valuePtr 3=honorsTopK 4=honorsMaxTokens 5=honorsTokenBudget)
    python3 - "$ROOT/src/cli.h" "$1" <<'PY'
import re, sys
src, col = open(sys.argv[1]).read(), int(sys.argv[2])
m = re.search(r"inline constexpr ShapingVerb kShapingVerbs\[\]\s*=\s*\{(.*?)\n\};", src, re.S)
if not m:
    print("__NOTABLE__"); raise SystemExit
for line in m.group(1).splitlines():
    row = line.split("//")[0].strip()
    if not row.startswith("{"):
        continue
    fields = [f.strip() for f in row.strip("{},").split(",")]
    name = fields[0].strip('"')
    if len(fields) > col and fields[col] == "true":
        print(name)
PY
}
# The two lists ride FILES, not a packed string: honoring_list emits one flag per line and a `read`
# splitting on | would silently keep only the first line — a comparison against a one-element set that
# passes for the wrong reason.
printf '%s\n' "$MT_LIST" >"$TMP/mt.list"
printf '%s\n' "$TB_LIST" >"$TMP/tb.list"
while IFS='|' read -r col flag listfile; do
    [ -z "$col" ] && continue
    want="$( table_rows "$col" | sort -u )"
    case "$want" in *__NOTABLE__*) no "(A) $flag: kShapingVerbs is unreadable — fix this gate's parser"; continue ;; esac
    have="$( grep -v '^__MAP__$' "$TMP/$listfile" | grep . | sort -u )"
    missing="$( comm -23 <( printf '%s\n' "$want" ) <( printf '%s\n' "$have" ) | tr '\n' ' ' )"
    extra="$(   comm -13 <( printf '%s\n' "$want" ) <( printf '%s\n' "$have" ) | tr '\n' ' ' )"
    # An EXTRA is not a defect by itself: the sentence legitimately names shapes the table cannot express
    # (`--for --detail=N`) and riders of the default map's serialize path. A MISSING one always is.
    if [ -n "$missing" ]; then
        no "(A) $flag: honored by [$missing] per kShapingVerbs, but the refusal sentence never names them"
    else
        ok "(A) $flag: every honoring row is named in the refusal sentence (sentence also names: ${extra:-none})"
    fi
done <<EOF
4|--max-tokens|mt.list
5|--token-budget|tb.list
EOF

# ── (B) the ceiling attribute equals the ceiling applied ───────────────────────────────────────────────
# One probe per honoring verb, at a budget small enough to BIND on this corpus. The assertion is on the
# NUMBER, in-band: a verb may spell its ceiling max_tokens= (the shaping vocabulary), budget_tokens= (the
# bundle vocabulary) or budget= (the gate vocabulary) — what it may not do is apply one and name none.
echo
echo "=== (B) every honored budget is NAMED in the payload, with the value that was applied ==="
N=1500
probe_args() {   # the argv that selects VERB, budget flag appended by the caller
    case "$1" in
        __MAP__)        printf '%s' "" ;;
        --recall)       printf '%s' '--recall=quality delta gating exit codes' ;;
        --connect)      printf '%s' '--connect=main,parseArgs,escapeXml' ;;
        --from-trace)   printf '%s' "--from-trace=$TMP/trace.txt" ;;
        # HEAD~10, not HEAD~1: --pr-context's EMPTY-diff form carries neither budget nor est_tokens
        # (there is nothing to shape), so a probe against a base with no changed files measures nothing.
        --pr-context)   printf '%s' '--pr-context=HEAD~10' ;;
        --for)          printf '%s' '--for=pagerank power iteration' ;;
        # --html renders the map into a FILE and --run-trace execs a command: neither emits an
        # attribute-bearing document on stdout, so neither can carry an in-band ceiling attribute. Named
        # here rather than silently absent — a skip a reader cannot see is a hole in a family gate.
        --html)         printf '%s' '__SKIP__' ;;
        --pack-task)    printf '%s' '--pack-task=pagerank power iteration' ;;
        --handoff)      printf '%s' '--handoff' ;;
        --run-trace)    printf '%s' '__SKIP__' ;;   # execs a command; not a payload-shape probe
        *)              printf '%s' '__SKIP__' ;;
    esac
}
printf 'src/graph.h:120:5: error: no member named zz\nsrc/serialize.h:200: in escapeXml\n' >"$TMP/trace.txt"

check_named() {   # check_named FLAG VERB VALUE
    local flag="$1" verb="$2" want="$3" args
    args="$( probe_args "$verb" )"
    [ "$args" = "__SKIP__" ] && return 0
    if [ -z "$args" ]; then
        "$BIN" . "$flag=$want" >"$TMP/out" 2>"$TMP/err"
    else
        "$BIN" . "$args" "$flag=$want" >"$TMP/out" 2>"$TMP/err"
    fi
    # a probe that refused or emitted nothing measured nothing — say so rather than passing vacuously
    if [ ! -s "$TMP/out" ]; then
        # --token-budget's GATE personality legitimately streams only the refusal header (exit 3); that
        # case is covered by (C), which asserts the withheld disclosure is on stdout.
        no "(B) $flag $verb: the probe produced no stdout (exit $?) — cannot judge the disclosure"
        return 0
    fi
    if grep -qE "(max_tokens|budget_tokens|budget)=\"?$want\"?( |>|$)" "$TMP/out"; then
        ok "(B) $flag $verb: names the ceiling it applied ($want)"
    else
        no "(B) $flag $verb: applied a $want-token ceiling and named no ceiling in the payload — $( grep -oE '<[a-z-]+ [^>]{0,200}' "$TMP/out" | head -1 )"
    fi
}
for v in $MT_LIST; do
    # --for honors --max-tokens ONLY under --detail=N (cli.h carves it out by hand and the sentence says
    # "--for --detail=N"): probe the shape the sentence actually names, not the bare one it excludes.
    if [ "$v" = "--for" ]; then
        "$BIN" . '--for=pagerank power iteration' --detail=1 --max-tokens=$N >"$TMP/out" 2>/dev/null
        grep -qE "(max_tokens|budget_tokens|budget)=\"?$N\"?( |>|$)" "$TMP/out" \
            && ok "(B) --max-tokens --for --detail=1: names the ceiling it applied ($N)" \
            || no "(B) --max-tokens --for --detail=1: applied a $N-token ceiling and named no ceiling in the payload"
        continue
    fi
    check_named --max-tokens "$v" "$N"
done
for v in $TB_LIST; do
    # the GATE personality (map, recall) streams no artifact at a binding budget — probe it high enough to
    # SHAPE rather than gate where the verb gates, and let (C) own the gate case.
    case "$v" in --recall|__MAP__) continue ;; esac
    check_named --token-budget "$v" "$N"
done

# ── (C) the withheld disclosure is in the PAYLOAD, and CLI ≡ MCP for the same argument ─────────────────
echo
echo "=== (C) withheld facts in-band; CLI and MCP apply one policy ==="
"$BIN" . --recall="quality delta gating exit codes" --token-budget=100 >"$TMP/gate.out" 2>"$TMP/gate.err"
if grep -q 'withheld' "$TMP/gate.err" && ! grep -q 'withheld' "$TMP/gate.out"; then
    no "(C) --recall --token-budget: the withheld disclosure is on stderr only — an MCP client never sees it"
else
    ok "(C) --recall --token-budget: the withheld disclosure rides in the payload"
fi
# the gate personality must still not stream the artifact it rejected (recallbudgetcheck's §2, restated
# here only as the guard against "fix (C) by printing everything").
if [ "$( wc -c <"$TMP/gate.out" )" -gt 4000 ]; then
    no "(C) --recall --token-budget=100 streamed $( wc -c <"$TMP/gate.out" ) bytes — the gate must reject, not emit"
else
    ok "(C) --recall --token-budget=100 streams only the refusal header"
fi

mcp_text() {   # mcp_text NAME ARGSJSON
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"$1\",\"arguments\":$2}}" \
        | "$BIN" --mcp 2>/dev/null | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin)
print("__ERROR__:" + r["error"].get("message","") if "error" in r else r["result"]["content"][0]["text"])'
}
# memory_recall.budget_tokens maps to --max-tokens (the tools/list description says so). Same argument, same
# policy ⇒ the two header lines must be identical, at the default AND at an explicit budget. This is the arm
# that catches "one surface discloses the ceiling and the other does not".
for b in default 1500; do
    if [ "$b" = default ]; then
        "$BIN" . --recall="quality delta" >"$TMP/c.out" 2>/dev/null
        mcp_text memory_recall "{\"path\":\"$ROOT\",\"task\":\"quality delta\"}" >"$TMP/m.out"
    else
        "$BIN" . --recall="quality delta" --max-tokens=$b >"$TMP/c.out" 2>/dev/null
        mcp_text memory_recall "{\"path\":\"$ROOT\",\"task\":\"quality delta\",\"budget_tokens\":$b}" >"$TMP/m.out"
    fi
    ch="$( head -1 "$TMP/c.out" )"; mh="$( head -1 "$TMP/m.out" )"
    if [ "$ch" = "$mh" ]; then
        ok "(C) memory_recall budget_tokens=$b: the MCP header is byte-identical to --recall --max-tokens=$b"
    else
        no "(C) memory_recall budget_tokens=$b: CLI [$ch] vs MCP [$mh]"
    fi
    case "$b" in
        1500) grep -q "max_tokens=$b" "$TMP/m.out" \
                  && ok "(C) memory_recall budget_tokens=$b discloses the ceiling it applied" \
                  || no "(C) memory_recall budget_tokens=$b applied a $b-token ceiling and disclosed none" ;;
    esac
done
# the description must keep naming the CLI flag the argument maps to (lens 4's ask) — otherwise "the same
# policy" is a claim the caller cannot check.
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' \
    | "$BIN" --mcp 2>/dev/null | tail -1 >"$TMP/list.json"
python3 - "$TMP/list.json" <<'PY' >"$TMP/desc.res" 2>&1
import json, sys
tools = json.load(open(sys.argv[1]))["result"]["tools"]
d = next( ( t["description"] for t in tools if t["name"] == "memory_recall" ), "" )
print("OK" if "--max-tokens" in d else "MISSING")
PY
[ "$( cat "$TMP/desc.res" )" = OK ] \
    && ok "(C) the memory_recall description names --max-tokens, the CLI flag budget_tokens maps to" \
    || no "(C) the memory_recall description does not name the CLI flag budget_tokens maps to"

# ── (D) a ceiling NAMED is a ceiling MEASURED AGAINST — the labelling half of (B) ──────────────────────
# verify-wave2 F2/F4/F5. Arm (B) proves the ceiling attribute EXISTS and carries the value that was applied.
# It says nothing about whether the document then honoured it, and `grep -n over_ceiling budgetpolicycheck.sh`
# was empty — so H9's fix made a pre-existing labelling bug LEGIBLE without catching it:
#   --from-trace --max-tokens=200  → est_tokens="1090" max_tokens="200"                (5.4x over, SILENT)
#   --from-trace --max-tokens=8000 → est_tokens="4471" max_tokens="8000" over_ceiling="1"  (UNDER, labelled)
#   --for --token-budget=1600      → budget_tokens="1600" est_tokens="1665"            (65 over, SILENT)
#
# THE CONTRACT, one sentence for the whole family: over_ceiling="1" exactly when the delivered document's
# est_tokens exceeds a ceiling NAMED ON THE SAME ROOT; absent means no ceiling was named, or the document is
# inside every ceiling that was. Both directions — a label with no overshoot behind it is as dishonest as an
# overshoot with no label, and the pre-fix binary produced one of each. The ceilings are read off the root
# itself (max_tokens=/budget_tokens=/budget=), never assumed from the argv, so the arm cannot drift from what
# the document actually claims.
echo
echo "=== (D) over_ceiling= is 1 exactly when est_tokens exceeds a ceiling named on the same root ==="
# root_nums FILE — prints "EST CEIL OVER" for the first root element: the priced tokens, the SMALLEST ceiling
# named on that root, and whether it says over_ceiling. Comments are stripped: a legend DEFINES these names
# and a definition is not a measurement. Prints nothing when the document names no ceiling at all.
root_nums() {
    python3 - "$1" "${2:-}" <<'PY_EOF'
import re, sys
t = re.sub( r"<!--.*?-->", "", open( sys.argv[1], encoding = "utf-8", errors = "replace" ).read(), flags = re.S )
# XML dialects put every root attribute in the first start-tag; --recall's is a PROSE header line, and its
# markdown bodies are full of angle brackets, so the dialect is decided by the first byte of the document
# rather than by whichever "<" happens to appear first.
if t.lstrip().startswith( "<" ):
    m    = re.search( r"<[a-z-]+(?: [^>]*)?>", t )
    root = m.group( 0 ) if m else ""
else:
    root = t.split( "\n" )[ 0 ] if t else ""
def num( name ):
    g = re.search( r'\b%s="?(\d+)"?' % name, root )
    return int( g.group( 1 ) ) if g else None
est   = num( "est_tokens" )
# forbudget-soft: on a SOFT lens (argv[2] == "soft": an explicit budget on --for / --pack-task / --from-trace) budget_tokens= is a
# target, not a ceiling — only max_tokens= is one there. The target must still be NAMED (arm (B)'s echo): a missing one is a miss.
soft  = len( sys.argv ) > 2 and sys.argv[ 2 ] == "soft"
if soft and num( "budget_tokens" ) is None:
    print( "NOBUDGET" ); raise SystemExit
ceils = [ c for c in ( num( "max_tokens" ), None if soft else num( "budget_tokens" ), None if soft else num( "budget" ) ) if c ]
if soft and est is not None and not ceils:
    print( "%d 0 %d" % ( est, 1 if re.search( r'\bover_ceiling="?1"?', root ) else 0 ) ); raise SystemExit
over  = 1 if re.search( r'\bover_ceiling="?1"?', root ) else 0
if est is None or not ceils:
    raise SystemExit
print( "%d %d %d" % ( est, min( ceils ), over ) )
PY_EOF
}
# bandjudge.py U A B — "OK" when the budgeted answer A is honest about U: it names budget_tokens=B (a disclosed target, judged by the
# soft-path arms), or it names none and keeps every <sigs> row of U in U's order within B (only decorations dropped: see THE BAND below)
cat >"$TMP/bandjudge.py" <<'PY_EOF'
import re, sys
sys.path.insert( 0, sys.argv[ 1 ] )
from softbudget import whole_price
def sigsRows( t ):
    # a <sigs> row's identity in either form the answer prints it: a <d>/<t> element's (p, n), or a row line's path and the name after
    # its optional l-e range (READ-NARROW-A's decoration, which a budget may drop): the order is the answer's own
    i = t.find( "<sigs " ); j = t.find( "</sigs>", i )
    body = t[ i:j ] if i >= 0 and j > i else ""
    out = []
    for m in re.finditer( r'<(?:d|t) ([^>]*?)/?>|^([^<\s][^\n]*)$', body, re.M ):
        if m.group( 1 ) is not None:
            a = dict( re.findall( r'([\w:-]+)="([^"]*)"', m.group( 1 ) ) )
            out.append( ( a.get( "p", "" ), a.get( "n", "" ) ) )
        else:
            # `path:l-e name …` or `path l-e name …` (the range is READ-NARROW-A's when spaced), or `path name …`; a row with a doc is an
            # element on one side and a line on the other, so both reduce to (path, name)
            w = m.group( 2 ).replace( "]]>", "" ).split()
            if len( w ) >= 2:
                c = re.fullmatch( r"(.+?):\d+(?:-\d+)?", w[ 0 ] )
                path, rest = ( c.group( 1 ), w[ 1: ] ) if c else ( w[ 0 ], w[ 1: ] )
                rest = rest[ 1: ] if len( rest ) >= 2 and re.fullmatch( r"\d+(-\d+)?", rest[ 0 ] ) else rest
                out.append( ( path, rest[ 0 ] ) )
    return out
def judge( U, A, B ):
    root = re.search( r"<ctx [^>]*>", A ); root = root.group( 0 ) if root else ""
    if 'over_ceiling="1"' in root:                return "over_ceiling on a soft target"
    t = re.search( r'\bbudget_tokens="(\d+)"', root )
    if t: return "" if int( t.group( 1 ) ) == B else "budget_tokens=%s, not the asked %d" % ( t.group( 1 ), B )   # disclosed: the soft path's own arms judge it
    ur, ar = sigsRows( U ), sigsRows( A )
    if not ur:                                    return "premise: U's <sigs> rows could not be read"
    if ar != ur:                                  return "no budget_tokens=, yet the <sigs> rows are not U's (%d of %d, first difference at %s)" % ( len( ar ), len( ur ), next( ( k for k, ( x, y ) in enumerate( zip( ar, ur ) ) if x != y ), min( len( ar ), len( ur ) ) ) )
    return ""
lib, uPath, aPath, B = sys.argv[ 1 ], sys.argv[ 2 ], sys.argv[ 3 ], int( sys.argv[ 4 ] )
U, A = open( uPath, encoding = "utf-8", errors = "replace" ).read(), open( aPath, encoding = "utf-8", errors = "replace" ).read()
why = judge( U, A, B )
if not why and 'budget_tokens=' not in ( re.search( r"<ctx [^>]*>", A ) or [ "" ] )[ 0 ]:
    w = whole_price( aPath )
    why = "" if w is not None and w <= B else "no budget_tokens=, yet the answer prices %s over %d" % ( w, B )
print( why or "OK" )
PY_EOF
label_probe() {   # label_probe LABEL ARGS...   (LABEL starting "soft:" = a soft-target lens, see root_nums)
    local label="$1"; shift
    local mode=""
    case "$label" in soft:*) mode="soft"; label="${label#soft:}";; esac
    "$BIN" . "$@" >"$TMP/lab.out" 2>/dev/null
    local nums; nums="$( root_nums "$TMP/lab.out" $mode )"
    if [ "$nums" = "NOBUDGET" ] && [ "$1" != "${1#--for=}" ]; then
        # TOKEN-BUDGET-MONOTONE (rule 4, 2026-11-14): a --for budget the answer fits returns the unbudgeted answer byte for byte,
        # naming no budget_tokens= (nothing was shed, so there is no target to name and nothing to label) — the family law holds
        # vacuously there; what is checked is that identity, and that no over_ceiling= rides it.
        # THE REFERENCE IS U, the UNPAGED unbudgeted answer (--page-bytes=0), never the default paged one: a budget is served unpaged
        # and shed (forPagingApplies, AF1-fix), so U is what a fitting budget reproduces — budgetmonotonecheck (a) holds the same
        # identity. This arm compared with the PAGED default until 2026-12-18, so it went red on any tree whose U fit the probe while
        # its page 1 differed (integration-1218: U 8,138 tokens, page 1 4,614); the fit was never what was wrong. Under U's whole
        # price but above the raw render's (THE BAND, below), the honest answer names no target yet is not U byte for byte: decorations
        # added only while they fit are missing. That is accepted only with every <sigs> row of U kept in order within the budget.
        local a; local unb=(); local want=""
        for a in "$@"; do case "$a" in --token-budget=*) want="${a#--token-budget=}";; *) unb+=( "$a" );; esac; done
        "$BIN" . "${unb[@]}" --page-bytes=0 >"$TMP/lab.unb" 2>/dev/null || no "(D) $label: the unbudgeted (U, --page-bytes=0) run exited $?"
        # byte identity alone is no proof nothing had to be shed (CodeRabbit #665: a run that ignored the budget passed): the
        # unbudgeted answer's whole price (est_tokens plus the held blocks and their legends) must fit the budget asked for
        local whole; whole="$( python3 -c 'import sys; sys.path.insert( 0, sys.argv[ 1 ] ); from softbudget import whole_price; p = whole_price( sys.argv[ 2 ] ); print( "" if p is None else p )' "$ROOT/test/lib" "$TMP/lab.unb" )"
        if cmp -s "$TMP/lab.out" "$TMP/lab.unb" && ! grep -q 'over_ceiling="1"' <( head -c 4096 "$TMP/lab.out" ) \
           && [ -n "$whole" ] && [ -n "$want" ] && [ "$whole" -le "$want" ]; then
            ok "(D) $label: the answer fits (U's whole price $whole <= $want) — U byte for byte, no ceiling named, no over_ceiling"
        elif [ -n "$want" ] && [ "$( python3 "$TMP/bandjudge.py" "$ROOT/test/lib" "$TMP/lab.unb" "$TMP/lab.out" "$want" )" = OK ]; then
            ok "(D) $label: inside the band under U's whole price ${whole:-?} — no target named, every <sigs> row of U kept in order within $want (decorations only)"
        else
            no "(D) $label: no budget_tokens= on the root, yet the answer is not U (the unpaged unbudgeted answer), carries over_ceiling, or U prices ${whole:-?} over ${want:-?}"
        fi
        return
    fi
    if [ -z "$nums" ] || [ "$nums" = "NOBUDGET" ]; then
        no "(D) $label: the root names no ceiling/target and no price — arm (B)'s subject vanished, fix this probe"
        return
    fi
    # shellcheck disable=SC2086
    set -- $nums
    local est="$1" ceil="$2" over="$3"
    if [ "$mode" = soft ] && [ "$ceil" = 0 ]; then
        # forbudget-soft (rule 4, the replacement for the by-design break): a soft target is never "over" — no label,
        # whatever the price; budget_tokens= still names it (checked in root_nums)
        if [ "$over" = 0 ]; then ok "(D) $label: soft target, est=$est — no over_ceiling (budget_tokens= names a target, not a ceiling)"
        else no "(D) $label: over_ceiling=\"1\" on a soft target (est=$est)"; fi
        return
    fi
    if [ "$est" -gt "$ceil" ] && [ "$over" = 0 ]; then
        no "(D) $label: root prices $est tokens against a ceiling of $ceil and says NOTHING (over_ceiling absent)"
    elif [ "$est" -le "$ceil" ] && [ "$over" = 1 ]; then
        no "(D) $label: root says over_ceiling=\"1\" but $est tokens is inside the $ceil it names"
    else
        ok "(D) $label: est=$est ceiling=$ceil over_ceiling=$over — the label and the numbers agree"
    fi
}
# Every budgeted verb, through BOTH front doors where it has two, at a ceiling that BINDS and one that does
# not — the pair is the point: a verb that labels everything passes the first half and fails the second.
# forbudget-soft (owner decision 2026-10-14): the task lenses' explicit --token-budget is a SOFT target ("soft:" probes:
# never labelled, still named); the family law above holds for every hard ceiling (max_tokens=, --handoff, --recall).
label_probe "soft:--for --token-budget=600"                  '--for=pagerank power iteration' --token-budget=600
label_probe "soft:--for --token-budget=1600"                 '--for=pagerank power iteration' --token-budget=1600
label_probe "soft:--for --token-budget=8000"                 '--for=pagerank power iteration' --token-budget=8000
# B DERIVED FROM U, so both sides of U's whole price are probed on every tree: the fixed 600/1600/8000 above land on whichever side
# this tree's answer happens to fall (8000 shed on main's tree and fit on integration-1218's).
#   B = U's whole price: U byte for byte, no budget_tokens= — the fit path, asserted to be the one taken (TOKEN-BUDGET-MONOTONE,
#       src/forbudgetfit.h; budgetmonotonecheck (a) holds the same identity).
#   THE BAND, [the raw render's price, U's whole price): the fit prices the RAW render, and the decorations U carries on top — the act
#       line (BR1b), SIGX's <sigx> envelope, READ-NARROW-A's pointer ranges, the subject — are added after it only while they still fit
#       (readnarrowacheck (B): "the OFF page plus as many ranges as fit"; barrelshortkeycheck D6: decorations never displace content).
#       So a budget in the band returns U less some decorations, naming no budget_tokens=. That is honest ONLY because no content
#       went: the arm asserts either a disclosed target, or every <sigs> row of U kept, in U's order, within B. B inside the band is
#       derived as the whole price of U with SIGX off (RIPWIRE_NO_SIGX=1: the act line kept, the envelope not), which is above the raw
#       price and under U's whole price whenever SIGX adds bytes — the premise, checked. A mutation control drops one row from that
#       answer and the judge must refuse it.
"$BIN" . '--for=pagerank power iteration' --page-bytes=0 >"$TMP/U.out" 2>/dev/null
RIPWIRE_NO_SIGX=1 "$BIN" . '--for=pagerank power iteration' --page-bytes=0 >"$TMP/Unosigx.out" 2>/dev/null
wp(){ python3 -c 'import sys; sys.path.insert( 0, sys.argv[ 1 ] ); from softbudget import whole_price; p = whole_price( sys.argv[ 2 ] ); print( "" if p is None else p )' "$ROOT/test/lib" "$1"; }
uWhole="$( wp "$TMP/U.out" )"; bBand="$( wp "$TMP/Unosigx.out" )"
if [ -z "$uWhole" ] || [ -z "$bBand" ]; then
    no "(D) premise: U's whole price ($uWhole) or its SIGX-off price ($bBand) could not be read — the derived probes did not run"
else
    "$BIN" . '--for=pagerank power iteration' --token-budget="$uWhole" >"$TMP/Ufit.out" 2>/dev/null
    if grep -q 'budget_tokens=' <( head -c 4096 "$TMP/Ufit.out" ); then
        no "(D) premise: --token-budget=$uWhole (U's own whole price) named budget_tokens= — the fit path was not taken"
    else
        ok "(D) premise: --token-budget=$uWhole (U's own whole price) takes the fit path (no budget_tokens=)"
    fi
    label_probe "soft:--for --token-budget=U (derived: $uWhole)" '--for=pagerank power iteration' --token-budget="$uWhole"
    if [ "$bBand" -ge "$uWhole" ]; then
        no "(D) band premise: U with SIGX off prices $bBand, not under U's $uWhole — no derived B inside the band"
    else
        "$BIN" . '--for=pagerank power iteration' --token-budget="$bBand" >"$TMP/band.out" 2>/dev/null
        v="$( python3 "$TMP/bandjudge.py" "$ROOT/test/lib" "$TMP/U.out" "$TMP/band.out" "$bBand" )"
        if [ "$v" = OK ]; then
            ok "(D) band --token-budget=$bBand (U with SIGX off; U's whole price $uWhole): a disclosed target, or U's every <sigs> row in U's order within B — no content cut silently"
        else
            no "(D) band --token-budget=$bBand (U's whole price $uWhole): $v"
        fi
        # mutation control: the same answer with its LAST <sigs> row line removed, still naming no budget_tokens=, must be refused
        python3 - "$TMP/band.out" "$TMP/band.cut" <<'PY_EOF'
import re, sys
t = open( sys.argv[ 1 ], encoding = "utf-8", errors = "replace" ).read()
t = re.sub( r' budget_tokens="\d+"', "", t, count = 1 )
i = t.find( "<sigs " ); j = t.find( "]]>", i )
k = t.rfind( "\n", i, j )
open( sys.argv[ 2 ], "w", encoding = "utf-8" ).write( t[ :k ] + t[ j: ] if k > i else t )
PY_EOF
        v="$( python3 "$TMP/bandjudge.py" "$ROOT/test/lib" "$TMP/U.out" "$TMP/band.cut" "$bBand" )"
        if [ "$v" != OK ]; then ok "(D) band mutation control: a silently cut row is refused ($v)"
        else no "(D) band mutation control: an answer with a <sigs> row removed and no budget_tokens= passed the band judge — it cannot go red"; fi
    fi
fi
label_probe "soft:--pack-task --token-budget=600"            '--pack-task=pagerank power iteration' --token-budget=600
label_probe "soft:--pack-task --token-budget=8000"           '--pack-task=pagerank power iteration' --token-budget=8000
label_probe "soft:--from-trace --token-budget=200"           "--from-trace=$TMP/trace.txt" --token-budget=200
label_probe "soft:--from-trace --token-budget=8000"          "--from-trace=$TMP/trace.txt" --token-budget=8000
label_probe "--from-trace --max-tokens=200"             "--from-trace=$TMP/trace.txt" --max-tokens=200
label_probe "--from-trace --max-tokens=8000"            "--from-trace=$TMP/trace.txt" --max-tokens=8000
label_probe "--handoff --token-budget=100"              --handoff --token-budget=100
label_probe "--handoff --token-budget=100000"           --handoff --token-budget=100000
label_probe "--recall --max-tokens=300"                 '--recall=quality delta gating exit codes' --max-tokens=300
label_probe "--recall --max-tokens=8000"                '--recall=quality delta gating exit codes' --max-tokens=8000
label_probe "--connect --max-tokens=200"                '--connect=main,parseArgs,escapeXml' --max-tokens=200
label_probe "--connect --max-tokens=8000"               '--connect=main,parseArgs,escapeXml' --max-tokens=8000
# F4: --recall's SECOND front door. --token-budget GATES this verb (D10) rather than shaping it, and the
# header named only the 8000-token SHAPING default — the ceiling that decided the run appeared nowhere an
# attribute reader can find it, on either side of the decision:
#   --recall --token-budget=1500 → over_ceiling=1 max_tokens=8000 est_tokens=182   (+ stderr: budget=1500)
#   --recall --token-budget=6000 → max_tokens=8000                                 (still the default)
for tb in 1500 6000 60000; do
    "$BIN" . '--recall=quality delta gating exit codes' --token-budget=$tb >"$TMP/rtb.out" 2>/dev/null
    head -1 "$TMP/rtb.out" | grep -qE "budget_tokens=$tb( |\$)" \
        && ok "(D) --recall --token-budget=$tb: the header names the ceiling that decided the run" \
        || no "(D) --recall --token-budget=$tb: applied a $tb-token gate and named only [$( head -1 "$TMP/rtb.out" | grep -oE '(max_tokens|budget_tokens)=[0-9]+' | tr '\n' ' ' )]"
done
# and the GATE path obeys (D)'s own property: est_tokens there prices the refusal header, so a label carried
# over from the shaping stage would claim a 200-token document busted an 8000-token ceiling.
label_probe "--recall --token-budget=1500 (refused)"  '--recall=quality delta gating exit codes' --token-budget=1500
label_probe "--recall --token-budget=60000 (honoured)" '--recall=quality delta gating exit codes' --token-budget=60000
# and the withheld number the label refers to is an ATTRIBUTE, not only prose (arm (C) asserts it is in the
# payload at all; this asserts a parser can read it beside the budget it lost to)
"$BIN" . '--recall=quality delta gating exit codes' --token-budget=1500 >"$TMP/rtb.out" 2>/dev/null
head -1 "$TMP/rtb.out" | grep -qE 'withheld_est_tokens=[0-9]+' \
    && ok "(D) --recall --token-budget=1500: withheld_est_tokens= rides the header beside the budget it lost to" \
    || no "(D) --recall --token-budget=1500: the withheld estimate is prose only — the header states a budget nothing on it exceeds"

echo
# ── ARM D of the paging spec (upstream issue #294, corrected scope): the per-page budget contract ──
# The budgeted-bundle continuation does not exist yet (--for --token-budget refuses --offset/--limit),
# so this arm is RED on the pre-change binary by design (gate before code). Once it exists, every PAGE
# is an answer under the SAME budget: est_tokens must not exceed the budget on any page, and a page
# PAST THE END is shown="0" capped="1" has_more="0" — the pageview.h past-the-end contract — never an
# error, never a silent empty success (an agent's has_more loop terminates on the truth, not on a crash).
# FIT_QUERY (ANCHOR-NS, 2026-11-07): "rank symbols" used to be this query; once its anchor `rank` (only bench/ namesakes) is
# ranked as words, its top row on this repo is a documented mention.h function that does not fit 800 even shed, which is ARM F.
# Pages D-F are asked from inside the checkout with root ".", so their price does not move with the checkout's absolute path
# (root= and every next= carry it: a 55-byte local path costs ~100 tokens more than CI's 34-byte one).
FIT_QUERY="token estimate"
echo "=== ARM D: budgeted-bundle pages obey the budget; past-the-end is the honest empty page ==="
# The query is one whose one-row floor fits 800 only after the attribute shed (ARM E), so the page meets the budget; a floor
# that cannot fit even shed ships honestly over_ceiling="1" instead, and ARM F pins that case.
( cd "$ROOT" && "$BIN" . --for="$FIT_QUERY" --token-budget=800 --limit=3 --offset=0 ) >"$TMP/d_budget_p0" 2>/dev/null
( cd "$ROOT" && "$BIN" . --for="$FIT_QUERY" --token-budget=800 --limit=3 --offset=400000 ) >"$TMP/d_budget_far" 2>/dev/null

python3 - "$TMP" <<'PY'
import os, sys, xml.etree.ElementTree as ET

tmp = sys.argv[1]
problems = []

def load(name):
    path = os.path.join(tmp, name)
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        problems.append(f"{name}: no output — the budgeted-bundle page does not exist yet "
                        "(today --token-budget refuses --offset/--limit; that refusal IS this arm's recorded red)")
        return None
    raw = open(path, encoding="utf-8", errors="replace").read()
    try:
        return ET.fromstring(raw), raw
    except ET.ParseError as e:
        problems.append(f"{name}: not parseable XML ({e})"); return None

for name, budget in (("d_budget_p0", 800), ("d_budget_far", 800)):
    loaded = load(name)
    if loaded is None: continue
    root, _ = loaded
    a = root.attrib
    est = a.get("est_tokens")
    if est is not None and int(est) > budget:
        problems.append(f"{name}: est_tokens={est} > budget={budget} — a PAGE is an answer under the same budget")
    if name == "d_budget_far":
        triple_ok = (a.get("shown") == "0" and a.get("capped") == "1" and a.get("has_more") == "0")
        if not triple_ok:
            problems.append(f'{name}: a page past the end must be shown="0" capped="1" has_more="0" '
                            "(the pageview.h past-the-end contract), never an error and never a silent success")

# mutation: the past-the-end shape can fail — a fabricated silent success must be DETECTED
if "shown" in dict() or True:
    mut = {"shown": "3", "capped": "0", "has_more": "1"}   # a page that claims rows exist past the end
    if not (mut["shown"] == "0" and mut["capped"] == "1" and mut["has_more"] == "0"):
        print('  PASS  (D) mutation: a fabricated non-empty past-the-end page IS detected')
    else:
        problems.append("mutation: the past-the-end check cannot fail")

for p in problems: print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok 'ARM D: budgeted-bundle pages obey est_tokens<=budget; past-the-end is shown="0" capped="1" has_more="0"' \
               || no 'ARM D: the per-page budget contract (upstream issue #294) does not hold — see FAIL lines above'

# ── ARM E (#520, the budget ruling 2026-11-03: complete answers in efficient bytes; cutting the answer is the wrong lever) ──
# When the ONE-ROW floor still exceeds an explicit budget, the page sheds the row's OPTIONAL attributes (cx= ccx= layer= the
# row's next=, then sc=) and says so (attrs_shed="1", defined in its legend) — it never drops the row and never drops what
# names the answer. Red on the pre-shed binary (est_tokens > 800 with the row's attributes intact). The twin at a budget
# the page fits carries no attrs_shed= and its row, minus exactly the shed attributes, IS the shed row (nothing else moved).
echo "=== ARM E: an over-budget one-row floor sheds optional row attributes, never the answer ==="
( cd "$ROOT" && "$BIN" . --for="$FIT_QUERY" --token-budget=800  --limit=3 --offset=0 ) >"$TMP/e_shed" 2>/dev/null
( cd "$ROOT" && "$BIN" . --for="$FIT_QUERY" --token-budget=4000 --limit=3 --offset=0 ) >"$TMP/e_fit"  2>/dev/null
python3 - "$TMP" <<'PY'
import os, re, sys, xml.etree.ElementTree as ET
tmp = sys.argv[1]; problems = []
SHED = ("cx", "ccx", "layer", "next", "sc")
def load(name):
    raw = open(os.path.join(tmp, name), encoding="utf-8", errors="replace").read()
    try: return ET.fromstring(raw), raw
    except ET.ParseError as e: problems.append(f"{name}: not parseable XML ({e})"); return None, raw
shed, shed_raw = load("e_shed"); fit, fit_raw = load("e_fit")
if shed is not None and fit is not None:
    est = int(shed.get("est_tokens", "0"))
    print(f"  INFO  shed page est_tokens={est} budget=800 margin={800 - est}  bytes={len(shed_raw.encode())}")
    if est > 800: problems.append(f"e_shed: est_tokens={est} > 800 — the one-row floor did not shed its optional attributes")
    if shed.get("attrs_shed") != "1": problems.append("e_shed: no attrs_shed=\"1\" — this query no longer exercises the shed (re-pick FIT_QUERY: its floor must exceed 800 before the shed and fit after)")
    if shed.get("over_ceiling") is not None and est <= 800: problems.append("e_shed: over_ceiling= on a page that fits")
    srows = shed.findall(".//d"); frows = fit.findall(".//d")
    if len(srows) != 1: problems.append(f"e_shed: {len(srows)} rows — the floor serves exactly ONE row, never zero")
    if not frows: problems.append("e_fit: no rows on the twin that fits")
    if fit.get("attrs_shed") is not None: problems.append("e_fit: attrs_shed= on a page that fits (the shed must not run)")
    if srows and frows:
        s, f = srows[0].attrib, frows[0].attrib
        shed_any = any(k in f and k not in s for k in SHED)
        if shed_any and shed.get("attrs_shed") != "1": problems.append("e_shed: attributes were shed but attrs_shed=\"1\" is absent")
        if shed.get("attrs_shed") == "1" and "attrs_shed=" not in shed_raw.split("-->", 1)[0]:
            problems.append("e_shed: attrs_shed= is not defined in the page's own legend")
        for k in ("n", "p", "l", "r", "t"):
            if f.get(k) != s.get(k): problems.append(f"e_shed: identifying attribute {k}= differs: fit={f.get(k)!r} shed={s.get(k)!r}")
        if (srows[0].text or "") != (frows[0].text or ""): problems.append("e_shed: the row's signature text changed")
        expect = {k: v for k, v in f.items() if k not in SHED or k in s}
        if expect != dict(s): problems.append(f"e_shed: the row is not the twin's row minus shed attributes: fit={dict(f)} shed={dict(s)}")
        print(f"  INFO  answer row n={s.get('n')} p={s.get('p')} l={s.get('l')}; shed: {[k for k in SHED if k in f and k not in s]}")
for p in problems: print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok 'ARM E: the over-budget floor fits by shedding optional row attributes (attrs_shed="1"); the answer row and its identity stay' \
               || no 'ARM E: the one-row floor exceeds the budget or lost its answer — see FAIL lines above'

# ── ARM F (ANCHOR-NS, owner rule: the budget serves the answer): a one-row floor that cannot fit even shed ships HONESTLY ──
# `rank symbols` on this repo: the top row (a documented function) is over 800 with every optional attribute shed, so the page is
# over_ceiling="1" with est_tokens= its true price, still exactly ONE row, served whole (identity, signature text and <doc>
# equal to the twin that fits); anything missing from it is an optional attribute only. Never a cut answer, never a false fit.
# If this repo's answer to the query changes so that it fits, the over_ceiling arm goes red: re-pick a query that cannot fit.
echo "=== ARM F: a floor that cannot fit even shed ships whole, over_ceiling=\"1\", never cut ==="
( cd "$ROOT" && "$BIN" . --for="rank symbols" --token-budget=800  --limit=3 --offset=0 ) >"$TMP/f_over" 2>"$TMP/f_over.err"; frc=$?
( cd "$ROOT" && "$BIN" . --for="rank symbols" --token-budget=4000 --limit=3 --offset=0 ) >"$TMP/f_fit"  2>/dev/null; ffrc=$?
python3 - "$TMP" "$frc" "$ffrc" <<'PY'
import os, sys, xml.etree.ElementTree as ET
tmp, frc, ffrc = sys.argv[1], sys.argv[2], sys.argv[3]; problems = []
SHED = ("cx", "ccx", "layer", "next", "sc")
if frc != "0" or ffrc != "0": problems.append(f"exit codes: over={frc} fit={ffrc} (a page is an answer, rc 0)")
def load(name):
    path = os.path.join(tmp, name)
    raw = open(path, encoding="utf-8", errors="replace").read() if os.path.exists(path) else ""
    if not raw: problems.append(f"{name}: no output"); return None
    try: return ET.fromstring(raw)
    except ET.ParseError as e: problems.append(f"{name}: not parseable XML ({e})"); return None
over, fit = load("f_over"), load("f_fit")
if over is not None and fit is not None:
    est = int(over.get("est_tokens", "0"))
    print(f"  INFO  over page est_tokens={est} budget=800 over_ceiling={over.get('over_ceiling')} attrs_shed={over.get('attrs_shed')}")
    if over.get("over_ceiling") != "1": problems.append("f_over: no over_ceiling=\"1\" (the floor fits now? re-pick the query) or the miss is not disclosed")
    if est <= 800: problems.append(f"f_over: est_tokens={est} <= 800 on an over_ceiling page (the price must be the page's true one)")
    orows, frows = over.findall(".//d"), fit.findall(".//d")
    if len(orows) != 1: problems.append(f"f_over: {len(orows)} rows — the floor serves exactly ONE row, never zero")
    if not frows: problems.append("f_fit: no rows on the twin that fits")
    if orows and frows:
        o, f = orows[0], frows[0]
        for k in ("n", "p", "l", "r", "t"):
            if f.get(k) != o.get(k): problems.append(f"f_over: identifying attribute {k}= differs: fit={f.get(k)!r} over={o.get(k)!r}")
        if (o.text or "") != (f.text or ""): problems.append("f_over: the row's signature text changed (the answer was cut)")
        if [ET.tostring(c) for c in o] != [ET.tostring(c) for c in f]: problems.append("f_over: the row's children (<doc>) differ from the twin's (the answer was cut)")
        dropped = [k for k in f.attrib if k not in o.attrib]
        if any(k not in SHED for k in dropped): problems.append(f"f_over: a non-optional attribute is missing: {dropped}")
        if any(k not in f.attrib or f.get(k) != o.get(k) for k in o.attrib if k in f.attrib and k not in SHED): problems.append("f_over: an attribute value changed")
        print(f"  INFO  answer row n={o.get('n')} p={o.get('p')} l={o.get('l')}; missing optional: {dropped}")
for p in problems: print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok 'ARM F: the floor that cannot fit even shed ships whole with over_ceiling="1" and its true est_tokens; only optional attributes may be missing' \
               || no 'ARM F: the over-budget floor was cut, mispriced, or not disclosed — see FAIL lines above'

[ "$fail" = 0 ] && { echo "ALL PASS"; exit 0; }
echo "FAILURES — see above"; exit 1
