#!/usr/bin/env bash
# collectioncapcheck.sh — capture-audit 2026-09-04, H8 (lens 4 HIGH/MED, lens 1 F5): an INTERNAL COLLECTION
# CAP must never be presented as a complete last page, and a root floor flag must be the OR of the children
# the document actually EMITS.
#
# THE DEFECT, quoted from the audited binary (docs/captures/COMMANDS_showcase_2026-09-04.md):
#     --match='(call_expression)' --limit=99999999
#       <match hits="5000" shown="5000" capped="0" total="5000" has_more="0" next_offset="5000" … hits_capped="1" …>
#     --lint --limit=99999999
#       <lint findings="3717" shown="3717" capped="0" total="3717" has_more="0" … findings_capped="1" …>
#     --lint --lint-select=cache-
#       <lint findings="398" shown="398" capped="0" findings_capped="1" selected="8 of 39" …>   every <rule> row uncapped
# The first two say, on ONE element, "the total is a floor" (hits_capped=/findings_capped=, pageview.h rule 4)
# and "you have seen everything" (capped="0" has_more="0") — an agent looping on has_more stops believing it
# saw every call expression in the corpus. The third inherits findings_capped="1" from the UNSELECTED
# magic-number rule, so a reader must take 398 as a floor when, by the verb's own definition, it is a total.
#
# THE RULE (pageview.h, THE TRUNCATION VOCABULARY rule 4, amended):
#   (i)  whenever a collection cap fired, the root carries counts_floor="1" (every count on this element is
#        a floor — the CAUSE is the sibling rule-4 marker) and capped="1" (rows exist that no page holds);
#        it never says has_more="0" capped="0";
#   (ii) a root floor flag derived from children == OR(child flags) over the EMITTED children, after any
#        select/ignore/scope filter.
#
# ARMS
#   (A) --match on this repo (>5000 call_expression nodes: the engine cap fires) — bare, --limit=99999999,
#       and a paged window: hits_capped="1" ⇒ counts_floor="1" ∧ capped="1"; presence-guarded.
#   (B) --lint on this repo (magic-number saturates its per-rule budget): the same three shapes on
#       findings_capped=.
#   (C) --lint --lint-select / --lint-ignore: root findings_capped == OR(<rule count_capped=>) over the
#       emitted rows, for the plain run, a select that drops the capped rule, and an ignore of it; and the
#       SARIF twin's run-level findingsCapped agrees with the XML root under the same select.
#   (D) SOURCE PROPERTY, presence-guarded: every statement in src/ that emits a rule-4 marker
#       (hits_capped= / findings_capped=) either passes the cap into pageDisclosure under the
#       /*collectionCapped=*/ annotation or splices the floor constant itself — so the next verb that grows
#       a collection cap cannot present it as a complete page without redding this arm.
#   (E) mutation — each assertion shape can fail.  (G4) every captured document is xmllint-clean.
#   (F) tier_budget= (verify-wave1 N2; H8's enumeration named it, the arms above did not implement it): the
#       grep span-tier classification stopped under its file/byte budget, so suppressed_comment=/
#       suppressed_string=/tier_parsed= are FLOORS — the root carries counts_floor="1". NOT capped="1": every
#       hit row was served, only the classification is partial, so it does not ride pageDisclosure's
#       collectionCapped path (which would claim rows no page holds). CLI --regex on this repo + the MCP grep
#       twin (spelled ONCE even beside hits_capped), each with a no-tier control that carries no floor.
#   (G) defs_capped= (N2): --context-ratio's defs_per_name_cap= is a published CONSTANT, always present, so it
#       cannot itself be the fired marker; the cap FIRING (a name with more definitions than the cap, its extra
#       candidates uncounted) is now disclosed as defs_capped="1" and floors the root. A 9-definition fixture
#       fires it; a 2-definition control carries neither attribute.
#   (H) rows_capped= (N2, the enumeration's third name) is NOT a floor marker and the arm says so: on the --lint
#       <rule> row it is rule 3's noun-prefixed window bit over a count= the legend calls "the true total"; on
#       --skipped it marks a 500-row SAMPLE while "every count stays exact". Both are asserted to carry NO
#       counts_floor= (a floor claimed over exact counts is the same lie in the other direction), and each
#       legend must still state the count is exact.
#   (D) also sweeps the JSON spellings ("hits_capped":/"findings_capped":/"tier_budget":) and the two new XML
#       markers, so an MCP twin can no longer emit a cap marker without the floor.
#   (J) the grep COLLECTION budget (kGrepCollectionBudget) ranks before it cuts (cut-fix lane D, 2026-09-23): a fixture of
#       two hit-dense docs files sorting before one source file, 5M hits against the 4M ceiling — the head row must be the
#       source file (CLI + MCP) and the cut must stay disclosed. Pre-fix the ceiling ran in fileId order and dropped it.
#   (K) the span-tier budget states its total: tier_files= beside tier_budget= (CLI + MCP), absent without it; and the
#       default compact legend reads tier_budget=, tier= and line_bytes= wherever they ride (they had no reading).
#   (I) run-vs-feature (2026-09-10): every arm above decides its verdict by reading an attribute out of a
#       file, so a command that DIES leaves the attribute missing for a reason that has nothing to do with
#       the feature. On 2026-09-09 arm (F) went red on one macOS CI shard with "tier_budget= did not fire
#       ... ()" — the empty parens were the whole story, the grep never returned a document — and two
#       engineers read the sentence, believed it about WHICH thing failed, and spent an evening falsifying
#       hypotheses about tier classification. Every $BIN call in this file now goes through runBin (rc and
#       stderr kept), every guard appends whyEmpty, and (I) proves that suffix discriminates: a dead run
#       names its rc and first stderr line, a clean run adds nothing, an unconverted call site says so.
#
# RED-FIRST: against the audited binary (A) and (B) fail on all three shapes and (C) fails the select arm;
# (D) fails on every emitter. (F)/(G) are RED on e3b52d3+wave-1 (tier_budget without a floor on --regex='e\w+'
# and on MCP grep; no defs_capped= at all). Usage: bash test/collectioncapcheck.sh [BIN]   (RIPWIRE_BIN honoured).

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" collectioncapcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "collectioncapcheck: python3 required"; exit 2; }
cd "$ROOT"
echo "collectioncapcheck: BIN=$BIN"

# rootOf FILE — the first start-tag AFTER the leading legend comments (never a legend's worded example).
rootOf(){ perl -0pe 's#<!--.*?-->##gs' "$1" | grep -oE '<[a-zA-Z][a-zA-Z_-]*( [^>]*)?>' | head -1; }
attr(){ printf '%s' "$1" | sed -nE "s/.* $2=\"([^\"]*)\".*/\1/p"; }

# runBin OUT ARGS... — run $BIN keeping its exit code and stderr beside OUT, so that a failed RUN can
# never be reported as a failed FEATURE.
#
# Every arm below decides its verdict by reading an attribute out of OUT. When the command dies, OUT is
# empty, the attribute is missing, and a presence guard says "X did not fire" — naming a cause it has
# not established. That is not hypothetical: on 2026-09-09 arm (F) went red on one macOS CI shard with
#
#     FAIL (F) presence guard — tier_budget= did not fire on --regex='e\w+' over this repo; ... ()
#
# The empty parens were the whole story — $GT held no root, so the grep never returned a document and
# the tier logic was never reached. Two engineers instead read the sentence, believed the arm about
# WHICH thing failed, and spent the evening falsifying two hypotheses about tier classification. The
# stderr line that would have named the real cause had gone to /dev/null.
runBin(){ local out="$1"; shift; "$BIN" "$@" >"$out" 2>"$out.err"; printf '%s' "$?" >"$out.rc"; }

# whyEmpty OUT — a suffix naming WHY the output is unusable, or empty when the run was clean.
# Append it to any verdict derived from OUT: a clean run that simply did not exercise the feature adds
# nothing, so honest arms read exactly as before, and anything else stops the message short of blaming
# the feature. Four distinguishable states, because "the run failed" is not one thing:
#
#   rc missing   the call site still uses a bare $BIN — say so, or a half-converted file looks covered
#   rc > 128     KILLED by signal rc-128. This is the state a CI runner produces under memory pressure
#                or a harness timeout, and it is the one most likely to be misread as a feature result,
#                because the process never got to write a diagnostic of its own.
#   rc != 0      the binary refused or errored and its own stderr says why — quote the first line
#   rc == 0 but  the run SUCCEEDED and wrote nothing. Distinct from every case above and the most
#   OUT empty    confusing to meet cold, so it gets its own sentence rather than falling through to
#                "the feature did not fire", which is what it would otherwise be reported as.
whyEmpty(){
    local rc sig signame; rc="$( cat "$1.rc" 2>/dev/null )"
    if [ -z "$rc" ]; then
        printf ' — NOTE: this arm did not record the run rc (still a bare $BIN call), so a dead run here would read as a feature failure'
        return 0
    fi
    if [ "$rc" -gt 128 ] 2>/dev/null; then
        sig=$(( rc - 128 ))
        case "$sig" in
            9)  signame=' (SIGKILL — on a CI runner usually the OOM killer or a harness timeout)' ;;
            15) signame=' (SIGTERM)' ;;
            6)  signame=' (SIGABRT)' ;;
            11) signame=' (SIGSEGV)' ;;
            *)  signame='' ;;
        esac
        printf ' — THE RUN WAS KILLED by signal %s%s, so this arm establishes NOTHING about the feature' "$sig" "$signame"
        return 0
    fi
    if [ "$rc" != "0" ]; then
        printf ' — THE RUN ITSELF FAILED (rc=%s), so this arm establishes NOTHING about the feature; stderr[1]: %s' \
            "$rc" "$( head -1 "$1.err" 2>/dev/null | cut -c1-160 )"
        return 0
    fi
    [ -s "$1" ] || printf ' — THE RUN EXITED 0 AND WROTE NOTHING, which is a silent-empty-output bug in its own right, not this feature failing'
}

# capFloor LABEL ROOT MARKER — rule (i) on one root element whose rule-4 MARKER fired.
capFloor(){
    local label="$1" root="$2" marker="$3"
    local fired; fired="$( attr "$root" "$marker" )"
    if [ "$fired" != "1" ]; then
        no "$label: presence guard — $marker=\"${fired:-<absent>}\" did not fire on this corpus, the arm asserts nothing ($root)"
        return
    fi
    [ "$( attr "$root" counts_floor )" = "1" ] \
        && ok "$label: $marker=\"1\" ⇒ counts_floor=\"1\" on the root" \
        || no "$label: $marker=\"1\" but NO counts_floor=\"1\" — the total is presented as exact: $root"
    [ "$( attr "$root" capped )" = "1" ] \
        && ok "$label: $marker=\"1\" ⇒ capped=\"1\" (rows exist that no page holds)" \
        || no "$label: $marker=\"1\" beside capped=\"$( attr "$root" capped )\" — a fired cap presented as an uncut listing: $root"
    if [ "$( attr "$root" has_more )" = "0" ] && [ "$( attr "$root" capped )" = "0" ]; then
        no "$label: has_more=\"0\" capped=\"0\" on a root whose $marker fired — the complete-last-page lie"
    else
        ok "$label: never has_more=\"0\" capped=\"0\" beside a fired $marker"
    fi
}

echo
echo "=== (A) --match: the engine hit cap (kMatchMaxHits) presented honestly ==="
runBin "$TMP/match_bare.xml" . --match='(call_expression)'
runBin "$TMP/match_all.xml" . --match='(call_expression)' --limit=99999999
runBin "$TMP/match_page.xml" . --match='(call_expression)' --limit=3 --offset=3
capFloor "(A) match bare"           "$( rootOf "$TMP/match_bare.xml" )" hits_capped
capFloor "(A) match --limit=99999999" "$( rootOf "$TMP/match_all.xml" )"  hits_capped
capFloor "(A) match --limit=3 --offset=3" "$( rootOf "$TMP/match_page.xml" )" hits_capped
# and the un-capped control: a query well under the engine cap says hits_capped="0" and carries NO floor.
runBin "$TMP/match_small.xml" . --match='(namespace_definition)'
SMALL="$( rootOf "$TMP/match_small.xml" )"
if [ "$( attr "$SMALL" hits_capped )" = "0" ]; then
    case "$SMALL" in
        *'counts_floor="1"'*) no "(A) control: an UN-capped --match carries counts_floor=\"1\" — the floor is unconditional, not a disclosure: $SMALL" ;;
        *)                    ok "(A) control: an un-capped --match (hits_capped=\"0\") carries no counts_floor=" ;;
    esac
else
    no "(A) control: (namespace_definition) tripped the engine cap on this corpus — pick a rarer node kind: $SMALL"
fi

echo
echo "=== (B) --lint: a rule's per-rule match budget (findings_capped) presented honestly ==="
runBin "$TMP/lint_bare.xml" . --lint
runBin "$TMP/lint_all.xml" . --lint --limit=99999999
runBin "$TMP/lint_page.xml" . --lint --limit=3 --offset=3
capFloor "(B) lint bare"              "$( rootOf "$TMP/lint_bare.xml" )" findings_capped
capFloor "(B) lint --limit=99999999"  "$( rootOf "$TMP/lint_all.xml" )"  findings_capped
capFloor "(B) lint --limit=3 --offset=3" "$( rootOf "$TMP/lint_page.xml" )" findings_capped

echo
echo "=== (C) root findings_capped == OR(emitted <rule count_capped=>) after select/ignore ==="
# The capped rule on this corpus, read off the plain run (never hard-coded: the corpus decides).
CAPPED_RULE="$( grep -oE '<rule name="[^"]+"[^>]* count_capped="1"' "$TMP/lint_bare.xml" | head -1 | sed -E 's/<rule name="([^"]+)".*/\1/' )"
if [ -z "$CAPPED_RULE" ]; then
    no "(C) presence guard — no <rule> row carries count_capped=\"1\" on this corpus; the OR property cannot be exercised$( whyEmpty "$TMP/lint_bare.xml" )"
else
    ok "(C) presence guard — '$CAPPED_RULE' saturates its per-rule budget on this corpus"
fi
# orProperty LABEL FILE — root flag == OR(emitted rule rows' count_capped)
orProperty(){
    local label="$1" f="$2"
    local root anyChild rootFlag
    root="$( rootOf "$f" )"
    anyChild="$( grep -cE '<rule name="[^"]+"[^>]* count_capped="1"' "$f" | tr -d ' ' )"
    rootFlag="$( attr "$root" findings_capped )"; rootFlag="${rootFlag:-0}"
    if { [ "$anyChild" != "0" ] && [ "$rootFlag" = "1" ]; } || { [ "$anyChild" = "0" ] && [ "$rootFlag" = "0" ]; }; then
        ok "$label: root findings_capped=$rootFlag == OR over $anyChild capped emitted rule row(s)"
    else
        no "$label: root findings_capped=$rootFlag but $anyChild emitted rule row(s) carry count_capped=\"1\" — the flag was inherited from a row this document does not print: $root"
    fi
    # rule (i) rides on the same fact: a floor on the root ⇔ a fired marker there
    local floor; floor="$( attr "$root" counts_floor )"
    if [ "$rootFlag" = "1" ] && [ "${floor:-0}" != "1" ]; then
        no "$label: findings_capped=\"1\" without counts_floor=\"1\""
    elif [ "$rootFlag" = "0" ] && [ "${floor:-0}" = "1" ]; then
        no "$label: counts_floor=\"1\" with no fired marker — a floor claimed for nothing"
    else
        ok "$label: counts_floor= agrees with findings_capped= ($rootFlag)"
    fi
}
orProperty "(C) plain --lint" "$TMP/lint_bare.xml"
if [ -n "$CAPPED_RULE" ]; then
    # a select that DROPS the capped rule (prefix 'cache-' keeps the cache pack; the capped rule is not one of them)
    SELECT_PREFIX="cache-"
    case "$CAPPED_RULE" in cache-*) SELECT_PREFIX="atom-";; esac
    runBin "$TMP/lint_select.xml" . --lint --lint-select="$SELECT_PREFIX"
    grep -qE "<rule name=\"$CAPPED_RULE\"" "$TMP/lint_select.xml" \
        && no "(C) select presence guard — --lint-select=$SELECT_PREFIX still prints the capped rule '$CAPPED_RULE'" \
        || ok "(C) select presence guard — --lint-select=$SELECT_PREFIX drops '$CAPPED_RULE'"
    orProperty "(C) --lint-select=$SELECT_PREFIX" "$TMP/lint_select.xml"
    runBin "$TMP/lint_ignore.xml" . --lint --lint-ignore="$CAPPED_RULE"
    orProperty "(C) --lint-ignore=$CAPPED_RULE" "$TMP/lint_ignore.xml"
    # a select that KEEPS the capped rule must keep the flag (the OR must not have become "always 0")
    runBin "$TMP/lint_keep.xml" . --lint --lint-select="$CAPPED_RULE"
    orProperty "(C) --lint-select=$CAPPED_RULE" "$TMP/lint_keep.xml"
    [ "$( attr "$( rootOf "$TMP/lint_keep.xml" )" findings_capped )" = "1" ] \
        && ok "(C) selecting the capped rule alone keeps findings_capped=\"1\" (the OR is live, not a constant 0)" \
        || no "(C) selecting the capped rule alone LOST findings_capped=\"1\""
    # the SARIF twin under the same select agrees with the XML root
    runBin "$TMP/lint_select.sarif" . --lint --lint-select="$SELECT_PREFIX" --sarif
    python3 - "$TMP/lint_select.sarif" <<'PY' && ok "(C) SARIF twin under --lint-select=$SELECT_PREFIX: run-level findingsCapped is false (agrees with the XML root)" \
                                             || no "(C) SARIF twin under --lint-select=$SELECT_PREFIX still says findingsCapped:true (inherited from the dropped rule)"
import json, sys
d = json.load( open( sys.argv[1] ) )
props = d[ "runs" ][ 0 ].get( "properties", {} )
sys.exit( 0 if props.get( "findingsCapped" ) in ( False, None ) else 1 )
PY
fi

echo
echo "=== (D) SOURCE PROPERTY — every rule-4 marker emitter carries the floor through the same statement ==="
python3 - "$ROOT/src" <<'PY'
import os, re, sys
src = sys.argv[1]
# N2: the XML fragments (marker=\") AND the JSON spellings (\"marker\":) — an MCP twin is an emitter too
MARK = re.compile( r'(hits_capped|findings_capped|tier_budget|defs_capped)(=\\"|\\":)' )
hits, fail = 0, 0
for fn in sorted( os.listdir( src ) ):
    if not ( fn.endswith( ".h" ) or fn.endswith( ".cpp" ) ): continue
    lines = open( os.path.join( src, fn ), encoding="utf-8", errors="replace" ).read().split( "\n" )
    for i, ln in enumerate( lines ):
        if not MARK.search( ln ) or ln.lstrip().startswith( "//" ): continue
        # the enclosing STATEMENT: back to the line that opens it (printf/fprintf/snprintf/+= /=), forward to the ';'
        b = i
        while b > 0 and not re.search( r'(printf|snprintf|fprintf)\s*\(|\+=|\bkeys\s*\+=|=\s*"', lines[ b ] ): b -= 1
        e = i
        while e < len( lines ) - 1 and not lines[ e ].rstrip().endswith( ";" ): e += 1
        stmt = "\n".join( lines[ b:e + 1 ] )
        # only EMITTERS: a format directive (hits_capped=\"%d\") or a string FRAGMENT that opens with the
        # marker (" findings_capped=\"1\""); legend prose carries the same words mid-sentence and is skipped
        if not re.search( r'(hits_capped|findings_capped)=\\"%[du]\\"|" (hits_capped|findings_capped|defs_capped)=\\"1\\"'
                          r'|" tier_budget=\\""|,\\"(hits_capped|findings_capped|tier_budget)\\":', stmt ): continue
        hits += 1
        if "/*collectionCapped=*/" in stmt or "kGraphCountFloorAttr" in stmt:
            print( f"  PASS  (D) {fn}:{i+1} emits a rule-4 marker and carries the floor in the same statement" )
        else:
            print( f"  FAIL  (D) {fn}:{i+1} emits a rule-4 marker with no /*collectionCapped=*/ pageDisclosure argument and no floor constant in the statement" ); fail = 1
if hits == 0:
    print( "  FAIL  (D) presence guard — no rule-4 marker emitter found in src/ (the grep is broken)" ); fail = 1
else:
    print( f"  ..    (D) {hits} rule-4 marker emitter statement(s) inspected" )
sys.exit( fail )
PY
[ $? = 0 ] || fail=1

echo
echo "=== (E) MUTATION — each assertion shape can fail ==="
MUT='<match hits="5000" shown="5000" capped="0" total="5000" has_more="0" hits_capped="1">'
[ "$( attr "$MUT" hits_capped )" = "1" ] && [ "$( attr "$MUT" counts_floor )" != "1" ] \
    && ok "(E) the audited shape (hits_capped=1, no floor, has_more=0 capped=0) IS detected" \
    || no "(E) the floor assertion cannot see the audited shape"
printf '<lint findings="3" findings_capped="1"><rule name="a" count="3" count_capped="0"/></lint>' >"$TMP/mut.xml"
[ "$( grep -cE '<rule name="[^"]+"[^>]* count_capped="1"' "$TMP/mut.xml" | tr -d ' ' )" = "0" ] \
    && ok "(E) an inherited root flag over uncapped emitted rows IS detected by the OR arm's count" \
    || no "(E) the OR arm cannot see an inherited flag"

echo
echo "=== (F) tier_budget= — a partial span-tier classification floors the root (CLI + MCP), rows still whole ==="
runBin "$TMP/grep_tier.xml" . --regex='e\w+' --no-cache
GT="$( rootOf "$TMP/grep_tier.xml" )"
if [ -z "$( attr "$GT" tier_budget )" ]; then
    no "(F) presence guard — tier_budget= did not fire on --regex='e\\w+' over this repo; the arm asserts nothing ($GT)$( whyEmpty "$TMP/grep_tier.xml" )"
else
    ok "(F) presence guard — tier_budget=\"$( attr "$GT" tier_budget )\" fired on --regex='e\\w+'"
    [ "$( attr "$GT" counts_floor )" = "1" ] \
        && ok "(F) tier_budget= ⇒ counts_floor=\"1\" on the <grep> root (suppressed_*/tier_parsed= are floors)" \
        || no "(F) tier_budget=\"$( attr "$GT" tier_budget )\" fired with NO counts_floor=\"1\" — 90% of the hits were never span-classified and the root says the opposite by omission: $GT"
    [ "$( printf '%s' "$GT" | grep -o 'counts_floor=' | wc -l | tr -d ' ' )" -le 1 ] \
        && ok "(F) counts_floor= is spelled at most once on the root" \
        || no "(F) counts_floor= is spelled more than once on the root: $GT"
fi
# control: a small literal grep — no tier_budget, hits_capped="0" — carries no floor
runBin "$TMP/grep_small.xml" . --grep=kGraphCountFloorAttrXml --no-cache
GS="$( rootOf "$TMP/grep_small.xml" )"
if [ -z "$( attr "$GS" tier_budget )" ] && [ "$( attr "$GS" hits_capped )" = "0" ]; then
    case "$GS" in
        *'counts_floor="1"'*) no "(F) control: a grep with no fired marker carries counts_floor=\"1\" — the floor is unconditional: $GS" ;;
        *)                    ok "(F) control: no tier_budget=, hits_capped=\"0\" ⇒ no counts_floor= on the root" ;;
    esac
else
    no "(F) control: --grep=kGraphCountFloorAttrXml tripped a cap on this corpus — pick a rarer literal: $GS$( whyEmpty "$TMP/grep_small.xml" )"
fi
# the MCP twin: the same two shapes, and the key spelled ONCE (a floor beside hits_capped must not double up)
python3 - "$BIN" >"$TMP/mcp_tier.out" 2>&1 <<'PY'
import json, subprocess, sys
binPath = sys.argv[ 1 ]
def call( pattern ):
    reqs = [ { "jsonrpc": "2.0", "id": 1, "method": "initialize" },
             { "jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": { "name": "grep", "arguments": { "path": ".", "pattern": pattern } } } ]
    out = subprocess.run( [ binPath, "--mcp" ], input = "".join( json.dumps( r ) + "\n" for r in reqs ).encode(),
                          stdout = subprocess.PIPE, stderr = subprocess.DEVNULL, timeout = 300 ).stdout.decode( "utf-8", "replace" ).strip().split( "\n" )[ -1 ]
    text = json.loads( out )[ "result" ][ "content" ][ 0 ][ "text" ]
    seen = {}
    def hook( pairs ):
        for k, _ in pairs: seen[ k ] = seen.get( k, 0 ) + 1
        return dict( pairs )
    d = json.loads( text, object_pairs_hook = hook )
    return d, seen
d, seen = call( "e" )
if "tier_budget" not in d:
    print( "FAIL (F) MCP presence guard — tier_budget absent on grep 'e' over this repo" )
else:
    print( "PASS (F) MCP presence guard — tier_budget=%r fired on grep 'e'" % d[ "tier_budget" ] )
    print( ( "PASS (F) MCP tier_budget ⇒ \"counts_floor\":true" ) if d.get( "counts_floor" ) is True else
           ( "FAIL (F) MCP tier_budget=%r with no \"counts_floor\":true (hits_capped=%r)" % ( d[ "tier_budget" ], d.get( "hits_capped" ) ) ) )
    print( ( "PASS (F) MCP counts_floor spelled once" ) if seen.get( "counts_floor", 0 ) <= 1 else ( "FAIL (F) MCP counts_floor spelled %d times" % seen[ "counts_floor" ] ) )
c, _ = call( "kGraphCountFloorAttrXml" )
if "tier_budget" in c or c.get( "hits_capped" ) is True:
    print( "FAIL (F) MCP control tripped a cap — pick a rarer literal: %s" % { k: c.get( k ) for k in ( "tier_budget", "hits_capped" ) } )
else:
    print( ( "FAIL (F) MCP control carries counts_floor with no fired marker" ) if "counts_floor" in c else ( "PASS (F) MCP control: no marker ⇒ no counts_floor" ) )
PY
while IFS= read -r line; do
    case "$line" in PASS\ *) ok "${line#PASS }" ;; FAIL\ *) no "${line#FAIL }" ;; *) no "(F) MCP probe crashed: $line" ;; esac
done <"$TMP/mcp_tier.out"

echo
echo "=== (J) the grep collection budget RANKS before it cuts: source hits survive, the doc tail is dropped (CLI + MCP) ==="
# Two hit-dense docs files that sort BEFORE src/ (2.5M hits each, 5M > kGrepCollectionBudget=4M) and one small source file.
# Pre-fix the budget ran in ascending fileId order before the tier sort: files="2", every hit docs, src/main.c ABSENT —
# the head of the answer's own stated order (SOURCE before docs) lost to its tail. RED on 60b65f02, GREEN after cut-fix D.
FIXB="$TMP/budget"; mkdir -p "$FIXB/docs" "$FIXB/src"
python3 - "$FIXB" <<'PY'
import sys
line = "x" * 999 + "\n"
for n in ( 1, 2 ):
    open( "%s/docs/big%d.md" % ( sys.argv[ 1 ], n ), "w" ).write( line * 2500 )
open( "%s/src/main.c" % sys.argv[ 1 ], "w" ).write( "int x_value = 1;\nint main( void ) { return x_value; }\n" )
PY
runBin "$TMP/grep_budget.xml" "$FIXB" --grep=x --limit=3 --no-cache
GB="$( rootOf "$TMP/grep_budget.xml" )"
if [ "$( attr "$GB" hits_capped )" != "1" ]; then
    no "(J) presence guard — the 5M-hit fixture did not reach the collection budget (hits_capped=\"$( attr "$GB" hits_capped )\"); the arm asserts nothing ($GB)$( whyEmpty "$TMP/grep_budget.xml" )"
else
    ok "(J) presence guard — hits_capped=\"1\" hits=\"$( attr "$GB" hits )\" on the 5M-hit fixture"
    firstF="$( perl -0pe 's#<!--.*?-->##gs' "$TMP/grep_budget.xml" | grep -oE '<f p="[^"]*"' | head -1 )"
    [ "$firstF" = '<f p="src/main.c"' ] \
        && ok "(J) the head row is the SOURCE file although both docs files sort before it and alone exceed the budget" \
        || no "(J) the budget cut the head: first row is [$firstF], not src/main.c — the collection spent its ceiling in fileId order before ranking"
    [ "$( attr "$GB" files )" = "3" ] \
        && ok "(J) files=\"3\": the cut dropped only the tail of the last-ranked docs file" \
        || no "(J) files=\"$( attr "$GB" files )\", expected 3 (src/main.c whole, docs/big1.md whole, docs/big2.md cut): $GB"
    [ "$( attr "$GB" counts_floor )" = "1" ] && [ "$( attr "$GB" capped )" = "1" ] \
        && ok "(J) the cut is still disclosed: counts_floor=\"1\" capped=\"1\"" \
        || no "(J) the budget fired without counts_floor=\"1\" capped=\"1\": $GB"
fi
python3 - "$BIN" "$FIXB" >"$TMP/mcp_budget.out" 2>&1 <<'PY'
import json, subprocess, sys
reqs = [ { "jsonrpc": "2.0", "id": 1, "method": "initialize" },
         { "jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": { "name": "grep", "arguments": { "path": sys.argv[ 2 ], "pattern": "x", "limit": 3 } } } ]
out = subprocess.run( [ sys.argv[ 1 ], "--mcp" ], input = "".join( json.dumps( r ) + "\n" for r in reqs ).encode(),
                      stdout = subprocess.PIPE, stderr = subprocess.DEVNULL, timeout = 300 ).stdout.decode( "utf-8", "replace" ).strip().split( "\n" )[ -1 ]
d = json.loads( json.loads( out )[ "result" ][ "content" ][ 0 ][ "text" ] )
if d.get( "hits_capped" ) is not True:
    print( "FAIL (J) MCP presence guard — hits_capped=%r on the 5M-hit fixture" % d.get( "hits_capped" ) )
else:
    head = d[ "hits" ][ 0 ][ "file" ] if d.get( "hits" ) else None
    print( ( "PASS (J) MCP head row is src/main.c under the budget (files=%r)" % d.get( "files" ) ) if head == "src/main.c" and d.get( "files" ) == 3 else
           ( "FAIL (J) MCP head row %r files=%r — the budget cut the head" % ( head, d.get( "files" ) ) ) )
PY
while IFS= read -r line; do
    case "$line" in PASS\ *) ok "${line#PASS }" ;; FAIL\ *) no "${line#FAIL }" ;; *) no "(J) MCP probe crashed: $line" ;; esac
done <"$TMP/mcp_budget.out"

echo
echo "=== (K) tier_budget= says how much it left: tier_files= beside tier_parsed=, and the compact dialect reads every grep cut ==="
# Reuses (F)'s run. tier_budget= named WHICH ceiling stopped the span classification but not how many hit files it had to
# cover; files= cannot stand in (it counts after suppression). RED on 60b65f02 (no tier_files=, and neither tier_budget=
# nor line_bytes= nor tier= had a reading in the default compact legend).
if [ -n "$( attr "$GT" tier_budget )" ]; then
    TF="$( attr "$GT" tier_files )"; TP="$( attr "$GT" tier_parsed )"
    [ -n "$TF" ] && [ "$TF" -gt "$TP" ] 2>/dev/null \
        && ok "(K) tier_files=\"$TF\" > tier_parsed=\"$TP\" beside tier_budget=: the cut states its total" \
        || no "(K) tier_budget= fired with tier_files=\"$TF\" tier_parsed=\"$TP\" — the classification cut does not say how much it left: $GT"
    perl -0ne 'print $1 if /\A((?:\s*<!--.*?-->)+)/s' "$TMP/grep_tier.xml" | grep -q 'tier_budget=:' \
        && ok "(K) the default (compact) legend defines tier_budget=" \
        || no "(K) tier_budget= rides the root and the default legend never reads it"
else
    no "(K) presence guard — (F)'s run carried no tier_budget=, so (K) asserts nothing"
fi
[ -z "$( attr "$GS" tier_files )" ] \
    && ok "(K) control: no tier_budget= ⇒ no tier_files=" \
    || no "(K) control: tier_files= rides an answer whose classification was not cut: $GS"
grep -q 'PASS (F) MCP presence guard' "$TMP/mcp_tier.out" && python3 - "$BIN" >"$TMP/mcp_tierfiles.out" 2>&1 <<'PY'
import json, subprocess, sys
reqs = [ { "jsonrpc": "2.0", "id": 1, "method": "initialize" },
         { "jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": { "name": "grep", "arguments": { "path": ".", "pattern": "e" } } } ]
out = subprocess.run( [ sys.argv[ 1 ], "--mcp" ], input = "".join( json.dumps( r ) + "\n" for r in reqs ).encode(),
                      stdout = subprocess.PIPE, stderr = subprocess.DEVNULL, timeout = 300 ).stdout.decode( "utf-8", "replace" ).strip().split( "\n" )[ -1 ]
d = json.loads( json.loads( out )[ "result" ][ "content" ][ 0 ][ "text" ] )
tf, tp = d.get( "tier_files" ), d.get( "tier_parsed" )
print( ( "PASS (K) MCP tier_files=%r > tier_parsed=%r beside tier_budget (CLI twin)" % ( tf, tp ) ) if isinstance( tf, int ) and isinstance( tp, int ) and tf > tp else
       ( "FAIL (K) MCP tier_budget=%r with tier_files=%r tier_parsed=%r" % ( d.get( "tier_budget" ), tf, tp ) ) )
PY
while IFS= read -r line; do
    case "$line" in PASS\ *) ok "${line#PASS }" ;; FAIL\ *) no "${line#FAIL }" ;; *) no "(K) MCP probe crashed: $line" ;; esac
done <"$TMP/mcp_tierfiles.out"
# line_bytes= and tier= in the default legend: one 700-byte comment line holding the only hit — the row's text is cut at the
# matched-line cap and the answer serves the comment tier.
FIXL="$TMP/longline"; mkdir -p "$FIXL/src"
python3 -c "print( 'int f() { return 1; } // ' + 'x' * 700 + ' NEEDLE' )" >"$FIXL/src/a.c"
runBin "$TMP/grep_long.xml" "$FIXL" --grep=NEEDLE --no-cache
GL="$( rootOf "$TMP/grep_long.xml" )"
LEGL="$( perl -0ne 'print $1 if /\A((?:\s*<!--.*?-->)+)/s' "$TMP/grep_long.xml" )"
if grep -q 'line_bytes="' "$TMP/grep_long.xml" && [ "$( attr "$GL" tier )" = "comment" ]; then
    ok "(K) presence guard — the long-line fixture carries line_bytes= and tier=\"comment\""
    case "$LEGL" in *'line_bytes='*) ok "(K) the default legend defines line_bytes= (the row's text was cut)" ;;
                    *)               no "(K) line_bytes= rides a row and the default legend never reads it: the cut reads as a bare number" ;; esac
    case "$LEGL" in *'tier=:'*)      ok "(K) the default legend defines tier=" ;;
                    *)               no "(K) tier=\"comment\" rides the root and the default legend never reads it" ;; esac
else
    no "(K) presence guard — the long-line fixture lost line_bytes= or tier=\"comment\"; (K) asserts nothing ($GL)$( whyEmpty "$TMP/grep_long.xml" )"
fi

echo
echo "=== (G) defs_capped= — a name with more definitions than defs_per_name_cap= floors --context-ratio ==="
FIX9="$TMP/defs9"; mkdir -p "$FIX9"
for i in 1 2 3 4 5 6 7 8 9; do printf 'int dup( int x ) { return x + %d; }\n' "$i" >"$FIX9/dup$i.cpp"; done
printf 'int dup( int x );\nint use() { return dup( 1 ); }\n' >"$FIX9/use.cpp"
runBin "$TMP/cr9.xml" "$FIX9" --context-ratio --no-cache
CR9="$( rootOf "$TMP/cr9.xml" )"
CAPV="$( attr "$CR9" defs_per_name_cap )"
[ -n "$CAPV" ] && [ "$CAPV" -lt 9 ] 2>/dev/null \
    && ok "(G) presence guard — defs_per_name_cap=\"$CAPV\" < 9 definitions of dup: the cap must have fired" \
    || no "(G) presence guard — defs_per_name_cap=\"$CAPV\" is not below the fixture's 9 definitions; the arm asserts nothing"
[ "$( attr "$CR9" defs_capped )" = "1" ] \
    && ok "(G) defs_capped=\"1\" discloses that a name's definitions were cut at the cap" \
    || no "(G) 9 definitions of one name against a cap of $CAPV and the root carries no defs_capped=\"1\" — the cap fired invisibly: $CR9"
[ "$( attr "$CR9" counts_floor )" = "1" ] \
    && ok "(G) defs_capped=\"1\" ⇒ counts_floor=\"1\" on the root (the uncounted candidates make ents=/rtok= floors)" \
    || no "(G) the cap fired and the root carries no counts_floor=\"1\": $CR9"
perl -0pe 's#-->#-->\n#g' "$TMP/cr9.xml" | grep -q 'defs_capped=' \
    && ok "(G) the legend defines defs_capped=" \
    || no "(G) defs_capped= is emitted but the legend never defines it"
# control: two definitions — under the cap — carry neither attribute
FIX2="$TMP/defs2"; mkdir -p "$FIX2"
for i in 1 2; do printf 'int dup( int x ) { return x + %d; }\n' "$i" >"$FIX2/dup$i.cpp"; done
printf 'int dup( int x );\nint use() { return dup( 1 ); }\n' >"$FIX2/use.cpp"
runBin "$TMP/cr2.xml" "$FIX2" --context-ratio --no-cache
CR2="$( rootOf "$TMP/cr2.xml" )"
case "$CR2" in
    *defs_capped=*|*'counts_floor="1"'*) no "(G) control: 2 definitions under the cap and the root carries a fired marker or a floor: $CR2" ;;
    *) ok "(G) control: under the cap ⇒ no defs_capped=, no counts_floor=" ;;
esac

echo
echo "=== (H) rows_capped= is a SAMPLE over EXACT counts — never counts_floor (the control the enumeration needed) ==="
# L1 (2026-09-19): the CLI default legend is compact; (H) reads the FULL --lint/--skipped legend prose, so both runs ask for it.
runBin "$TMP/lint_rows.xml" . --lint --limit=3 --no-cache --legend=full
RC_ROWS="$( grep -oE '<rule [^>]*rows_capped="1"[^>]*/>' "$TMP/lint_rows.xml" | wc -l | tr -d ' ' )"
if [ "$RC_ROWS" = "0" ]; then
    no "(H) presence guard — no <rule> row carries rows_capped=\"1\" under --lint --limit=3 on this repo$( whyEmpty "$TMP/lint_rows.xml" )"
else
    ok "(H) presence guard — $RC_ROWS <rule> row(s) carry rows_capped=\"1\" under --limit=3"
    [ "$( grep -oE '<rule [^>]*rows_capped="1"[^>]*/>' "$TMP/lint_rows.xml" | grep -c 'counts_floor' )" = "0" ] \
        && ok "(H) no rows_capped=\"1\" <rule> row carries counts_floor= (its count= is the true total)" \
        || no "(H) a <rule> row with rows_capped=\"1\" carries counts_floor= — an exact count presented as a floor"
    grep -q 'count= stays the true total' "$TMP/lint_rows.xml" \
        && ok "(H) the --lint legend states that count= stays the true total beside rows_capped=" \
        || no "(H) the --lint legend no longer says count= stays the true total"
fi
# --skipped (verbs_report.h's crawl-disclosure verb): 501 files of an unsupported extension overflow its 500-row list
FIXR="$TMP/rep501"; mkdir -p "$FIXR"
printf 'int a() { return 1; }\n' >"$FIXR/a.cpp"
python3 -c 'import sys,os
d=sys.argv[1]
for i in range(501): open(os.path.join(d,"blob%03d.zzz"%i),"w").write("x\n")' "$FIXR"
runBin "$TMP/rep501.md" "$FIXR" --skipped --no-cache --legend=full
REL="$( grep -oE '<[a-zA-Z_-]+ [^>]*rows_capped="1"[^>]*>' "$TMP/rep501.md" | head -1 )"
if [ -z "$REL" ]; then
    no "(H) presence guard — --skipped on 501 unsupported files carries no rows_capped=\"1\" element ($( grep -oE 'unsupported="[0-9]+"' "$TMP/rep501.md" | head -1 ))$( whyEmpty "$TMP/rep501.md" )"
else
    ok "(H) presence guard — the --skipped root carries rows_capped=\"1\" on 501 unsupported files"
    case "$REL" in
        *counts_floor*) no "(H) --skipped's rows_capped=\"1\" root carries counts_floor= — a SAMPLE marker over exact counts presented as a floor: $REL" ;;
        *)              ok "(H) --skipped's rows_capped=\"1\" root carries no counts_floor= (every count stays exact)" ;;
    esac
    grep -q 'every count stays exact' "$TMP/rep501.md" \
        && ok "(H) the --skipped legend states every count stays exact beside rows_capped=" \
        || no "(H) the --skipped legend no longer says every count stays exact"
fi

echo
echo "=== (G4) well-formedness ==="
if command -v xmllint >/dev/null 2>&1; then
    for f in match_bare match_all match_page match_small lint_bare lint_all lint_page lint_select lint_ignore lint_keep grep_tier grep_small cr9 cr2 lint_rows; do
        [ -s "$TMP/$f.xml" ] || continue
        if xmllint --noout "$TMP/$f.xml" 2>/dev/null; then ok "(G4) $f.xml is well-formed"; else no "(G4) $f.xml FAILED xmllint"; fi
    done
else
    no "(G4) xmllint is NOT INSTALLED — the arm could not run"
fi

# ── (I) run-vs-feature: a verdict derived from a DEAD run must not name the feature ──────────────────
#
# The arm the 2026-09-09 macOS shard needed and did not have. Every guard above reads an attribute out
# of a file; when the command that wrote it dies, the attribute is missing for a reason that has nothing
# to do with the feature under test. The guards now append whyEmpty; this proves that suffix actually
# discriminates instead of being decoration.
echo
echo "=== (I) a verdict from a DEAD run names the run, not the feature ==="
: >"$TMP/i_dead.xml"; printf '3' >"$TMP/i_dead.xml.rc"; printf 'ripwire: could not open index\nsecond line\n' >"$TMP/i_dead.xml.err"
: >"$TMP/i_live.xml"; printf '0' >"$TMP/i_live.xml.rc"; : >"$TMP/i_live.xml.err"
: >"$TMP/i_kill.xml"; printf '137' >"$TMP/i_kill.xml.rc"; : >"$TMP/i_kill.xml.err"
printf '<grep/>' >"$TMP/i_ok.xml"; printf '0' >"$TMP/i_ok.xml.rc"; : >"$TMP/i_ok.xml.err"
: >"$TMP/i_silent.xml"; printf '0' >"$TMP/i_silent.xml.rc"; : >"$TMP/i_silent.xml.err"
deadMsg="$( whyEmpty "$TMP/i_dead.xml" )"
killMsg="$( whyEmpty "$TMP/i_kill.xml" )"
okMsg="$( whyEmpty "$TMP/i_ok.xml" )"
silentMsg="$( whyEmpty "$TMP/i_silent.xml" )"
unrecMsg="$( whyEmpty "$TMP/i_never_ran.xml" )"

case "$deadMsg" in
    *"THE RUN ITSELF FAILED (rc=3)"*"could not open index"*)
        ok "(I) a refusal is named with its rc AND its first stderr line, so the verdict cannot be read as a feature failure" ;;
    *)  no "(I) a refusal produced no diagnostic naming rc and stderr: [$deadMsg]" ;;
esac
case "$deadMsg" in
    *'second line'*) no "(I) whyEmpty spilled the whole stderr — one line is the contract, a wall of text gets skipped rather than read: [$deadMsg]" ;;
    *)               ok "(I) only the FIRST stderr line is quoted, so the diagnostic stays readable" ;;
esac
# A KILLED run is the CI case: the process never reached its own error path, so there is no stderr to
# quote and rc is the only evidence there is. Reporting it as a plain non-zero exit would send the next
# reader looking for a ripwire message that was never written.
case "$killMsg" in
    *"KILLED by signal 9"*"OOM killer"*) ok "(I) a killed run is named by SIGNAL, with the reading a CI runner actually needs (137 is not an exit code)" ;;
    *)                                   no "(I) rc=137 was not decoded as a signal — the next reader hunts for a stderr line that cannot exist: [$killMsg]" ;;
esac
# The arm above matches SUBSTRINGS, and the first draft of whyEmpty passed it while emitting raw shell
# source: a nested case-inside-printf leaked `printf ' (SIGKILL ...)';;` verbatim, which contains both
# substrings and so satisfied the assertion without ever producing a sentence. Shape matched where a
# value was meant, in the arm written to catch exactly that. So: no diagnostic may carry shell syntax.
for m in "$deadMsg" "$killMsg" "$silentMsg" "$unrecMsg"; do
    case "$m" in
        *";;"*|*"printf "*|*'$( '*|*"esac"*)
            no "(I) a diagnostic leaked SHELL SOURCE instead of prose — a substring assertion would still pass on it: [$m]" ;;
    esac
done
ok "(I) no diagnostic carries shell syntax (;; printf esac \$( ) — the messages are sentences, not source"
# Exited 0 and wrote nothing: currently indistinguishable from "the feature did not fire", and the more
# alarming of the two, so it must not be silent.
case "$silentMsg" in
    *"EXITED 0 AND WROTE NOTHING"*) ok "(I) a silent-empty success is called out as its own bug rather than blamed on the feature" ;;
    *)                              no "(I) a run that exited 0 and wrote nothing added no diagnostic: [$silentMsg]" ;;
esac
# The negative control is the load-bearing half: a clean run WITH output must add NOTHING, or every
# honest arm in this file grows a spurious suffix and the signal is worth nothing.
if [ -z "$okMsg" ]; then
    ok "(I) control: a clean run that produced output adds nothing, so honest verdicts are unchanged"
else
    no "(I) control: a CLEAN run still appended a diagnostic — every arm would carry noise: [$okMsg]"
fi
case "$unrecMsg" in
    *"did not record the run rc"*) ok "(I) an unconverted call site says so, so a half-converted file cannot look fully covered" ;;
    *)                             no "(I) a call site with no recorded rc was treated as clean: [$unrecMsg]" ;;
esac
# The discrimination that matters: all four unusable states must differ from the clean one AND from
# each other. Identical text for two different causes is the entire defect this arm exists for.
if [ "$deadMsg" != "$okMsg" ] && [ "$killMsg" != "$okMsg" ] && [ "$silentMsg" != "$okMsg" ] \
   && [ "$deadMsg" != "$killMsg" ] && [ "$deadMsg" != "$silentMsg" ] && [ "$killMsg" != "$silentMsg" ]; then
    ok "(I) refusal, kill, silent-empty and clean all yield DIFFERENT text — the defect was that the first three were indistinguishable from the last"
else
    no "(I) two distinct causes still yield identical text — the arm proves nothing: refusal=[$deadMsg] kill=[$killMsg] silent=[$silentMsg] clean=[$okMsg]"
fi

echo
[ "$fail" -eq 0 ] && { echo "collectioncapcheck: ALL PASS"; exit 0; }
echo "collectioncapcheck: FAILURES"; exit 1
