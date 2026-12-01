#!/usr/bin/env bash
# grepzerofallbackcheck.sh — GREP-ZERO-FALLBACK (src/grepfallbackswitch.h, verbs_grep.h emitGrepReport).
#
# L4 session forensics (where-defined, 2026-12-01): a literal --grep whose pattern reads as a regex matched 0 lines, the answer
# said next=--regex, and the agent paid a whole request for its next move (w1-5B, w1-13B twice, 2a-26WH). GREP-WHY (CLI-ERRORS,
# test/clierrorreplaycheck.sh (H)) answers a 0-hit literal holding a bare | with its regex reading, marked literal_hits="0".
# This lane widens that ONE path to every regex piece grepPatternMeta names, and adds its switch.
#
# ARMS
#   (F1) a regex-shaped literal with 0 literal hits is answered by its regex reading: literal_hits="0" on a regex root
#        (regex_lines_skipped= rides only a regex answer, no pattern_meta=, no complete=) with the expected hits=, for an
#        alternation, an escaped brace, an anchor, .* inside and a bracket class; the full legend and the compact one each
#        define literal_hits=; GNU grep's basic a\|b is run as a|b. PREMISE: at least 6 fallen-back answers.
#   (F2) a regex-shaped literal WITH literal hits: byte-identical to the switch-off answer, no note
#   (F3) a pattern with no regex syntax, with and without hits: byte-identical to the switch-off answer, no note
#   (F4) bounded: an invalid regex and the catastrophic family (each refused by the regex verb, though a branch of each would
#        match) are each byte-identical to the switch-off answer (the old hint, nothing more); a valid regex that also finds
#        nothing is its regex reading with hits="0" (both readings are empty, said in one answer)
#   (F5) the switch: RIPWIRE_GREP_FALLBACK=0 is the literal answer; --grep-fallback=on decides over the variable set to 0, and
#        --grep-fallback=off over the variable unset (FLAG OVER ENV, both directions); --grep-fallback=off equals the variable
#   (F6) refused in the house shape (exit 1, empty stdout, a stderr sentence naming the flag): an unknown value, an empty value,
#        the flag without --grep, the flag with --regex
#   (F7) a paged fallen-back answer's next= pages the REGEX (the continuation is the answer that was served)
#   Red on a binary without the fallback: (F1), (F5)'s on arm, (F6)'s value arms read differently or fail.
#
# Usage:  test/grepzerofallbackcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/grepzerofallbackcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
echo "grepzerofallbackcheck: BIN=$BIN"
unset RIPWIRE_GREP_FALLBACK

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
R="$TMP/repo"; mkdir -p "$R/src"
cat > "$R/src/pane.c" <<'EOF'
struct gzf_pane {
	int n;
};
int gzf_alpha( int a ) { return a; }
int gzf_beta( int b ) { return b; }
/* the literal gzf_x|gzf_y sits in this comment */
int gzf_x( void ) { return gzf_alpha( 1 ) + gzf_beta( 2 ); }
EOF
cat > "$R/src/many.c" <<'EOF'
int gzf_m1( void ) { return 1; }
int gzf_m2( void ) { return 2; }
int gzf_m3( void ) { return 3; }
EOF
( cd "$R" && git init -q && git add -A && git -c user.email=t@t -c user.name=t commit -qm fixture ) || { echo "fixture repo failed"; exit 2; }

g()   { ( cd "$R" && "$BIN" "$R" --no-cache "$@" 2>/dev/null ); }
off() { ( cd "$R" && RIPWIRE_GREP_FALLBACK=0 "$BIN" "$R" --no-cache "$@" 2>/dev/null ); }
root() { grep -o '<grep [^>]*>' | head -1; }
fellback() { root | grep -q ' literal_hits="0"'; }

# ── (F1) ───────────────────────────────────────────────────────────────────────────────────────────────────────
fell=0
f1() {   # f1 LABEL HITS ARGS... : the answer opens with the note, its root is a regex root with hits=HITS
    local label="$1" want="$2"; shift 2
    local o r; o="$( g "$@" )"; r="$( printf '%s' "$o" | root )"
    if printf '%s' "$r" | grep -q ' literal_hits="0"' && printf '%s' "$r" | grep -q 'regex_lines_skipped=' && printf '%s' "$r" | grep -q " hits=\"$want\"" \
       && ! printf '%s' "$r" | grep -q 'pattern_meta=' && ! printf '%s' "$r" | grep -q 'complete=' && printf '%s' "$o" | grep -q 'literal_hits='"[ =(0]"; then
        ok "F1 $label: regex reading, literal_hits=0, hits=$want, defined in the legend"; fell=$(( fell + 1 ))
    else
        no "F1 $label: root is not the regex answer with hits=$want: $r"
    fi
}
f1 "alternation"         2 --grep='int gzf_alpha|int gzf_beta'
f1 "escaped brace"       1 --grep='struct gzf_pane \{'
f1 "anchor"              2 --grep='^int gzf_(alpha|beta)'
f1 "compact legend"      2 --grep='int gzf_alpha|int gzf_beta' --legend=compact
f1 "full legend"         2 --grep='int gzf_alpha|int gzf_beta' --legend=full
f1 ".* inside"           1 --grep='struct gzf.*pane'
f1 "bracket class"       1 --grep='int [a-z]+_alpha'
f1 "basic-grep a\\|b"    2 --grep='int gzf_alpha\|int gzf_beta'
o="$( g --grep='int gzf_alpha\|int gzf_beta' | root )"
if printf '%s' "$o" | grep -qF 'pattern="int gzf_alpha|int gzf_beta"'; then ok "F1 a\\|b ran as the regex a|b"; else no "F1 a\\|b root: $o"; fi
if [ "$fell" -ge 6 ]; then ok "F1 premise: $fell answers fell back"; else no "F1 premise: only $fell answers fell back (want >= 6)"; fi

# ── (F2)–(F4): byte-identical to the switch-off answer, no note ────────────────────────────────────────────────
same=0
eqoff() {   # eqoff ARM LABEL ARGS...
    local arm="$1" label="$2"; shift 2
    local a b; a="$( g "$@" )"; b="$( off "$@" )"
    if [ -z "$a" ]; then no "$arm $label: empty answer"; return; fi
    if [ "$a" = "$b" ] && ! printf '%s' "$a" | fellback; then ok "$arm $label: byte-identical to the switch-off answer"; same=$(( same + 1 ))
    else no "$arm $label: differs from the switch-off answer (or carries the note)"; fi
}
eqoff F2 "meta pattern with literal hits"   --grep='gzf_x|gzf_y'
eqoff F2 "meta pattern with hits, compact"  --grep='gzf_x|gzf_y' --legend=compact
o="$( g --grep='gzf_x|gzf_y' | root )"
if printf '%s' "$o" | grep -q 'pattern_meta=' && printf '%s' "$o" | grep -q ' hits="1"'; then ok "F2 premise: the literal answer has its 1 hit"; else no "F2 premise: $o"; fi
eqoff F3 "plain literal with hits"          --grep='gzf_alpha'
eqoff F3 "plain literal, zero hits"         --grep='gzf_nowhere'
eqoff F3 "plain literal, zero hits, compact" --grep='gzf_nowhere' --legend=compact
# each of these two has a branch that WOULD match (int gzf_alpha), so a fallback that ran it would fall back: the arm can fail
eqoff F4 "invalid regex"                     --grep='int gzf_alpha|gzf_(beta'
eqoff F4 "catastrophic family"               --grep='(gzf_a+)+b|int gzf_alpha'
for pat in 'int gzf_alpha|gzf_(beta' '(gzf_a+)+b|int gzf_alpha'; do
    ( cd "$R" && "$BIN" "$R" --no-cache --regex="$pat" >/dev/null 2>&1 ); rc=$?
    if [ "$rc" = 1 ]; then ok "F4 premise: the regex verb refuses $pat"; else no "F4 premise: the regex verb accepted $pat (rc=$rc)"; fi
done
o="$( g --grep='gzf_zzz|gzf_yyy' | root )"
if printf '%s' "$o" | grep -q ' literal_hits="0"' && printf '%s' "$o" | grep -q ' hits="0"' && ! printf '%s' "$o" | grep -q 'complete='; then ok "F4 a valid regex that also finds nothing: its regex reading, hits=0, no complete="; else no "F4 regex-zero: $o"; fi
o="$( off --grep='int gzf_alpha|gzf_(beta' | root )"
if printf '%s' "$o" | grep -q 'pattern_meta="|"' && printf '%s' "$o" | grep -q ' hits="0"'; then ok "F4 premise: the refused-regex literal answer is a zero-hit literal answer"; else no "F4 premise: $o"; fi
if [ "$same" -ge 7 ]; then ok "F2-F4 premise: $same comparisons held"; else no "F2-F4 premise: only $same comparisons held (want 7)"; fi

# ── (F5) the switch ───────────────────────────────────────────────────────────────────────────────────────────
lit="$( off --grep='int gzf_alpha|int gzf_beta' )"
if printf '%s' "$lit" | root | grep -q 'pattern_meta=' && ! printf '%s' "$lit" | fellback; then ok "F5 RIPWIRE_GREP_FALLBACK=0: the literal answer"; else no "F5 env off still fell back"; fi
o="$( cd "$R" && RIPWIRE_GREP_FALLBACK=0 "$BIN" "$R" --no-cache --grep='int gzf_alpha|int gzf_beta' --grep-fallback=on 2>/dev/null )"
if printf '%s' "$o" | fellback; then ok "F5 --grep-fallback=on decides over RIPWIRE_GREP_FALLBACK=0"; else no "F5 flag on did not win over env 0"; fi
o="$( g --grep='int gzf_alpha|int gzf_beta' --grep-fallback=off )"
if [ "$o" = "$lit" ]; then ok "F5 --grep-fallback=off (env unset) == the env-off answer"; else no "F5 flag off differs from env off"; fi
o="$( cd "$R" && RIPWIRE_GREP_FALLBACK=1 "$BIN" "$R" --no-cache --grep='int gzf_alpha|int gzf_beta' 2>/dev/null )"
if printf '%s' "$o" | fellback; then ok "F5 RIPWIRE_GREP_FALLBACK=1 keeps it on"; else no "F5 env 1 turned it off"; fi

# ── (F6) refusals ─────────────────────────────────────────────────────────────────────────────────────────────
refused() {   # refused LABEL ARGS...
    local label="$1"; shift
    local out err rc
    out="$( cd "$R" && "$BIN" "$R" --no-cache "$@" 2>"$TMP/err" )"; rc=$?; err="$( cat "$TMP/err" )"
    if [ "$rc" = 1 ] && [ -z "$out" ] && printf '%s' "$err" | grep -q 'grep-fallback'; then ok "F6 refused: $label"; else no "F6 $label: rc=$rc stdout=${#out}B stderr=$err"; fi
}
refused "unknown value"   --grep='int gzf_alpha|int gzf_beta' --grep-fallback=maybe
refused "empty value"     --grep='int gzf_alpha|int gzf_beta' --grep-fallback=
refused "without --grep"  --defs=gzf_alpha --grep-fallback=off
refused "with --regex"    --regex='int gzf_alpha|int gzf_beta' --grep-fallback=on
o="$( g --grep='int gzf_alpha|int gzf_beta' --grep-fallback=on )"
if printf '%s' "$o" | fellback; then ok "F6 negative control: a valid --grep-fallback=on is accepted"; else no "F6 negative control: --grep-fallback=on refused or ignored"; fi

# ── (F7) continuation ─────────────────────────────────────────────────────────────────────────────────────────
o="$( g --grep='^int gzf_m' --limit=1 | root )"
if printf '%s' "$o" | grep -q "next=\"--regex='^int gzf_m' --offset=1"; then ok "F7 a paged fallen-back answer pages the regex"; else no "F7 next= is not the regex page: $o"; fi

exit "$fail"
