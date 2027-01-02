#!/usr/bin/env bash
# forautobodycheck.sh — T3 terminal-by-default --for (pre-registered: docs/EVALS.md §4, T3 round).
# The default --for bundle serves the top-ranked symbols' FULL bodies inline after the signatures,
# under the bundle budget, assembled by the SAME packBodies machinery --pack-task uses — rank-first,
# whole-body-or-not-at-all, disclosed on the container.
#
# Contract:
#   1) default --for emits an auto <bodies> section (CDATA bodies, the --expand shape) AFTER the
#      signatures, and the <ctx> root discloses it: bundle="auto" bodies="N" (N >= 1 when any fit).
#   2) the header legend explains the bundle=auto attributes (a reader never guesses).
#   3) a TIGHT explicit --token-budget drops the bodies (never cuts one mid-def), disclosed at ANY
#      tightness: while an allowance exists, bundle="auto" bodies="0" reason="budget" plus the
#      honest <bodies shown="0"> shell (W3-S: elements never vanish); at a ceiling the signature
#      bundle already EXHAUSTED, the attribute alone (legend + shell dropped — only the attribute
#      has reserved bytes there; the full path coverage is test/fordisclosurecheck.sh #2). The
#      <sigs> block is intact either way and the disclosure is never silently dropped.
#   4) --signatures-only opts out: no bundle= attribute, no <bodies> — the pre-T3 bundle shape.
#      It refuses loudly without --for, and refuses the contradictory --signatures-only --detail=N.
#   5) escalation is capped and disclosed: bodies= on the root equals the emitted <b> count and
#      never exceeds the pack-task body-candidate cap (6). Asserted on a CONCEPTUAL query UNDER
#      --auto-bodies, because that is where the rank-first walk still runs — see (5b) and the compact
#      round in docs/EVALS.md.
#   5b) on a route that NAMES an anchor, the allowance serves that anchor's own body or none at all;
#      a generous budget does not escalate past it, and a same-named symbol in another file is never
#      substituted for it. Mechanism + band: docs/EVALS.md, the anchor-only round; the dedicated
#      gate is test/anchorbodycheck.sh.
#   6) auto bodies take only genuine LEFTOVER budget: at the same explicit --token-budget, the
#      <sigs> block is byte-identical with and without --signatures-only.
#   7) the budget ledger accounts the bodies: est_tokens(default) > est_tokens(--signatures-only).
#   8) deterministic (x3 byte-identical); xmllint-clean (G4).
#   9) --detail=N supersedes auto (explicit shape: <bodies> present, no bundle="auto" attribute).
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/forautobodycheck.sh
# Exits non-zero on any failure.

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
# The lookup class cap (kLookupCapBytes, 7,000 B; int-071 round 3): the name-exact pageRankDouble page is ~14 KB uncapped, so under
# the class budget its body is a pointer row (<skip next=>, body_form="pointer") and #1-#4 found no <b>. This gate pins the auto
# bundle's body delivery, not the page cap (classbudgetcheck owns that), so it reads the uncapped page; (#1k) holds the capped
# default to the honest-cut contract.
export RIPWIRE_CLASS_BUDGET=0
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forautobodycheck   # a binary that cannot run fails every arm: stop before them
cd "$ROOT"
echo "forautobodycheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
TASK="pageRankDouble"                        # name-exact: rank-1 is a small, stable symbol

bodycount(){ grep -o '<b t=' "$1" | wc -l | tr -d ' '; }
rootattr(){ grep -o "$2" "$1" | head -1; }   # first match of an attr pattern in the file
# the <sigs>…</sigs> span, extracted byte-exactly (python3 is a suite prerequisite; sed's pattern-space
# handling of the very long minified line proved unreliable for a byte-identity assertion)
sigsblock(){ python3 -c 'import sys; s=open(sys.argv[1],"rb").read(); a=s.find(b"<sigs"); b=s.find(b"</sigs>"); sys.stdout.buffer.write(s[a:b+7] if a>=0 and b>=0 else b"")' "$1"; }

# ── presence guard: the fixture symbol must exist and rank (a gate that cannot observe is inert) ────────
grep -rq "pageRankDouble" src/pagerank.h src/pagerank.cpp 2>/dev/null \
    && ok "presence: pageRankDouble exists in the fixture corpus" \
    || no "presence: pageRankDouble missing from src/ — the arms below cannot observe what they assert"

# ── #1: default --for serves the rank-1 body inline, disclosed on the container ─────────────────────────
"$BIN" src --for="$TASK" --no-cache >"$TMP/auto" 2>/dev/null; rc=$?
[ "$rc" = 0 ] || no "default --for exited $rc"
NB=$( bodycount "$TMP/auto" )
{ grep -q '<bodies [^>]*>' "$TMP/auto" && [ "$NB" -ge 1 ]; } \
    && ok "default --for includes $NB full bod(ies) inline (auto <bodies> section)" \
    || no "default --for has no inline body (expected the rank-1 body under the default allowance)"
grep -q '<b [^>]*n="pageRankDouble"[^>]*><!\[CDATA\[' "$TMP/auto" \
    && ok "the rank-1 body is pageRankDouble, in CDATA (the --expand shape)" \
    || no "rank-1 body missing or not CDATA (expected <b ... n=\"pageRankDouble\"><![CDATA[...)"
ATTR=$( rootattr "$TMP/auto" 'bundle="auto" bodies="[0-9]*"' )
DN=${ATTR##*bodies=\"}; DN=${DN%\"}
{ [ -n "$ATTR" ] && [ "${DN:-x}" = "$NB" ]; } \
    && ok "container disclosure: <ctx ... $ATTR> matches the emitted body count" \
    || no "container disclosure wrong (attr='$ATTR' vs emitted $NB bodies)"

# ── #1k: the capped default (class budget on) cuts honestly: the body is on page 1, or it is a pointer row whose next= serves it
#         and whose l-e range rides act read= ───────────────────────────────────────────────────────────────────────────────────
env -u RIPWIRE_CLASS_BUDGET "$BIN" src --for="$TASK" --no-cache >"$TMP/autocap" 2>/dev/null; rc=$?
if [ "$rc" = 0 ] && WHY="$( python3 -I "$ROOT/test/lib/honestcut.py" "$TMP/autocap" pageRankDouble )"; then ok "#1k capped default: $WHY"
else no "#1k capped default (rc=$rc): ${WHY:-no answer}"; fi

# ── #2: the legend explains the disclosure ──────────────────────────────────────────────────────────────
grep -q 'bundle="auto"' "$TMP/auto" && grep -qi 'bodies.*inline\|inline.*bod' "$TMP/auto" \
    && ok "header legend names the bundle=auto mechanism" \
    || no "header legend does not explain bundle=auto"

# ── #3a: an explicit --token-budget the signature bundle exhausts serves NO body and STILL discloses —
#         the bodies="0" reason="budget" attribute (attribute ONLY: legend and shell have no reserved
#         bytes at a spent ceiling — fordisclosurecheck #2 owns that half), per the registration's own
#         sentence ("when no body fits the remaining budget"). This arm used to assert the OPPOSITE
#         (surface silently off, byte-identical to --signatures-only) — the 2026-08-22 Lane-AA
#         transcript mine caught that silent shape on 5 of 26 real --for calls (bodyuse-memo §7), and
#         a disclosure that disappears exactly when the budget is tight is the opposite of a
#         disclosure. The <sigs> block still may not move a byte vs the opt-out run (bodies/disclosure
#         ride leftover only — the #6 contract, asserted here at the tight budget too).
#         TOKEN-BUDGET-MONOTONE (train 1111i) prices the WHOLE --for document and trims it in one shed order
#         (shed=), while --signatures-only caps its own rows on another path, so at a budget no answer fits the
#         two <sigs> blocks may differ in attributes (docs_dropped= vs capped=). What still must hold, and is
#         asserted: the bodies never displace a signature row (the SAME rows, by n/p/l/r, as --signatures-only),
#         and the shed order drops bodies before any signature doc. ───────────────────────────────────────
"$BIN" src --for="$TASK" --token-budget=400 --no-cache >"$TMP/tight" 2>/dev/null; rc=$?
[ "$rc" = 0 ] || no "tight-budget --for exited $rc (D10: --token-budget shapes, never gates, this bundle)"
"$BIN" src --for="$TASK" --token-budget=400 --signatures-only --no-cache >"$TMP/tightso" 2>/dev/null
grep -q 'bundle="auto" bodies="0" reason="budget"' "$TMP/tight" \
    && ok "ultra-tight budget: bodies=\"0\" reason=\"budget\" disclosed (never a silent surface)" \
    || no "ultra-tight budget: missing bodies=\"0\" reason=\"budget\" disclosure (the memo's silent shape)"
grep -q '<b [^>]*><!\[CDATA\[' "$TMP/tight" \
    && no "ultra-tight budget: emitted body bytes past an exhausted ceiling" \
    || ok "ultra-tight budget: no body bytes (whole-body-or-nothing holds)"
sigsblock "$TMP/tight" >"$TMP/tight_sigs"; sigsblock "$TMP/tightso" >"$TMP/tightso_sigs"
[ -s "$TMP/tight_sigs" ] || no "ultra-tight budget: could not extract a <sigs> block"
# sigrows FILE → one line per <d> row of a <sigs> block: n p l r (the row's identity, not its attributes)
sigrows(){ python3 -c 'import re,sys; s=open(sys.argv[1]).read()
for d in re.findall(r"<d [^>]*>", s):
    a=dict(re.findall(r"([a-z_]+)=\"([^\"]*)\"", d)); print(a.get("n"), a.get("p"), a.get("l"), a.get("r"))' "$1"; }
TROWS="$( sigrows "$TMP/tight_sigs" )"; SROWS="$( sigrows "$TMP/tightso_sigs" )"
{ [ -n "$TROWS" ] && [ "$TROWS" = "$SROWS" ]; } \
    && ok "ultra-tight budget: <sigs> serves the same $( printf '%s\n' "$TROWS" | wc -l | tr -d ' ' ) row(s) as --signatures-only (bodies displaced no signature)" \
    || no "ultra-tight budget: the <sigs> rows differ from --signatures-only: [$( printf '%s' "$TROWS" | tr '\n' ';' )] vs [$( printf '%s' "$SROWS" | tr '\n' ';' )]"
SHED="$( grep -o ' shed="[^"]*"' "$TMP/tight" | head -1 )"
case "$SHED" in
    "") ok "ultra-tight budget: no shed= (the answer was not trimmed), nothing to order" ;;
    *bodies:*docs:*|*bodies:*) case "$SHED" in *docs:*bodies:*) no "ultra-tight budget: signature docs shed before bodies ($SHED)" ;;
                                                *) ok "ultra-tight budget: bodies shed before any signature doc ($SHED)" ;; esac ;;
    *) no "ultra-tight budget: the answer was trimmed but no body shed is named ($SHED)" ;;
esac
grep -q '<sigs' "$TMP/tight" && ok "ultra-tight budget: the <sigs> block is intact" \
    || no "ultra-tight budget: the <sigs> block vanished (signatures must survive)"

# ── #3b: candidates exist but none fits the body budget whole → shown="0", DISCLOSED, never truncated ────
#         (--pack-budget-bytes=64 forces the no-fit case corpus-robustly; the default budget is generous)
# R9 fix (W3-S, 2026-08-19): this used to assert <bodies> was WHOLLY ABSENT here — packBodies had already
# rendered the honest "<bodies shown="0" total="N" capped="1"></bodies>" shell (buildForAutoBodies called
# it just to find out nothing fit), and the caller threw that render away ("drop the empty section whole").
# "A zero means none found, never none exists" (CONTRIBUTING #3) applies to elements, not only counts, so
# the fixed behaviour KEEPS the element — this arm now asserts presence-with-shown="0", not absence.
"$BIN" src --for="$TASK" --pack-budget-bytes=64 --no-cache >"$TMP/nofit" 2>/dev/null
grep -q 'bundle="auto" bodies="0" reason="budget"' "$TMP/nofit" \
    && ok "no body fits whole: disclosed (bodies=\"0\" reason=\"budget\")" \
    || no "no-fit case: missing bodies=\"0\" reason=\"budget\" disclosure"
grep -qE '<bodies shown="0" total="[1-9][0-9]*" capped="1">' "$TMP/nofit" \
    && ok "no-fit case: <bodies shown=\"0\" total=\"N\" capped=\"1\"> is PRESENT (not absent — R9)" \
    || no "no-fit case: <bodies shown=\"0\"> missing or malformed (element must not vanish)"
grep -q '<b [^>]*><!\[CDATA\[' "$TMP/nofit" \
    && no "no-fit case emitted a truncated body (never cut mid-def)" \
    || ok "no-fit case: no body bytes at all (never a truncated one — whole-body-or-nothing still holds)"

# ── #4: --signatures-only opts out; guarded against misuse ──────────────────────────────────────────────
# L1 (2026-09-19): the CLI default legend is compact and spells bundle= inside its comment; #4 greps for the attribute, so this run asks for the full legend.
"$BIN" src --for="$TASK" --signatures-only --no-cache --legend=full >"$TMP/sigonly" 2>/dev/null; rc=$?
{ [ "$rc" = 0 ] && ! grep -q 'bundle=' "$TMP/sigonly" && ! grep -q '<bodies [^>]*>' "$TMP/sigonly"; } \
    && ok "--signatures-only restores the signatures-only bundle (no bundle= attr, no <bodies>)" \
    || no "--signatures-only did not restore the pre-T3 shape (rc=$rc)"
"$BIN" src --signatures-only --no-cache >/dev/null 2>"$TMP/err1"; rc=$?
{ [ "$rc" != 0 ] && grep -qi 'signatures-only' "$TMP/err1"; } \
    && ok "--signatures-only without --for refuses loudly" \
    || no "--signatures-only without --for did not refuse (rc=$rc)"
"$BIN" src --for="$TASK" --signatures-only --detail=3 --no-cache >/dev/null 2>"$TMP/err2"; rc=$?
{ [ "$rc" != 0 ] && grep -qi 'signatures-only' "$TMP/err2"; } \
    && ok "--signatures-only + --detail refuses loudly (contradictory)" \
    || no "--signatures-only + --detail did not refuse (rc=$rc)"

# ── #5: escalation capped at the pack-task candidate cap (6) and disclosed ──────────────────────────────
# RE-ANCHORED (the anchor-only round, docs/EVALS.md): this arm used to escalate $TASK, a name-exact
# query. The allowance now serves the ANCHOR's own body or none on a route that names one, so a name-exact
# query has exactly ONE candidate by construction and "capped at 6" stopped being observable through it —
# green while inert, the failure mode CONTRIBUTING §2 names. A CONCEPTUAL query names no anchor, keeps the
# rank-first walk, and is where the cap is still a real bound. The presence guard is what keeps that true.
# COMPACT conceptual serving (docs/EVALS.md, the T3 route-narrowing round): the rank-first body walk on
# the conceptual route now lives behind --auto-bodies, so that is where the candidate cap is still a real
# bound and where this arm has to look. The compact default's own contract is test/compactroutecheck.sh.
CONCEPTUAL="how are identifiers split into subtokens for ranking"
"$BIN" src --for="$CONCEPTUAL" --auto-bodies --token-budget=20000 --no-cache >"$TMP/big" 2>/dev/null
grep -q 'anchors: ' "$TMP/big" \
    && no "#5 presence: the escalation query routed name-exact — re-author it, the cap is unobservable there" \
    || ok "#5 presence: the escalation query routed subtoken+body, where the candidate cap still binds"
BB=$( bodycount "$TMP/big" )
BATTR=$( rootattr "$TMP/big" 'bundle="auto" bodies="[0-9]*"' )
BN=${BATTR##*bodies=\"}; BN=${BN%\"}
{ [ -n "$BATTR" ] && [ "${BN:-x}" = "$BB" ] && [ "$BB" -gt 1 ] && [ "$BB" -le 6 ]; } \
    && ok "generous budget escalates to $BB bodies — capped at 6, disclosed ($BATTR)" \
    || no "escalation cap/disclosure wrong (attr='$BATTR', emitted $BB, expected 2..6)"

# ── #5b: …and on a route that NAMES an anchor, the allowance serves that anchor alone (never a namesake
#         substituted for it). The mechanism and its band: docs/EVALS.md, the anchor-only round; the
#         dedicated gate is test/anchorbodycheck.sh. Asserted here too so T3's own contract carries it.
"$BIN" src --for="$TASK" --token-budget=20000 --no-cache >"$TMP/bigname" 2>/dev/null
grep -q 'anchors: ' "$TMP/bigname" \
    && ok "#5b presence: the name-exact query does name an anchor" \
    || no "#5b presence: no anchors: clause on $TASK — this arm cannot observe the anchor-only rule"
NBB=$( bodycount "$TMP/bigname" )
{ [ "$NBB" = "1" ] && grep -q '<b [^>]*n="pageRankDouble"[^>]*><!\[CDATA\[' "$TMP/bigname"; } \
    && ok "#5b a generous budget does NOT escalate past the anchor on a name-exact route (1 body, the anchor's own)" \
    || no "#5b expected exactly the anchor's own body at a generous budget, got $NBB bod(ies)"

# ── #6: auto bodies ride only the LEFTOVER — <sigs> byte-identical with and without the opt-out ─────────
"$BIN" src --for="$TASK" --token-budget=6000 --no-cache >"$TMP/b6a" 2>/dev/null
"$BIN" src --for="$TASK" --token-budget=6000 --signatures-only --no-cache >"$TMP/b6s" 2>/dev/null
sigsblock "$TMP/b6a" >"$TMP/s_a"; sigsblock "$TMP/b6s" >"$TMP/s_s"
[ -s "$TMP/s_a" ] || no "#6 presence: could not extract a <sigs> block from the auto run"
diff -q "$TMP/s_a" "$TMP/s_s" >/dev/null \
    && ok "the <sigs> block is byte-identical with/without --signatures-only (bodies take leftover only)" \
    || no "auto mode changed the <sigs> bytes (bodies must never eat the signature budget)"

# ── #7: the budget ledger accounts the bodies' tokens ───────────────────────────────────────────────────
ETA=$( grep -o 'est_tokens="[0-9]*"' "$TMP/auto"    | head -1 | grep -o '[0-9]*' )
ETS=$( grep -o 'est_tokens="[0-9]*"' "$TMP/sigonly" | head -1 | grep -o '[0-9]*' )
{ [ -n "${ETA:-}" ] && [ -n "${ETS:-}" ] && [ "$ETA" -gt "$ETS" ]; } \
    && ok "est_tokens charges the bodies (auto $ETA > signatures-only $ETS)" \
    || no "est_tokens does not account the bodies (auto='$ETA' vs signatures-only='$ETS')"

# ── #8: determinism x3 — auto body inclusion is a pure function of (corpus, query, budget) ──────────────
"$BIN" src --for="$TASK" --no-cache >"$TMP/x1" 2>/dev/null
"$BIN" src --for="$TASK" --no-cache >"$TMP/x2" 2>/dev/null
"$BIN" src --for="$TASK" --no-cache >"$TMP/x3" 2>/dev/null
{ diff -q "$TMP/x1" "$TMP/x2" >/dev/null && diff -q "$TMP/x2" "$TMP/x3" >/dev/null; } \
    && ok "default --for deterministic (byte-identical x3)" \
    || no "default --for NON-deterministic across three runs"

# ── #9: --detail=N supersedes auto (explicit shape, no auto disclosure) ─────────────────────────────────
"$BIN" src --for="$TASK" --detail=2 --no-cache >"$TMP/det" 2>/dev/null
{ grep -q '<bodies [^>]*>' "$TMP/det" && ! grep -q 'bundle="auto"' "$TMP/det"; } \
    && ok "--detail=2 supersedes auto (explicit <bodies>, no bundle=\"auto\" attr)" \
    || no "--detail=2 did not supersede auto cleanly"

# ── #10: xmllint-clean (G4) ─────────────────────────────────────────────────────────────────────────────
if command -v xmllint >/dev/null 2>&1; then
    lint=1
    for F in "$TMP/auto" "$TMP/tight" "$TMP/sigonly" "$TMP/big" "$TMP/b6a" "$TMP/det"; do
        xmllint --noout "$F" 2>/dev/null || { echo "    malformed: $F"; lint=0; }
    done
    if [ "$lint" = 1 ]; then ok "all shapes well-formed XML (G4)"; else no "malformed XML"; fi
else
    printf '  SKIP  xmllint (not installed)\n'
fi

# ── #11: the DEGRADED bundle — the signature block could not be measured, so no body is served ─────────────
# RIPWIRE_FAULT_CHARGE_BUFFER=1 fails every charge buffer. The bundle then has no measured <sigs>, so the bodies
# decision never runs; the root used to keep the bundle legend promising bodies with NO bundle= attribute and no
# <bodies> — the silent surface T3 abolished. Now a third reason rides beside budget/no_candidates, defined in the
# same header. The switch exists only on the non-NDEBUG flavour (src/infra/emit.h faultSwitchOn), so this arm reads
# the flavour from --version (kotlincheck/estchargecheck's reading) and SKIPs on Release rather than pass blind;
# the DISCLOSE( sink, why ) that sets the attribute is the same code in both flavours (selfcheckcheck arm (S)).
DG_FLAVOUR="$( "$BIN" --version 2>/dev/null | sed -nE 's/^[^(]*\(([^,)]*).*/\1/p' )"
case "$DG_FLAVOUR" in
    Release|RelWithDebInfo|MinSizeRel)
        printf '  SKIP  #11 the charge-buffer fault switch is compiled out of this %s (NDEBUG) binary — the plain-flavour leg proves it\n' "$DG_FLAVOUR" ;;
    *)
        for q in parseConfig "parse the config file"; do
            RIPWIRE_FAULT_CHARGE_BUFFER=1 "$BIN" "$ROOT/test/fixture" --for="$q" --no-cache >"$TMP/dg11" 2>/dev/null; rc=$?
            root11="$( grep -o '<ctx [^>]*>' "$TMP/dg11" | head -1 )"
            case "$root11" in
                *' bodies="0" reason="degraded"'*) ok "#11 [$q] a degraded bundle names itself on the root: ${root11##*bundle=}" ;;
                *) no "#11 [$q] the degraded bundle carries no reason (rc=$rc): $root11" ;;
            esac
            grep -q 'reason=degraded: ' "$TMP/dg11" \
                && ok "#11 [$q] reason=degraded is defined in the same header" \
                || no "#11 [$q] reason=degraded is emitted with no definition"
            ! grep -q '<bodies' "$TMP/dg11" && ! printf '%s' "$root11" | grep -q 'est_tokens=' \
                && ok "#11 [$q] no <bodies> and no est_tokens= — nothing is claimed the degrade could not measure" \
                || no "#11 [$q] the degraded bundle still carries <bodies> or an est_tokens= it could not measure"
            command -v xmllint >/dev/null 2>&1 && { xmllint --noout "$TMP/dg11" 2>/dev/null \
                && ok "#11 [$q] the degraded bundle is well-formed" || no "#11 [$q] the degraded bundle fails xmllint"; }
        done
        "$BIN" "$ROOT/test/fixture" --for=parseConfig --no-cache 2>/dev/null | grep -o '<ctx [^>]*>' | grep -q 'reason="degraded"' \
            && no "#11 control: the UNFAULTED run carries reason=\"degraded\"" \
            || ok "#11 control: the unfaulted run carries no degraded reason" ;;
esac

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
