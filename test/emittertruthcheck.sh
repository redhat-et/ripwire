#!/usr/bin/env bash
# emittertruthcheck.sh — the gate for the r27-emitters lane ( items 1, 2, 8,
# 10, 14). Every check here pins a behavior that USED to lie to the caller: a truncated list with no marker,
# a refusal that shipped a payload anyway, a "not reachable" that was reachable, and an "unknown flag" that
# was really an unknown value.
#
# Asserts:
#   P2.1  silent truncation — total=/shown=/capped= (the --communities / --graph-query vocabulary):
#           --impact             reaches= is the TRUE radius, shown= the printed slice, capped="1" when cut
#           --match              hits=/shown=/capped= + hits_capped= (hits= is a FLOOR at the engine limit)
#           --grep               hits=/shown=/capped= + hits_capped= (collection-budget floor)
#           --seams              seam_pairs=/shown=/capped=, and per-<seam> untested=/shown=/capped=
#           --external-surface   names=/shown=/capped=
#           the UNtruncated case reports capped="0" and shown==total (no false alarm)
#           --impact --json and --format=columnar carry the same shown=/capped= as the XML
#   P2.2  --top-k=0 = "payload only": `--top-k=0 --expand=X` EMITS THE BODY (it used to emit zero bytes),
#         is strictly smaller than the default ride-along run, stays xmllint-clean, and --top-k=0 with no
#         payload verb is refused with exit 1 (never a zero-byte success)
#   P2.8  error-path hygiene: --expand/--outline on a missing symbol exit 1 with ZERO bytes on stdout (the
#         22 KB unrelated-map payload is gone); --uses on a name with no def AND no reference site exits 1
#         with a did-you-mean, while a genuine EXTERNAL symbol (no def, real reference sites) still exits 0
#         with external="1" — the documented feature is preserved
#   P2.10 --path echoes the def it actually bound (from_p=/to_p=) and how many it could have (from_defs=/
#         to_defs=), reaches the RIGHT def when a name has many (the old lowest-NodeId bind reported
#         reachable="0" for a path that exists), and prints hint="… --connect=A,B …" on a real dead end
#   P2.14 --rank-by=BOGUS / --format=BOGUS name the unknown VALUE and list the supported set (they used to
#         claim the FLAG did not exist); every supported value still parses
#   G4    every changed emitter stays xmllint-clean
#   G5    the DEFAULT map (`ripwire <dir>`, no flags) is byte-identical across two runs and gained no
#         attribute from this lane — flags stayed additive
#
# Usage:
#   test/emittertruthcheck.sh
#   RIPWIRE_BIN=asan/ripwire test/emittertruthcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" emittertruthcheck   # a binary that cannot run fails every arm: stop before them

# attribute reader: attr <file> <name>  ->  the first value of name="…"
attr(){ sed -n "s/.*[[:space:]]$2=\"\([^\"]*\)\".*/\1/p" "$1" | head -1; }
has(){ grep -q "$2" "$1"; }

# ---------------------------------------------------------------------------------------------------
# a corpus with a KNOWN, large blast radius so the 40-row --impact cap is guaranteed to engage, plus a
# same-name-in-two-files pair so the --path multi-def bind is exercised deterministically.
# ---------------------------------------------------------------------------------------------------
SRC="$TMP/corpus"
mkdir -p "$SRC/lib" "$SRC/app"

cat > "$SRC/lib/core.c" <<'EOF'
int leaf( int x ) { return x + 1; }
EOF

# 60 distinct callers of leaf() → reaches=60 > the 40-row cap. They live in app/ so the same 60 edges are
# also one app→lib SEAM with far more than the 5 example edges a <seam> prints — that is the --seams cut.
{
  echo 'int leaf( int x );'
  i=0
  while [ "$i" -lt 60 ]; do
    printf 'int caller_%02d( int x ) { return leaf( x ); }\n' "$i"
    i=$(( i + 1 ))
  done
} > "$SRC/app/callers.c"

# a call to a name this corpus never DEFINES — the genuine external-dependency case that --uses'
# external="1" and --external-surface both exist to report.
cat > "$SRC/app/ext.c" <<'EOF'
int shout( void )  { return zz_undefined_helper( 1 ); }
int shout2( void ) { return zz_undefined_beta( 2 ); }
int shout3( void ) { return zz_undefined_gamma( 3 ); }
int shout4( void ) { return zz_undefined_delta( 4 ); }
EOF

# two defs of entry(): the one in lib/ sorts first by path (lower NodeId) and is a DEAD END; the one in
# app/ genuinely reaches deep(). The old lowest-id bind picked lib/ and answered reachable="0".
cat > "$SRC/lib/entry_stub.c" <<'EOF'
int entry( void ) { return 0; }
EOF

cat > "$SRC/app/main.c" <<'EOF'
int deep( int x ) { return x * 2; }
int middle( int x ) { return deep( x ); }
int entry( void ) { return middle( 7 ); }
int orphan( void ) { return 3; }
EOF

echo "== P2.1 silent truncation: --impact =="
# L1 (2026-09-19): the CLI default legend is compact; these arms count real rows ('<s ', '<m ', '<hit '), and the compact legend spells those row shapes inside its comment, so they ask for the full legend.
"$BIN" "$SRC" --impact=leaf --legend=full > "$TMP/impact.xml" 2>/dev/null
rch="$( attr "$TMP/impact.xml" reaches )"; shw="$( attr "$TMP/impact.xml" shown )"; cap="$( attr "$TMP/impact.xml" capped )"
# IMPACT-POINTER-TAIL (verb-cap fix round 1b, 647286967): page 1 of a cut window prints rows 1-10 as <s> rows and rows 11-40 as
# <t p= sym=name:L,...> pointer rows, one per file. shown= and next_offset= count the <s> rows (an --offset walk serves 11.. unfolded),
# so the arithmetic is shown == <s> rows == next_offset, and <s> rows + pointer names == the 40-row window: no row of it is dropped.
read -r srows trows <<<"$( python3 -c 'import re,sys; t=re.sub(r"<!--.*?-->","",open(sys.argv[1]).read(),flags=re.S); print(t.count("<s "), sum(len(re.findall(r"[^,]+?:\d+(?:,|$)",s)) for s in re.findall(r"<t p=\"[^\"]*\" sym=\"([^\"]*)\"",t)))' "$TMP/impact.xml" )"
nof="$( attr "$TMP/impact.xml" next_offset )"
if [ "$rch" = "60" ]; then ok "--impact reaches=60 (true blast radius)"; else no "--impact reaches='$rch' (want 60)"; fi
if [ "$shw" = "$srows" ] && [ "$nof" = "$shw" ]; then ok "--impact shown=$shw = the <s> rows printed = next_offset"; else no "--impact shown='$shw' next_offset='$nof' but $srows <s> rows printed"; fi
if [ "$cap" = "1" ]; then ok "--impact capped=1 on a truncated listing"; else no "--impact capped='$cap' (want 1)"; fi
if [ $(( ${srows:-0} + ${trows:-0} )) = 40 ]; then ok "--impact the 40-row window is printed whole: $srows <s> rows + $trows pointer names"; else no "--impact window: $srows <s> rows + $trows pointer names != 40"; fi

"$BIN" "$SRC" --impact=middle > "$TMP/impact_small.xml" 2>/dev/null
srch="$( attr "$TMP/impact_small.xml" reaches )"; sshw="$( attr "$TMP/impact_small.xml" shown )"; scap="$( attr "$TMP/impact_small.xml" capped )"
[ "$scap" = "0" ] && [ "$srch" = "$sshw" ] && ok "--impact capped=0 + shown==reaches when nothing was cut" \
                                           || no "--impact untruncated: reaches='$srch' shown='$sshw' capped='$scap'"

"$BIN" "$SRC" --impact=leaf --json > "$TMP/impact.json" 2>/dev/null
# The JSON page disclosure is pageDisclosure's seven-key vocabulary now, so
# `capped` is a JSON BOOLEAN (true/false) rather than the 0/1 the hand-rolled pair emitted — the XML attribute
# keeps "0"/"1", the JSON sibling spells the same fact the way JSON spells booleans, and both are ALWAYS
# present rather than inferable from a missing key.
if has "$TMP/impact.json" '"shown":40'; then ok "--impact --json carries shown"; else no "--impact --json lost shown"; fi
if has "$TMP/impact.json" '"capped":true'; then ok "--impact --json carries capped"; else no "--impact --json lost capped"; fi

"$BIN" "$SRC" --impact=leaf --format=columnar > "$TMP/impact.col" 2>/dev/null
if has "$TMP/impact.col" 'shown="40"'; then ok "--impact --format=columnar carries shown"; else no "--impact columnar lost shown"; fi
if has "$TMP/impact.col" 'capped="1"'; then ok "--impact --format=columnar carries capped"; else no "--impact columnar lost capped"; fi

echo "== P2.1 silent truncation: --match / --grep / --seams / --external-surface =="
"$BIN" "$SRC" --match='(call_expression function: (identifier) @f)' --pack-top-n=5 --legend=full > "$TMP/match.xml" 2>/dev/null
mh="$( attr "$TMP/match.xml" hits )"; ms="$( attr "$TMP/match.xml" shown )"; mc="$( attr "$TMP/match.xml" capped )"
mrows="$( grep -o '<m ' "$TMP/match.xml" | wc -l | tr -d ' ' )"
[ -n "$mh" ] && [ "$ms" = "5" ] && [ "$mc" = "1" ] && [ "$mrows" = "5" ] \
    && ok "--match hits=$mh shown=5 capped=1 over 5 rows" || no "--match hits='$mh' shown='$ms' capped='$mc' rows=$mrows"
if has "$TMP/match.xml" 'hits_capped='; then ok "--match reports hits_capped (hits= floor vs total)"; else no "--match has no hits_capped"; fi

"$BIN" "$SRC" --grep=leaf --pack-top-n=4 --legend=full > "$TMP/grep.xml" 2>/dev/null
gh="$( attr "$TMP/grep.xml" hits )"; gs="$( attr "$TMP/grep.xml" shown )"; gc="$( attr "$TMP/grep.xml" capped )"
grows="$( grep -o '<hit ' "$TMP/grep.xml" | wc -l | tr -d ' ' )"
[ "$gs" = "4" ] && [ "$gc" = "1" ] && [ "$grows" = "4" ] \
    && ok "--grep hits=$gh shown=4 capped=1 over 4 rows" || no "--grep hits='$gh' shown='$gs' capped='$gc' rows=$grows"
if has "$TMP/grep.xml" 'hits_capped='; then ok "--grep reports hits_capped (collection-budget floor)"; else no "--grep has no hits_capped"; fi

"$BIN" "$SRC" --seams > "$TMP/seams.xml" 2>/dev/null
if has "$TMP/seams.xml" 'seam_pairs='; then ok "--seams reports seam_pairs (total)"; else no "--seams has no seam_pairs"; fi
# §P8 vocabulary: the root said shown_seam_pairs= AND capped= — the noun-prefixed spelling and the bare one
# in a single element. The root has ONE listing, so it is the bare pair now (src/pageview.h, THE TRUNCATION
# VOCABULARY, rule 1); the noun prefix is reserved for elements carrying SEVERAL independent listings.
grep -q '<seams [^>]*seam_pairs="[0-9]*" shown="[0-9]*" capped="[01]"' "$TMP/seams.xml" \
    && ok "--seams root carries seam_pairs=/shown=/capped= (one convention, not two)" \
    || no "--seams root does not carry the bare seam_pairs=/shown=/capped= triple"
has "$TMP/seams.xml" 'shown_seam_pairs=' \
    && no "--seams still emits shown_seam_pairs= (the noun-prefixed form was retired)" \
    || ok "--seams no longer emits shown_seam_pairs= beside a bare capped="
grep -q '<seam [^>]*untested="[0-9]*" shown="[0-9]*" capped="[01]"' "$TMP/seams.xml" \
    && ok "--seams per-<seam> carries untested=/shown=/capped=" || no "--seams <seam> row lacks shown=/capped="

"$BIN" "$SRC" --external-surface --pack-top-n=2 > "$TMP/ext.xml" 2>/dev/null
en="$( attr "$TMP/ext.xml" names )"; es="$( attr "$TMP/ext.xml" shown )"; ec="$( attr "$TMP/ext.xml" capped )"
[ "$es" = "2" ] && [ "$ec" = "1" ] && ok "--external-surface names=$en shown=2 capped=1" \
                                   || no "--external-surface names='$en' shown='$es' capped='$ec'"

echo "== P2.2 --top-k=0 emits the requested payload, not zero bytes =="
"$BIN" "$SRC" --top-k=0 --expand=middle > "$TMP/tk0.xml" 2>/dev/null; tk0rc=$?
# §L10: the SIZE comparison is against an EXPLICIT ranked-map run (--top-k=5), not the bare default. The
# bare default now runs through M6's own cheapest-complete-answer serving (src/main.cpp) and, on a small
# enough file, picks WHOLE-FILE mode — no ranked map AND no kBodiesLegend (src/serialize.h) — which can be
# smaller than the lean top-k=0 form's own legend overhead on a tiny fixture like this one's `middle()`.
# That is M6 doing its job, not a regression in what THIS arm means to assert: "--top-k=0 emits the body but
# skips the RANKED MAP a caller who did not ask for --top-k=0 pays for" — --top-k=5 pins that comparison to
# an actual map-riding-along run, which the bare default no longer reliably is.
"$BIN" "$SRC" --top-k=5 --expand=middle > "$TMP/tkd.xml" 2>/dev/null
n0="$( wc -c < "$TMP/tk0.xml" | tr -d ' ' )"; nd="$( wc -c < "$TMP/tkd.xml" | tr -d ' ' )"
if [ "$tk0rc" = "0" ]; then ok "--top-k=0 --expand exits 0"; else no "--top-k=0 --expand exit=$tk0rc"; fi
if [ "$n0" -gt 0 ]; then ok "--top-k=0 --expand emits $n0 bytes (was 0 — the body vanished)"; else no "--top-k=0 --expand emitted 0 bytes"; fi
if has "$TMP/tk0.xml" 'middle'; then ok "--top-k=0 --expand contains the requested body"; else no "--top-k=0 --expand has no body"; fi
if [ "$n0" -lt "$nd" ]; then ok "--top-k=0 ($n0 B) < explicit ranked-map run (--top-k=5, $nd B)"; else no "--top-k=0 $n0 B not smaller than the ranked-map run's $nd B"; fi
grep -q '<r ' "$TMP/tk0.xml" && no "--top-k=0 still emitted the ranked map" || ok "--top-k=0 emitted NO ranked map"

# --token-budget must still gate on what was ACTUALLY emitted: serialize() normally folds the body tokens
# into est_tokens, and with the map suppressed it never runs — the budget would otherwise pass on 0 no
# matter how large the payload.
"$BIN" "$SRC" --top-k=0 --expand=middle --token-budget=1 > /dev/null 2>&1; tbrc=$?
[ "$tbrc" = "3" ] && ok "--top-k=0 still honors --token-budget (exit 3 on overrun)" \
                  || no "--top-k=0 --token-budget=1 exit=$tbrc (want 3 — budget went blind)"
"$BIN" "$SRC" --top-k=0 --expand=middle --token-budget=100000 > /dev/null 2>&1; tbrc2=$?
if [ "$tbrc2" = "0" ]; then ok "--top-k=0 under a generous --token-budget exits 0"; else no "--top-k=0 generous budget exit=$tbrc2"; fi

"$BIN" "$SRC" --top-k=0 > "$TMP/tk0alone.xml" 2>/dev/null; alonerc=$?
na="$( wc -c < "$TMP/tk0alone.xml" | tr -d ' ' )"
[ "$alonerc" != "0" ] && [ "$na" = "0" ] && ok "--top-k=0 with no payload verb: exit $alonerc, 0 bytes" \
                                         || no "--top-k=0 alone: exit=$alonerc bytes=$na (want non-zero exit, 0 bytes)"

echo "== P2.8 a refusal ships no payload =="
# §P12.1: didYouMean() now does true bounded edit distance and honestly omits a suggestion when nothing in
# the corpus is within a few edits (the old shared-prefix*4-lenDelta score always forced SOME guess, however
# nonsensical). "NoSuchSymbolZZZ" was never meant to be a plausible near-miss — it existed only to exercise
# the missing-symbol exit/payload path — so it no longer reliably carries a "did you mean" and testing that
# would be pinning the old bug, not a contract. Switched to "entryy", a genuine 1-edit typo of this
# fixture's real "entry" symbol, so the did-you-mean assertions test the actual (fixed) behavior.
"$BIN" "$SRC" --expand=entryy > "$TMP/exmiss.out" 2>"$TMP/exmiss.err"; exrc=$?
nx="$( wc -c < "$TMP/exmiss.out" | tr -d ' ' )"
if [ "$exrc" = "1" ]; then ok "--expand=MISSING exits 1"; else no "--expand=MISSING exit=$exrc (want 1)"; fi
if [ "$nx" = "0" ]; then ok "--expand=MISSING writes 0 bytes to stdout"; else no "--expand=MISSING wrote $nx bytes of payload"; fi
if has "$TMP/exmiss.err" 'did you mean'; then ok "--expand=MISSING keeps its did-you-mean"; else no "--expand=MISSING lost did-you-mean"; fi

"$BIN" "$SRC" --outline=entryy > "$TMP/olmiss.out" 2>/dev/null; olrc=$?
no_="$( wc -c < "$TMP/olmiss.out" | tr -d ' ' )"
[ "$olrc" = "1" ] && [ "$no_" = "0" ] && ok "--outline=MISSING exits 1 with 0 bytes" \
                                      || no "--outline=MISSING exit=$olrc bytes=$no_"

"$BIN" "$SRC" --uses=entryy > "$TMP/usmiss.out" 2>"$TMP/usmiss.err"; usrc=$?
nu="$( wc -c < "$TMP/usmiss.out" | tr -d ' ' )"
if [ "$usrc" = "1" ]; then ok "--uses=MISSING exits 1 like its six siblings"; else no "--uses=MISSING exit=$usrc (want 1)"; fi
# 2026-10-01 (fix list #2): the refusal also prints its found="0" ANSWER on stdout, so "0 bytes" became "no payload":
# the answer element and its legend only, never a use-site row.
if grep -q 'found="0"' "$TMP/usmiss.out" && ! sed 's/<!--.*-->//' "$TMP/usmiss.out" | grep -q '<u '; then ok "--uses=MISSING writes only its found=\"0\" answer (no use-site row)"; else no "--uses=MISSING wrote $nu bytes of payload"; fi
if has "$TMP/usmiss.err" 'did you mean'; then ok "--uses=MISSING offers a did-you-mean"; else no "--uses=MISSING has no did-you-mean"; fi

# the DOCUMENTED external case must survive: zz_undefined_helper is CALLED in app/ext.c but defined nowhere.
"$BIN" "$SRC" --uses=zz_undefined_helper > "$TMP/usext.out" 2>/dev/null; usextrc=$?
uext="$( attr "$TMP/usext.out" external )"; ucnt="$( attr "$TMP/usext.out" count )"
if [ "$usextrc" = "0" ]; then ok "--uses on a genuine external symbol still exits 0"; else no "--uses external exit=$usextrc"; fi
[ "$uext" = "1" ] && [ "${ucnt:-0}" -gt 0 ] && ok "--uses external=\"1\" count=$ucnt preserved (def-less but referenced)" \
                                            || no "--uses external='$uext' count='$ucnt' — the documented feature broke"

echo "== P2.10 --path: which def, and a pivot on a dead end =="
"$BIN" "$SRC" --path=entry,deep > "$TMP/path.xml" 2>/dev/null
pr="$( attr "$TMP/path.xml" reachable )"; pfd="$( attr "$TMP/path.xml" from_defs )"; pfp="$( attr "$TMP/path.xml" from_p )"
if [ "$pfd" = "2" ]; then ok "--path from_defs=2 makes the ambiguity visible"; else no "--path from_defs='$pfd' (want 2)"; fi
if [ -n "$pfp" ]; then ok "--path echoes the bound def from_p=$pfp"; else no "--path has no from_p"; fi
if [ "$pr" = "1" ]; then ok "--path finds the path through the RIGHT def (was reachable=0)"; else no "--path reachable='$pr' (want 1)"; fi
if has "$TMP/path.xml" 'to_p='; then ok "--path echoes to_p"; else no "--path has no to_p"; fi
if has "$TMP/path.xml" 'to_defs='; then ok "--path echoes to_defs"; else no "--path has no to_defs"; fi

"$BIN" "$SRC" --path=orphan,leaf > "$TMP/dead.xml" 2>/dev/null
dr="$( attr "$TMP/dead.xml" reachable )"
if [ "$dr" = "0" ]; then ok "--path reports reachable=0 on a genuine dead end"; else no "--path dead end reachable='$dr'"; fi
if has "$TMP/dead.xml" 'hint='; then ok "--path dead end carries a hint="; else no "--path dead end has no hint="; fi
if has "$TMP/dead.xml" 'connect=orphan,leaf'; then ok "--path hint names --connect=A,B"; else no "--path hint does not name --connect=A,B"; fi
grep -q 'hint=' "$TMP/path.xml" && no "--path emits a hint on a REACHABLE path (should not)" || ok "--path emits no hint when reachable"

echo "== P2.14 an unknown VALUE is not an unknown FLAG =="
"$BIN" "$SRC" --rank-by=bogus > /dev/null 2>"$TMP/rb.err"; rbrc=$?
if [ "$rbrc" != "0" ]; then ok "--rank-by=bogus exits non-zero ($rbrc)"; else no "--rank-by=bogus exit=0"; fi
if has "$TMP/rb.err" "unknown value 'bogus'"; then ok "--rank-by names the unknown VALUE"; else no "--rank-by still blames the flag: $( cat "$TMP/rb.err" )"; fi
if has "$TMP/rb.err" 'pagerank'; then ok "--rank-by lists the supported set"; else no "--rank-by lists no supported values"; fi
grep -q "unknown flag" "$TMP/rb.err" && no "--rank-by still says 'unknown flag'" || ok "--rank-by no longer says 'unknown flag'"

"$BIN" "$SRC" --format=bogus > /dev/null 2>"$TMP/fm.err"; fmrc=$?
if [ "$fmrc" != "0" ]; then ok "--format=bogus exits non-zero ($fmrc)"; else no "--format=bogus exit=0"; fi
if has "$TMP/fm.err" "unknown value 'bogus'"; then ok "--format names the unknown VALUE"; else no "--format still blames the flag: $( cat "$TMP/fm.err" )"; fi
if has "$TMP/fm.err" 'columnar'; then ok "--format lists the supported set"; else no "--format lists no supported values"; fi

# §P6.7 (2026-07-28 output audit): the error text's advertised value set must equal the set that ACTUALLY
# WORKS — this is the deckcheck fabrication class, in the binary's own error string, where deckcheck cannot
# see it. Extract the "(supported: a|b|c)" list from the live error text itself (not a hardcoded copy of it)
# and assert every one of those values actually parses with exit 0.
fmsupported="$( grep -oE '\(supported: [^)]+\)' "$TMP/fm.err" | sed -E 's/\(supported: //; s/\)//' )"
if [ -n "$fmsupported" ]; then ok "--format error names a supported set to reconcile against"; else no "--format error has no (supported: …) list to reconcile"; fi
IFS='|' read -r -a fmvalues <<< "$fmsupported"
# Each value is exercised on a verb it is DEFINED for.: columnar/rows on the bare map
# used to exit 0 by ignoring the flag, so testing them there proved the accept-and-ignore bug rather than the
# feature; they now refuse there, and the honest probe is the flat-list verb they actually re-serialize —
# exactly the shape `candidates` (a --for/--query-only value) has always needed.
fmprobe(){ # $1 = --format value → the verb that value is defined for
    case "$1" in
        candidates)    printf '%s' "--query=leaf" ;;
        columnar|rows) printf '%s' "--callers=leaf" ;;
        lines)         printf '%s' "--callers=leaf" ;;   # one of the ten row verbs (src/lineform.h)
        *)             printf '%s' "--top-k=2" ;;
    esac
}
for v in "${fmvalues[@]}"; do
    "$BIN" "$SRC" "$( fmprobe "$v" )" "--format=$v" > /dev/null 2>&1 \
        && ok "--format=$v (as advertised in the error text) actually works" \
        || no "--format=$v is advertised in the error text but does not work"
done

# The other half of the same reconciliation: every value the error string advertises must also be documented
# in --help — a real, working value that --help omits is exactly the fabrication class deckcheck exists to
# catch, just in text deckcheck cannot see (the binary's own --help/error strings, not a doc file).
helptext="$( "$BIN" --help=all 2>&1 )"
# collect every value --help actually advertises after "--format=" (e.g. "--format=xml|columnar|rows" and
# the standalone "--format=candidates" line), then check each error-advertised value is among them — not a
# bare substring match, which "rows"/"xml" would false-match against unrelated English prose elsewhere in
# --help (e.g. "New-symbol rows are still PRINTED").
helpvalues="$( echo "$helptext" | grep -oE -- '--format=[a-zA-Z|]+' | sed -E 's/--format=//' | tr '|' '\n' | sort -u )"
for v in "${fmvalues[@]}"; do
    echo "$helpvalues" | grep -qxF -- "$v" \
        && ok "--help documents --format=$v (matches the error text's advertised set)" \
        || no "--help does NOT document --format=$v, but the error text advertises it as supported"
done

# every documented value still parses
for v in pagerank authority hub rrf churn; do
    "$BIN" "$SRC" "--rank-by=$v" --top-k=2 > /dev/null 2>&1 \
        && ok "--rank-by=$v still accepted" || no "--rank-by=$v regressed"
done
for v in xml columnar rows; do
    "$BIN" "$SRC" "$( fmprobe "$v" )" "--format=$v" > /dev/null 2>&1 \
        && ok "--format=$v still accepted" || no "--format=$v regressed"
done
"$BIN" "$SRC" --query=leaf --format=candidates > /dev/null 2>&1 \
    && ok "--format=candidates still accepted" || no "--format=candidates regressed"
# §A5b, the other direction: a value that is real on ITS verb must REFUSE on a verb it cannot re-serialize,
# instead of exiting 0 unchanged. (--format=xml is the default shape, so it stays legal everywhere.)
for v in columnar rows; do
    "$BIN" "$SRC" --hotspots "--format=$v" > /dev/null 2>&1 \
        && no "--format=$v on --hotspots exits 0 — accepted and silently ignored" \
        || ok "--format=$v refuses on a verb with no flat row list (§A5b)"
done

echo "== G4 xmllint on every changed emitter =="
xmlok(){
    "$BIN" "$SRC" "$@" > "$TMP/g4.xml" 2>/dev/null
    if xmllint --noout "$TMP/g4.xml" 2>/dev/null; then ok "xmllint clean: $*"; else no "xmllint FAILED: $*"; fi
}
if command -v xmllint > /dev/null 2>&1; then
    xmlok --impact=leaf
    xmlok --seams
    xmlok --external-surface
    xmlok --path=entry,deep
    xmlok --path=orphan,leaf
    xmlok --grep=leaf
    xmlok --match='(call_expression function: (identifier) @f)'
    xmlok --top-k=0 --expand=middle
else
    echo "  SKIP  xmllint unavailable"
fi

echo "== MCP/CLI parity: the agent-facing surface must not keep the old lie =="
# The MCP `impact` and `path` verbs are SEPARATE emitters (mcpverbs.h), so a CLI-only fix would leave the
# surface most agents actually use still reporting 40-of-N with no marker and reachable="0" for a path that
# exists. Both verbs now carry the same attributes as the CLI.
if command -v python3 > /dev/null 2>&1; then
    mcp_text(){
        printf '%s\n%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$1" | "$BIN" --mcp 2>/dev/null | tail -1 |
        python3 -c 'import sys,json; r=json.load(sys.stdin); print("" if "error" in r else r["result"]["content"][0]["text"])'
    }
    mcp_text '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"impact","arguments":{"path":"'"$SRC"'","symbol":"leaf"}}}' > "$TMP/mcp_impact.xml"
    mi_r="$( attr "$TMP/mcp_impact.xml" reaches )"; mi_s="$( attr "$TMP/mcp_impact.xml" shown )"; mi_c="$( attr "$TMP/mcp_impact.xml" capped )"
    # MCP impact folds page 1 the same way (647286967): its shown= is the CLI's (the <s> rows), not 40
    [ "$mi_r" = "60" ] && [ "$mi_s" = "$shw" ] && [ "$mi_c" = "1" ] \
        && ok "MCP impact carries reaches=60 shown=$mi_s capped=1 (CLI parity)" \
        || no "MCP impact reaches='$mi_r' shown='$mi_s' capped='$mi_c' (CLI shown='$shw')"

    mcp_text '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"path_between","arguments":{"path":"'"$SRC"'","from":"entry","to":"deep"}}}' > "$TMP/mcp_path.xml"
    mp_r="$( attr "$TMP/mcp_path.xml" reachable )"; mp_d="$( attr "$TMP/mcp_path.xml" from_defs )"
    if [ "$mp_r" = "1" ]; then ok "MCP path resolves through the RIGHT def (reachable=1)"; else no "MCP path reachable='$mp_r'"; fi
    if [ "$mp_d" = "2" ]; then ok "MCP path echoes from_defs=2"; else no "MCP path from_defs='$mp_d'"; fi
    if has "$TMP/mcp_path.xml" 'from_p='; then ok "MCP path echoes from_p"; else no "MCP path has no from_p"; fi

    mcp_text '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"path_between","arguments":{"path":"'"$SRC"'","from":"orphan","to":"leaf"}}}' > "$TMP/mcp_dead.xml"
    if has "$TMP/mcp_dead.xml" 'hint='; then ok "MCP path dead end carries a hint="; else no "MCP path dead end has no hint="; fi
else
    echo "  SKIP  MCP parity (python3 unavailable)"
fi

echo "== G5 the default map stayed additive =="
"$BIN" "$SRC" --no-cache > "$TMP/def1.xml" 2>/dev/null
"$BIN" "$SRC" --no-cache > "$TMP/def2.xml" 2>/dev/null
cmp -s "$TMP/def1.xml" "$TMP/def2.xml" && ok "default map byte-identical run-to-run (det-gate)" \
                                       || no "default map is NOT deterministic"
# NOTE: the map header has carried its own shown= since long before this lane, so shown= alone is NOT a
# marker of contamination — check only the attributes this lane introduced.
grep -q 'capped=\|hits_capped=\|from_p=\|to_p=\|from_defs=\|to_defs=\|seam_pairs=' "$TMP/def1.xml" \
    && no "default map gained an r27-emitters attribute — G5 violated" \
    || ok "default map carries no r27-emitters attribute (flags stayed additive)"
# §P8 (2026-07-28) — REPINNED. What this line guards is that the default map is still the UNWRAPPED <r>
# document (no verb wrapper element around it), not that <r> has zero attributes. The root gained one
# attribute in the vocabulary pass — est_tokens=, the map's own size, previously reachable only inside
# an XML comment a conformant parser may discard. Matching '<r' followed by space-or-'>' keeps the
# wrapper check and stops re-breaking on every future root attribute.
if grep -q '<r[ >]' "$TMP/def1.xml"; then ok "default map still the bare, UNWRAPPED <r> root"; else no "default map root changed"; fi

# the hard G5 proof: the committed golden for test/fixture must still match byte-for-byte.
if [ -f "$ROOT/test/golden.xml" ]; then
    # L1 (2026-09-19): the CLI default legend is compact; test/golden.xml was recorded from the full default, so this run asks for it.
    ( cd "$ROOT" && "$BIN" test/fixture --no-cache --legend=full > "$TMP/gold.now" 2>/dev/null )
    cmp -s "$TMP/gold.now" "$ROOT/test/golden.xml" && ok "test/golden.xml still byte-identical (default output unchanged)" \
                                                  || no "test/golden.xml DIFFERS — the default map changed"
fi

# §P12.3: the "byte-identical to the (plain) default map" claim for --map-diff was FALSE (the map-diff
# header keeps changed= and an at= stamp). The corrected wording must not regress to the old absolute claim.
if grep -qE "byte-identical to the (plain )?default map" src/cli.h README.md; then
    no "P12.3 regression: the false byte-identical map-diff claim is back in cli.h or README"
else
    ok "P12.3: no absolute byte-identical map-diff claim in cli.h/README"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# P2.Z — THE ZERO-VS-OMITTED DISCLOSURE FAMILY (harvest-B card C5, 2026-09-05)
# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# THE PROPERTY: an attribute the tool's own CONSUMER-VISIBLE text declares unconditional is actually
# unconditional — it rides even when its value is 0, on every surface that carries it.
#
# Why this arm belongs in emittertruthcheck and not in a gate of its own. Every other check in this file
# pins a behaviour that USED to lie to the caller; this one pins the narrowest possible lie, and the one
# no other gate in the tree can see. test/legendcoveragecheck.sh asks "is every attribute you EMITTED
# defined in the legend?" — its enumeration is built FROM the emitted document, so an attribute that was
# SUPPRESSED is structurally invisible to it. test/truncvocabcheck.sh owns the paging/cap vocabulary and
# its rules are all "if shown= then …", so it cannot see an element that emits nothing either. The gap
# between them is exactly this: a legend that promises a field and an emitter that drops it at zero.
#
# The live case that made the arm (RED before the fix, on db6a416d): --grep prints, in its own legend,
# "tier_unclassified= hits in files nothing classified — always EMITTED, never suppressed", and
# grepTierAttrs()/grepTierKeys() guarded it behind `unclassifiedHits > 0`. A comment-only match with every
# hit file classified therefore printed `tier="comment" tier_parsed="2"` and NO tier_unclassified= — while
# the legend beside it swore the field could not be missing. The reading is load-bearing: tier_unclassified
# is what qualifies the tier= LABEL, so "0" is the PROOF the label covers every hit, and absence is the one
# state a reader cannot interpret. Same defect on the MCP twin, which has no CLI to re-ask from.
#
# (Z1) is the family half, and it is the arm's first question: WHICH MEMBER IS MISSING FROM THIS LIST?
# The roster is DERIVED from src/ (every consumer-visible string literal that claims unconditionality),
# never typed from memory, and compared against the expected set below. A new claim — in a new emitter or
# in an old one — fails this gate until someone decides whether it is true and gives it a (Z2) probe.
# Keyed by file + claim phrase, not line number, so the roster survives ordinary prose edits and re-opens
# the question when a claim itself changes. Source `//` comments are deliberately OUT of the family: the
# claim a consumer relies on is the one the tool PRINTS.
echo "== P2.Z zero-vs-omitted: a declared-unconditional attribute rides at zero =="

ZROSTER_EXPECTED="$( cat <<'EOF'
cli.h|always carries|1
cli.h|never dropped|2
cli.h|never suppressed|1
cli.h|prints even at 0|1
compactlegend.h|never dropped|1
forpage.h|never dropped|1
handoff.h|never dropped|1
ingest_astquery.h|never suppressed|1
landingplan.h|always printed|1
verbs_grep.h|always emitted|1
verbs_grep.h|always present|1
verbs_grep.h|never suppressed|1
verbs_quality.h|printed even at zero|2
verbs_report.h|never omitted|1
EOF
)"

ZROSTER_DERIVED="$( python3 - "$ROOT/src" <<'PY'
import re, os, sys, collections
SRC = sys.argv[1]
CLAIM = re.compile( r'(always (?:EMITTED|emitted|present|printed|carries|rides)'
                    r'|never (?:omitted|suppressed|absent|dropped|conditional)'
                    r'|prints? even at (?:0|zero)|printed even at (?:0|zero)|even when zero)' )
LIT = re.compile( r'"((?:[^"\\]|\\.)*)"' )
seen = collections.Counter()
for root, dirs, fns in os.walk( SRC ):
    for fn in sorted( fns ):
        if not fn.endswith( ( '.h', '.cpp' ) ):
            continue
        for line in open( os.path.join( root, fn ), errors='replace' ):
            if line.lstrip().startswith( '//' ):
                continue
            for lit in LIT.findall( line ):
                for m in CLAIM.finditer( lit ):
                    seen[ ( fn, m.group( 1 ).lower() ) ] += 1
for ( fn, ph ), n in sorted( seen.items() ):
    print( '%s|%s|%d' % ( fn, ph, n ) )
PY
)"

# presence guard: an extractor that finds nothing would make the whole arm green and inert.
if [ -z "$ZROSTER_DERIVED" ]; then
    no "(Z1) presence guard: the unconditionality-claim extractor found NOTHING in src/ — the arm is inert"
elif [ "$ZROSTER_DERIVED" = "$ZROSTER_EXPECTED" ]; then
    ok "(Z1) the unconditionality-claim roster is unchanged ($( printf '%s\n' "$ZROSTER_DERIVED" | wc -l | tr -d ' ' ) claims)"
else
    no "(Z1) the unconditionality-claim family CHANGED — a claim was added, moved or reworded; decide whether it is true, give it a (Z2) probe, then update ZROSTER_EXPECTED"
    printf '%s\n' "$ZROSTER_DERIVED" | diff -u <( printf '%s\n' "$ZROSTER_EXPECTED" ) - | sed -n '1,40p'
fi

# ── (Z2a) tier_unclassified= — the claim's own verb, CLI ────────────────────────────────────────────
# The corpus is built here rather than borrowed: the property is about a ZERO, so the probe must MAKE the
# zero. A token that appears only inside comments elects tier="comment" (so the disclosure block rides at
# all), and two tiny files are classified well inside the tier budget (so unclassifiedHits is 0).
ZSB="$TMP/zerosb"; mkdir -p "$ZSB"
cat > "$ZSB/a.cpp" <<'EOF'
// ZEROMARK_probe lives only in this comment
int alpha( int x ) { return x + 1; }
EOF
cat > "$ZSB/b.cpp" <<'EOF'
int beta( int x ) { return x * 2; }   // ZEROMARK_probe again, still only prose
EOF

"$BIN" "$ZSB" --grep=ZEROMARK_probe --no-cache > "$TMP/ztier.xml" 2>/dev/null
zRoot="$( grep -o '<grep [^>]*>' "$TMP/ztier.xml" | head -1 )"
if [ -z "$zRoot" ]; then
    no "(Z2a) presence guard: --grep produced no <grep> root on the zero corpus — the probe is inert"
elif ! printf '%s' "$zRoot" | grep -q 'tier_parsed='; then
    no "(Z2a) presence guard: the span-tier disclosure did NOT ride on the zero corpus (no tier_parsed=) — the probe no longer exercises the claim"
else
    ok "(Z2a) presence guard: the span-tier disclosure rides on the zero corpus (tier_parsed= present)"
    if printf '%s' "$zRoot" | grep -q 'tier_unclassified='; then
        zVal="$( printf '%s' "$zRoot" | sed -n 's/.*tier_unclassified="\([^"]*\)".*/\1/p' )"
        if [ "$zVal" = "0" ]; then
            ok "(Z2a) --grep: tier_unclassified=\"0\" rides at zero, as its legend promises"
        else
            no "(Z2a) --grep: tier_unclassified=\"$zVal\" — the probe stopped being a ZERO case; rebuild the corpus so it is one"
        fi
    else
        no "(Z2a) --grep DROPPED tier_unclassified= at zero while its own legend says 'always EMITTED, never suppressed' — root: $zRoot"
    fi
fi
# the claim itself must still be printed, or (Z2a) is asserting against nothing
# L1 (2026-09-19): the CLI default legend is compact; the (Z2a)/(Z2h) presence guards read the FULL legend's prose, so they ask for it.
"$BIN" "$ZSB" --grep=ZEROMARK_probe --no-cache --legend=full 2>/dev/null | grep -q 'always EMITTED, never suppressed' \
    && ok "(Z2a) presence guard: the legend clause under test is still printed by the verb" \
    || no "(Z2a) presence guard: --grep no longer prints the 'always EMITTED, never suppressed' clause"

# ── (Z2h) regex_lines_skipped= — "(regex only, always present)" ─────────────────────────────────────
# The long-line count is the proof that no line was kept from the regex engine, so "0" must ride; absence would read
# equally as "none skipped" and "the emitter dropped it".
"$BIN" "$ZSB" --regex='ZEROMARK_probe' --no-cache --legend=full >"$TMP/z2h.xml" 2>/dev/null
zRegexRoot="$( grep -o '<grep [^>]*>' "$TMP/z2h.xml" | head -1 )"
if [ -z "$zRegexRoot" ]; then
    no "(Z2h) presence guard: --regex produced no <grep> root on the zero corpus — the probe is inert"
elif printf '%s' "$zRegexRoot" | grep -q ' regex_lines_skipped="0"'; then
    ok "(Z2h) --regex: regex_lines_skipped=\"0\" rides at zero, as its legend promises"
else
    no "(Z2h) --regex DROPPED regex_lines_skipped= at zero while its own legend says 'always present' — root: $zRegexRoot"
fi
grep -q 'regex only, always present' "$TMP/z2h.xml" \
    && ok "(Z2h) presence guard: the legend clause under test is still printed by the verb" \
    || no "(Z2h) presence guard: --regex no longer prints the 'regex only, always present' clause"

# ── (Z2b) tier_unclassified= — the MCP twin ─────────────────────────────────────────────────────────
# Crossing the CLI/MCP seam is the point: an MCP-only agent has no CLI to re-ask from, so a dialect that
# drops a confidence qualifier drops it for good.
zMcp="$( printf '%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$ZSB"'","pattern":"ZEROMARK_probe"}}}' \
    | "$BIN" --mcp --no-cache 2>/dev/null | tail -1 )"
if ! printf '%s' "$zMcp" | grep -q 'tier_parsed'; then
    no "(Z2b) presence guard: the MCP grep verb returned no span-tier disclosure — the probe is inert"
elif printf '%s' "$zMcp" | grep -q 'tier_unclassified'; then
    ok "(Z2b) MCP grep: tier_unclassified rides at zero (CLI/MCP parity on the claim)"
else
    no "(Z2b) MCP grep DROPPED tier_unclassified at zero — the CLI legend's promise does not hold on the MCP surface"
fi

# ── (Z2c) register-macro-excluded= — 'printed even at zero' (verbs_quality.h + cli.h) ────────────────
# A fresh repo with no self-registering test macro makes the honest zero this claim is about.
ZQ="$TMP/zerorepo"; mkdir -p "$ZQ"
(
  cd "$ZQ" && git init -q . && git config user.email t@t && git config user.name t
  printf 'int keep( int a ) { return a + 1; }\n' > lib.h
  git add lib.h && git commit -qm base
  printf 'int keep( int a ) { return a + 1; }\nint added( int a ) { return a + 2; }\n' > lib.h
) >/dev/null 2>&1
"$BIN" "$ZQ" --quality-delta --no-cache > "$TMP/zqd.xml" 2>/dev/null
"$BIN" "$ZQ" --quality-delta --json --no-cache > "$TMP/zqd.json" 2>/dev/null
if ! grep -q '<quality-delta ' "$TMP/zqd.xml"; then
    no "(Z2c) presence guard: --quality-delta produced no root on the zero repo — the probe is inert"
else
    zRme="$( sed -n 's/.*register-macro-excluded="\([^"]*\)".*/\1/p' "$TMP/zqd.xml" | head -1 )"
    [ -n "$zRme" ] && ok "(Z2c) --quality-delta XML: register-macro-excluded=\"$zRme\" rides at zero" \
                   || no "(Z2c) --quality-delta XML DROPPED register-macro-excluded= — cli.h says it 'prints even at 0'"
    grep -q '"register-macro-excluded"' "$TMP/zqd.json" \
        && ok "(Z2c) --quality-delta --json: register-macro-excluded rides at zero" \
        || no "(Z2c) --quality-delta --json DROPPED register-macro-excluded"
fi

# ── (Z2g) api-new-surface= — 'printed even at zero' (verbs_quality.h, the second claim in that file) ────
# The zero repo's change added an export (api-new-surface=1), so make a second change that adds NONE: the
# body of keep() moves, no new symbol. The count must still ride, as the legend promises, at 0.
(
  cd "$ZQ" && git add lib.h && git commit -qm added
  printf 'int keep( int a ) { return a + 3; }\nint added( int a ) { return a + 2; }\n' > lib.h
) >/dev/null 2>&1
"$BIN" "$ZQ" --quality-delta --no-cache > "$TMP/zqd2.xml" 2>/dev/null
"$BIN" "$ZQ" --quality-delta --json --no-cache > "$TMP/zqd2.json" 2>/dev/null
if ! grep -q '<quality-delta ' "$TMP/zqd2.xml"; then
    no "(Z2g) presence guard: --quality-delta produced no root on the body-only change — the probe is inert"
else
    zAns="$( sed -n 's/.*api-new-surface="\([^"]*\)".*/\1/p' "$TMP/zqd2.xml" | head -1 )"
    [ "$zAns" = "0" ] && ok "(Z2g) --quality-delta XML: api-new-surface=\"0\" rides at zero on a body-only change" \
                      || no "(Z2g) --quality-delta XML: api-new-surface= is '$zAns' on a body-only change — the legend says it is printed even at zero"
    grep -q '"api-new-surface"' "$TMP/zqd2.json" \
        && ok "(Z2g) --quality-delta --json: api-new-surface rides at zero" \
        || no "(Z2g) --quality-delta --json DROPPED api-new-surface at zero"
fi

# ── (Z2d) sub_windows= — 'the denominator and is never omitted' (verbs_report.h) ─────────────────────
"$BIN" "$ROOT" --cochange --no-cache > "$TMP/zco.xml" 2>/dev/null
zCoRoot="$( grep -o '<cochange [^>]*>' "$TMP/zco.xml" | head -1 )"
if [ -z "$zCoRoot" ]; then
    ok "(Z2d) --cochange produced no root here (no git history) — probe skipped, not asserted"
elif printf '%s' "$zCoRoot" | grep -q 'sub_windows='; then
    ok "(Z2d) --cochange: sub_windows= rides, as its legend promises"
else
    no "(Z2d) --cochange DROPPED sub_windows= — its own legend says it 'is never omitted'"
fi

# ── (Z2e) confidence=/margin_pct= — 'the <ctx> root always carries' (cli.h) ──────────────────────────
# margin_pct is 0 on the zero corpus, which is precisely the value a present-only emitter would drop.
"$BIN" "$ZSB" --for="alpha" --no-cache > "$TMP/zfor.xml" 2>/dev/null
"$BIN" "$ZSB" --for="alpha" --json --no-cache > "$TMP/zfor.json" 2>/dev/null
zForRoot="$( grep -o '<ctx [^>]*>' "$TMP/zfor.xml" | head -1 )"
if [ -z "$zForRoot" ]; then
    no "(Z2e) presence guard: --for produced no <ctx> root on the zero corpus — the probe is inert"
else
    printf '%s' "$zForRoot" | grep -q 'confidence=' && printf '%s' "$zForRoot" | grep -q 'margin_pct=' \
        && ok "(Z2e) --for XML: the <ctx> root carries confidence=/margin_pct= at margin_pct=0" \
        || no "(Z2e) --for XML dropped confidence=/margin_pct= — cli.h says the <ctx> root ALWAYS carries them"
    grep -q '"confidence"' "$TMP/zfor.json" && grep -q '"margin_pct"' "$TMP/zfor.json" \
        && ok "(Z2e) --for --json: the same two keys ride" \
        || no "(Z2e) --for --json dropped confidence/margin_pct"
fi
# (Z2f) the three surface counts --for's JSON reserves budget for BECAUSE 0 must mean "genuinely none on
# this surface", not "not computed this run" (verbs_for.h §B1.4).
zMissing=""
for k in lego_total compose_total routes_total; do
    grep -q "\"$k\"" "$TMP/zfor.json" || zMissing="$zMissing $k"
done
[ -z "$zMissing" ] && ok "(Z2f) --for --json: lego_total/compose_total/routes_total all ride at 0" \
                   || no "(Z2f) --for --json dropped at zero:$zMissing"

# ── (Z2i) --handoff verified rows — "verified rows are never dropped" (handoff.h, and TRAIN 9's compact
#     reading of withheld_rows= in compactlegend.h, which restates the same promise in the DEFAULT posture) ──
# The claim is about what a BUDGET may not take, so the probe has to make the budget bite: an unbudgeted run
# gives the verified row count, and a budget small enough to set withheld="1" must leave that count identical.
# Asserted in the default posture, which is where a reader now meets the claim.
"$BIN" "$ROOT" --handoff --no-cache > "$TMP/zho.xml" 2>/dev/null
"$BIN" "$ROOT" --handoff --token-budget=400 --no-cache > "$TMP/zhb.xml" 2>/dev/null
zHoV="$( tr '<' '\n' < "$TMP/zho.xml" | sed -n '/^verified/,/^\/verified/p' | grep -c '^[a-z]' )"
zHbV="$( tr '<' '\n' < "$TMP/zhb.xml" | sed -n '/^verified/,/^\/verified/p' | grep -c '^[a-z]' )"
zHbRoot="$( grep -o '<handoff [^>]*>' "$TMP/zhb.xml" | head -1 )"
if [ -z "$zHbRoot" ] || [ "$zHoV" -lt 2 ]; then
    no "(Z2i) presence guard: --handoff produced no root or no verified rows here — the probe is inert"
elif ! printf '%s' "$zHbRoot" | grep -q 'withheld="1"'; then
    no "(Z2i) presence guard: --token-budget=400 did not make the budget bite (no withheld=\"1\") — the probe proves nothing"
elif [ "$zHoV" = "$zHbV" ]; then
    ok "(Z2i) --handoff: the budget withheld heuristic rows and left all $zHoV verified rows, as both legends promise"
else
    no "(Z2i) --handoff DROPPED verified rows under a budget ($zHoV -> $zHbV) while its legend says they are never dropped"
fi
grep -q 'verified rows are never dropped' "$TMP/zhb.xml" \
    && ok "(Z2i) presence guard: the default posture still prints the clause under test" \
    || no "(Z2i) presence guard: the default --handoff legend no longer prints the never-dropped clause"

# ── (Z2j) --for page attrs_shed= — "the row itself is never dropped" (forpage.h, #520's attribute shed) ──
# The claim is about what the shed may not take, so the probe has to make the shed fire: a --for page whose ONE-ROW
# floor exceeds an explicit --token-budget. The fixture's only answer row carries a very long sc= (twelve nested
# namespaces), so the shed's scope rung can bring the page under budget even in the full legend, which is where the
# clause is printed (the compact reading of attrs_shed= does not restate it). The budget is derived from the same
# page's own price at --token-budget=9999 (where it fits unshed), so it does not depend on $TMP's path length: 40 tokens
# under that price is inside the shed's ~95-token window (measured: 955 unshed, 859 shed on the 7c851ba77 build).
ZSH="$TMP/shedsb"; mkdir -p "$ZSH"
{
  printf 'namespace %s {\n' "$( i=0; s=''; while [ "$i" -lt 12 ]; do s="$s${s:+::}shedprobe_namespace_level_$( printf '%02d' "$i" )"; i=$(( i + 1 )); done; printf '%s' "$s" )"
  echo 'int shed_probe_target( int a ) { return a + 1; }'
  echo 'int shed_probe_caller( int a ) { return shed_probe_target( a ); }'
  echo '}'
} > "$ZSH/probe.cpp"
"$BIN" "$ZSH" --for="shed probe target" --token-budget=9999 --limit=1 --offset=0 --legend=full --no-cache > "$TMP/zsh_fit.xml" 2>/dev/null
zShFitEst="$( grep -o '<sigs [^>]*>' "$TMP/zsh_fit.xml" | head -1 | sed -n 's/.* est_tokens="\([0-9]*\)".*/\1/p' )"
zShBudget=$(( ${zShFitEst:-0} - 40 ))
"$BIN" "$ZSH" --for="shed probe target" --token-budget="$zShBudget" --limit=1 --offset=0 --legend=full --no-cache > "$TMP/zsh.xml" 2>/dev/null
zShRoot="$( grep -o '<sigs [^>]*>' "$TMP/zsh.xml" | head -1 )"
zShRows="$( grep -o '<d [^>]*>' "$TMP/zsh.xml" )"
zShN="$( printf '%s' "$zShRows" | grep -c '<d ' )"
if [ -z "$zShFitEst" ] || [ "$zShBudget" -le 0 ] || [ -z "$zShRoot" ]; then
    no "(Z2j) presence guard: --for produced no candidate page on the shed fixture — the probe is inert"
elif ! printf '%s' "$zShRoot" | grep -q 'attrs_shed="1"'; then
    no "(Z2j) presence guard: --token-budget=$zShBudget (page price $zShFitEst) did not make the shed fire (no attrs_shed=\"1\") — the probe proves nothing"
elif [ "$zShN" = "1" ] && printf '%s' "$zShRows" | grep ' n="shed_probe_target"' | grep ' p="probe.cpp"' | grep -q ' l="[0-9]'; then
    ok "(Z2j) --for page: the shed fired (attrs_shed=\"1\" at budget $zShBudget) and the answer row still ships with n= p= l=, as its legend promises"
else
    no "(Z2j) --for page DROPPED the answer row (or what names it) while shedding ($zShN rows) — its legend says the row itself is never dropped"
fi
grep -q 'the row itself is never dropped' "$TMP/zsh.xml" \
    && ok "(Z2j) presence guard: the shed page's full legend still prints the clause under test" \
    || no "(Z2j) presence guard: the shed page no longer prints the 'the row itself is never dropped' clause"

[ "$fail" = "0" ] && { echo "ALL PASS"; exit 0; }
echo "FAILURES PRESENT"; exit 1
