#!/usr/bin/env bash
# borrowedverdictcheck.sh — gate for the NINTH --quality-delta defect-shape facet, borrowed-verdict: a Bash
# test script that reports a verdict through `cmd && ok "…" || no "…"` on ONE line.
#
# THE DEFECT. `||` binds to the whole `&&` chain, so the FAIL reporter fires when the PASS reporter ITSELF
# returns non-zero — not only when `cmd` failed. A failed write of the PASS line (a closed stdout, a full
# disk, a `printf` that cannot reach its pipe) then runs the FAIL reporter for an arm that PASSED, and the
# arm's words are the ones the reader sees. The committed house reporter returns 0 deliberately for this reason:
#     ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write …: %s\n' "$*"; }; return 0; }
#
# WHOSE DEFINITION THIS IS, so the two checks can never disagree. test/gateexitcheck.sh arm (G2) OWNS this
# shape: "no gate reports a verdict through a single-line `… && ok … || no …` any more", with the wrapped
# spelling (`cmd \` / `  && ok … \` / `  || no …`) deliberately NOT asserted — it is the identical construct,
# made safe by G1's contract on ok(), and a rule that forbade one spelling while tolerating the other would be
# a style pin wearing a correctness rule's clothes. The scanner takes that definition verbatim: ONE physical
# line, the `&& <PASS reporter>` before the `|| <FAIL reporter>`, heredoc bodies and $( ) read as data. The
# only generalization is the two NAMES: G2 greps the literal words `ok` and `no` because that is what this
# suite spells them, while the scanner asks defectshape.h's reporter classifier (ok/pass/passed/good vs
# no/fail/failed/bad/die, an echo/printf of PASS/FAIL), the same classifier the sibling Bash facets already
# use — so a repo that spells them report_pass/report_fail is covered and this suite reads the same either way.
# G2 is still the gate that pins the suite; this facet is the same finding at the AUTHOR'S desk, before CI,
# and it is delta-scoped, so the instances already on a branch stay visible without blocking.
#
# WHY IT IS REPORT-ONLY (sev="minor", like utf8-cut / vacuous-assert / zero-evidence) and does NOT gate the
# way format-arity does: whether a given chain actually misreports depends on the PASS reporter's RETURN
# CONTRACT (gateexitcheck's G1), which this syntactic check does not verify. format-arity gates on any origin
# because a field/argument mismatch on a literal format has no reading under which it is intended; here a
# reading does exist — a reporter that always returns 0 makes the chain safe — so the row is debt to read, not
# a verdict to block on. §5 asserts that, and the two legend sentences that say "always sev=minor" stay true.
#
# WHAT THIS GATE ASSERTS
#   §1 POSITIVES  — the planted chain is reported, with the right facet, anchored in the right file: the bare
#                   spelling, the `|| { no …; }` brace spelling, a repo that names its reporters differently,
#                   and G2's own mutation-control line copied VERBATIM (the textual tie between the two checks).
#   §2 NEGATIVES  — each paired with a POSITIVE TWIN, because an absence off a blind extraction proves nothing:
#                   `|| no` alone, the if/else form, the WRAPPED spelling G2 deliberately leaves alone, the
#                   chain inside a heredoc body, `&& ok` with no `|| no`, the reverse polarity
#                   (`&& no … || ok …`, the suite's usual absence spelling: the FAIL arm runs FIRST, so no
#                   verdict is borrowed), a NEGATED reporter on either arm (`&& ! ok … || no …` runs its FAIL
#                   arm when the PASS reporter SUCCEEDED, and `|| ! no …` hands the next link the inverse of
#                   the FAIL arm's own status: neither chain borrows a verdict), a brace-group FAIL reporter
#                   that sits on the NEXT line (`|| {` then `no …; }` — the wrapped population again, spelled
#                   with a brace instead of a backslash, while the ONE-LINE brace form stays a positive), and
#                   the same bad chain in a script OUTSIDE a test path.
#   §3 MUTATION   — the one mutation that creates the defect, applied to a byte-identical pair in ONE run: the
#                   negative stays silent and its twin fires. Every §2 arm carries one.
#   §4 ENUMERATIONS — the facet NAME the binary emits, the name in --help's defect-shape list, the name in
#                   --help's --ack-only list and the name in the compact legend's defect= row are ONE string in
#                   this gate, so the three enumerations cannot drift apart unnoticed; --ack-only=NAME selects
#                   that shape alone.
#   §5 REPORT-ONLY — the row carries sev="minor", carries no gating=, is not counted in the header's gating=,
#                   and a run whose only finding is this facet exits 0.
#
# STATED FLOORS (no row is not a verdict on these). A PASS reporter the script never defines and does not name
# like one (a sourced library's `verdict_say`) is not classified, so its chain is not judged. A chain inside a
# $( ) is not a statement (vacuous-assert's own rule) and is not judged. A chain spelled across continuation
# lines is G2's printed-not-flagged population and is deliberately no site here either — and the chain ends at
# the FAIL REPORTER, not at the punctuation before it, so a `|| { no …; }` whose `no` sits on the next line is
# that same wrapped population (the one-line brace form is not). A script outside a test path is not read for
# this facet at all (isTestScriptPath), as for vacuous-assert and zero-evidence.
#
# Every absence below is read off a delta run that SUCCEEDED (rc 0 or 2 and a <quality-delta root) — the very
# shape the vacuous-assert facet detects. Operates in temp dirs; the repo is never touched.
#
# This gate's own reporters are never chained the way it detects (that is G2's business, and it sweeps this
# file like any other): every verdict below is an if/else or a bare `|| no`.
#
# Usage:  bash test/borrowedverdictcheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" borrowedverdictcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  borrowedverdictcheck (git not available)"; exit 0; }

NAME=borrowed-verdict      # §4: the ONE spelling every arm below reads — scanner, --help, legend, --ack-only

WORK="$( mktemp -d )" || { echo "  FAIL  borrowedverdictcheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  borrowedverdictcheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "borrowedverdictcheck: BIN=$BIN  facet=$NAME  (temp corpora)"

# ── harness ─────────────────────────────────────────────────────────────────────────────────────────────
QD_OUT=""; QD_RC=99; QD_OK=0
bv_run(){    # DIR [extra args] → QD_OUT, QD_RC, QD_OK (1 only when the run succeeded and produced its root)
    local d="$WORK/$1"; shift
    QD_OUT="$( cd "$d" && "$BIN" . --quality-delta --no-cache "$@" 2>/dev/null )"
    QD_RC=$?
    QD_OK=0
    if { [ "$QD_RC" = 0 ] || [ "$QD_RC" = 2 ]; } && printf '%s' "$QD_OUT" | grep -q '<quality-delta '; then
        QD_OK=1
    else
        no "the delta run in $1 failed (rc=$QD_RC) — no assertion below reads an absence off it"
    fi
}
bv_rows(){ printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r kind="defect-shape" '; }
bv_row(){  bv_rows | grep "defect=\"$NAME\"" | grep " p=\"$1:"; }          # the row anchored in PATH
bv_any(){  bv_rows | grep " p=\"$1:"; }                                     # any facet's row anchored in PATH

bv_has(){    # LABEL PATH — exactly one borrowed-verdict row anchored in PATH
    local row; row="$( bv_row "$2" )"
    if [ -z "$row" ]; then
        no "$1: no defect=\"$NAME\" row anchored in $2"
        bv_rows | head -20
        return 1
    fi
    if [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" != 1 ]; then
        no "$1: more than one defect=\"$NAME\" row in $2: $row"
        return 1
    fi
    ok "$1: defect=\"$NAME\" in $2"
    return 0
}
bv_none(){   # LABEL PATH WHY — no defect-shape row of ANY facet anchored in PATH
    if [ "$QD_OK" != 1 ]; then
        no "$1: cannot read an absence in $2 off a failed run"
        return 1
    fi
    local row; row="$( bv_any "$2" )"
    if [ -z "$row" ]; then
        ok "$1: no defect-shape row in $2 ($3)"
        return 0
    fi
    no "$1: false positive in $2 ($3): $row"
    return 1
}
# The absence of THIS facet's row only, for the negatives where ANOTHER facet fires by design: n_reverse's
# `cmd && no "…" || ok "…"` is the suite's usual absence spelling and is exactly the vacuous-assert shape (an
# absence grep off a capture whose run status nothing reads), and n_orno / n_if / n_wrapped judge a PRESENCE arm
# (`grep -q …`) off such a capture, which is the status-unread shape, so a row there is a sibling facet doing its
# job, not a false positive of this one. n_negpass / n_negfail / n_brace2 read the same kind of capture, for the same
# reason. Everywhere else the stronger any-facet absence is what is asserted.
bv_none_facet(){  # LABEL PATH WHY
    if [ "$QD_OK" != 1 ]; then
        no "$1: cannot read an absence in $2 off a failed run"
        return 1
    fi
    local row; row="$( bv_row "$2" )"
    if [ -z "$row" ]; then
        ok "$1: no $NAME row in $2 ($3)"
        return 0
    fi
    no "$1: false positive in $2 ($3): $row"
    return 1
}
# §3 the mutation control, per negative: NEG and TWIN differ by exactly the mutation that plants the chain, and
# both are read off the SAME run. A silent negative whose twin is also silent proves only that the scan is blind.
bv_pair(){   # NEG TWIN WHY [facet-only]
    if [ -z "$( bv_row "test/$2.sh" )" ]; then
        no "§3 $1: the mutation twin test/$2.sh printed no $NAME row, so the absence in test/$1.sh proves nothing"
        return 1
    fi
    if [ "${4:-}" = facet-only ]; then
        bv_none_facet "§2 $1" "test/$1.sh" "$3; twin $2 fires"
    else
        bv_none "§2 $1" "test/$1.sh" "$3; twin $2 fires"
    fi
}

# ── the corpus: one repo, one fixture per form ──────────────────────────────────────────────────────────
# The HEADER is committed into every fixture, so nothing it contains can read as added; each fixture's own
# form is appended AFTER the baseline commit, which is what makes its site new. The header deliberately holds
# no chain of any polarity.
mkdir -p "$WORK/bv/test" "$WORK/bv/scripts" || { echo "  FAIL  borrowedverdictcheck: mkdir failed"; exit 1; }
( cd "$WORK/bv" && git init -q && git config user.email t@t && git config user.name t ) \
    || { echo "  FAIL  borrowedverdictcheck: fixture repo could not be created"; exit 1; }

HDR="$( cat <<'EOF'
#!/usr/bin/env bash
BIN="${1:?}"
fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
V="$( "$BIN" --version 2>&1 )"
if [ -n "$V" ]; then
    ok "version prints"
else
    no "version printed nothing"
fi
EOF
)"
HDR="$HDR
"
BVFX="p_bare p_brace p_names p_g2 n_orno n_if n_wrapped n_heredoc n_passonly n_reverse n_negpass n_negfail n_brace2"
for f in $BVFX; do
    printf '%s' "$HDR" >"$WORK/bv/test/$f.sh" || no "could not seed test/$f.sh"
done
printf '%s' "$HDR" >"$WORK/bv/scripts/n_nontest.sh" || no "could not seed scripts/n_nontest.sh"
cat >"$WORK/bv/test/p_names.sh" <<'EOF'
#!/usr/bin/env bash
BIN="${1:?}"
status=0
report_pass(){ echo "PASS $*"; }
report_fail(){ echo "FAIL $*"; status=1; }
W="$( "$BIN" --version 2>&1 )"
if [ -n "$W" ]; then
    report_pass "version prints"
else
    report_fail "version printed nothing"
fi
EOF
( cd "$WORK/bv" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 ) \
    || { echo "  FAIL  borrowedverdictcheck: baseline commit failed"; exit 1; }

# §1 POSITIVES — appended after the commit, so each is a NEW site.
cat >>"$WORK/bv/test/p_bare.sh" <<'EOF'
A="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$A" | grep -q 'alpha' && ok "(A) alpha is listed" || no "(A) alpha is missing"
EOF
cat >>"$WORK/bv/test/p_brace.sh" <<'EOF'
B="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$B" | grep -q 'beta' && ok "(B) beta is listed" || { no "(B) beta is missing"; }
EOF
cat >>"$WORK/bv/test/p_names.sh" <<'EOF'
C="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$C" | grep -q 'gamma' && report_pass "(C) gamma is listed" || report_fail "(C) gamma is missing"
EOF
# G2's own mutation-control line, copied verbatim from test/gateexitcheck.sh's PLANT: if this one ever stops
# being a site, the two checks have drifted apart and G2's planted-site control is the thing to read next.
cat >>"$WORK/bv/test/p_g2.sh" <<'EOF'
[ "$verdict" = OK ] && ok "$tag $rest" || no "$tag $rest"
EOF

# §2 NEGATIVES — each one mutation away from a positive above.
cat >>"$WORK/bv/test/n_orno.sh" <<'EOF'
D="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$D" | grep -q 'alpha' || no "(D) alpha is missing"
ok "(D) alpha is listed"
EOF
cat >>"$WORK/bv/test/n_if.sh" <<'EOF'
E="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$E" | grep -q 'alpha'; then
    ok "(E) alpha is listed"
else
    no "(E) alpha is missing"
fi
EOF
cat >>"$WORK/bv/test/n_wrapped.sh" <<'EOF'
F="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$F" | grep -q 'alpha' \
    && ok "(F) alpha is listed" \
    || no "(F) alpha is missing"
EOF
cat >>"$WORK/bv/test/n_heredoc.sh" <<'EOF'
cat > /dev/null <<'INNER'
printf '%s' "$G" | grep -q 'alpha' && ok "(G) inside a heredoc is DATA" || no "(G) must not be found"
INNER
ok "(G) the heredoc body is data"
EOF
cat >>"$WORK/bv/test/n_passonly.sh" <<'EOF'
H="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$H" | grep -q 'alpha' && ok "(H) alpha is listed"
EOF
cat >>"$WORK/bv/test/n_reverse.sh" <<'EOF'
I="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$I" | grep -q 'alpha' && no "(I) alpha must be absent" || ok "(I) alpha is absent"
EOF
# A NEGATED PASS reporter: `!` inverts what the `||` reads, so the FAIL arm runs when ok SUCCEEDED. Byte-for-byte
# p_bare with one `!` added, which is the mutation §3 removes.
cat >>"$WORK/bv/test/n_negpass.sh" <<'EOF'
K="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$K" | grep -q 'alpha' && ! ok "(K) alpha is listed" || no "(K) alpha is missing"
EOF
# A NEGATED FAIL reporter: the `!` hands whatever follows the inverse of the FAIL arm's own status, so this is
# not the chain either. Same one-`!` mutation distance from p_bare.
cat >>"$WORK/bv/test/n_negfail.sh" <<'EOF'
L="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$L" | grep -q 'alpha' && ok "(L) alpha is listed" || ! no "(L) alpha is missing"
EOF
# A brace-group FAIL reporter the chain reaches only on the NEXT line: the wrapped population, spelled with a
# brace instead of a backslash. One newline away from p_brace, which stays a positive.
cat >>"$WORK/bv/test/n_brace2.sh" <<'EOF'
M="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$M" | grep -q 'beta' && ok "(M) beta is listed" || {
    no "(M) beta is missing"; }
EOF
cat >>"$WORK/bv/scripts/n_nontest.sh" <<'EOF'
J="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$J" | grep -q 'alpha' && ok "(J) alpha is listed" || no "(J) alpha is missing"
EOF

bv_run bv --legend=compact

# §1
bv_has "§1 bare" "test/p_bare.sh"
bv_has "§1 brace (|| { no …; })" "test/p_brace.sh"
bv_has "§1 other reporter names (report_pass/report_fail)" "test/p_names.sh"
bv_has "§1 G2's planted line, verbatim" "test/p_g2.sh"

# §2 + §3 — every negative carries its mutation twin
bv_pair n_orno    p_bare "no PASS reporter in the chain: the FAIL arm reads the assertion's own status" facet-only
bv_pair n_if      p_bare "the if/else form: neither reporter's status reaches the other" facet-only
bv_pair n_wrapped p_bare "the WRAPPED spelling G2 counts and deliberately does not flag" facet-only
bv_pair n_heredoc p_bare "the chain is a heredoc BODY, which is data"
bv_pair n_passonly p_bare "\`&& ok\` with no \`|| no\`: nothing borrows the verdict"
bv_pair n_reverse p_bare "reverse polarity (\`&& no … || ok …\`): the FAIL arm runs first" facet-only
bv_pair n_negpass p_bare "a NEGATED PASS reporter (\`&& ! ok …\`): the FAIL arm runs when ok SUCCEEDED" facet-only
bv_pair n_negfail p_bare "a NEGATED FAIL reporter (\`|| ! no …\`): the next link reads the inverse of its status" facet-only
bv_pair n_brace2  p_brace "the brace-group FAIL reporter is on the NEXT line: the wrapped population" facet-only
if [ -z "$( bv_row "test/p_bare.sh" )" ]; then
    no "§3 n_nontest: the mutation twin test/p_bare.sh printed no $NAME row, so the absence in scripts/n_nontest.sh proves nothing"
else
    bv_none "§2 n_nontest" "scripts/n_nontest.sh" "not a test-script path (isTestScriptPath); twin p_bare fires"
fi

# §5 REPORT-ONLY — the facet never gates, and is never counted as gating in the header.
BVROW="$( bv_row "test/p_bare.sh" )"
if printf '%s' "$BVROW" | grep -q 'sev="minor"'; then
    ok "§5 the row carries sev=\"minor\""
else
    no "§5 the row does not carry sev=\"minor\": ${BVROW:-<no row>}"
fi
BVGATING="$( bv_rows | grep "defect=\"$NAME\"" | grep -c 'gating=' )"
if [ "$BVGATING" = 0 ]; then
    ok "§5 no $NAME row carries gating= (report-only, unlike format-arity)"
else
    no "§5 $BVGATING $NAME rows carry gating=: $( bv_rows | grep "defect=\"$NAME\"" | grep 'gating=' | head -2 )"
fi
# the only findings this corpus can produce are this facet's, so the run must exit 0
BVALLGATING="$( printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r ' | grep -c 'gating="1"' )"
if [ "$BVALLGATING" = 0 ]; then
    if [ "$QD_RC" = 0 ]; then
        ok "§5 exit 0: a report-only facet is the whole report"
    else
        no "§5 no row gates but the run exited $QD_RC"
    fi
else
    no "§5 $BVALLGATING rows gate in a corpus whose only shape is report-only: $( printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r ' | grep 'gating="1"' | head -2 )"
fi

# §4 ENUMERATIONS — the scanner, --help (twice) and the legend must all carry the SAME spelling. The arms above
# already proved the scanner emits $NAME; these prove the two help lists and the legend row name it too, and
# that --ack-only accepts it. A shape in the detector but not the legend is a legendcoveragecheck failure, and
# the three lists drifting apart is the recurring defect this arm exists to catch.
# `ripwire --help` is one line per flag; the shape lists live in tier 2 (--help=--FLAG, folded into --help=all).
for hflag in --quality-delta --ack-only; do
    HN="$( "$BIN" "--help=$hflag" 2>/dev/null | grep -c -- "$NAME" )"
    if [ "${HN:-0}" -ge 1 ]; then
        ok "§4 --help=$hflag names $NAME"
    else
        no "§4 --help=$hflag does not name $NAME — its shape list and the scanner's facet have drifted apart"
    fi
done
HELPN="$( "$BIN" --help=all 2>/dev/null | grep -c -- "$NAME" )"
if [ "${HELPN:-0}" -ge 2 ]; then
    ok "§4 --help=all names $NAME in $HELPN places (the defect-shape list and the --ack-only facet list)"
else
    no "§4 --help=all names $NAME in ${HELPN:-0} place(s), want >= 2 (the defect-shape list AND the --ack-only facet list)"
fi
LEGROW="$( printf '%s' "$QD_OUT" | tr '>' '\n' | grep 'defect=: a defect-shape' | head -1 )"
if [ -z "$LEGROW" ]; then
    no "§4 the compact legend of a run that HOLDS a $NAME row carries no defect= definition at all"
elif printf '%s' "$LEGROW" | grep -q -- "$NAME"; then
    ok "§4 the compact legend's defect= row names $NAME"
else
    no "§4 the compact legend's defect= row does not name $NAME: $LEGROW"
fi
ACKOUT="$( cd "$WORK/bv" && "$BIN" . --quality-delta --no-cache --quality-ack="borrowedverdictcheck §4" --ack-only="$NAME" 2>&1 )"
ACKRC=$?
if [ "$ACKRC" = 1 ]; then
    no "§4 --ack-only=$NAME was refused (exit 1) — the facet name the scanner emits is not a selectable facet: $( printf '%s' "$ACKOUT" | tail -2 )"
else
    ok "§4 --ack-only=$NAME selects that shape (exit $ACKRC, not the match-nothing refusal)"
fi
rm -f "$WORK/bv/.ripwire_quality_acks"

if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "FAILURES ABOVE"; fi
exit "$fail"
