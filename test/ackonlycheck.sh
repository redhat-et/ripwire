#!/usr/bin/env bash
# ackonlycheck.sh — --ack-only=SUBSTR must ack a SUBSET, and refuse when it matches nothing.
#
# Why this flag exists: --quality-ack accepted THE WHOLE REPORT or nothing. To accept one deliberate
# contract change you had to accept every finding on screen — which is how a per-finding ratchet quietly
# becomes a rubber stamp, the exact failure the origin split was built to stop. Acking by KIND is not
# precise enough either: "api-surface" also covers the never-gating new-symbol rows, so on this repo's own
# round it would have swept in 59 findings to accept 8. Matching the FACET (contract-change) is what makes
# a narrow, honest ack expressible.
#
# The gate runs on a synthetic repo so it never depends on ripwire's own current debt.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" ackonlycheck   # a binary that cannot run fails every arm: stop before them

echo "ackonlycheck: BIN=$BIN"

R="$TMP/repo"; mkdir -p "$R"
cd "$R"; git init -q .; git config user.email t@t; git config user.name t

# baseline: two public functions with a small arity, plus a function we will make more complex
cat > lib.h <<'EOF'
#pragma once
inline int alpha( int a ) { return a; }
inline int beta( int a ) { return a + 1; }
inline int gamma_fn( int a )
{
    int t = 0;
    for( int i = 0; i < a; ++i ) { if( i % 2 == 0 ) t += i; else t -= i; }
    return t;
}
EOF
git add lib.h; git commit -qm base
"$BIN" . --quality-baseline >/dev/null 2>&1
if [ -f .ripwire_quality_baseline ]; then ok "baseline snapshot written"; else { no "no baseline written"; echo "ALL FAIL"; exit 1; }; fi

# the change: alpha and beta each gain a parameter (api-surface contract-change on a PREEXISTING symbol),
# and gamma_fn gets markedly more complex (a complexity regression, a DIFFERENT kind).
cat > lib.h <<'EOF'
#pragma once
inline int alpha( int a, int b ) { return a + b; }
inline int beta( int a, int b ) { return a + b + 1; }
inline int gamma_fn( int a )
{
    int t = 0;
    for( int i = 0; i < a; ++i )
    {
        if( i % 2 == 0 )      { if( i % 3 == 0 ) t += i * 2; else t += i; }
        else if( i % 5 == 0 ) { if( i % 7 == 0 ) t -= i * 2; else t -= i; }
        else if( i % 11 == 0 ){ t += 1; }
        else                  { if( i > 100 ) t -= 1; else t += 3; }
    }
    return t;
}
EOF

"$BIN" . --quality-delta >"$TMP/before.xml" 2>/dev/null
TOTAL="$( grep -oE '<r ' "$TMP/before.xml" | wc -l | tr -d ' ' )"
if [ "$TOTAL" -ge 2 ]; then ok "fixture produced $TOTAL findings of >1 kind to select among"; else no "fixture produced too few findings ($TOTAL)"; fi

# 0) --ack-only WITHOUT --quality-ack must refuse loudly, not silently print the ordinary default map
#    (§P1, 2026-07-28 output audit: this was the exact rubber-stamp failure the flag exists to prevent —
#    a typo'd narrowing, or an invocation the operator believes narrowed something, quietly acking nothing
#    and exiting 0). Runs on the real repo root, not the synthetic fixture — the guard fires pre-scan.
"$BIN" . --ack-only=gating >"$TMP/noack.out" 2>"$TMP/noack.err"
rc=$?
if [ $rc -eq 1 ]; then ok "--ack-only without --quality-ack refuses (exit 1)"; else no "--ack-only without --quality-ack exited $rc (expected 1)"; fi
if [ ! -s "$TMP/noack.out" ]; then ok "…and prints nothing to stdout (no silent default map)"; else no "…but printed $( wc -c <"$TMP/noack.out" ) bytes to stdout"; fi
grep -q -- '--quality-ack' "$TMP/noack.err" && grep -q -- '--ack-only' "$TMP/noack.err" \
    && ok "…and the message names both flags" || no "…without naming both flags: $( cat "$TMP/noack.err" )"

# 1) a pattern matching NOTHING must refuse loudly and write nothing, never silently ack everything.
cp .ripwire_quality_acks "$TMP/acks.pre" 2>/dev/null || : > "$TMP/acks.pre"
"$BIN" . --quality-delta --ack-only=zzz-no-such-finding --quality-ack="probe" >/dev/null 2>"$TMP/none.err"
rc=$?
if [ $rc -eq 1 ]; then ok "--ack-only matching nothing exits 1"; else no "--ack-only matching nothing exited $rc (expected 1)"; fi
if grep -q 'matched none' "$TMP/none.err"; then ok "…and says so on stderr"; else no "…with no explanatory stderr"; fi
if [ -f .ripwire_quality_acks ]; then
    if cmp -s .ripwire_quality_acks "$TMP/acks.pre"; then ok "…and wrote nothing"; else no "…but MODIFIED the ack file"; fi
else ok "…and wrote nothing (no ack file)"; fi

# 2) the narrow ack: only the api-surface contract-changes, leaving the complexity finding gating.
"$BIN" . --quality-delta --ack-only=contract-change --quality-ack="deliberate arity change" >/dev/null 2>"$TMP/narrow.err"
grep -qE 'acknowledged [0-9]+ of [0-9]+ finding' "$TMP/narrow.err" \
    && ok "narrow ack reports acked-of-total, not just a count" \
    || { no "narrow ack did not report the subset shape"; cat "$TMP/narrow.err"; }
if grep -q 'left UNACKED' "$TMP/narrow.err"; then ok "…and names how many it deliberately left alone"; else no "…without naming what it left"; fi

"$BIN" . --quality-delta >"$TMP/after.xml" 2>/dev/null
rc=$?
GA="$( grep -oE 'gating="[0-9]+"' "$TMP/after.xml" | grep -oE '[0-9]+' | head -1 )"
GB="$( grep -oE 'gating="[0-9]+"' "$TMP/before.xml" | grep -oE '[0-9]+' | head -1 )"
if [ "${GA:-0}" -lt "${GB:-0}" ]; then ok "gating dropped after the narrow ack ($GB -> $GA)"; else no "gating did not drop ($GB -> $GA)"; fi
[ "${GA:-0}" -gt 0 ] \
    && ok "a finding of ANOTHER kind still gates — the ack was a subset, not a blanket" \
    || no "the narrow ack silenced everything (gating=0) — that is the rubber stamp this flag exists to avoid"
if [ $rc -eq 2 ]; then ok "exit is still 2 while an unacked major preexisting finding remains"; else no "exit was $rc (expected 2)"; fi

# 3) the acked kind really is gone from the gating set.
grep -oE '<r [^>]*gating="1"[^>]*/>' "$TMP/after.xml" | grep -q 'contract-change' \
    && no "an acked contract-change is still marked gating" \
    || ok "no acked contract-change remains in the gating set"

# 4) 'gating' pseudo-token selects exactly what would exit 2.
"$BIN" . --quality-delta --ack-only=gating --quality-ack="accept the rest" >/dev/null 2>&1
"$BIN" . --quality-delta >"$TMP/all.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "--ack-only=gating clears the gate (exit 0)"; else no "--ack-only=gating left exit $rc"; fi
if grep -q 'gating="0"' "$TMP/all.xml"; then ok "…and the header agrees (gating=\"0\")"; else no "…but the header still counts gating findings"; fi

# 5) CR721: "gating" is a RESERVED token, not a substring. A new symbol named gatingHelper carries never-gating
#    new-symbol rows (params, dead-code); --ack-only=gating must ack only the one gating contract-change, never those
#    rows because "gating" occurs in their sym=. RED before CR721 (train GE3 cbed31d4c): "acknowledged 3 of 3".
R5="$TMP/repo5"; mkdir -p "$R5"; cd "$R5"; git init -q .; git config user.email t@t; git config user.name t
printf '#pragma once\ninline int alpha( int a ) { return a; }\n' > lib.h
git add lib.h; git commit -qm base; "$BIN" . --quality-baseline >/dev/null 2>&1; b5=$?
printf '#pragma once\ninline int alpha( int a, int b ) { return a + b; }\ninline int gatingHelper( int a, int b, int c ) { return a + b + c; }\n' > lib.h
"$BIN" . --quality-delta >"$TMP/g5.xml" 2>/dev/null; d5=$?
n5="$( grep -oE '<r [^>]*sym="gatingHelper"[^>]*' "$TMP/g5.xml" | wc -l | tr -d ' ' )"
if [ "$b5" = 0 ] && [ "$d5" = 2 ] && [ "${n5:-0}" -ge 1 ] && ! grep -oE '<r [^>]*sym="gatingHelper"[^>]*' "$TMP/g5.xml" | grep -q 'gating="1"'; then
    ok "(5) premise: $n5 never-gating row(s) on gatingHelper"
else no "(5) premise: want baseline rc 0 (got $b5), delta rc 2 (got $d5) and >=1 non-gating gatingHelper row, got $n5: $( grep -oE '<r [^>]*' "$TMP/g5.xml" | tr '\n' ' ' )"; fi
"$BIN" . --quality-delta --ack-only=gating --quality-ack="the gating one" >/dev/null 2>"$TMP/g5.err"; k5=$?
a5="$( grep -c '^ack ' .ripwire_quality_acks 2>/dev/null )"
if [ "$k5" = 0 ] && grep -q 'acknowledged 1 of ' "$TMP/g5.err" && [ "${a5:-0}" = 1 ] && grep -q '^ack api-surface .*facet=contract-change' .ripwire_quality_acks; then
    ok "(5) --ack-only=gating acks only the gating row, not gatingHelper's: $( head -1 "$TMP/g5.err" )"
else no "(5) --ack-only=gating swept in gatingHelper by substring: $( head -1 "$TMP/g5.err" ) (rc=$k5); ack lines: ${a5:-0}"; fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
