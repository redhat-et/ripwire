#!/usr/bin/env bash
# impactroutecheck.sh — IMPACT-ROUTE (0.7.2; src/forroute.h asksChangeImpact, src/verbs_forroute.h changeImpactSubject): a --for
# question that asks what a change to a symbol breaks, and names that symbol WITHOUT backticks, is answered by --impact on it when the
# name has exactly one definition. Before IMPACT-ROUTE rules E and 4 routed only a backticked name, so that wording got the ranked page.
# ARMS (each counts what it saw and FAILS on zero)
#   (I)  ROUTED: change-impact wording on a one-definition, unbackticked name (a C prototype beside the body is not a second one) is
#        answered by <route kind="transitive" verb="--impact=NAME"> (FILE:NAME when the question names the file) and the <impact> root, whose reach set lists the transitive caller (outer_entry, two hops up)
#   (M)  SEVERAL DEFINITIONS: the same wording on a name defined twice stays on the --for page (premise: --defs counts 2)
#   (P)  RESIDUAL: a radius the call graph cannot prove whole (report_error is reached through a callback registered as a value) is
#        not routed: the routed answer would carry the --for page after the radius. Premise: the backticked transitive question on
#        the same name routes and its <route> names the value hop (why="value-hop...")
#   (K)  OTHER WORDING keeps its answer: a rename / signature / test-selection / who-calls / "affected" question on the same name,
#        and a backticked "what breaks" (rule R: --uses, forverbroutecheck pins it), route exactly as --qsubject=report routes them
#   (R)  KILL SWITCH: under --qsubject=report the routed questions of (I) are NOT routed (the --for page)
#   (D)  deterministic: two runs of a routed question are byte-identical
#   (B)  BASE_BIN set: base serves the (I) questions unrouted (the premise this gate is red on before IMPACT-ROUTE); SKIP unset
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${BASE_BIN:-}"
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
say(){ if [ "$1" = 0 ]; then ok "$2"; else no "$3"; fi; }

echo "impactroutecheck: BIN=$BIN${BASE:+ BASE_BIN=$BASE}"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }
unset RIPWIRE_QSUBJECT

# fixture: compute_total (one definition) <- run_main <- outer_entry; render_cell defined twice (two backends)
FX="$DIR/fx"; mkdir -p "$FX/src"
printf 'int compute_total( int a );\n' >"$FX/src/lib.h"
printf '#include "lib.h"\nint compute_total( int a )\n{\n    return a + 1;\n}\n' >"$FX/src/lib.c"
printf '#include "lib.h"\nint run_main( void )\n{\n    return compute_total( 2 );\n}\n' >"$FX/src/main.c"
printf 'int run_main( void );\nint outer_entry( void )\n{\n    return run_main();\n}\n' >"$FX/src/outer.c"
printf 'int render_cell( int c )\n{\n    return c;\n}\nint paint_a( void )\n{\n    return render_cell( 1 );\n}\n' >"$FX/src/gl.c"
printf 'int render_cell( int c )\n{\n    return c + 1;\n}\nint paint_b( void )\n{\n    return render_cell( 2 );\n}\n' >"$FX/src/vk.c"

rw(){ ( cd "$FX" && "$1" "$FX" --no-cache "--for=$2" "${@:3}" 2>/dev/null ); }
route(){ grep -o '<route [^>]*>' "$1" | head -1; }
attr(){ printf '%s' "$1" | grep -o " $2=\"[^\"]*\"" | head -1 | sed "s/^ $2=\"//; s/\"\$//"; }

ROUTED=(
    'what breaks if compute_total changes'
    'impact of changing compute_total in lib.c'
    'is it safe to change compute_total'
    'what depends on compute_total'
)
nI=0
for q in "${ROUTED[@]}"; do
    nI=$(( nI + 1 ))
    rw "$BIN" "$q" >"$DIR/i$nI.xml"; rc=$?
    r="$( route "$DIR/i$nI.xml" )"
    kind="$( attr "$r" kind )"; verb="$( attr "$r" verb )"
    reach=0; grep -q '<s [^>]*n="outer_entry"' "$DIR/i$nI.xml" && reach=1
    root=0; grep -q '<impact ' "$DIR/i$nI.xml" && root=1
    [ "$rc" = 0 ] && [ "$kind" = transitive ] && [ "${verb#--impact=}" != "$verb" ] && [ "${verb##*:}" = "--impact=compute_total" -o "${verb##*:}" = compute_total ] && [ "$root" = 1 ] && [ "$reach" = 1 ]
    say $? "(I) '$q' -> kind=$kind verb=$verb, <impact> root, outer_entry in the reach set" \
           "(I) '$q' -> rc=$rc kind='$kind' verb='$verb' impact_root=$root outer_entry=$reach (want transitive --impact=[FILE:]compute_total, both 1)"
    rw "$BIN" "$q" --qsubject=report >"$DIR/r$nI.xml"
    [ -z "$( route "$DIR/r$nI.xml" )" ] && grep -q '<ctx ' "$DIR/r$nI.xml"
    say $? "(R) '$q' under --qsubject=report: not routed (the --for page)" "(R) '$q' under --qsubject=report is routed or not the --for page"
    if [ -n "$BASE" ]; then
        rw "$BASE" "$q" >"$DIR/b$nI.xml"
        [ -z "$( route "$DIR/b$nI.xml" )" ]
        say $? "(B) BASE_BIN serves '$q' unrouted (the premise this gate is red on before IMPACT-ROUTE)" "(B) BASE_BIN already routes '$q'"
    fi
done
[ "$nI" -gt 0 ]; say $? "(I) $nI routed questions checked" "(I) no routed question checked"
[ -n "$BASE" ] || echo "  SKIP  (B) BASE_BIN unset: the base premise is not checked"

rw "$BIN" "${ROUTED[0]}" >"$DIR/d.xml"; cmp -s "$DIR/d.xml" "$DIR/i1.xml"
say $? "(D) two runs of a routed question are byte-identical" "(D) two runs of a routed question differ"

# (M) several definitions
( cd "$FX" && "$BIN" "$FX" --no-cache --defs=render_cell 2>/dev/null ) >"$DIR/defs.xml"
ndefs="$( grep -o '<d n="render_cell"[^>]*' "$DIR/defs.xml" | grep -c 'p="src/' )"
[ "$ndefs" -ge 2 ]; say $? "(M) premise: --defs=render_cell lists $ndefs definitions" "(M) premise: --defs=render_cell lists $ndefs definitions (want >= 2)"
rw "$BIN" 'what breaks if render_cell changes' >"$DIR/m.xml"
[ -z "$( route "$DIR/m.xml" )" ] && grep -q '<ctx ' "$DIR/m.xml"
say $? "(M) a two-definition name stays on the --for page" "(M) a two-definition name was routed: $( route "$DIR/m.xml" )"

# (P) residual evidence keeps the --for page
HOP="$DIR/hop"; mkdir -p "$HOP"
printf 'struct ops\n{\n    void ( *on_err )( int );\n};\nvoid report_error( int code )\n{\n    ( void )code;\n}\nstatic void handle_failure( int code )\n{\n    report_error( code );\n}\nstatic struct ops table = { handle_failure };\nvoid dispatch( int c )\n{\n    table.on_err( c );\n}\n' >"$HOP/cb.c"
( cd "$HOP" && "$BIN" "$HOP" --no-cache '--for=Trace the transitive callers of `report_error`.' 2>/dev/null ) >"$DIR/p0.xml"
p0="$( route "$DIR/p0.xml" )"
[ "$( attr "$p0" kind )" = transitive ] && printf '%s' "$( attr "$p0" why )" | grep -q 'value-hop'
say $? "(P) premise: the backticked transitive question routes with why=$( attr "$p0" why )" "(P) premise: no value-hop residual on the backticked question: $p0"
( cd "$HOP" && "$BIN" "$HOP" --no-cache '--for=what breaks if report_error changes' 2>/dev/null ) >"$DIR/p1.xml"
[ -z "$( route "$DIR/p1.xml" )" ] && grep -q '<ctx ' "$DIR/p1.xml"
say $? "(P) a change-impact question with a residual stays on the --for page" "(P) a residual radius was routed: $( route "$DIR/p1.xml" )"

# (K) other wording routes as --qsubject=report routes it (IMPACT-ROUTE adds nothing there)
KEEP=(
    'what breaks if I rename compute_total'
    'what breaks if the signature of compute_total changes'
    'which tests break if compute_total changes'
    'who calls compute_total and what breaks'
    'which files are affected if compute_total changes'
    'what breaks if I change `compute_total`'
)
nK=0
for q in "${KEEP[@]}"; do
    nK=$(( nK + 1 ))
    rw "$BIN" "$q" >"$DIR/k$nK.xml"; rw "$BIN" "$q" --qsubject=report >"$DIR/kr$nK.xml"
    a="$( route "$DIR/k$nK.xml" )"; b="$( route "$DIR/kr$nK.xml" )"
    ka="$( attr "$a" kind )"; kb="$( attr "$b" kind )"
    [ "$ka" = "$kb" ] && [ "$ka" != transitive ]
    say $? "(K) '$q' -> kind='${ka:-none}' as under report" "(K) '$q' -> kind='${ka:-none}', report '${kb:-none}'"
done
[ "$nK" -gt 0 ]; say $? "(K) $nK kept questions checked" "(K) no kept question checked"

if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "FAILURES ABOVE"; fi
exit "$fail"
