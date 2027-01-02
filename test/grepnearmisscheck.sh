#!/usr/bin/env bash
# grepnearmisscheck.sh — GREP-NEARMISS: a zero-hit literal --grep answers with the reading that finds what the agent meant.
#
# Session data (tmp/orch-1227/grepnear, 36 zero-hit greps of 206): 23 were regex-shaped (`to_content\(`, `a\|b`, `class.*X`,
# `[Tt]imer`) and each cost the agent a --regex or native Grep re-run; others were respellings (`escape_time` for the tmux option
# escape-time, `self.degraded =` for `self._degraded = False`, #1099's isToolOrVendoredPath typed as is_tool_or_vendored_path).
#   (R) a regex-shaped literal that matched nothing answers with its regex reading (literal_hits="0", pattern= the regex that
#       ran), served even when that is a zero too; GREP-WHY did this for a bare | only. A reading the parser refuses keeps the
#       literal zero and its hint=.
#   (S) any other literal that matched nothing is retried in another case / separator spelling; when that finds something the
#       answer serves it with literal_hits="0" and respelled= naming the spellings; pattern= stays the pattern as given.
#   (D) --defs=NAME with no parsed definition lists where NAME is written (text_hits=, <text> rows, next= the grep), as the
#       callers family already did: a name bound by a declaration --defs does not list is one Read away.
#   (N) negatives: a literal with hits, and a zero whose respelling finds nothing, are answered exactly as before.
#   (C) CodeRabbit round on PR #1144: C1 tied spellings list by their bytes, whatever the row (path) order; C2 respelled= reads
#       the off-index rows the page PRINTS (--limit=1), not every off-index hit; C3/C4 respelled= stays (empty) when no printed
#       row shows a spelling (a line cut before its match, a page past the rows), so literal_hits="0" never reads as "ran as a
#       regex"; C5 a `$` beside the name is a name byte in the not-found text (`$gnmDollarTool` is not gnmDollarTool); C6 the
#       text-evidence next= quotes a `$` name for the shell (XML and JSON), and leaves a plain name bare.
# Every arm counts what it saw; a premise that finds nothing FAILS (no vacuous pass).
# RED-FIRST: every (R) and (S) positive arm FAILS on main f59375a57 (the literal zero, hint=, no literal_hits=); every (C) arm
# but C5's control FAILS on the PR head before the CodeRabbit round (18f580cda).
#
# Usage:  test/grepnearmisscheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/grepnearmisscheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0; pass=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; pass=$(( pass + 1 )); return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" grepnearmisscheck   # a binary that cannot run fails every arm: stop before them
echo "grepnearmisscheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
R="$TMP/repo"; mkdir -p "$R/t"
cat > "$R/a.c" <<'EOF'
static int gnm_to_content(int x) { return x + 1; }
int gnm_use(void) { return gnm_to_content(1); }
EOF
cat > "$R/tools.ts" <<'EOF'
export const gnmScanTool = { name: "gnm-scan", run: (p: string) => p.length };
EOF
cat > "$R/opts.c" <<'EOF'
struct gnm_opt { const char *name; int value; };
static const struct gnm_opt gnm_options[] = {
	{ .name = "gnm-escape-time", .value = 10 },
};
EOF
cat > "$R/w.py" <<'EOF'
class GnmWatch:
    def __init__(self):
        self._gnm_degraded = False
GNM_MAX_RETRIES = 3
EOF
cat > "$R/v.ts" <<'EOF'
export function isGnmToolOrVendoredPath(p: string): boolean {
  return p.length > 0;
}
export class GNMProcessor { run(): number { return 1; } }
export function useGnm(p: GNMProcessor): number {
  const gnmProcessor = p;
  return gnmProcessor.run();
}
EOF
cat > "$R/t/test_timer.py" <<'EOF'
class GnmTimer:
    pass
EOF
g() { ( cd "$R" && "$BIN" . "$@" 2>/dev/null ); }
root() { grep -o '<grep [^>]*>' | head -1; }
attr() { sed -n "s/.* $1=\"\([^\"]*\)\".*/\1/p"; }

echo "── (R) regex-shaped zero-hit literal → its regex reading ──"
o="$( g --grep='gnm_to_content\(' | root )"
h="$( printf '%s' "$o" | attr hits )"
if [ "${h:-0}" -ge 1 ] && printf '%s' "$o" | grep -q 'literal_hits="0"' && ! printf '%s' "$o" | grep -q ' hint=' && ! printf '%s' "$o" | grep -q ' complete='; then
    ok "R1 'gnm_to_content\\(' answers its regex reading: hits=$h, literal_hits=0, no hint=, no complete="
else no "R1 $o"; fi
o="$( g --grep='gnm_to_content\|gnmNoSuchName' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 2 ] && printf '%s' "$o" | grep -q 'pattern="gnm_to_content|gnmNoSuchName"'; then
    ok "R2 a basic-grep alternation a\\|b runs as a|b (hits=2, pattern= the regex that ran)"
else no "R2 $o"; fi
o="$( g --grep='class.*GnmWatch' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'literal_hits="0"'; then ok "R3 'class.*GnmWatch' → 1 hit by its regex reading"; else no "R3 $o"; fi
o="$( g --grep='[Gg]nmTimer' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'literal_hits="0"'; then ok "R4 the case-class idiom '[Gg]nmTimer' reads as regex (1 hit)"; else no "R4 $o"; fi
o="$( g --grep='gnm_absent_name\(' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 0 ] && printf '%s' "$o" | grep -q 'literal_hits="0"' && ! printf '%s' "$o" | grep -q 'next="--regex='; then
    ok "R5 both readings empty: literal_hits=0 hits=0, and next= no longer names the --regex re-run"
else no "R5 $o"; fi
o="$( g --grep='gnm\.c(' | root )"
if printf '%s' "$o" | grep -qF 'hint="0 hits as a literal; did you mean --regex?"' && ! printf '%s' "$o" | grep -q 'literal_hits='; then
    ok "R6 a regex reading the parser refuses keeps the literal zero and its hint="
else no "R6 $o"; fi
if g --grep='gnm_to_content\(' --legend=full | grep -q 'literal_hits= (present only'; then ok "R7 the full legend defines literal_hits= when it rides"; else no "R7 literal_hits clause missing"; fi

# R8: a repo with more than 500 unsupported-ext files (kMaxSkipRowsPerClass) caps the unindexed candidate list; that cap alone
# must not block the other reading (R1: zulip and transmission set it on every grep).
RC="$TMP/capped"; mkdir -p "$RC/assets"
cp "$R/a.c" "$R/opts.c" "$RC/"
i=0; while [ "$i" -lt 520 ]; do printf 'blob %s\n' "$i" > "$RC/assets/b$i.gnmdat"; i=$(( i + 1 )); done
gc() { ( cd "$RC" && "$BIN" . "$@" 2>/dev/null ); }
o="$( gc --grep='gnm_to_content\(' | root )"
if ! printf '%s' "$o" | grep -q 'unindexed_candidates_capped="1"'; then no "R8 premise: the capped fixture did not cap the unindexed candidates: $o"
elif [ "$( printf '%s' "$o" | attr hits )" = 2 ] && printf '%s' "$o" | grep -q 'literal_hits="0"'; then ok "R8 unindexed candidates capped: the regex reading still answers (hits=2), the cap disclosed"
else no "R8 $o"; fi
o="$( gc --grep=gnm_escape_time | root )"
if printf '%s' "$o" | grep -q 'respelled="gnm-escape-time"' && printf '%s' "$o" | grep -q 'unindexed_candidates_capped="1"'; then ok "S7 unindexed candidates capped: the respelled reading still answers"
else no "S7 $o"; fi

echo "── (S) respelled zero-hit literal ──"
o="$( g --grep=gnm_escape_time | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'literal_hits="0"' && printf '%s' "$o" | grep -q 'respelled="gnm-escape-time"' \
   && printf '%s' "$o" | grep -q 'pattern="gnm_escape_time"'; then
    ok "S1 gnm_escape_time → the string gnm-escape-time, respelled= names it, pattern= as given"
else no "S1 $o"; fi
o="$( g --grep='self.gnm_degraded =' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'respelled="self._gnm_degraded ="'; then ok "S2 'self.gnm_degraded =' finds self._gnm_degraded ="; else no "S2 $o"; fi
o="$( g --grep=is_gnm_tool_or_vendored_path | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'respelled="isGnmToolOrVendoredPath"'; then ok "S3 snake spelling finds the camelCase definition"; else no "S3 $o"; fi
o="$( g --grep=GNM_TIMER | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'respelled="GnmTimer"'; then ok "S4 SCREAMING spelling finds the PascalCase class"; else no "S4 $o"; fi
o="$( g --grep=gnmMaxRetries | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && printf '%s' "$o" | grep -q 'respelled="GNM_MAX_RETRIES"'; then ok "S8 camelCase spelling finds the SCREAMING_CASE constant (the all-capitals shape)"; else no "S8 $o"; fi
o="$( g --grep=gnm_processor )"
if printf '%s' "$o" | root | grep -q 'respelled="gnmProcessor"' && printf '%s' "$o" | grep -q '<suggest near="GNMProcessor"/>'; then
    ok "S9 rows that miss the definition keep the literal zero's near= (gnm_processor → rows gnmProcessor, near=GNMProcessor)"
else no "S9 $( printf '%s' "$o" | grep -o '<grep [^>]*>\|<suggest[^>]*>' | tr '\n' ' ' )"; fi
o="$( g --grep=gnm_escape_time )"
if ! printf '%s' "$o" | root | grep -q 'respelled="gnm-escape-time"'; then no "S10 premise: gnm_escape_time was not respelled: $( printf '%s' "$o" | root )"
elif printf '%s' "$o" | grep -q '<suggest'; then no "S10 a respelled answer whose rows hold the spelling still carries <suggest>"
else ok "S10 no <suggest> beside rows that hold the spelling"; fi
o="$( g --grep=gnm_escape_time --legend=full )"
if printf '%s' "$o" | grep -q 'With respelled=, pattern= is the pattern as given'; then ok "S5 the full legend defines respelled= when it rides"; else no "S5 respelled clause missing"; fi
if g --grep=gnm_escape_time --legend=compact | grep -q 'respelled=:'; then ok "S6 the compact legend defines respelled="; else no "S6 compact legend lacks respelled="; fi

echo "── (D) --defs not-found carries the plain-text rows ──"
o="$( g --defs=gnmScanTool )"
if printf '%s' "$o" | grep -q 'found="0"' && printf '%s' "$o" | grep -q 'text_hits="1"' && printf '%s' "$o" | grep -q '<text p="tools.ts:1"' \
   && printf '%s' "$o" | grep -q 'next="--grep=gnmScanTool"'; then
    ok "D1 --defs=gnmScanTool (an object literal, no parsed definition): found=0, text_hits=1, <text p=tools.ts:1>, next= the grep"
else no "D1 $( printf '%s' "$o" | tr '\n' ' ' | head -c 400 )"; fi
if g --defs=gnmScanTool --legend=compact | grep -q 'text_hits=N:'; then ok "D2 the compact legend defines text_hits= on the defs answer"; else no "D2 compact legend lacks text_hits= for defs"; fi
o="$( g --defs=gnmNoSuchThing )"
if printf '%s' "$o" | grep -q 'found="0"' && ! printf '%s' "$o" | grep -q 'text_hits='; then ok "D3 a name written nowhere keeps the bare found=0 answer"; else no "D3 $o"; fi
o="$( g --defs=gnm_to_content )"
if printf '%s' "$o" | grep -q 'gnm_to_content' && ! printf '%s' "$o" | grep -q 'found="0"\|text_hits='; then ok "D4 a parsed definition is answered as before"; else no "D4 $( printf '%s' "$o" | head -c 300 )"; fi

echo "── (N) unchanged answers ──"
o="$( g --grep=gnm-escape-time | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 1 ] && ! printf '%s' "$o" | grep -q 'literal_hits=\| respelled='; then ok "N1 a literal with hits is answered as before"; else no "N1 $o"; fi
o="$( g --grep=gnmNothingAnywhere | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 0 ] && ! printf '%s' "$o" | grep -q 'literal_hits=' && printf '%s' "$o" | grep -q ' stop="complete'; then
    ok "N2 a zero whose respelling finds nothing keeps the literal answer (stop=complete)"
else no "N2 $o"; fi
o="$( g --grep=g_nm | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 0 ] && ! printf '%s' "$o" | grep -q 'literal_hits='; then ok "N3 fewer than 4 letters is never respelled (g_nm stays a zero)"; else no "N3 $o"; fi
o="$( g --regex='gnm_escape_time' | root )"
if [ "$( printf '%s' "$o" | attr hits )" = 0 ] && ! printf '%s' "$o" | grep -q 'literal_hits=\| respelled='; then ok "N4 --regex is never re-read"; else no "N4 $o"; fi

echo "── (C) CodeRabbit round ──"
RT="$TMP/tie"; mkdir -p "$RT/t1" "$RT/t2"
printf '// the gnm-tie-time option\nint o1;\n' > "$RT/t1/a.c"; printf '// the gnmTieTime knob\nint o2;\n' > "$RT/t1/b.c"
printf '// the gnmTieTime knob\nint o2;\n' > "$RT/t2/a.c"; printf '// the gnm-tie-time option\nint o1;\n' > "$RT/t2/b.c"
o1="$( ( cd "$RT/t1" && "$BIN" . --grep=gnm_tie_time 2>/dev/null ) | root )"; o2="$( ( cd "$RT/t2" && "$BIN" . --grep=gnm_tie_time 2>/dev/null ) | root )"
if [ "$( printf '%s' "$o1" | attr hits )" = 2 ] && [ "$( printf '%s' "$o2" | attr hits )" = 2 ] && printf '%s' "$o1" | grep -q 'respelled="gnm-tie-time,gnmTieTime"' \
   && printf '%s' "$o2" | grep -q 'respelled="gnm-tie-time,gnmTieTime"'; then
    ok "C1 two spellings tied at one row each list by their bytes, in either path order"
else no "C1 t1: $o1 | t2: $o2"; fi
RA="$TMP/aux"; mkdir -p "$RA"
printf 'int main(void) { return 0; }\n' > "$RA/m.c"; printf 'set gnm-aux-time 10\ngnmAuxTime = 3\ngnmAuxTime = 4\n' > "$RA/opts.gnmconf"
o="$( ( cd "$RA" && "$BIN" . --grep=gnm_aux_time --limit=1 2>/dev/null ) )"
if ! printf '%s' "$o" | grep -q '<unindexed count="3" shown="1"'; then no "C2 premise: the page did not print one of three off-index rows: $( printf '%s' "$o" | root )"
elif printf '%s' "$o" | root | grep -q 'respelled="gnm-aux-time"'; then ok "C2 --limit=1: respelled= names the one off-index row printed (gnm-aux-time), not the two past the page"
else no "C2 $( printf '%s' "$o" | root )"; fi
RL="$TMP/cut"; mkdir -p "$RL"
python3 -c "print('// ' + 'word ' * 120 + 'the gnm-cut-time option'); print('int o1;')" > "$RL/a.c"
o="$( ( cd "$RL" && "$BIN" . --grep=gnm_cut_time 2>/dev/null ) )"
if ! printf '%s' "$o" | grep -q 'line_bytes="'; then no "C3 premise: the matched line was not cut: $( printf '%s' "$o" | root )"
elif [ "$( printf '%s' "$o" | root | attr hits )" = 1 ] && printf '%s' "$o" | root | grep -q 'literal_hits="0" respelled=""'; then ok "C3 the only match lies past the cut line's printed bytes: respelled=\"\" still marks the respelled reading"
else no "C3 $( printf '%s' "$o" | root )"; fi
o="$( ( cd "$RT/t1" && "$BIN" . --grep=gnm_tie_time --offset=5 2>/dev/null ) | root )"
if printf '%s' "$o" | grep -q 'shown="0"' && printf '%s' "$o" | grep -q 'literal_hits="0" respelled=""'; then ok "C4 a page past the rows keeps respelled=\"\""
else no "C4 $o"; fi
RD="$TMP/dollar"; mkdir -p "$RD"
printf '// see $gnmDollarTool and gnmTrailTool$ here\nexport const z = 1;\n' > "$RD/a.ts"; printf '// gnmDollarPlain is named here\n// see $gnmOnlyText in the docs\nexport const y = 2;\n' > "$RD/b.ts"
gd() { ( cd "$RD" && "$BIN" . "$@" 2>/dev/null ); }
o="$( gd --defs=gnmDollarTool )$( gd --defs=gnmTrailTool )"
if printf '%s' "$o" | grep -q 'found="0"' && ! printf '%s' "$o" | grep -q 'text_hits='; then ok "C5 \$gnmDollarTool / gnmTrailTool\$ are other names: no text rows for gnmDollarTool or gnmTrailTool"
else no "C5 $( printf '%s' "$o" | tr '\n' ' ' | head -c 400 )"; fi
o="$( gd --defs=gnmDollarPlain )"
if printf '%s' "$o" | grep -q 'text_hits="1"' && printf '%s' "$o" | grep -q 'next="--grep=gnmDollarPlain"'; then ok "C5 control: a plain whole word still counts, its next= bare"
else no "C5 control $( printf '%s' "$o" | tr '\n' ' ' | head -c 400 )"; fi
o="$( gd --defs='$gnmOnlyText' )"
if printf '%s' "$o" | grep -q 'text_hits="1"' && printf '%s' "$o" | grep -qF "next=\"--grep='\$gnmOnlyText'\""; then ok "C6 a \$ name's text next= is shell-quoted: --grep='\$gnmOnlyText'"
else no "C6 $( printf '%s' "$o" | tr '\n' ' ' | head -c 400 )"; fi
o="$( gd --json --defs='$gnmOnlyText' )"
if printf '%s' "$o" | grep -qF "\"next\":\"--grep='\$gnmOnlyText'\""; then ok "C6 the JSON twin quotes it too"
else no "C6 json $( printf '%s' "$o" | head -c 400 )"; fi

[ "$pass" -ge 34 ] || no "premise: $pass arms passed, 34 expected"
[ "$fail" -eq 0 ] && echo "grepnearmisscheck: ALL PASS ($pass arms)" || echo "grepnearmisscheck: FAILURES"
exit "$fail"
