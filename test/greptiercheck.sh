#!/usr/bin/env bash
# greptiercheck.sh — gate for R-H (2026-08-15 harvest report-ugrep §F3+§F4, funded by wave-2 experiment E5):
# SPAN TIERS on --grep. Every hit is classified by the tree-sitter span it lands in — code / comment /
# string — and the default answer emits only the TIGHTEST NON-EMPTY tier, disclosing what it held back.
#
# The measured problem (report-ugrep §F3): 22-42% of a --grep answer's rows are comment/#include/prose
# mentions the verb could not enrich; --regex=mcp[A-Za-z]*Stale paid 19 rows for the 1 definition.
#
# The cost model (E5, PLAN_WAVE2_REPORTS_2026-08-17/exp-e5.md): a per-hit-file on-demand parse, NOT
# astQuery (which always walks the whole corpus). E5's third design condition — a disclosed bail-out for
# the giant-file ceiling — is arms (5)/(6) here.
#
# Asserts:
#   (1) TIERING FIRES: one literal in code, in a comment and in a string ⇒ the default answer shows the
#       CODE hit only, and discloses suppressed_comment=/suppressed_string= exactly.
#   (2) ESCAPE HATCH: --grep-in=any shows all three and carries NO tier attributes at all (a plain
#       untiered answer is byte-identical to the pre-lane shape — purely additive, no re-run hint).
#   (3) F4 FALLBACK (code, else EVERYTHING ELSE): a literal that exists ONLY in comments is still
#       answered — with tier="comment", never an honest-looking empty.
#  (3c/3d) THE COLLAPSED LADDER (wave-3 verifier P4-B): below code there is no ranking — comment and
#       string are served TOGETHER as tier="comment+string". The ranked ladder it replaces inverted the
#       flagship answer: one `#` mention of an error message in a gate script outranked the string
#       literal that emits it. (3c) is the synthetic; (3d) is the verifier's own live repro, guarded by a
#       --grep-in=any liveness precondition so a moved anchor reds instead of passing vacuously.
#   (4) AN ANSWER THAT HELD NOTHING BACK CLAIMS NOTHING: a doc-file-only hit prints with no tier
#       vocabulary at all. (The unclassified population — hits the budget never reached — is arm (5c):
#       they are COUNTED in tier_unclassified= and always emitted, never suppressed.)
#   (5) BAIL-OUT (files): past kGrepTierFileBudget hit files the scan stops and says tier_budget="files";
#       the hits it did not classify are still emitted.
#   (6) BAIL-OUT (bytes): past kGrepTierByteBudget the scan stops and says tier_budget="bytes".
#   (7) COMPLETENESS: complete= is WITHHELD when rows were suppressed (a filtered listing may not claim
#       to be exhaustive) and still claimed on the same corpus under --grep-in=any.
#   (8) LEGEND: the tier prose appears exactly when a tier attribute does (legendcoveragecheck's rule,
#       enforced locally on both directions so a byte-frugal answer stays byte-frugal).
#   (9) MCP PARITY: the MCP grep verb suppresses the same rows and reports the same counters (search.h's
#       one-collection rule — the CLI verb and the MCP verb may never diverge).
#  (10) DETERMINISM + well-formedness on every tiered surface.
#
# MUTATION EVIDENCE: arms (1), (3), (5) and (6) all FAIL against the pre-lane baseline binary (the
# integration head this lane branched from), which has no tier axis at all — run
#   bash test/greptiercheck.sh /path/to/baseline/build/ripwire
# to see the gate red on baseline behaviour.
#
# Usage:
#   bash test/greptiercheck.sh                            # uses build/ripwire
#   bash test/greptiercheck.sh path/to/ripwire            # explicit binary (the mutation arm)
#   RIPWIRE_BIN=asan/ripwire bash test/greptiercheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
# Attributes are read from the ROOT `<grep …>` ELEMENT ONLY, never from the whole document. This gate
# greps the live tree for words this gate is itself about, so a returned HIT's CDATA can contain the
# literal text of an attribute: src/grep_tier.h documents the very defect arm 11g checks, in a comment
# that spells `tier="comment+string"`. A whole-document search then reads an "attribute" out of a search
# RESULT. That is how 11g went red on 2026-09-20 (CI run 35533898709, gcc Release shard 1): a corpus
# change flipped --grep=deterministic to the CODE tier, the root correctly carried no tier= at all and
# suppressed_comment= instead, and the helper picked the sentence up out of the hit text and demanded a
# tier_partial for a label the answer had never made. Every attribute this gate asks for is a root
# attribute, so narrowing the region is correct for all of them and fixes the class, not the instance.
attr(){ printf '%s' "$2" | grep -o '<grep [^>]*>' | head -1 | grep -oE "$1=\"[^\"]*\"" | head -1 | sed -E "s/^$1=\"//; s/\"$//"; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" greptiercheck   # a binary that cannot run fails every arm: stop before them
echo "greptiercheck: BIN=$BIN"

# ── the sandbox: ONE token (TIERTOKEN_frob) placed deliberately in all three spans ─────────────────────
# notes.md carries the same token: markdown HAS a grammar here (kLangTable's Markdown DOC tier), so its
# prose parses to code-tier nodes and the row is served — deliberately, since a doc hit is a real answer
# and the path tier already ranks docs last. The genuinely unclassifiable population is arm (5c)'s.
SB="$TMP/tiersandbox"
mkdir -p "$SB/src"
cat >"$SB/src/tiers.c" <<'EOF'
// TIERTOKEN_frob is named here in a COMMENT and must not print by default
const char* tierMessage = "TIERTOKEN_frob lives in a STRING literal too";
int TIERTOKEN_frob( int x )
{
    return x + 1;
}
/* TIERTOKEN_frob again, block comment */
/* lane lean-trio (idea #5): seven more CODE uses, so this token's code tier is FULL (>= 8 hits) and arm (1) keeps its
   premise — an identifier with a full code tier holds its comments AND strings back. A thin code tier lifts the string
   tier now; arm (12h) is that path. */
int tier_uses( void )
{
    return TIERTOKEN_frob( 1 )
         + TIERTOKEN_frob( 2 )
         + TIERTOKEN_frob( 3 )
         + TIERTOKEN_frob( 4 )
         + TIERTOKEN_frob( 5 )
         + TIERTOKEN_frob( 6 )
         + TIERTOKEN_frob( 7 );
}
int TIERTOKEN_onlycomment_caller( int y )
{
    // TIERTOKEN_onlycomment appears in comments and NOWHERE else
    return y;   /* TIERTOKEN_onlycomment second mention */
}
EOF
cat >"$SB/notes.md" <<'EOF'
TIERTOKEN_md is mentioned in markdown, which has no grammar to tier it by.
TIERTOKEN_frob is mentioned here too, and an unclassifiable row is never suppressed.
EOF

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (1) tiering fires: the default answer is the CODE tier only ==="
# ═══════════════════════════════════════════════════════════════════════════
D_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_frob 2>/dev/null )"
d_hits="$( attr hits "$D_OUT" )"
d_comment="$( attr suppressed_comment "$D_OUT" )"
d_string="$( attr suppressed_string "$D_OUT" )"
if [ "$d_hits" = "9" ] && [ "$d_comment" = "2" ] && [ "$d_string" = "1" ]; then
    ok "(1) the 8 code hits + the doc-file mention kept, 2 comment + 1 string suppressed and disclosed"
else
    no "(1) expected hits=9 suppressed_comment=2 suppressed_string=1, got hits=$d_hits comment=$d_comment string=$d_string"
    printf '%s\n' "$D_OUT" | grep -o '<grep [^>]*>'
fi
# the surviving row must be the DEFINITION line, not one of the prose mentions
printf '%s' "$D_OUT" | grep -q 'in="TIERTOKEN_frob"' \
    && ok "(1b) the kept row is the definition (enclosing symbol present)" \
    || no "(1b) the kept row is not the definition — tier assignment picked the wrong hit"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (2) --grep-in=any: every tier, and NO tier attributes at all ==="
# ═══════════════════════════════════════════════════════════════════════════
A_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_frob --grep-in=any 2>/dev/null )"
a_hits="$( attr hits "$A_OUT" )"
if [ "$a_hits" = "12" ]; then ok "(2) --grep-in=any keeps all 12 hits (8 code + 2 comment + 1 string + 1 doc)"; else no "(2) --grep-in=any expected hits=12, got $a_hits"; fi
if printf '%s' "$A_OUT" | grep -qE 'suppressed_comment=|suppressed_string=|tier_budget=|tier_unclassified=|tier="'; then
    no "(2b) --grep-in=any leaked a tier attribute onto an untiered answer"
else
    ok "(2b) an untiered answer carries no tier attribute (purely additive)"
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (3) F4: the globally tightest NON-EMPTY tier — comments-only still answers ==="
# ═══════════════════════════════════════════════════════════════════════════
C_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_onlycomment 2>/dev/null )"
c_hits="$( attr hits "$C_OUT" )"
c_tier="$( attr tier "$C_OUT" )"
# 3 occurrences: the function NAME (code) + 2 comment mentions. The name makes code non-empty, so the
# tightest tier is code and the 2 comment rows are suppressed — the ANCHOR of the fallback arm is the
# token below, which exists ONLY inside comments.
cat >"$SB/src/onlyprose.c" <<'EOF'
int proseHost( void )
{
    // TIERTOKEN_prose is discussed only in comments
    return 0;   /* TIERTOKEN_prose, second mention */
}
EOF
P_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_prose 2>/dev/null )"
p_hits="$( attr hits "$P_OUT" )"
p_tier="$( attr tier "$P_OUT" )"
if [ "$p_hits" = "2" ] && [ "$p_tier" = "comment" ]; then
    ok "(3) a comments-only pattern still answers, disclosed as tier=comment"
else
    no "(3) expected hits=2 tier=comment on a comments-only pattern, got hits=$p_hits tier=$p_tier"
    printf '%s\n' "$P_OUT" | grep -o '<grep [^>]*>'
fi
[ "$c_hits" = "1" ] && ok "(3b) a token present in BOTH code and comments serves the code tier" \
                    || no "(3b) expected hits=1 (code tier) for TIERTOKEN_onlycomment, got $c_hits (tier=$c_tier)"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (3c) the COLLAPSED ladder — below code, comment and string serve TOGETHER ==="
# ═══════════════════════════════════════════════════════════════════════════
# Wave-3 verifier P4-B. The synthetic of arm (3d)'s live repro: an error message EMITTED as a string
# literal, and MENTIONED once in a gate script's `#` comment. Under the pre-fix ranked ladder
# (code > comment > string) that single comment outranked the emit site and buried it behind
# suppressed_string= — "tightest span type" and "most likely to be the answer" come apart exactly here.
cat >"$SB/src/ladder.c" <<'EOF'
int ladderHost( void )
{
    return reportFailure( "TIERTOKEN_ladder went wrong" );
}
EOF
cat >"$SB/src/laddercheck.sh" <<'EOF'
# check 9: a TIERTOKEN_ladder line must REJECT the whole file loudly
echo checking
EOF
L_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_ladder 2>/dev/null )"
l_hits="$( attr hits "$L_OUT" )"
l_tier="$( attr tier "$L_OUT" )"
l_sup_c="$( attr suppressed_comment "$L_OUT" )"
l_sup_s="$( attr suppressed_string "$L_OUT" )"
if [ "$l_hits" = "2" ] && [ "$l_tier" = "comment+string" ] && [ -z "$l_sup_c" ] && [ -z "$l_sup_s" ]; then
    ok "(3c) an empty code tier serves comment AND string together, disclosed as tier=comment+string"
else
    no "(3c) expected hits=2 tier=comment+string with nothing suppressed, got hits=$l_hits tier=$l_tier suppressed_comment=$l_sup_c suppressed_string=$l_sup_s"
    printf '%s\n' "$L_OUT" | grep -o '<grep [^>]*>'
fi
if printf '%s' "$L_OUT" | grep -q 'ladder\.c' && printf '%s' "$L_OUT" | grep -q 'laddercheck\.sh'; then
    ok "(3c-b) BOTH the emit site and the gate-script mention are served"
else
    no "(3c-b) the collapsed tier dropped one of the two files — the P4-B inversion is back"
fi

# ── (3d) the verifier's OWN live repro, with a liveness precondition so it can never go vacuously green ──
# --grep-in=any establishes that both anchors still exist before the default view is judged; if the live
# text moves, this arm goes RED asking to be re-anchored rather than silently passing on an absent fixture.
#
# --exclude=docs (2026-09-04): docs/COMMANDS.md is generated FROM the capture and now quotes this very
# error message twice. Markdown has a grammar here, so those quotes classify as CODE tier, the code tier
# stops being empty, and the collapsed ladder correctly serves them and suppresses BOTH of P4-B's anchors
# — the arm went red on a corpus fact, not on the inversion it exists to catch. Excluding the generated
# doc tree restores the two-population corpus the arm is about (a string literal in src/ and a `#` comment
# in test/) without weakening it: the liveness precondition below still runs on the SAME excluded corpus,
# so an anchor that moves still reds.
V_ANY="$( "$BIN" "$ROOT" --no-cache --exclude=docs --grep="malformed rules line" --grep-in=any --limit=200 2>/dev/null )"
if printf '%s' "$V_ANY" | grep -q 'src/arch\.h' && printf '%s' "$V_ANY" | grep -q 'test/archcheck\.sh'; then
    V_DEF="$( "$BIN" "$ROOT" --no-cache --exclude=docs --grep="malformed rules line" --limit=200 2>/dev/null )"
    if printf '%s' "$V_DEF" | grep -q 'src/arch\.h' && printf '%s' "$V_DEF" | grep -q 'test/archcheck\.sh'; then
        ok "(3d) live repro: a pasted error message serves its EMIT SITE (src/arch.h) as well as the gate-script comment"
    else
        no "(3d) live repro: the default answer still buries one of the two — the P4-B ladder inversion is back"
        printf '%s\n' "$V_DEF" | grep -o '<grep [^>]*>'
    fi
else
    no "(3d) the live anchor moved: --grep-in=any no longer finds \"malformed rules line\" in BOTH src/arch.h and test/archcheck.sh — re-anchor this arm"
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (4) a file with no grammar is never suppressed, and claims nothing ==="
# ═══════════════════════════════════════════════════════════════════════════
M_OUT="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_md 2>/dev/null )"
m_hits="$( attr hits "$M_OUT" )"
if [ "$m_hits" = "1" ] && ! printf '%s' "$M_OUT" | grep -qE 'suppressed_comment=|suppressed_string=|tier_unclassified=|tier="'; then
    ok "(4) the markdown-only hit survives, and an answer that held nothing back says nothing"
else
    no "(4) expected hits=1 with NO tier vocabulary for a markdown-only hit, got hits=$m_hits"
    printf '%s\n' "$M_OUT" | grep -o '<grep [^>]*>'
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (5) disclosed bail-out — the FILE budget ==="
# ═══════════════════════════════════════════════════════════════════════════
FB="$TMP/filebudget"; mkdir -p "$FB"
python3 - "$FB" <<'PY'
import sys, os
d = sys.argv[1]
# 300 files, each with ONE comment hit and ONE code hit of the same token: the tiered prefix suppresses
# its comment rows, and the untiered tail must still emit BOTH of its rows.
for i in range( 300 ):
    with open( os.path.join( d, "f%03d.c" % i ), "w" ) as fh:
        fh.write( "// BUDGETTOKEN_wide in a comment\nint BUDGETTOKEN_wide_%03d( void ) { return %d; }\n" % ( i, i ) )
PY
FB_OUT="$( "$BIN" "$FB" --no-cache --grep=BUDGETTOKEN_wide --limit=1000 2>/dev/null )"
fb_budget="$( attr tier_budget "$FB_OUT" )"
fb_files="$( attr tier_parsed "$FB_OUT" )"
fb_hits="$( attr hits "$FB_OUT" )"
fb_comment="$( attr suppressed_comment "$FB_OUT" )"
fb_unc="$( attr tier_unclassified "$FB_OUT" )"
# The EXACT constant, not `< 300` (wave-3 verifier P2-1): rebuilt with kGrepTierFileBudget 128 -> 12 the
# gate stayed ALL GREEN while the feature went ~90% inert on the real tree (tier_parsed="12"
# tier_unclassified="231" against 17 fully-tiered hit files at 128). A loose bound let the budget drop ~10x
# — a typo, or a well-meaning "let us be cheaper" edit — without turning anything red. This corpus has 300
# hit files, so the prefix is budget-limited and tier_parsed IS kGrepTierFileBudget, read back out.
if [ "$fb_budget" = "files" ] && [ "$fb_files" = "128" ]; then
    ok "(5) the file budget trips, is disclosed, and tier_parsed pins kGrepTierFileBudget exactly (128/300)"
else
    no "(5) expected tier_budget=files with tier_parsed=128 (kGrepTierFileBudget), got budget=$fb_budget files=$fb_files — if the constant moved DELIBERATELY, re-pin this arm in the same commit"
    printf '%s\n' "$FB_OUT" | grep -o '<grep [^>]*>'
fi
# the tail's comment hits are still emitted — a budget may not silently delete rows it never looked at
if [ -n "$fb_hits" ] && [ -n "$fb_comment" ] && [ "$fb_hits" = "$(( 600 - fb_comment ))" ] && [ "$fb_comment" = "$fb_files" ]; then
    ok "(5b) exactly the tiered prefix's comment rows were suppressed; the untiered tail is emitted whole"
else
    no "(5b) budget arithmetic is off: hits=$fb_hits suppressed_comment=$fb_comment tier_parsed=$fb_files (expected hits = 600 - suppressed, suppressed == tier_parsed)"
fi
# and the rows it never looked at are COUNTED as unclassified, not silently folded into the code tier
[ -n "$fb_unc" ] && [ "$fb_unc" = "$(( ( 300 - fb_files ) * 2 ))" ] \
    && ok "(5c) every hit past the budget is counted in tier_unclassified ($fb_unc)" \
    || no "(5c) tier_unclassified=$fb_unc does not account for the untiered tail (expected $(( ( 300 - fb_files ) * 2 )))"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (6) disclosed bail-out — the BYTE budget (E5's giant-file ceiling) ==="
# ═══════════════════════════════════════════════════════════════════════════
BB="$TMP/bytebudget"; mkdir -p "$BB"
python3 - "$BB" <<'PY'
import sys, os
d = sys.argv[1]
# 16 files x ~1 MB of real C — big enough to pass any sane byte budget, few enough to stay under the
# file budget, so the two bail-outs are distinguishable by the value of tier_budget=.
body = "".join( "int giantFn_%05d( int a ) { return a * %d; }\n" % ( i, i ) for i in range( 22000 ) )
for i in range( 16 ):
    with open( os.path.join( d, "big%02d.c" % i ), "w" ) as fh:
        fh.write( "// GIANTTOKEN_heavy in a comment\n" )
        fh.write( body )
        fh.write( "int GIANTTOKEN_heavy_%02d( void ) { return 0; }\n" % i )
PY
BB_OUT="$( "$BIN" "$BB" --no-cache --grep=GIANTTOKEN_heavy 2>/dev/null )"
bb_budget="$( attr tier_budget "$BB_OUT" )"
bb_files="$( attr tier_parsed "$BB_OUT" )"
bb_comment="$( attr suppressed_comment "$BB_OUT" )"
[ -n "$bb_comment" ] && [ "$bb_comment" = "$bb_files" ] \
    && ok "(6b) exactly the tiered prefix's comment rows were suppressed under the byte budget" \
    || no "(6b) byte-budget arithmetic is off: suppressed_comment=$bb_comment tier_parsed=$bb_files"
# The exact parsed count, not `< 16` (P2-1, the byte-budget half): this corpus is a FROZEN generator — 16
# files of identical construction — so how many fit under kGrepTierByteBudget is a pure function of the
# constant. `< 16` let the budget fall ~7x (to ~1.1 MB) with every arm green. 7 is the measured admitted
# prefix at 8 MB; if the constant moves deliberately, re-pin this number in the same commit.
if [ "$bb_budget" = "bytes" ] && [ "$bb_files" = "7" ]; then
    ok "(6) the byte budget trips before the file budget and is disclosed, tier_parsed pinned at 7/16"
else
    no "(6) expected tier_budget=bytes with tier_parsed=7 (the prefix kGrepTierByteBudget admits), got budget=$bb_budget files=$bb_files"
    printf '%s\n' "$BB_OUT" | grep -o '<grep [^>]*>'
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (7) complete= is withheld from a tier-filtered listing ==="
# ═══════════════════════════════════════════════════════════════════════════
printf '%s' "$D_OUT" | grep -q 'complete="1"' \
    && no "(7) a listing that suppressed rows still claimed complete= — a false completeness claim" \
    || ok "(7) complete= withheld while rows are suppressed"
printf '%s' "$A_OUT" | grep -q 'complete="1"' \
    && ok "(7b) the same corpus under --grep-in=any DOES claim complete= (the claim still works)" \
    || no "(7b) --grep-in=any lost the completeness claim — the withholding is too broad"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (8) the legend defines the tier vocabulary exactly when it appears ==="
# ═══════════════════════════════════════════════════════════════════════════
# L1 (2026-09-19): the CLI default legend is compact; (8)/(8b) read the FULL legend's tier prose, so both legends are taken from full-legend runs.
D_LEGEND="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_frob --legend=full 2>/dev/null | grep -o '<!--.*-->' | head -1 )"
A_LEGEND="$( "$BIN" "$SB" --no-cache --grep=TIERTOKEN_frob --grep-in=any --legend=full 2>/dev/null | grep -o '<!--.*-->' | head -1 )"
printf '%s' "$D_LEGEND" | grep -qi 'suppressed_comment' \
    && ok "(8) the suppressing answer defines its own tier attributes in-band" \
    || no "(8) rows were suppressed and the legend never said what suppressed_comment means"
printf '%s' "$A_LEGEND" | grep -qi 'suppressed_comment' \
    && no "(8b) an untiered answer still pays for tier prose it can never emit" \
    || ok "(8b) an untiered answer pays no bytes for tier prose"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (9) MCP parity — the grep verb suppresses the same rows ==="
# ═══════════════════════════════════════════════════════════════════════════
MCP_OUT="$( printf '%s\n%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$SB"'","pattern":"TIERTOKEN_frob"}}}' \
    | "$BIN" "$SB" --mcp --no-cache 2>/dev/null )"
# The JSON payload carries no matched TEXT (file/line/in only), so parity is asserted on the COUNTERS
# and the served row count — which is the fact that would diverge if the two surfaces filtered differently.
jkey(){ printf '%s' "$2" | grep -oE "\\\\\"$1\\\\\":[0-9]+" | head -1 | grep -oE '[0-9]+$'; }
mcpTotal="$( jkey total "$MCP_OUT" )"
mcpComment="$( jkey suppressed_comment "$MCP_OUT" )"
mcpString="$( jkey suppressed_string "$MCP_OUT" )"
# -n on the counters as well as equality: two surfaces that BOTH emit nothing are trivially "in parity",
# which would let this arm pass on a binary with no tier axis at all.
if [ -n "$mcpComment" ] && [ -n "$mcpString" ] && [ "$mcpTotal" = "$d_hits" ] && [ "$mcpComment" = "$d_comment" ] && [ "$mcpString" = "$d_string" ]; then
    ok "(9) the MCP grep verb serves the same rows and the same counters as the CLI verb"
else
    no "(9) MCP grep diverged from the CLI verb: total=$mcpTotal/$d_hits comment=$mcpComment/$d_comment string=$mcpString/$d_string"
    printf '%s\n' "$MCP_OUT" | tail -1 | cut -c1-400
fi

# ── (9b/9c) the BATCH sub-query's own hatch and its own refusal (wave-3 verifier P3-4/P6-1) ─────────────
# R-H's stated reason for putting `in` on the live MCP verb — an MCP-only agent that reads
# suppressed_comment= has no CLI to re-ask from — applies verbatim to `batch`, and was not applied there:
# the batch arm took the DEFAULTED GrepIn::Code and read no `in` field at all, so the one surface with no
# fallback was the one left closed. (The api-surface ack claimed both callers were updated; one was.)
mcpcall(){ printf '%s\n%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    "$1" | "$BIN" "$SB" --mcp --no-cache 2>/dev/null | tail -1; }

B_ANY="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"batch","arguments":{"path":"'"$SB"'","queries":[{"verb":"grep","pattern":"TIERTOKEN_frob","in":"any"}]}}}' )"
B_DEF="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"batch","arguments":{"path":"'"$SB"'","queries":[{"verb":"grep","pattern":"TIERTOKEN_frob"}]}}}' )"
b_any="$( jkey total "$B_ANY" )"
b_def="$( jkey total "$B_DEF" )"
# Both directions, so the arm cannot pass on a surface that ignores `in` (which would make the two equal)
# NOR on one that always un-tiers (which would make both 5).
if [ "$b_any" = "$a_hits" ] && [ "$b_def" = "$d_hits" ]; then
    ok "(9b) the batch grep sub-query honours in=\"any\" ($b_any) and still tiers by default ($b_def)"
else
    no "(9b) batch grep in= is not wired: in=any gave total=$b_any (expected $a_hits), default gave total=$b_def (expected $d_hits)"
    printf '%s\n' "$B_ANY" | cut -c1-400
fi

B_BAD="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"batch","arguments":{"path":"'"$SB"'","queries":[{"verb":"grep","pattern":"TIERTOKEN_frob","in":"Any"}]}}}' )"
if printf '%s' "$B_BAD" | grep -q 'invalid value for field: in'; then
    ok "(9c) the batch grep sub-query REFUSES an unknown in= value instead of silently tiering"
else
    no "(9c) batch grep swallowed in=\"Any\" — a closed value set that defaults on a typo hides the rows the caller asked for"
    printf '%s\n' "$B_BAD" | cut -c1-400
fi

# ── (9d) the LIVE grep verb refuses the same typo, on the same words (wave-3 verifier P6-2) ─────────────
# `in:"Any"` / `in:"all"` / `in:"comments"` used to read as the default and silently return the TIERED
# answer. The CLI twin has always refused, and its own comment says why: a typo would read as "code" and
# quietly suppress the very rows the user asked to see. Both MCP dialects now read the value through the
# same reader, so this arm and (9c) assert the SAME sentence — two dialects cannot drift on a closed set.
V_BAD="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$SB"'","pattern":"TIERTOKEN_frob","in":"Any"}}}' )"
V_OK="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$SB"'","pattern":"TIERTOKEN_frob","in":"code"}}}' )"
if printf '%s' "$V_BAD" | grep -q 'invalid value for field: in'; then
    ok "(9d) the live MCP grep verb REFUSES an unknown in= value, as the CLI twin does"
else
    no "(9d) the live MCP grep verb swallowed in=\"Any\" and answered — the closed set is enforced on one dialect only"
    printf '%s\n' "$V_BAD" | cut -c1-400
fi
# The refusal must not be over-broad: an EXPLICIT in="code" is a legal spelling of the default and answers.
[ "$( jkey total "$V_OK" )" = "$d_hits" ] \
    && ok "(9d-b) an explicit in=\"code\" still answers (the refusal is on unknown values, not on presence)" \
    || no "(9d-b) in=\"code\" was refused or changed the answer — the value check is too broad"
# ── (9e) a NON-STRING in= refuses through the shared shape gate and echoes the value SENT (CodeRabbit 5468003465's
# sibling: `in` used to be read inside the grep arm, after that gate, so in:5 decoded to "" and the verb answered the
# default tier as if nothing had been sent). Near-miss twins: (9d) a string outside the set still refuses by name.
for arm in '5|5' '["any"]|["any"]' '{"v":1}|{"v":1}' 'true|true'; do
    val="${arm%%|*}"; echo_="${arm#*|}"
    V_NS="$( mcpcall '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$SB"'","pattern":"TIERTOKEN_frob","in":'"$val"'}}}' )"
    # the message is read out of the JSON (a quote inside the echoed value is \" on the wire), as crossrefcheck (L10b) does
    V_MSG="$( printf '%s' "$V_NS" | python3 -c 'import sys,json
for line in sys.stdin:
    line=line.strip()
    if not line: continue
    d=json.loads(line)
    if "error" in d: print("ERROR", d["error"].get("code"), d["error"].get("message",""), end="")
    elif d.get("result",{}).get("content"): print("ANSWER", end="")' 2>/dev/null )"
    case "$V_MSG" in
        "ERROR -32602 invalid value for field: in"*"got '$echo_'"*) ok "(9e) the live MCP grep verb refuses a non-string in=$val through the shape gate and echoes '$echo_'" ;;
        *) no "(9e) the live MCP grep verb did not refuse in=$val echoing '$echo_' — got: ${V_MSG:-nothing}" ;;
    esac
done

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (11) M17 — a class label decided under a budget says so ==="
# ═══════════════════════════════════════════════════════════════════════════
# M17 (capture-audit 2026-09-04, lens1 F4). The served tier is chosen over the CLASSIFIED hits only —
# correctly, since an unclassified hit cannot vote for a tier nobody proved it belongs to. But the LABEL
# was then stated as a fact about the whole answer: live, --grep=deterministic said tier="comment+string",
# whose legend reading is "no hit is code", decided over 128 classified files while 892 of 1,357 hits were
# never classified — and the served rows included test/verify_radix.cpp's `deterministicShuffle`
# DEFINITION plus three of its call sites. Four code-tier rows under a label asserting there are none.
#
# The rule: whenever the label was decided over a partial classification, it carries tier_partial="1".
# Narrow on purpose — a complete classification that lands on comment is a proven fact and pays nothing.
PB="$TMP/partialbudget"; mkdir -p "$PB"
python3 - "$PB" <<'PARTIALPY'
import sys, os
d = sys.argv[1]
# 300 hit files so the file budget (128) stops the classification well short, every classified one
# carrying a COMMENT-ONLY mention — so the label the classified prefix elects is "comment". The ONE
# code-tier occurrence sits in the LAST file by path order, deep in the unclassified tail: it is served
# (unclassified is never suppressible) under a label that says no hit is code.
for i in range( 300 ):
    with open( os.path.join( d, "f%03d.c" % i ), "w" ) as fh:
        fh.write( "// PARTIALTOKEN_late in a comment\nint partialHost_%03d( void ) { return %d; }\n" % ( i, i ) )
with open( os.path.join( d, "f299.c" ), "a" ) as fh:
    fh.write( "int PARTIALTOKEN_late_fn( void ) { return 0; }\n" )
PARTIALPY
PB_OUT="$( "$BIN" "$PB" --no-cache --grep=PARTIALTOKEN_late --limit=1000 2>/dev/null )"
pb_tier="$( attr tier "$PB_OUT" )"
pb_budget="$( attr tier_budget "$PB_OUT" )"
pb_unc="$( attr tier_unclassified "$PB_OUT" )"
pb_partial="$( attr tier_partial "$PB_OUT" )"
# (11a) the SETUP is live — without this the marker arm below could pass on a fixture that stopped
# reproducing the shape (the (3d) lesson: a fixture that quietly stops exercising the case is worse than
# a red one).
if [ "$pb_tier" = "comment" ] && [ "$pb_budget" = "files" ] && [ -n "$pb_unc" ] && [ "$pb_unc" != "0" ]; then
    ok "(11a) the fixture reproduces M17: tier=comment elected over a budget-truncated classification ($pb_unc hits unclassified)"
else
    no "(11a) the M17 fixture stopped reproducing the shape: tier=$pb_tier tier_budget=$pb_budget tier_unclassified=$pb_unc — re-anchor it"
    printf '%s\n' "$PB_OUT" | grep -o '<grep [^>]*>'
fi
[ "$pb_partial" = "1" ] \
    && ok "(11b) the label decided under a partial classification carries tier_partial=1" \
    || no "(11b) tier=$pb_tier was asserted over $pb_unc unclassified hits with NO partial marker (tier_partial=$pb_partial)"
# (11c) and the code-tier row the label denies exists IS in the served set — which is what makes the
# unqualified label a false claim rather than merely an imprecise one.
printf '%s' "$PB_OUT" | grep -q 'in="PARTIALTOKEN_late_fn"' \
    && ok "(11c) the unclassified CODE-tier definition is served under the comment label (the claim M17 is about)" \
    || no "(11c) the fixture's code-tier definition is not in the answer — the arm cannot show the false claim"
# (11d) NOT blanket noise: a label decided over a COMPLETE classification pays nothing. P_OUT is arm (3)'s
# comments-only answer on the small sandbox, where every hit file was parsed.
if [ "$( attr tier "$P_OUT" )" = "comment" ] && [ -z "$( attr tier_partial "$P_OUT" )" ]; then
    ok "(11d) a fully classified comment label carries no partial marker (the marker is a claim, not decoration)"
else
    no "(11d) tier_partial appeared on a fully classified answer — the condition is too broad"
    printf '%s\n' "$P_OUT" | grep -o '<grep [^>]*>'
fi
# (11e) defined where it is met, and mirrored on the other dialect.
printf '%s' "$PB_OUT" | grep -o '<!--.*-->' | head -1 | grep -qi 'tier_partial' \
    && ok "(11e) the legend defines tier_partial in the answer that emits it" \
    || no "(11e) tier_partial was emitted and the legend never says what it means"
PB_MCP="$( printf '%s\n%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$PB"'","pattern":"PARTIALTOKEN_late","limit":1000}}}' \
    | "$BIN" "$PB" --mcp --no-cache 2>/dev/null | tail -1 )"
printf '%s' "$PB_MCP" | grep -q 'tier_partial' \
    && ok "(11f) the MCP grep twin carries tier_partial too (one collection, one disclosure)" \
    || { no "(11f) the MCP grep twin dropped tier_partial — the two dialects state different confidence in the same label"; printf '%s\n' "$PB_MCP" | cut -c1-400; }
# (11g) THE PROPERTY, derived from live answers rather than from a fixture: on ANY answer, a tier= label
# and a non-zero tier_unclassified= together imply tier_partial="1", and a label with nothing unclassified
# implies its absence. Runs over the real tree, so a pattern nobody anticipated is still covered.
for q in deterministic "malformed rules line" TIERTOKEN_prose; do
    case "$q" in
        TIERTOKEN_prose) P_CORPUS="$SB" ;;
        *)               P_CORPUS="$ROOT" ;;
    esac
    Q_OUT="$( "$BIN" "$P_CORPUS" --no-cache --grep="$q" 2>/dev/null )"
    q_tier="$( attr tier "$Q_OUT" )"
    q_unc="$( attr tier_unclassified "$Q_OUT" )"
    q_par="$( attr tier_partial "$Q_OUT" )"
    if [ -z "$q_tier" ]; then
        ok "(11g) '$q': serves the code tier — no label to qualify"
    elif [ -n "$q_unc" ] && [ "$q_unc" != "0" ]; then
        [ "$q_par" = "1" ] && ok "(11g) '$q': tier=$q_tier over $q_unc unclassified hits, marked partial" \
                           || no "(11g) '$q': tier=$q_tier asserted over $q_unc unclassified hits with no tier_partial"
    else
        [ -z "$q_par" ] && ok "(11g) '$q': tier=$q_tier decided over a complete classification, unmarked" \
                        || no "(11g) '$q': tier_partial=1 on an answer that classified everything"
    fi
done

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (12) the literal question — no code hit in source code lifts the source STRING hits ==="
# ═══════════════════════════════════════════════════════════════════════════
# Comparison-table rows tmux-16 / textual-16 (find-literal, 2026-09-30): "which code reads the option
# escape-time" / "who reads the TEXTUAL_DRIVER env var". The code tier was NOT empty — a regress shell
# script's `set -g escape-time 0` and a CHANGELOG line parse as code — so the code tier won and the
# answers themselves, the C string "escape-time" in the options table and get_environ("TEXTUAL_DRIVER"),
# rode only as suppressed_string=N. A code hit in a test/doc file, or in a shell/YAML/TOML/JSON file where a
# bare word IS code, is a usage of the literal, not the program text that holds it. When no code hit sits
# in source code and a string hit sits in a source file, the string tier is served WITH code
# (tier="code+string"); comments stay held back. RED on the pre-fix binary: tier absent, the options.c row
# missing, suppressed_string="1".
LT="$TMP/literalsandbox"
mkdir -p "$LT/src" "$LT/tests" "$LT/scripts"
cat >"$LT/src/options.c" <<'EOF'
static const char *option_names[] = { "LITTOKEN-escape-time", 0 };
/* LITTOKEN-escape-time is documented in a comment, which stays held back */
int options_count( void )
{
    return 1;
}
EOF
cat >"$LT/tests/keys.sh" <<'EOF'
tmux set -g LITTOKEN-escape-time 0
EOF
cat >"$LT/scripts/setup.sh" <<'EOF'
tmux set -s LITTOKEN-escape-time 10
EOF
cat >"$LT/NEWS.md" <<'EOF'
- added the LITTOKEN-escape-time option
EOF
LT_OUT="$( "$BIN" "$LT" --no-cache --grep=LITTOKEN-escape-time 2>/dev/null )"
lt_tier="$( attr tier "$LT_OUT" )"
lt_sup_s="$( attr suppressed_string "$LT_OUT" )"
lt_sup_c="$( attr suppressed_comment "$LT_OUT" )"
if [ "$lt_tier" = "code+string" ] && [ -z "$lt_sup_s" ] && [ "$lt_sup_c" = "1" ]; then
    ok "(12) no code hit in source code: the source string is served with code, tier=code+string, the comment still held"
else
    no "(12) expected tier=code+string, no suppressed_string, suppressed_comment=1; got tier=$lt_tier suppressed_string=$lt_sup_s suppressed_comment=$lt_sup_c"
    printf '%s\n' "$LT_OUT" | grep -o '<grep [^>]*>'
fi
printf '%s' "$LT_OUT" | grep -q '<f p="src/options.c"' \
    && ok "(12b) the string literal that holds the option (src/options.c) is a row" \
    || no "(12b) src/options.c is not served — the literal's own definition is still behind suppressed_string"
if printf '%s' "$LT_OUT" | grep -q '<f p="tests/keys.sh"' && printf '%s' "$LT_OUT" | grep -q '<f p="NEWS.md"' \
   && printf '%s' "$LT_OUT" | grep -q '<f p="scripts/setup.sh"'; then
    ok "(12c) the code-tier usages (test script, shell script, doc) are still served beside it"
else
    no "(12c) the lift dropped a code-tier row"
fi
printf '%s' "$LT_OUT" | grep -o '<!--.*-->' | head -1 | grep -q 'code+string' \
    && ok "(12d) the legend defines the code+string label in the answer that emits it" \
    || no "(12d) tier=code+string was emitted and the legend never says what it means"
# (12e) NOT a blanket lift: the same literal as an IDENTIFIER in a C source file keeps the code tier alone.
# lane lean-trio: seven more code uses keep this identifier's code tier FULL (>= 8 hits) — the premise this arm tests; a
# THIN code tier now lifts the string tier (arm 12h).
cat >"$LT/src/reader.c" <<'EOF'
int LITTOKEN_reader( void ) { return 0; }
const char *reader_name = "LITTOKEN_reader";
int reader_uses( void )
{
    return LITTOKEN_reader() + LITTOKEN_reader() + LITTOKEN_reader()
         + LITTOKEN_reader() + LITTOKEN_reader() + LITTOKEN_reader()
         + LITTOKEN_reader();
}
EOF
cat >"$LT/tests/reader.sh" <<'EOF'
LITTOKEN_reader
EOF
LR_OUT="$( "$BIN" "$LT" --no-cache --grep=LITTOKEN_reader 2>/dev/null )"
if [ -z "$( attr tier "$LR_OUT" )" ] && [ "$( attr suppressed_string "$LR_OUT" )" = "1" ]; then
    ok "(12e) a code hit in source code keeps today's answer: code tier, the string held back"
else
    no "(12e) the lift fired with a source code hit present: tier=$( attr tier "$LR_OUT" ) suppressed_string=$( attr suppressed_string "$LR_OUT" )"
fi
# (12g) BOTH halves mean the same "source code" (review of this lane, item 3): a STRING in a JSON or shell file under a
# source path is not "a source file holds it as a string", any more than a bare word there is a code hit. With only
# such strings the lift must not fire and the answer is main's: code tier, the string held back. RED at 6ef65b15.
LN="$TMP/literalneg"
mkdir -p "$LN/regress" "$LN/src"
printf 'tmux set -g LNTOKEN-escape-time 0\n'         >"$LN/regress/keys.sh"
printf '{"LNTOKEN-escape-time": 500}\n'                >"$LN/src/defaults.json"
printf 'echo "LNTOKEN-escape-time"\n'                  >"$LN/src/tool.sh"
LN_OUT="$( "$BIN" "$LN" --no-cache --grep=LNTOKEN-escape-time 2>/dev/null )"
if [ -z "$( attr tier "$LN_OUT" )" ] && [ -n "$( attr suppressed_string "$LN_OUT" )" ]; then
    ok "(12g) strings only in JSON/shell files under src/ do not lift: code tier, suppressed_string=$( attr suppressed_string "$LN_OUT" )"
else
    no "(12g) a JSON/shell string under src/ lifted the string tier: tier=$( attr tier "$LN_OUT" ) suppressed_string=$( attr suppressed_string "$LN_OUT" )"
    printf '%s\n' "$LN_OUT" | grep -o '<grep [^>]*>'
fi

# (12h) lane lean-trio (idea #5): a THIN code tier (fewer than 8 code hits) serves the source string WITH code — an
# identifier asked for once or twice is as likely to be the text a table holds. string_hits= keeps the per-tier count.
# RED on main 0852bc0f: no tier=, suppressed_string="1".
LH="$TMP/thinsandbox"
mkdir -p "$LH/src"
cat >"$LH/src/thin.c" <<'EOF'
int THINTOKEN_name( void ) { return 0; }
const char *thin_label = "THINTOKEN_name";
EOF
LH_OUT="$( "$BIN" "$LH" --no-cache --grep=THINTOKEN_name 2>/dev/null )"
if [ "$( attr tier "$LH_OUT" )" = "code+string" ] && [ "$( attr string_hits "$LH_OUT" )" = "1" ] && [ -z "$( attr suppressed_string "$LH_OUT" )" ] \
   && printf '%s' "$LH_OUT" | grep -q '<hit l="2"'; then
    ok "(12h) a thin code tier lifts the source string: tier=code+string string_hits=1, the string row served"
else
    no "(12h) a thin code tier did not lift the string: tier=$( attr tier "$LH_OUT" ) string_hits=$( attr string_hits "$LH_OUT" ) suppressed_string=$( attr suppressed_string "$LH_OUT" )"
fi
# (12i) lane lean-trio (idea #5, round-2 tmux-05): a literal no identifier can spell is served from its string tier even
# beside a FULL code tier in source, ranked: the source file whose NAME holds the literal first, then other source, then
# shell scripts; the table entry that holds it carries ref= — the first site naming that callerless entry (where it is
# registered). RED on main 0852bc0f: the shell rows first, cmd-split.c behind suppressed_string=.
LS="$TMP/shapesandbox"
mkdir -p "$LS/src" "$LS/regress"
cat >"$LS/src/cmd-shape-split.c" <<'EOF'
struct entry { const char *name; };
const struct entry cmd_split_entry = {
    .name = "shape-split",
};
EOF
# a-keys.c sorts BEFORE it by path: the rank, not the path order, must put the file named like the literal first
cat >"$LS/src/a-keys.c" <<'EOF'
const char *bindings[] = { "bind x shape-split", 0 };
EOF
cat >"$LS/src/cmd.c" <<'EOF'
extern const struct entry cmd_split_entry;
const struct entry *cmd_table[] = {
    &cmd_split_entry,
    0
};
EOF
for i in 1 2 3 4 5 6 7 8 9; do printf 'tmux shape-split -t %s\n' "$i" >"$LS/regress/a$i.sh"; done
LS_OUT="$( "$BIN" "$LS" --no-cache --grep=shape-split 2>/dev/null )"
ls_first="$( printf '%s' "$LS_OUT" | grep -o '<f p="[^"]*"' | head -1 )"
ls_second="$( printf '%s' "$LS_OUT" | grep -o '<f p="[^"]*"' | sed -n 2p )"
if [ "$( attr tier "$LS_OUT" )" = "code+string" ] && [ "$ls_first" = '<f p="src/cmd-shape-split.c"' ] && [ "$ls_second" = '<f p="src/a-keys.c"' ]; then
    ok "(12i) a dashed literal lifts its source strings: the file named like it first, then other source, then scripts"
else
    no "(12i) expected tier=code+string, src/cmd-shape-split.c then src/a-keys.c; got tier=$( attr tier "$LS_OUT" ) first=$ls_first second=$ls_second"
    printf '%s\n' "$LS_OUT" | grep -o '<grep [^>]*>'
fi
printf '%s' "$LS_OUT" | grep -q 'in="cmd_split_entry" ref="src/cmd.c:3"' \
    && ok "(12j) the callerless table entry carries ref= at its registration (src/cmd.c:3), not the extern line" \
    || no "(12j) no ref=src/cmd.c:3 on the cmd_split_entry hit: $( printf '%s' "$LS_OUT" | grep -o '<hit [^>]*>' | head -2 | tr '\n' ' ' )"
printf '%s' "$LS_OUT" | grep -o '<!--.*-->' | head -1 | grep -q 'ref=' \
    && ok "(12k) the legend defines ref= and string_hits= where they are emitted" \
    || no "(12k) ref= emitted with no reading in the legend"
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$LS_OUT" | xmllint --noout - 2>/dev/null; then
        ok "(12l) the ranked answer is well-formed XML"
    else
        no "(12l) the ranked answer is not well-formed XML"
    fi
fi

# (12m) fix round 1 (rv-lean-trio item 2): the literal's SHAPE is a text heuristic, so it never outvotes a FULL source code
# tier — the lift fires only while source code holds fewer than 8 of its code hits. A dotted member pattern (Python
# docstrings are string tier, so nearly every one has a source string), a TS member call and a SCREAMING constant, each with
# 12 code uses in source and one string mention, keep main's code-tier answer: no tier=, the string held back, all 12 code
# rows. RED on 33873861: tier="code+string" and a 10-row window (the textual self.app / hono c.json / DEFAULT_CSS repro).
LF="$TMP/fullsandbox"
mkdir -p "$LF/src"
{
    printf 'class Screen:\n    """Talks to self.app and DEFAULT_CSS for its styles."""\n'
    for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf '    def m%s(self):\n        return self.app.tick(%s)\n' "$i" "$i"; done
    printf 'DEFAULT_CSS = "x"\n'
    for i in 1 2 3 4 5 6 7 8 9 10 11; do printf 'def css%s():\n    return DEFAULT_CSS\n' "$i"; done
} >"$LF/src/screen.py"
{
    printf 'const doc = "send it with c.json";\n'
    for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'export function h%s(c: any) { return c.json({ n: %s }); }\n' "$i" "$i"; done
} >"$LF/src/routes.ts"
for lit in self.app DEFAULT_CSS c.json; do
    LF_OUT="$( "$BIN" "$LF" --no-cache --grep="$lit" 2>/dev/null )"
    if [ -z "$( attr tier "$LF_OUT" )" ] && [ "$( attr hits "$LF_OUT" )" = "12" ] && [ "$( attr suppressed_string "$LF_OUT" )" = "1" ] \
       && [ -z "$( attr string_hits "$LF_OUT" )" ] && [ "$( attr shown "$LF_OUT" )" = "12" ]; then
        ok "(12m) --grep=$lit: 12 code hits in source keep the code tier (no lift, all 12 rows, the string held back)"
    else
        no "(12m) --grep=$lit lifted beside a full source code tier: tier=$( attr tier "$LF_OUT" ) hits=$( attr hits "$LF_OUT" ) shown=$( attr shown "$LF_OUT" ) suppressed_string=$( attr suppressed_string "$LF_OUT" )"
    fi
done
# (12m) the code vote counts TEST files too: a call there is parsed code, a use a "list every use" question needs (hono
# c.json: ~490 code hits, nearly all in *.test.ts). Two code uses and a string in source plus 12 calls in a test file keep
# the code answer; the same 12 lines in a shell script are a command typed, not code, and the literal lifts.
LX="$TMP/testsandbox"
mkdir -p "$LX/src" "$LX/tests"
printf 'const note = "reply with r.send";
export function a(r: any) { return r.send(1); }
export function b(r: any) { return r.send(2); }
' >"$LX/src/app.ts"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'test("t%s", () => { r.send(%s); });
' "$i" "$i"; done >"$LX/tests/app.test.ts"
LX_OUT="$( "$BIN" "$LX" --no-cache --grep=r.send 2>/dev/null )"
[ -z "$( attr tier "$LX_OUT" )" ] && [ "$( attr shown "$LX_OUT" )" = "14" ] && [ "$( attr suppressed_string "$LX_OUT" )" = "1" ] \
    && ok "(12m) 2 source + 12 test-file code uses: no lift, all 14 code rows" \
    || no "(12m) test-file code uses did not hold the lift back: tier=$( attr tier "$LX_OUT" ) shown=$( attr shown "$LX_OUT" )"
rm "$LX/tests/app.test.ts"; mkdir -p "$LX/scripts"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'tool r.send %s\n' "$i" >"$LX/scripts/s$i.sh"; done
LX_OUT="$( "$BIN" "$LX" --no-cache --grep=r.send 2>/dev/null )"
[ "$( attr tier "$LX_OUT" )" = "code+string" ] \
    && ok "(12m) 2 source code uses + 12 script lines: the literal lifts (script lines do not vote)" \
    || no "(12m) script lines voted against the lift: tier=$( attr tier "$LX_OUT" )"
# (12n) the boundary, both ways: the count is CODE hits in SOURCE code — lines in shell scripts that type the literal are
# bare-word code and do not count (tmux split-window: 2 code hits in .c, 85 in .sh, and it lifts; K1). 7 in source plus 9
# script lines lifts; 8 in source does not.
for n in 7 8; do
    LB="$TMP/boundary$n"
    mkdir -p "$LB/src" "$LB/regress"
    {
        printf 'class Pane:\n    """Reads self.pane on demand."""\n'
        i=0; while [ "$i" -lt "$n" ]; do i=$(( i + 1 )); printf '    def p%s(self):\n        return self.pane\n' "$i"; done
    } >"$LB/src/pane.py"
    for i in 1 2 3 4 5 6 7 8 9; do printf 'tool self.pane %s\n' "$i" >"$LB/regress/r$i.sh"; done
    LB_OUT="$( "$BIN" "$LB" --no-cache --grep=self.pane 2>/dev/null )"
    eval "LB_TIER_$n=\"\$( attr tier \"\$LB_OUT\" )\""
done
[ "$LB_TIER_7" = "code+string" ] && ok "(12n) 7 source code hits (+9 script lines): the dotted literal still lifts" \
                                  || no "(12n) 7 source code hits should lift: tier=$LB_TIER_7"
[ -z "$LB_TIER_8" ] && ok "(12n) 8 source code hits: no lift (the floor is kGrepLiftCodeFloor)" \
                     || no "(12n) 8 source code hits must not lift: tier=$LB_TIER_8"
# (12o) fix round 1 (rv-lean-trio item 3): ref= names a CODE site only. A comment and a string that name the callerless
# entry inside other definitions, in files that sort BEFORE the registration, are prose, not registrations — in C and in
# Python. RED on 33873861: ref= pointed at the comment (src/alpha.c:3 / src/aaa.py:2).
LR="$TMP/refsandbox"
mkdir -p "$LR/src"
cat >"$LR/src/do-thing.c" <<'EOF'
struct entry { const char *name; int (*exec)(int); };
static int do_thing_exec(int x) { return x; }
const struct entry do_thing_entry = { .name = "do-thing", .exec = do_thing_exec };
EOF
cat >"$LR/src/alpha.c" <<'EOF'
struct entry;
void helper(void) {
    /* unlike do_thing_entry, this one is not registered */
    int k = 0;
}
EOF
cat >"$LR/src/alpha2.c" <<'EOF'
const char *describe(void) {
    return "do_thing_entry";
}
EOF
cat >"$LR/src/zeta.c" <<'EOF'
struct entry;
extern const struct entry do_thing_entry;
const struct entry *table[] = {
    &do_thing_entry,
    0
};
EOF
printf '#!/bin/sh\ntool do-thing a\ntool do-thing b\n' >"$LR/run.sh"   # script lines that TYPE it: the code tier beside the string (fxg)
cat >"$LR/src/jobrun.py" <<'EOF'
def jobrun_handler(req):
    return "jobrun"
EOF
cat >"$LR/src/aaa.py" <<'EOF'
def unrelated():
    # jobrun_handler is documented elsewhere
    return 1
EOF
cat >"$LR/src/abc.py" <<'EOF'
def describe_job():
    return "jobrun_handler"
EOF
cat >"$LR/src/routes.py" <<'EOF'
from jobrun import jobrun_handler

def register(table):
    table["job"] = jobrun_handler
EOF
LR_C="$( "$BIN" "$LR" --no-cache --grep=do-thing 2>/dev/null )"
printf '%s' "$LR_C" | grep -q 'in="do_thing_entry" ref="src/zeta.c:4"' \
    && ok "(12o) C: ref= is the registration (src/zeta.c:4), never the comment (alpha.c:3) or the string (alpha2.c:2)" \
    || no "(12o) C: ref= is not src/zeta.c:4: $( printf '%s' "$LR_C" | grep -o '<hit [^>]*in="do_thing_entry"[^>]*>' )"
LR_P="$( "$BIN" "$LR" --no-cache --grep=jobrun 2>/dev/null )"
printf '%s' "$LR_P" | grep -q 'in="jobrun_handler" ref="src/routes.py:4"' \
    && ok "(12o) Python: ref= is the registration (src/routes.py:4), never the comment (aaa.py:2) or the string (abc.py:2)" \
    || no "(12o) Python: ref= is not src/routes.py:4: $( printf '%s' "$LR_P" | grep -o '<hit [^>]*in="jobrun_handler"[^>]*>' )"

# (12o) fix round 2 (rv-lean-trio2 nit c): the occurrence PAIRING — the k-th raw hit on a line is the k-th whole-word
# occurrence on it. Same-line shapes, both ways: a comment then the code reference on ONE line is a registration
# (ref=src/zeta.c:4); a near-namesake in code, then a comment and a string on one line, is not (no ref=). Dropping the
# pairing ("some hit on the line is code, some occurrence is whole-word") claims src/zeta.c:4 on the second; reading only
# the line's first occurrence misses the first. RED on 33873861: the second claimed src/a.c:3 (a string).
for shape in comment-then-code namesake-comment-string; do
    LQ="$TMP/refline-$shape"
    mkdir -p "$LQ/src"
    cp "$LR/src/do-thing.c" "$LQ/src/do-thing.c"
    printf '#!/bin/sh\ntool do-thing a\ntool do-thing b\n' >"$LQ/run.sh"
    printf 'struct entry;\nvoid say(void) {\n    const char *s = "do_thing_entry";\n    (void)s;\n}\n' >"$LQ/src/a.c"
    if [ "$shape" = comment-then-code ]; then reg='    /* do_thing_entry */ &do_thing_entry,'; else reg='    &do_thing_entry_old, /* do_thing_entry */ "do_thing_entry",'; fi
    printf 'struct entry;\nextern const struct entry do_thing_entry;\nconst struct entry *table[] = {\n%s\n    0 };\n' "$reg" >"$LQ/src/zeta.c"
    LQ_OUT="$( "$BIN" "$LQ" --no-cache --grep=do-thing 2>/dev/null; printf "\nrc=%s\n" "$?" )"
    LQ_HIT="$( printf '%s' "$LQ_OUT" | grep -o '<hit [^>]*in="do_thing_entry"[^>]*>' )"
    if ! printf '%s' "$LQ_OUT" | grep -q '^rc=0$' || [ "$( attr tier "$LQ_OUT" )" != "code+string" ] || [ -z "$LQ_HIT" ]; then
        no "(12o) $shape: premise — the ranked answer with the do_thing_entry hit: tier=$( attr tier "$LQ_OUT" ) hit=$LQ_HIT"
    elif [ "$shape" = comment-then-code ]; then
        printf '%s' "$LQ_HIT" | grep -q 'ref="src/zeta.c:4"' \
            && ok "(12o) one line, a comment then the code reference: ref=src/zeta.c:4 (the second occurrence pairs with its code hit)" \
            || no "(12o) one line, a comment then the code reference: ref= is not src/zeta.c:4: $LQ_HIT"
    else
        printf '%s' "$LQ_HIT" | grep -q 'ref=' \
            && no "(12o) one line, a code near-namesake then a comment and a string: a ref= was claimed: $LQ_HIT" \
            || ok "(12o) one line, a code near-namesake then a comment and a string: no ref= (neither occurrence is code)"
    fi
done

# (12p) fix round 2 (rv-lean-trio2 item 1b, checklist 13b): a STOPPED classification cannot prove a code tier thin. 140
# files hold the dotted literal in a docstring, 3 early files call it, and 30 more callers sort past the 128-file tier
# budget (unclassified). The ONE program-code count includes unclassified hits, so the shape lift does not fire: main's
# code-tier answer, every row (all 30 late callers), no window. RED on 9bd8528a: tier=code+string, shown=10 of 173, 0 of
# the 30 late rows.
LP="$TMP/budgetsandbox"
mkdir -p "$LP/pkg"
printf 'class O:\n    def frob(self, x=0):\n        return x\n\nobj = O()\n' >"$LP/pkg/core.py"
for i in 1 2 3; do printf 'from pkg.core import obj\n\ndef early_%s():\n    return obj.frob(%s)\n' "$i" "$i" >"$LP/pkg/a_000$i.py"; done
i=0; while [ "$i" -lt 140 ]; do i=$(( i + 1 )); n="$( printf '%03d' "$i" )"
    printf 'def doc_%s():\n    """Call obj.frob to frob."""\n    return 1\n' "$n" >"$LP/pkg/a_$n.py"; done
i=0; while [ "$i" -lt 30 ]; do i=$(( i + 1 )); n="$( printf '%02d' "$i" )"
    printf 'from pkg.core import obj\n\ndef use_%s():\n    return obj.frob(%s)\n' "$n" "$i" >"$LP/pkg/z_$n.py"; done
LP_OUT="$( "$BIN" "$LP" --no-cache --grep=obj.frob 2>/dev/null; printf "\nrc=%s\n" "$?" )"
lp_late="$( printf '%s' "$LP_OUT" | grep -o '<f p="pkg/z_[0-9]*\.py"' | wc -l | tr -d ' ' )"
if ! printf '%s' "$LP_OUT" | grep -q '^rc=0$' || [ "$( attr tier_budget "$LP_OUT" )" != "files" ]; then
    no "(12p) premise: the tier budget should stop on the files ceiling: tier_budget=$( attr tier_budget "$LP_OUT" )"
elif [ -z "$( attr tier "$LP_OUT" )" ] && [ -z "$( attr string_hits "$LP_OUT" )" ] && [ "$lp_late" = 30 ] \
     && [ -n "$( attr hits "$LP_OUT" )" ] && [ "$( attr shown "$LP_OUT" )" = "$( attr hits "$LP_OUT" )" ]; then
    ok "(12p) a stopped tier budget: the code tier answers, all $( attr hits "$LP_OUT" ) rows, the 30 unclassified callers among them"
else
    no "(12p) a stopped tier budget read the code tier as thin: tier=$( attr tier "$LP_OUT" ) shown=$( attr shown "$LP_OUT" ) hits=$( attr hits "$LP_OUT" ) late_rows=$lp_late"
fi

# (12q) fix round 2 (rv-lean-trio2 item 1a): the SAME count decides the window under main's literal-question lift. Source
# holds the dotted literal only in a docstring and 12 test files call it (textual app.query: 1023 hits, its code is
# test-file uses): main's lift serves code+string as main does — collection order, the 100-row default, no string_hits=,
# every row. RED on 9bd8528a: shown=10, string_hits=1. The near miss: 7 test calls plus 7 script lines (which never vote)
# is a thin count, and the same lift is RANKED and windowed (tmux escape-time's shape).
for n in 12 7; do
    LQ="$TMP/literalwindow$n"
    mkdir -p "$LQ/src" "$LQ/tests"
    printf 'class App:\n    """Widgets are found with app.query."""\n    def run(self):\n        return 1\n' >"$LQ/src/app.py"
    i=0; while [ "$i" -lt "$n" ]; do i=$(( i + 1 )); printf 'def test_q%s(app):\n    assert app.query("#w%s")\n' "$i" "$i" >"$LQ/tests/test_q$i.py"; done
    if [ "$n" = 7 ]; then mkdir -p "$LQ/scripts"; i=0; while [ "$i" -lt 7 ]; do i=$(( i + 1 )); printf 'tool app.query %s\n' "$i" >"$LQ/scripts/s$i.sh"; done; fi
    LQ_OUT="$( "$BIN" "$LQ" --no-cache --grep=app.query 2>/dev/null; printf "\nrc=%s\n" "$?" )"
    if ! printf '%s' "$LQ_OUT" | grep -q '^rc=0$' || [ "$( attr tier "$LQ_OUT" )" != "code+string" ]; then
        no "(12q) $n test calls: premise — main's literal lift should serve code+string: tier=$( attr tier "$LQ_OUT" )"
    elif [ "$n" = 12 ]; then
        [ -z "$( attr string_hits "$LQ_OUT" )" ] && [ "$( attr hits "$LQ_OUT" )" = 13 ] && [ "$( attr shown "$LQ_OUT" )" = 13 ] \
            && ok "(12q) 12 test-file code uses under the literal lift: main's answer, all 13 rows, no window, no string_hits=" \
            || no "(12q) 12 test-file code uses: the window cut code rows: shown=$( attr shown "$LQ_OUT" ) hits=$( attr hits "$LQ_OUT" ) string_hits=$( attr string_hits "$LQ_OUT" )"
    else
        [ "$( attr string_hits "$LQ_OUT" )" = 1 ] && [ "$( attr hits "$LQ_OUT" )" = 15 ] && [ "$( attr shown "$LQ_OUT" )" = 10 ] \
            && ok "(12q) 7 test calls + 7 script lines (a thin count): the literal lift is ranked and windowed (10 of 15, string_hits=1)" \
            || no "(12q) a thin count under the literal lift should rank and window: shown=$( attr shown "$LQ_OUT" ) hits=$( attr hits "$LQ_OUT" ) string_hits=$( attr string_hits "$LQ_OUT" )"
    fi
done

# (12f) the MCP grep twin lifts the same rows (one collection, one decision).
LT_MCP="$( printf '%s\n%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"path":"'"$LT"'","pattern":"LITTOKEN-escape-time"}}}' \
    | "$BIN" "$LT" --mcp --no-cache 2>/dev/null | tail -1 )"
if printf '%s' "$LT_MCP" | grep -q 'code+string' && printf '%s' "$LT_MCP" | grep -q 'src/options.c'; then
    ok "(12f) the MCP grep twin serves the lifted string row and the same label"
else
    no "(12f) the MCP grep twin did not lift the string tier"; printf '%s\n' "$LT_MCP" | cut -c1-400
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (10) determinism + well-formed XML on every tiered surface ==="
# ═══════════════════════════════════════════════════════════════════════════
for q in TIERTOKEN_frob TIERTOKEN_prose TIERTOKEN_md; do
    r1="$( "$BIN" "$SB" --no-cache --grep="$q" 2>/dev/null )"
    r2="$( "$BIN" "$SB" --no-cache --grep="$q" 2>/dev/null )"
    if [ "$r1" = "$r2" ]; then ok "(10) --grep=$q is byte-identical across runs"; else no "(10) --grep=$q is nondeterministic"; fi
    if command -v xmllint >/dev/null 2>&1; then
        if printf '%s' "$r1" | xmllint --noout - 2>/dev/null; then ok "(10b) --grep=$q is well-formed XML"; else no "(10b) --grep=$q is not well-formed XML"; fi
    fi
done

echo
[ "$fail" = 0 ] && { echo "greptiercheck: PASS"; exit 0; } || { echo "greptiercheck: FAIL"; exit 1; }
