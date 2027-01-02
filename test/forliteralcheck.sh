#!/usr/bin/env bash
# forliteralcheck.sh — THE LITERAL ANCHOR of a --for answer whose task names a literal (lane MF1-LIT; src/forliteral.h).
#
# THE CONTRACT THIS PINS (arms tagged [P] are RED on the pre-change binary 251ac97c; [G] arms are twins and near-miss negatives
# that hold on both binaries and must keep holding — PROCESS rule 4, no gate erosion):
#
#   TRIGGER  CLI --for (XML, default regime, one root) whose task carries a "double-quoted message" (two words or more) or a
#            CONST_SHAPED word (APPTOOL_RENDER_MODE, PYTHONASYNCIODEBUG).
#   WHAT     a legend comment + <lit s= shape= hits= src= shown= comment= test= doc= next="--grep=S" bytes=> just before </ctx>:
#            <ls p= l= k=string|code|? in= ink=> source sites (sites in a function first), <b> owner bodies, <x> excerpts.
#   NOT      a comment, a docstring, a test path or a doc file is never an <ls> row (counted only); no literal, no hit,
#            --json and --token-budget carry none (byte-identical to RIPWIRE_NO_LITERAL_ANCHOR=1).
#
# Arms:
#   L1 [P] --for=APPTOOL_RENDER_MODE: shape="const"; config.py k="string" in="read_mode", runner.py in="debug_mode" and the
#          a_table.py rows (src="3", several sites listed, never one picked); the read_mode body is printed whole
#   L1b [P] the first row is the site inside a function (config.py), not a_table.py, which the scan's path order puts first
#   L1c [P] the a_table.py string site (outside any function) carries lines="3-5" and the entry after it
#   L2 [P] the counts: comment="2" (a # comment and a docstring), test="1", doc="1"; none of those files' lines is an <ls> row
#   L3 [P] a quoted message ("dependency cycle detected" error): shape="quoted", the check_cycle row; the ranked answer already
#          prints check_cycle's body, so the row says body="above" and the body appears exactly once
#   L4 [P] a body over the cap (big_dispatch): an <x> excerpt holding the site line, of= the body's lines, next="--expand=…big_dispatch"
#   L2b [P] a triple-quoted string is a docstring only as the FIRST statement of a module / class / def body (Python): a `"""`
#          opening a call-argument line (raise ValueError(\n """msg""")), a bare string in an `if` body and a Kotlin raw
#          string and a GDScript triple-quoted string at the top of the file are string SITES (rows), the four real docstrings stay
#          counted (comment="4")
#   L4b [P] two far-apart sites in one over-ten-line body: ONE window per site, joined by an ellipsis, never the span between
#   L4c [P] a ten-line body is printed whole (<b>); an eleven-line body is an excerpt [site-1, site+5] plus its signature line
#   L4d [G] a ten-line body over 3000 bytes is still an excerpt (the byte cap on a short body), the long line left out
#   L10 [G] caps: ten one-site readers: shown="8" capped="1", exactly three <b>/<x> bodies
#   L11 [P] the compact legend (the default) is a short form; --legend=full keeps the long text; the payload is the same
#   L5 [G] no literal: a lower-case word, a ONE-word quoted value ("full", and "detected", which a source string holds), a
#          backticked span, a 4-byte CONST (ABC_D): no <lit
#   L6 [G] a CONST_SHAPED literal with no hit: no <lit (never a "the literal is unused" claim)
#   L6b [P] a literal met only in a test path and a README (APPTOOL_TEST_ONLY): no <lit (counts alone anchor nothing)
#   L7 [G] prefix identity: the answer minus the legend comment and <lit>…</lit> equals RIPWIRE_NO_LITERAL_ANCHOR=1 byte for byte
#   L8 [G] --json, --token-budget=3000, --format=candidates and a two-root call (--format=columnar is refused with --for): no <lit, byte-identical to
#          RIPWIRE_NO_LITERAL_ANCHOR=1
#   L9 [G] bytes= is the element's own size (open tag to </lit>)
#   X1 [G] determinism  X2 [G] xmllint well-formed  X3 [G] no "--" inside the lit legend comment
#   N2 [train 42b T-5] `x = x + 1  # note:` is no def header: the bare string after it is a row, not a docstring (twin: the same without the comment)
#   M6 (READER-CALLERS MSG-VERBATIM): a cue-less task of 4+ words whose whole text is a string site verbatim is a message; M5 keeps a near miss one letter short
#   K1-K10, M1-M5 (lane LITERAL-ANCHOR; RED on base 4e8bfde7 where [P], fixture built at runtime): a dotted key (3+ segments, or 2 with a setting/option/key/command/flag word) or
#          an unquoted/backticked/single-quoted 3+ word message with an error/notification/message word, read from the --for text: whole-key rows, longer= counts, frag=1, near misses
#   T28-T37 (fix round 2; RED on 5bbee3cb where [P]): tbl= is an allowlist of proven openers per language; a closer ends the opener walk; read= and <lit_capped> say the rank cap; table rows first
#   T38, T38b (fix round 3): a call in a list a function builds, and an enum struct variant, are no table rows (they killed two surviving mutants)
#   T39-T42 (fix round 4; RED on d23529d9 where [P]): `= (` is data only in Python; a declaration names something before `{`; a TS/JS function's object literal is no table; an unread anchor is one scan
#   T22f (fix round 3, C4): two elements past 39,200 B; the third anchor is counted, never printed (killed the byte-cap mutant)
#   T23-T27, T24g-h (fix round; RED on e2df59ee where [P]): natural wording near `add a new argument to run_it` prints no block, a statement in a function body carries no tbl=, the capped note is true, no silent anchor
#   T1-T22 (lane TABLE-CONST V2; RED on base b8c31789 where [P], fixture built at runtime): shape="table", the last try: a registration, table, compile-time or
#          add-a-new word, or default/handler when a table row exists, reaches the sites of the identifier the task names; near misses keep the answer byte-identical
#   N1 [train 42b T-3] an <x> excerpt line over 200 bytes is cut on a UTF-8 boundary with cut="1" (a 48.9 KB minified body); twin: none
#   D1-D8 (lane LIT-SITE-DECOY; RED on base 6bae81c6 where [P], fixture built at runtime): sites ordered by nearness to the answer (its rows and bodies,
#          the literal's source definitions: file, directory, one call); capped blocks cut the far sites and far tables (lit_cut=, legend, next=);
#          an uncapped block is only reordered (D5b; D4c: a minified copy listed last, not cut); an authored static/ file is a row (D4); twins: a
#          static-only literal, an uncapped block's rows, an unanchored single-table block, a cut that moved no row (D8: no lit_cut)
#   D9-D14 (fix round 1; RED on 8c7cf2011 where [P]): a Dir-near map cuts no table (D9); the home table counts table rows, then a #define list
#          (D10, D7 with the home file sorting last); a far registration keeps its reserve slot (D11); one-call nearness kept, its twin cut (D12);
#          the answer's reader rows anchor nothing when they are most of it (D13); a hub (fan-in > 16) lends no one-call nearness (D14)
#   T8/T8b (forliteral-3 G-STORED-B): a task with no cue word lists strong rows only (a top-level macro row prints, #define X-macro rows do not)
#   E1-E10 (forliteral-3 EXCERPT-ARM; RED on 2562d9931 where [P]): an <x> window that leaves out the head of the match arm or case holding its site
#          starts there (Rust tuple-pattern arm through an else, Go case through an if, Python elif, C++ brace-less case, two sites in one arm);
#          twins keep the old window: an arm 13 lines up (cap), an if above the window, a JS arrow callback; determinism, prefix, xmllint
#   B1-B3 (forliteral-3 BODY-ABOVE-CHECK): body="above" only beside a whole <b>: a hop row with a fold skip (rw-02 P1) and a truncated <b> are not;
#          twin: a whole <b> still is
#   F1-F13 (forliteral-3 FLAG-SHAPE-LIT; RED on 2562d9931 where [P]): a `--flag` the task names anchors on the quoted name at the call that
#          registers it, def= the default argument (Go pflag plain and ...P shorthand, argparse default=, click, TCLAP), and when def= names a
#          field, ld rows = its constant writes, defaults first; near misses (docs only, no site, Rust clap field, no flag word) print no flag lit
#
#   F14-F28, E11-E12 (forliteral-3 fix round 1, rv-forliteral-3; RED on 57b487740 where [P]): def= reads only a flag API's own default slot (an alias
#          after the name, a nushell `.named`, an exec.Command argument are no default; the registration row, not the invocation ranked before it, carries
#          def=); a name with no inner hyphen is a site only dashed or as a flag call's argument (a dict value, `__all__`, an error message are not);
#          ld rows are the writes of the field's owner type (a same-named field of another struct is not), a package var and an anonymous struct stay;
#          a JS object key `default: {` is no arm, a switch's `default:` stays; the flag legend carries the try=N sentence only beside a try=
#
# Usage:  bash test/forliteralcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/forliteralcheck.sh
# BIN is $1, else RIPWIRE_BIN, else build/ripwire; the first output line names the binary used. Exits non-zero on any failure.

set -u
# θ5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer (or pins its bytes/rows); the default's
# core legend is pinned by test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_NO_LITERAL_ANCHOR
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP (θ11 question-sites block on by default): L7 reads the answer outside <lit> against its RIPWIRE_NO_LITERAL_ANCHOR=1 twin, and <lit> is read as the last element before the trailing legend; the question-sites block is pinned by test/forqsitescheck.sh
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "forliteralcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { no "binary not executable: $BIN"; exit 1; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home" TMPDIR="$TMP/"; mkdir -p "$HOME"
FIX="$ROOT/test/forliteralfix"
run(){ ( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache "$@" </dev/null 2>/dev/null ); }
off(){ ( cd "$FIX" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$FIX" --no-cache "$@" </dev/null 2>/dev/null ); }
lit(){ python3 -I -c 'import sys;s=sys.stdin.read();i=s.find("<lit ");print(s[i:s.find("</lit>",i)+6] if i>=0 else "")'; }
has(){ grep -qF -- "$2" <<<"$1"; }

# ── L1 ──
A="$( run --for=APPTOOL_RENDER_MODE )"; rc=$?
L="$( lit <<<"$A" )"
if [ "$rc" -eq 0 ] && [ -n "$L" ] && has "$L" 's="APPTOOL_RENDER_MODE" shape="const"' && has "$L" 'src="3"' \
   && has "$L" '<ls p="app/config.py" l="5" k="string" in="read_mode" ink="fn"' && has "$L" 'in="debug_mode"' \
   && has "$L" '<b t="fn" l="4" p="app/config.py" n="read_mode">'; then
    ok "L1 const literal: every source site listed (src=3), read_mode body printed"
else no "L1 const literal block wrong (rc=$rc): ${L:0:600}"; fi
# ── L1b / L1c ──
first="$( grep -o '<ls p="[^"]*" l="[0-9]*"' <<<"$L" | head -1 )"
if [ "$first" = '<ls p="app/config.py" l="5"' ]; then ok "L1b a site inside a function is the first row (a_table.py sorts earlier by path)"
else no "L1b first row is not the function site: $first"; fi
if has "$L" '<ls p="app/a_table.py" l="3" k="string" in="MODES" ink="var" lines="3-5">' && has "$L" '"OTHER": "flag",'; then
    ok "L1c a string site outside any function carries the lines after it (lines=3-5)"
else no "L1c table row context wrong: ${L:0:600}"; fi
# ── L2 ──
if has "$L" 'comment="2"' && has "$L" 'test="1"' && has "$L" 'doc="1"' && ! has "$L" '<ls p="tests/' && ! has "$L" '<ls p="README.md"' \
   && ! has "$L" 'in="helper"' && ! has "$L" 'l="7" k='; then
    ok "L2 comment/docstring/test/doc sites counted (2/1/1), never an <ls> row"
else no "L2 counts or rows wrong: ${L:0:600}"; fi
# ── L2c/L2d ──
LOC="$TMP/locations"
mkdir -p "$LOC/docs" "$LOC/tests"
git -C "$LOC" init -q
cat > "$LOC/opts.c" <<'C'
const char *option = "escape-time";
// "escape-time" is set in milliseconds.
int tty_next(const char *s) { return s[0] == "escape-time"[0]; }
C
LocationDoc="$LOC/docs/manual & keys.md"
printf 'escape-time defaults to 500.\n\nSet escape-time before connecting.\nescape-time is in milliseconds.\nSee escape-time below.\n' > "$LocationDoc"
printf 'option = "escape-time"\n' > "$LOC/tests/test_opts.py"
loc_run(){ "$BIN" "$LOC" --no-cache '--for=escape-time option read and defined' "$@" </dev/null; }
location_rows='<lo p="opts.c" l="2"/><lo p="tests/test_opts.py" l="1"/><lo p="docs/manual &amp; keys.md" l="1"/><lo p="docs/manual &amp; keys.md" l="3"/><lo p="docs/manual &amp; keys.md" l="4"/><lo p="docs/manual &amp; keys.md" l="5"/>'
for loc_legend in compact full; do
    LA="$( loc_run "--legend=$loc_legend" )" || no "L2c $loc_legend: command failed"
    LB="$( lit <<<"$LA" )"
    ln="$( grep -o '<lo ' <<<"$LB" | wc -l | tr -d ' ' )"
    lb="$( printf '%s' "$LB" | wc -c | tr -d ' ' )"
    if has "$LB" 's="escape-time" shape="flag"' && has "$LB" 'comment="1" test="1" doc="4"' && [ "$ln" = 6 ] \
       && has "$LB" "$location_rows" && has "$LB" "bytes=\"$lb\"" && has "$LA" 'lo: counted comment, test and doc hit'; then
        ok "L2c [P] $loc_legend: six other hits have ordered escaped locations, counted in lit bytes"
    else no "L2c $loc_legend: wrong locations (lo=$ln): ${LB:0:850}"; fi
done
LA_off="$( RIPWIRE_NO_LITERAL_ANCHOR=1 loc_run --legend=full )" || no 'L2c no-anchor control: command failed'
loc_est="$( grep -o ' est_tokens="[0-9][0-9]*"' <<<"$LA" | head -1 )"
if [ -n "$loc_est" ] && has "$LA_off" "$loc_est" && ! has "$LA_off" '<lit '; then
    ok 'L2c literal locations are outside est_tokens'
else no 'L2c literal locations changed est_tokens'; fi
printf 'escape-time also works in config files.\n' >> "$LocationDoc"
LA="$( loc_run --legend=compact )" || no 'L2d over-cap control: command failed'
LB="$( lit <<<"$LA" )"
if has "$LB" 's="escape-time" shape="flag"' && has "$LB" 'comment="1" test="1" doc="5"' && has "$LB" 'next="--grep=escape-time"' \
   && has "$LB" '<ls ' && ! has "$LB" '<lo ' && ! has "$LA" 'lo: counted comment, test and doc hit'; then
    ok 'L2d [G] seven other hits keep the counts, source rows and grep pointer'
else no "L2d wrong over-cap behavior: ${LB:0:700}"; fi
printf 'const char *option = "escape-time";\n' > "$LOC/opts.c"
: > "$LOC/tests/test_opts.py"
printf 'Adjust escape-time here.\nAnother escape-time example.\n' >> "$LocationDoc"
LA="$( loc_run --legend=compact )" || no 'L2e docs-only over-cap control: command failed'
LB="$( lit <<<"$LA" )"
if has "$LB" 's="escape-time" shape="flag"' && has "$LB" 'comment="0" test="0" doc="7"' && has "$LB" 'next="--grep=escape-time"' \
   && has "$LB" '<ls ' && ! has "$LB" '<lo ' && ! has "$LA" 'lo: counted comment, test and doc hit'; then
    ok 'L2e [G] seven doc hits alone keep the counts, source rows and grep pointer'
else no "L2e wrong docs-only over-cap behavior: ${LB:0:700}"; fi
# ── L3 ──
QA="$( run '--for="dependency cycle detected" error' )"; Q="$( lit <<<"$QA" )"
nb="$( grep -o 'n="check_cycle"><!\[CDATA\[' <<<"$QA" | wc -l | tr -d ' ' )"
if has "$Q" 's="dependency cycle detected" shape="quoted"' && has "$Q" 'in="check_cycle" ink="fn" body="above"' && [ "$nb" = "1" ]; then
    ok "L3 quoted message: check_cycle row; its body, already in the answer, is marked body=above and printed once"
else no "L3 quoted literal block wrong: ${Q:0:600}"; fi
# ── L4 ──
X="$( run --for=APPTOOL_BIG_FLAG | lit )"
if has "$X" '<x p="app/big.py" n="big_dispatch"' && has "$X" 'of="1-' && has "$X" 'next="--expand=app/big.py:1:big_dispatch"' \
   && has "$X" 'environ.get("APPTOOL_BIG_FLAG")' && ! has "$X" '<b t="fn" l="1" p="app/big.py"' && has "$X" 'l="1,63-69"'; then
    ok "L4 a body over ten lines is an excerpt: the signature line and site-1..site+5, next= the whole body"
else no "L4 excerpt wrong: ${X:0:600}"; fi
# ── L2b ──
QB="$( run '--for="bad things happened here" error' )"; B2="$( lit <<<"$QB" )"
if has "$B2" 's="bad things happened here" shape="quoted"' && has "$B2" 'comment="4"' \
   && has "$B2" '<ls p="app/errs.py" l="24" k="string" in="fail_hard" ink="fn"' \
   && has "$B2" '<ls p="app/errs.py" l="31" k="string" in="branch_str" ink="fn"' && has "$B2" '<ls p="app/Msg.kt" l="4"' && has "$B2" '<ls p="app/top.gd" l="1" k="string"' \
   && ! has "$B2" '<ls p="app/errs.py" l="1"' && ! has "$B2" '<ls p="app/errs.py" l="6"' && ! has "$B2" '<ls p="app/errs.py" l="9"' \
   && ! has "$B2" '<ls p="app/errs.py" l="17"'; then
    ok "L2b only a first-statement string of a module/class/def body is a docstring (4); a call argument, an if-body string, a Kotlin raw string and a GDScript file-top string are sites"
else no "L2b docstring position/language wrong: ${B2:0:900}"; fi
# ── L4b ──
F="$( run --for=APPTOOL_FAR_FLAG | lit )"
nl="$( python3 -I -c 'import sys,re;m=re.search(r"<x [^>]*><!\[CDATA\[(.*?)\]\]></x>",sys.argv[1],re.S);print(len(m.group(1).split(chr(10))) if m else -1)' "$F" )"
if has "$F" '<x p="app/far.py" n="far_apart" l="4-10,29-35" of="4-35"' && has "$F" 'next="--expand=app/far.py:4:far_apart"' \
   && ! has "$F" '<b t="fn" l="4" p="app/far.py"' && ! has "$F" 'filler line number 12' && has "$F" 'filler line number 3' \
   && has "$F" 'filler line number 24' && [ "$nl" = "15" ]; then
    ok "L4b two far-apart sites: one window each (4-10 and 29-35), 15 lines with the ellipsis line between, never the span between them"
else no "L4b far-apart excerpt wrong (lines=$nl): ${F:0:900}"; fi
# ── L4c ──
T10="$( run --for=APPTOOL_TEN_FLAG | lit )"; T11="$( run --for=APPTOOL_ELEVEN_FLAG | lit )"
if has "$T10" '<b t="fn" l="3" p="app/mid.py" n="ten_lines">' && ! has "$T10" '<x ' \
   && has "$T11" '<x p="app/mid.py" n="eleven_lines" l="15-21" of="15-25"' && ! has "$T11" '<b ' && ! has "$T11" 'eleven 6'; then
    ok "L4c a ten-line body is printed whole; an eleven-line body is an excerpt (15-21 of 15-25)"
else no "L4c ten/eleven-line boundary wrong: ${T10:0:400} || ${T11:0:600}"; fi
# ── L4d ──
LL="$( run --for=APPTOOL_LONG_FLAG | lit )"
if has "$LL" '<x p="app/longline.py" n="long_line" l="3,11-12" of="3-12"' && ! has "$LL" '<b ' && ! has "$LL" 'ZZZZZZZZ'; then
    ok "L4d a ten-line body over the 3000-byte cap is an excerpt (3,11-12 of 3-12), the 3.3 KB line left out"
else no "L4d byte cap on a short body wrong: ${LL:0:500}"; fi
# ── L10 ──
M="$( run --for=APPTOOL_MANY_FLAG | lit )"
nbx="$( grep -o '<[bx] ' <<<"$M" | wc -l | tr -d ' ' )"
nls="$( grep -o '<ls ' <<<"$M" | wc -l | tr -d ' ' )"
if has "$M" 'src="10" shown="8" capped="1"' && [ "$nls" = "8" ] && [ "$nbx" = "3" ]; then
    ok "L10 caps: ten readers show 8 rows (capped=1) and exactly 3 bodies"
else no "L10 caps wrong (ls=$nls bodies=$nbx): ${M:0:500}"; fi
# ── L5 / L6 ──
neg=0
for t in 'apptool_render_mode' '"full" mode' 'the `APPTOOL` switch' 'ABC_D toggle' 'NOPE_NOT_HERE_ANYWHERE' 'APPTOOL_TEST_ONLY' '"detected" banner'; do
    o="$( run "--for=$t" )"; nrc=$?
    # CR 5712563408 (forliteralcheck.sh:136): an absence arm reads a run whose success was checked
    if [ "$nrc" -ne 0 ] || [ -z "$o" ]; then neg=1; no "L5/L6 the task did not answer (rc=$nrc): $t"
    elif has "$o" '<lit '; then neg=1; no "L5/L6 a block rode on: $t"; fi
done
if [ "$neg" -eq 0 ]; then
    ok "L5/L6/L6b no block: lower-case word, one-word quotes, backticked word, short CONST, CONST with no hit, test/doc-only CONST"
fi
# ── L7 ──
for t in APPTOOL_RENDER_MODE '"dependency cycle detected" error' APPTOOL_BIG_FLAG; do
    # AF1 (2026-11-18): answer-first — <syms> is the last ROW block and only the trailing DOCUMENT legend (comments) may follow it
    # the K-WRONGSYM <syms> block reads the answer's own bytes (the <lit> block among them), so it differs with the literal block off: both sides drop it
    a="$( run "--for=$t" | python3 -I -c 'import sys,re;s=sys.stdin.read();s=re.sub(r"<!-- ripwire for lit:.*?-->(<lit .*?</lit>)","",s,flags=re.S);print(re.sub(r"<!-- (?:ripwire for )?syms:(?:(?!-->).)*-->(?:<syms .*?</syms>|<syms [^>]*/>)(?=<graph fmt=|(?:<!--(?:(?!-->).)*-->)*</ctx>)","",s,flags=re.S),end="")' )"
    b="$( off "--for=$t" | python3 -I -c 'import sys,re;s=sys.stdin.read();print(re.sub(r"<!-- (?:ripwire for )?syms:(?:(?!-->).)*-->(?:<syms .*?</syms>|<syms [^>]*/>)(?=<graph fmt=|(?:<!--(?:(?!-->).)*-->)*</ctx>)","",s,flags=re.S),end="")' )"
    if [ -n "$b" ] && [ "$a" = "$b" ]; then ok "L7 prefix identity vs RIPWIRE_NO_LITERAL_ANCHOR=1: $t"; else no "L7 answer outside the block changed: $t"; fi
done
# ── L8 ──
for f in --json --format=candidates; do
    a="$( run --for=APPTOOL_RENDER_MODE "$f" )"; b="$( off --for=APPTOOL_RENDER_MODE "$f" )"
    if [ -n "$a" ] && [ "$a" = "$b" ] && ! has "$a" '<lit '; then ok "L8 $f: no block, byte-identical"; else no "L8 $f carries a block or differs"; fi
done
# L8t TOKEN-BUDGET-MONOTONE (2026-11-14): --token-budget no longer switches the block off (it was in L8's list). The XML answer
# under a budget is the unbudgeted answer trimmed, so a budget that fits returns it byte for byte, the block included.
a="$( run --for=APPTOOL_RENDER_MODE --token-budget=100000 )" || no "L8t: the budgeted run exited $?"; b="$( run --for=APPTOOL_RENDER_MODE )" || no "L8t: the unbudgeted run exited $?"
if [ -n "$a" ] && [ "$a" = "$b" ] && has "$a" '<lit '; then ok "L8t --token-budget=100000: the unbudgeted answer byte for byte, block included"; else no "L8t --token-budget=100000 is not the unbudgeted answer (or it has no block)"; fi
co="$( run --for=APPTOOL_RENDER_MODE --format=columnar )"; crc=$?
if [ "$crc" -ne 0 ] && [ -z "$co" ]; then ok "L8 --format=columnar: the CLI refuses it with --for (the columnar guard in the block is defensive, unreachable)"
else no "L8 --format=columnar with --for no longer refused (rc=$crc): the lit block's columnar guard is now reachable and needs an arm"; fi
mkdir -p "$TMP/root2" && printf 'def second_root():\n    return 1\n' > "$TMP/root2/second.py"
a="$( cd "$FIX" || exit 1; "$BIN" "$FIX" "$TMP/root2" --no-cache --for=APPTOOL_RENDER_MODE </dev/null 2>/dev/null )"
b="$( cd "$FIX" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$FIX" "$TMP/root2" --no-cache --for=APPTOOL_RENDER_MODE </dev/null 2>/dev/null )"
if [ -n "$a" ] && [ "$a" = "$b" ] && ! has "$a" '<lit '; then ok "L8 two roots: no block, byte-identical"; else no "L8 a two-root call carries a block or differs"; fi
# ── L9 ──
if python3 -I -c 'import sys,re;s=sys.argv[1];m=re.search(r" bytes=\"(\d+)\"",s);sys.exit(0 if m and int(m.group(1))==len(s.encode()) else 1)' "$L"; then
    ok "L9 bytes= is the element's own size"
else no "L9 bytes= disagrees with the element"; fi
# ── L11 ──
# SIZE-1 (size-trim): a row clause rides iff its attribute does — iffHas TEXT ATTR LEGEND CLAUSE
iffHas(){ if has "$1" "$2"; then has "$3" "$4"; else ! has "$3" "$4"; fi; }
legendOf(){ python3 -I -c 'import sys,re;m=re.search(r"<!-- ripwire for lit:.*?-->",sys.stdin.read(),re.S);print(m.group(0) if m else "MISSING",end="")'; }
noLegend(){ python3 -I -c 'import sys,re;print(re.sub(r"<!-- ripwire for lit:.*?-->","",sys.stdin.read(),flags=re.S),end="")'; }
LC="$( run --for=APPTOOL_RENDER_MODE | legendOf )"; LF="$( run --for=APPTOOL_RENDER_MODE --legend=full | legendOf )"
PC="$( run --for=APPTOOL_RENDER_MODE | lit | noLegend )"; PF="$( run --for=APPTOOL_RENDER_MODE --legend=full | lit | noLegend )"
literalGrepHint='next= uses grep defaults (grep-in=any includes all tiers).'
if has "$LF" "$literalGrepHint"; then ok 'L11a the full literal legend explains how to include all grep tiers'
else no 'L11a full literal legend lacks the all-tier grep hint'; fi
LZ="$( run --for=APPTOOL_BIG_FLAG --legend=full --page-bytes=0 )"
if has "$( lit <<<"$LZ" )" 'comment="0" test="0" doc="0"' && has "$LZ" 'counts are floors; next= on lit lists every site. -->'; then
    ok 'L11b the full literal legend keeps its original bytes with zero other hits'
else no 'L11b the full literal legend changed with zero other hits'; fi
# train 42b T-4 (rv-mf1-lit-delta N3): the compact form names every attribute the element prints (hits= src= shown= capped= shape=
# bytes= next= and T-3's cut=) (SIZE-1: body=above|held only beside a body= row) and says of= is the body's line range, never "whole": the ceiling moved 340 -> 450 for those names only; CR harvest 42b: 450 -> 470 for body=held (the cap's disclosure)
if [ "${#LC}" -le 470 ] && [ "${#LC}" -ge 250 ] && [ "${#LF}" -ge 700 ] && has "$LF" 'docs, shell, config' && [ "$LC" != "MISSING" ] \
   && has "$LC" 'k=' && has "$LC" 'comment=' && has "$LC" 'floor=' && iffHas "$PC" ' body="' "$LC" 'body=above|held' && [ -n "$PC" ] && [ "$PC" = "$PF" ] \
   && has "$LC" 'hits=' && has "$LC" 'src=' && has "$LC" 'shown=' && has "$LC" 'capped=' && has "$LC" 'shape=' && has "$LC" 'bytes=' \
   && has "$LC" 'next=' && has "$LC" 'cut=' && has "$LF" 'cut=' && has "$LC" 'of= body lines' && ! has "$LC" 'of= whole'; then
    ok "L11 compact legend ${#LC} B (the default); --legend=full keeps ${#LF} B naming docs, shell, config; same payload"
else no "L11 legend sizes wrong: compact=${#LC} full=${#LF} samepayload=$([ "$PC" = "$PF" ] && echo y || echo n)"; fi
# ── N1 (train 42b T-3, rv-mf1-lit-delta N1): an <x> excerpt cuts each line at 200 bytes (a minified one-line body printed 48.9 KB) ──
MIN="$TMP/min"; mkdir -p "$MIN/web"
python3 -I -c 'import sys;b="".join("var v%d=a+%d;"%(i,i) for i in range(3000));open(sys.argv[1],"w").write("function minFail(a){"+b+"throw new Error(\"bad things happened here minified\")}\n")' "$MIN/web/m.js"
printf 'export function ok(){ return 1 }\n' >"$MIN/web/ok.js"
# S2 SUBJECT-ROUTE: by default a quoted text with no symbol is ROUTED to --grep (subjectroutecheck L); N1/N2 read the --for page's <lit>
# block, which S2's switch keeps: --qsubject=report
MO="$( cd "$MIN" && "$BIN" "$MIN" --no-cache '--for=where is the "bad things happened here" error raised' --qsubject=report </dev/null 2>/dev/null )"   # status: the <x> excerpt is the verdict; a refusal leaves none (MISSING) and N1 FAILs
MX="$( python3 -I -c 'import sys,re;m=re.search(r"<x [^>]*>.*?</x>",sys.stdin.read(),re.S);print(m.group(0) if m else "MISSING",end="")' <<<"$MO" )"
if [ "$MX" != "MISSING" ] && [ "${#MX}" -le 3000 ] && has "$MX" 'cut="1"' && has "$MX" 'l="1"' && has "$MX" 'function minFail(a)'; then
    ok "N1 a minified body's excerpt is cut per line (${#MX} B), cut=\"1\" disclosed, the site line kept"
else no "N1 excerpt not capped: ${#MX} B, cut=$(has "$MX" 'cut="1"' && echo y || echo n)"; fi
SX="$( run --for=APPTOOL_RENDER_MODE | lit )"
if ! has "$SX" 'cut="1"'; then ok "N1 twin: short lines are never marked cut"; else no "N1 twin: a short-line answer says cut=\"1\""; fi
# ── N2 (train 42b, rv-mf1-lit-delta N2): a trailing comment ending in a colon is no def header, so the next bare string is no docstring ──
DOC="$TMP/doc"; mkdir -p "$DOC/app"
printf 'def colon_comment(x):\n    x = x + 1\n    """bad things happened here in a bare mid-body string"""\n    return x\n\n\ndef colon_comment2(x):\n    x = x + 1  # note:\n    """bad things happened here in a bare mid-body string two"""\n    return x\n' >"$DOC/app/d.py"
DO="$( cd "$DOC" && "$BIN" "$DOC" --no-cache '--for=where is the "bad things happened here" string' --qsubject=report </dev/null 2>/dev/null | lit )"   # status: both <ls> rows are the verdict; a refusal leaves neither and N2 FAILs
if has "$DO" '<ls p="app/d.py" l="9"' && has "$DO" '<ls p="app/d.py" l="3"'; then ok "N2 a mid-body string after a '# note:' comment is a row (l=9), like its twin (l=3)"
else no "N2 the comment-colon string is not a row: $(grep -o '<ls p="app/d.py" l="[0-9]*"' <<<"$DO" | tr '\n' ' ')"; fi
# ── R1 (CR 4423843223): the matched line, the context lines and an <x> excerpt are raw source text: a credential in them is redacted ──
RD="$TMP/red"; mkdir -p "$RD/app"
# The two secret-shaped values are joined at runtime: the tracked file must not itself hold a credential-shaped literal (ripwirepubliccheck arm 4).
RAWS_AWS="AKIA""IOSFODNN7EXAMPLE"; RAWS_GH="ghp""_abcdefghijklmnopqrstuvwxyz0123456789"
python3 -I -c 'import sys
d,aws,gh=sys.argv[1:4]
body=["def big(x):"]+["    filler%d = %d"%(i,i) for i in range(30)]
body.insert(15,"    key = \""+aws+"\"; mode = os.environ.get(\"APPTOOL_SECRET_FLAG\")")
open(d+"/app/big.py","w").write("\n".join(body)+"\n")
open(d+"/app/tbl.py","w").write("X = 1\nTABLE = {\n  \"APPTOOL_SECRET_FLAG\": \""+gh+"\",\n  \"k\": \""+aws+"\",\n}\n")' "$RD" "$RAWS_AWS" "$RAWS_GH"
RO="$( cd "$RD" && "$BIN" "$RD" --no-cache --for=APPTOOL_SECRET_FLAG </dev/null 2>/dev/null | lit )"
RN="$( cd "$RD" && "$BIN" "$RD" --no-cache --no-redact --for=APPTOOL_SECRET_FLAG </dev/null 2>/dev/null | lit )"
if [ -n "$RO" ] && has "$RO" '<x p="app/big.py"' && has "$RO" 'lines="3-5"' && ! has "$RO" "$RAWS_AWS" && ! has "$RO" "${RAWS_GH:0:15}" \
   && has "$RO" '[REDACTED:aws-key]' && has "$RO" '[REDACTED:github-token]' && has "$RN" "$RAWS_AWS" && has "$RN" "${RAWS_GH:0:15}"; then
    ok "R1 a secret on the matched line, in the lines after a table entry and in an <x> window is redacted; --no-redact keeps it verbatim (twin)"
else no "R1 redaction wrong: ${RO:0:900}"; fi
# ── H1 (CR 5712563408, forliteral.h:619): an owner whose body the 3-body cap held back says body="held" on its rows ──
nheld="$( grep -o 'body="held"' <<<"$M" | wc -l | tr -d ' ' )"; nabove="$( grep -o 'body="above"' <<<"$M" | wc -l | tr -d ' ' )"
if [ "$nheld" = "5" ] && [ "$nabove" = "0" ] && [ "$nbx" = "3" ]; then ok "H1 ten readers: 3 bodies printed, the 5 other shown rows say body=\"held\""
else no "H1 held markers wrong: held=$nheld above=$nabove bodies=$nbx"; fi
TWH="$( run --for=APPTOOL_RENDER_MODE | lit )"
if ! has "$TWH" 'body="held"'; then ok "H1 twin: an answer inside the cap carries no held marker"; else no "H1 twin: held marker with bodies under the cap"; fi
# ── F1 (CR 5712563408, forliteral.h:500): 70 source files hold the literal, 64 are classified: the rest are k=? and comment= is a floor ──
FL="$TMP/floor"; mkdir -p "$FL/app"
python3 -I -c 'import sys
d=sys.argv[1]
for i in range(70):
    open("%s/app/m%02d.py"%(d,i),"w").write("# APPTOOL_FLOOR_FLAG is described here\ndef f%d():\n    return \"APPTOOL_FLOOR_FLAG\"\n"%i)' "$FL"
FO="$( cd "$FL" && "$BIN" "$FL" --no-cache --for=APPTOOL_FLOOR_FLAG </dev/null 2>/dev/null | lit )"
if has "$FO" 'floor="1"'; then ok "F1 a literal in more than 64 source files: floor=\"1\" (comment= cannot see the unclassified ones)"
else no "F1 floor flag missing with unclassified sites: ${FO:0:400}"; fi
if ! has "$L" 'floor="1"'; then ok "F1 twin: a fully classified answer carries no floor"; else no "F1 twin: floor on a clean answer"; fi
# ── K / M (lane LITERAL-ANCHOR): a dotted key or an unquoted cued message read from the --for text; fixture built here at runtime ──
KF="$TMP/keys"; mkdir -p "$KF/app/test" "$KF/docs" "$KF/pkg"
python3 -I -c 'import sys
d=sys.argv[1]
mention="".join("  \"see #files.autoSave# in row %d\",\n"%i for i in range(12))
open(d+"/app/registry.ts","w").write("export const R = {\n  \"files.autoSave\": {\n    \"type\": \"string\",\n    \"default\": \"off\",\n  },\n  \"files.autoSaveDelay\": { \"type\": \"number\" },\n  \"files.autoSave.onWindowChange\": { \"type\": \"boolean\" },\n};\n")
open(d+"/app/aaa_mentions.ts","w").write("export const D = [\n"+mention+"];\n")
open(d+"/app/service.ts","w").write("export function readAuto(c: any) {\n  return c.getValue(\"files.autoSave\");\n}\nexport function other(c: any) {\n  return c.getValue(\"myfiles.autoSave\") + c.getValue(\"files.autoSaveDelay\");\n}\n")
open(d+"/app/cfg.py","w").write("def load(cfg):\n    return cfg.get(\"sql.stats.collection.enabled\")\n\ndef fail():\n    # Stale cache entry found\n    raise ValueError(\"Invalid user settings file\")\n\ndef chain(n):\n    raise ValueError(\"terminal {} must be the last filter in a chain\".format(n))\n\ndef nameit():\n    return \"Widget.render\" + \"config.settings.json\" + \"self.alpha.beta\" + \"why does retry fail\" + \"bad state\" + \"Widget.render.now\" + \"a.b.c\" + \"foo(x) bar baz\" + \"a.b.k\" + \"no outer cue message here\"\n\ndef codeonly(alpha, beta):\n    x = alpha if beta else 0\n    return x\n\ndef caller():\n    return \"foo.bar.baz\"\n")
open(d+"/app/cfg.go","w").write("package app\n\nfunc Reg() string {\n\treturn \"go.only.key\"\n}\n")
open(d+"/app/test/registry.test.ts","w").write("const a = \"only.test.key\";\nconst m = \"Only a test message here\";\n")
open(d+"/app/note.py","w").write("# only.comment.key is mentioned here\nX = 1\n")
open(d+"/docs/guide.md","w").write("only.doc.key is documented\n")
many="".join("def r%d():\n    return \"many.sites.key\"\n\n"%i for i in range(11))
open(d+"/pkg/many.py","w").write(many)' "$KF"
krun(){ ( cd "$KF" || exit 1; "$BIN" "$KF" --no-cache "$@" </dev/null 2>/dev/null ); }
koff(){ ( cd "$KF" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$KF" --no-cache "$@" </dev/null 2>/dev/null ); }
K1="$( krun '--for=files.autoSave afterDelay setting flow' )"; KL="$( lit <<<"$K1" )"
if has "$KL" 's="files.autoSave" shape="dotted"' && has "$KL" '<ls p="app/registry.ts" l="2" k="string"' && has "$KL" 'lines="2-4"' \
   && has "$KL" '<ls p="app/service.ts" l="2" k="string" in="readAuto"' && has "$KL" 'in="readAuto" ink="fn" body="above"'; then
    ok "K1 [P] a two-segment key with a setting cue, bare in the --for text: the registration (lines after it) and the reader, whose body the answer already printed"
else no "K1 dotted key block wrong: ${KL:0:900}"; fi
# K2: rows are the WHOLE key; a longer name or a child key is counted, never a row; quoted whole-key sites rank above the mentions past the row cap
if has "$KL" 'longer="4"' && has "$KL" 'capped="1"' && ! has "$KL" 'autoSaveDelay":' && ! has "$KL" 'onWindowChange' && ! has "$KL" 'myfiles.autoSave'; then
    ok "K2 [P] files.autoSaveDelay, a child key and myfiles.autoSave are counted in longer=, never rows"
else no "K2 whole-key filter wrong: ${KL:0:900}"; fi
frs="$( grep -o '<ls p="[^"]*" l="[0-9]*"' <<<"$KL" | head -2 | tr '\n' ' ' )"
if [ "$frs" = '<ls p="app/service.ts" l="2" <ls p="app/registry.ts" l="2" ' ] && [ "$( grep -o '<ls ' <<<"$KL" | wc -l | tr -d ' ' )" = "8" ]; then
    ok "K2b [P] whole-key sites first (in-function, then the top-level registration), the row cap (8) cuts mentions and says so"
else no "K2b order wrong: $frs"; fi
K3="$( krun '--for=which code reads sql.stats.collection.enabled' | lit )"
if has "$K3" 's="sql.stats.collection.enabled" shape="dotted"' && has "$K3" 'in="load"'; then ok "K3 [P] three segments need no cue"; else no "K3 three-segment key: ${K3:0:500}"; fi
K3G="$( krun '--for=go.only.key' | lit )"
if has "$K3G" 'p="app/cfg.go"' && has "$K3G" 'in="Reg"'; then ok "K3b [P] the same in a Go file of the polyglot fixture"; else no "K3b: ${K3G:0:500}"; fi
K4="$( krun '--for=Widget.render option' | lit )"
if has "$K4" 's="Widget.render" shape="dotted"'; then ok "K4 [P] Class.method WITH a cue is a key"; else no "K4 cued Class.method: ${K4:0:300}"; fi
for near in 'files.autoSave flow' 'files.autoSave' 'Widget.render flow' 'config.settings.json option' 'app/service.ts setting' 'service.ts setting' \
            'self.alpha.beta flow' 'foo.bar.baz() flow' 'only.test.key' 'only.test.key setting' 'files.autoSave keyboard flow' 'files.autoSave hotkeys flow' 'Widget.render.now flow' 'a.b.c' 'a.b.k' 'only.comment.key' 'only.doc.key' 'absent.dotted.key' '1.2.3 setting'; do
    N="$( krun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( koff "--for=$near" )" ]; then ok "K5 [G] near miss, no <lit and byte-identical: $near"
    else no "K5 near miss fired: $near: $( lit <<<"$N" | cut -c1-300 )"; fi
done
K6="$( krun '--for=files.autoSave setting' )"; K6O="$( koff '--for=files.autoSave setting' )"
K6S="$( python3 -I -c 'import sys,re;s=sys.stdin.read();s=re.sub(r"<!-- ripwire for lit:.*?-->","",s,flags=re.S);print(re.sub(r"<lit .*?</lit>","",s,flags=re.S),end="")' <<<"$K6" )"
if [ "$K6S" = "$K6O" ] && has "$K6" '<lit '; then ok "K6 [P] prefix identity: minus legend and block, the answer equals RIPWIRE_NO_LITERAL_ANCHOR=1"; else no "K6 the ordinary answer moved"; fi
if has "$K6" 'shape=dotted' && has "$K6" 'longer=' && has "$( krun '--for=sql.stats.collection.enabled' --legend=full )" 'shape=dotted'; then
    ok "K7 [P] the key legend clause rides with a dotted fire, compact and full"; else no "K7 legend clause missing"; fi
KT="$( run --for=APPTOOL_RENDER_MODE )"
if ! has "$KT" 'shape=dotted'; then ok "K7b [G] a const fire carries no key clause (its bytes do not move)"; else no "K7b clause on a const fire"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$K1" | xmllint --noout - 2>/dev/null; then ok "K8 [P] xmllint well-formed"; else no "K8 not well-formed"; fi
else ok "K8 SKIP: xmllint not installed"; fi
K9="$( krun '--for=many.sites.key' | lit )"
if has "$K9" 'src="11" shown="8" capped="1"' && has "$K9" 'next="--grep=many.sites.key"'; then ok "K9 [P] the row guard discloses the cut with next="; else no "K9 cap: ${K9:0:300}"; fi
for j in --json; do
    if [ "$( krun '--for=files.autoSave setting' "$j" )" = "$( koff '--for=files.autoSave setting' "$j" )" ]; then ok "K10 [G] $j carries no block"; else no "K10 $j moved"; fi
done
# K10t TOKEN-BUDGET-MONOTONE: a budget that fits returns the unbudgeted answer byte for byte (it was "--token-budget carries no block")
k10a="$( krun '--for=files.autoSave setting' --token-budget=100000 )" || no "K10t: the budgeted run exited $?"
k10b="$( krun '--for=files.autoSave setting' )" || no "K10t: the unbudgeted run exited $?"
if [ -n "$k10a" ] && [ "$k10a" = "$k10b" ]; then ok "K10t --token-budget=100000 is the unbudgeted answer"; else no "K10t --token-budget=100000 moved the answer"; fi
# messages: the stored --for subject is unquoted, so the text around the cue word IS the message
M1="$( krun '--for=Invalid user settings file notification' | lit )"
if has "$M1" 's="Invalid user settings file" shape="message"' && has "$M1" 'k="string" in="fail"' && ! has "$M1" 'frag='; then ok "M1 [P] an unquoted message with a trailing cue"; else no "M1: ${M1:0:500}"; fi
M2="$( krun '--for=error Invalid user settings file' | lit )"; M2b="$( krun '--for=Invalid user settings file error message' | lit )"
if has "$M2" 's="Invalid user settings file"' && has "$M2b" 's="Invalid user settings file"'; then ok "M2 [P] a leading cue; a two-word trailing cue"; else no "M2: ${M2:0:300} / ${M2b:0:300}"; fi
M3="$( krun '--for=the `Invalid user settings file` error' | lit )"; M3b="$( krun "--for=it shows the 'Invalid user settings file' message" | lit )"
if has "$M3" 'shape="message"' && has "$M3b" 'shape="message"'; then ok "M3 [P] a backticked or single-quoted span with a cue outside it"; else no "M3: ${M3:0:300} / ${M3b:0:300}"; fi
M4="$( krun '--for=terminal foo must be the last filter in a chain error' | lit )"
if has "$M4" 's="must be the last filter in a chain" shape="message"' && has "$M4" 'frag="1"' && has "$M4" 'in="chain"'; then ok "M4 [P] no whole hit: the longest end-anchored fragment, frag=1 says so"; else no "M4: ${M4:0:500}"; fi
for near in 'Invalid user settings fil' 'bad state error' 'Stale cache entry found error' 'Only a test message here error' 'why does retry fail error' '`no outer cue message here`' 'the `no outer cue message here` text' 'Zzq yyx wwv uut error' 'alpha if beta error' 'foo(x) bar baz error' 'Invalid user settings file errorHandler' 'Invalid user settings file terror'; do
    N="$( krun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( koff "--for=$near" )" ]; then ok "M5 [G] near miss, no <lit and byte-identical: $near"
    else no "M5 near miss fired: $near: $( lit <<<"$N" | cut -c1-300 )"; fi
done
# MSG-VERBATIM (forreadercallerscheck owns the trigger): a cue-less task that IS a source string verbatim is a message; one letter short is not (M5)
M6="$( krun '--for=Invalid user settings file' | lit )"
if has "$M6" 's="Invalid user settings file" shape="message"' && ! has "$M6" 'frag='; then ok "M6 [P] a cue-less 4-word task that is a string site verbatim: shape=message"; else no "M6: ${M6:0:300}"; fi
# ── Q (lane LITERAL-ANCHOR fix round 1; [P] arms are RED on a4ac4941): the review's C1-C5 and the mid-sentence cue; fixture built at runtime ──
QF="$TMP/qfix"; mkdir -p "$QF/app" "$QF/pkg"
python3 -I -c 'import sys
d=sys.argv[1]
for i in range(9):
    open(d+"/app/r%d.ts"%i,"w").write("export function rd%d(c: any) {\n  return c.getValue(\x27svc.retry.limit\x27);\n}\n"%i)
for i in range(3):
    open(d+"/app/a_top%d.ts"%i,"w").write("export const T%d = [\x27svc.retry.limit\x27, %d];\n"%(i,i))
open(d+"/app/reg.ts","w").write("export const R = {\n  \x27svc.retry.limit\x27: { type: \x27number\x27 },\n};\n")
open(d+"/app/long.ts","w").write("export function lng(c: any) {\n  const pad = \""+"x"*230+"\"; return c.getValue(\x27svc.long.line\x27);\n}\n")
open(d+"/app/dev.ts","w").write("export const D = {\n  \x27svc.dev.mode\x27: { type: \x27boolean\x27 },\n};\nexport function dm(c: any) {\n  return c.getValue(\x27svc.dev.mode\x27);\n}\n")
open(d+"/app/field.py","w").write("def is_set(self):\n    return \"the value of this field isn\x27t null\"\n")
open(d+"/app/forms.py","w").write("def clean(self):\n    raise ValueError(\"This field is required.\")\n")
open(d+"/app/net.py","w").write("def pool():\n    return \"cannot connect to servers pool\"\n")
open(d+"/app/tx_a.go","w").write("package app\n\nfunc closedMsg() string {\n\treturn \"the transaction is closed\"\n}\n")
open(d+"/app/tx_b.go","w").write("package app\n\nfunc abortedMsg() string {\n\treturn \"transaction is aborted\"\n}\n")
open(d+"/app/fw.py","w").write("def plan():\n    return \"the value of the plan\"\n")
names=[".terraform.lock.hcl","terraform.tfstate","terraform.tfvars","BUILD.bazel","insiders.vscode.dev","vscode.dev","application.properties",".env.local","CHANGES.rst","api.acme.dev","views.jbuilder"]
open(d+"/app/names.py","w").write("def names():\n    return [" + ", ".join("\""+n+"\"" for n in names)+"]\n")
open(d+"/app/views.jbuilder","w").write("json.x = 1\n")
open(d+"/app/lit.py","w").write("def pick(left, right, other):\n    value = left if right else other\n    return value\n\ndef msg():\n    return \"left if right else other\"\n")
open(d+"/app/cmds.ts","w").write("export function reg(r: any) {\n  r.register(\x27workbench.action.files.save\x27, 1);\n}\n")
open(d+"/app/zed.ts","w").write("export const Z = {\n  \x27zed.autoSave\x27: { type: \x27string\x27 },\n  \x27files.autoSave\x27: { type: \x27string\x27 },\n};\nexport function rz(c: any) {\n  return c.getValue(\x27zed.autoSave\x27) + c.getValue(\x27files.autoSave\x27);\n}\n")
open(d+"/app/widget.py","w").write("def boot():\n    raise RuntimeError(\"the widget failed to start\")\n")
open(d+"/app/us_a.py","w").write("def ua():\n    return \"the user settings are stale\"\n")
open(d+"/app/us_b.py","w").write("def ub():\n    return \"user settings file missing\"\n")
open(d+"/app/nu.py","w").write("def nf():\n    return \"Command not found\"\n")' "$QF"
qrun(){ ( cd "$QF" || exit 1; "$BIN" "$QF" --no-cache "$@" </dev/null 2>/dev/null ); }
qoff(){ ( cd "$QF" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$QF" --no-cache "$@" </dev/null 2>/dev/null ); }
rowsOf(){ python3 -I -c 'import sys,re;print("\n".join(m.group(0) for m in re.finditer(r"<ls [^>]*>.*?</ls>",sys.stdin.read(),re.S)))'; }
# C1: nine in-function readers and one top-level quoted registration: the registration survives the 8-row cap
Q1="$( qrun '--for=svc.retry.limit setting' | lit )"
if has "$Q1" 's="svc.retry.limit" shape="dotted"' && has "$Q1" '<ls p="app/reg.ts" l="2" k="string"' && has "$Q1" 'shown="8"' && has "$Q1" 'capped="1"' \
   && [ "$( grep -o '<ls ' <<<"$Q1" | wc -l | tr -d ' ' )" = "8" ]; then
    ok "Q1 [P] 9 readers, 3 top-level quoted mentions that sort first and 1 property-key registration: the registration keeps a row slot (8 rows, capped=1 still disclosed)"
else no "Q1 registration cut by the readers: $( grep -o '<ls p="[^"]*" l="[0-9]*"' <<<"$Q1" | tr '\n' ' ' )"; fi
# C1: a row whose key sits past byte 200 is cut around the key
Q2="$( qrun '--for=svc.long.line setting' | lit | rowsOf )"
if [ -n "$Q2" ] && [ "$( grep -c 'svc.long.line' <<<"$Q2" )" = "$( grep -c '<ls ' <<<"$Q2" )" ]; then ok "Q2 [P] a row whose key sits past byte 200 shows the key (window around it)"
else no "Q2 key hidden by the 200-byte cut: ${Q2:0:500}"; fi
# the same registration-slot guard does not move a key the old order already served: the K2b order stands (checked above)
# C2: a fragment is bounded by word edges and holds two content words; a start-anchored stop-word fragment never wins
Q3="$( qrun '--for=this field is required error' | lit )"
if has "$Q3" 'frag="1"' && has "$Q3" 'p="app/forms.py"' && ! has "$Q3" 'app/field.py'; then ok "Q3 [P] 'this field is' is not found inside 'this field isn't': the real message row (forms.py) prints"
else no "Q3 message fragment: ${Q3:0:500}"; fi
Q4="$( qrun '--for=the transaction is aborted error' | lit )"
if has "$Q4" 's="transaction is aborted"' && has "$Q4" 'in="abortedMsg"' && ! has "$Q4" 'closedMsg'; then ok "Q4 [P] 'the transaction is' (start-anchored, one content word) does not win: transaction is aborted prints abortedMsg"
else no "Q4 try order: ${Q4:0:500}"; fi
for near in 'the value of the error' 'cannot connect to server error'; do
    N="$( qrun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( qoff "--for=$near" )" ]; then ok "Q5 [P] near miss, no <lit and byte-identical: $near"; else no "Q5 near miss fired: $near: $( lit <<<"$N" | cut -c1-300 )"; fi
done
# C3: file names and hosts are no key (a leading dot; an extension or host suffix; the name of an indexed file)
for near in '.terraform.lock.hcl' 'terraform.tfstate key' 'terraform.tfvars setting' 'BUILD.bazel flag' 'insiders.vscode.dev' 'vscode.dev option' 'application.properties setting' \
            '.env.local setting' 'CHANGES.rst option' 'api.acme.dev' 'views.jbuilder setting'; do
    N="$( qrun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( qoff "--for=$near" )" ]; then ok "Q6 [P] file name or host, no <lit and byte-identical: $near"; else no "Q6 file or host fired: $near: $( lit <<<"$N" | cut -c1-200 )"; fi
done
Q6="$( qrun '--for=svc.dev.mode setting' | lit )"
if has "$Q6" 's="svc.dev.mode" shape="dotted"'; then ok "Q6b [G] a key with dev in the middle is a key (only the last segment names a host)"; else no "Q6b key with a dev segment refused: ${Q6:0:300}"; fi
# C4: a message never prints a code row; the legend says what rows hold
Q7="$( qrun '--for=left if right else other error' | lit )"
if has "$Q7" 'shape="message"' && has "$Q7" 'k="string" in="msg"' && ! has "$Q7" 'k="code"'; then ok "Q7 [P] a message block holds string rows only (the code line 'left if right else other' is no row)"
else no "Q7 code row on a message: ${Q7:0:500}"; fi
QL="$( qrun '--for=svc.retry.limit setting' )"
if ! has "$QL" 'rows hold the whole key' && has "$QL" 'prefix'; then ok "Q8 [P] the legend no longer claims rows hold the whole key and says a dotted prefix may stand before it"; else no "Q8 legend still says the whole key"; fi
# C5: more than the first literal gets a try, capped and disclosed (try=N)
Q9="$( qrun '--for=workbench.action.files.save files.autoSave setting' | lit )"
if has "$Q9" 's="files.autoSave" shape="dotted"' && ! has "$Q9" 'workbench.action'; then ok "Q9 [P] the key beside the cue leads: files.autoSave, not the command id before it"; else no "Q9 cue-adjacent key: ${Q9:0:400}"; fi
Q10="$( qrun '--for=foo.bar zed.autoSave option' | lit )"
if has "$Q10" 's="zed.autoSave" shape="dotted"'; then ok "Q10 [P] 'foo.bar zed.autoSave option': the key beside the cue"; else no "Q10: ${Q10:0:300}"; fi
Q11="$( qrun '--for=API_KEY zed.autoSave setting' | lit )"; Q12="$( qrun '--for="not in repo words" zed.autoSave setting' | lit )"
if has "$Q11" 's="zed.autoSave" shape="dotted"' && has "$Q11" 'try="2"' && has "$Q12" 's="zed.autoSave" shape="dotted"' && has "$Q12" 'try="2"'; then
    ok "Q11 [P] a CONST word or a quoted span with no site does not hide the key after it; try=\"2\" says it was the second literal"
else no "Q11: ${Q11:0:300} | ${Q12:0:300}"; fi
Q13="$( qrun '--for=foo.bar.baz the widget failed to start error' | lit )"
if has "$Q13" 's="the widget failed to start" shape="message"' && has "$Q13" 'try="2"'; then ok "Q12 [P] a dotted word with no site does not hide the message after it (try=\"2\")"; else no "Q12: ${Q13:0:300}"; fi
Q14="$( qrun '--for=files.autoSave setting' | lit )"
if ! has "$Q14" 'try='; then ok "Q12b [G] a first-literal fire carries no try="; else no "Q12b try= on a first literal"; fi
# mid-sentence cue (ld-nushell-05 shape)
Q15="$( qrun '--for=Command not found error for an unknown word' | lit )"
if has "$Q15" 's="Command not found" shape="message"' && has "$Q15" 'in="nf"'; then ok "Q13 [P] a cue inside the sentence: the words before it are the message"; else no "Q13 mid-sentence cue: ${Q15:0:300}"; fi
for near in 'how to report an error when disk is full' 'the message queue handler' 'files.autoSave' 'files.autoSave config' '"files.autoSave setting"x'; do
    N="$( qrun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( qoff "--for=$near" )" ]; then ok "Q14 [G] near miss, no <lit and byte-identical: $near"; else no "Q14 near miss fired: $near: $( lit <<<"$N" | cut -c1-200 )"; fi
done
for twin in '`svc.retry.limit` setting' '"svc.retry.limit" setting' 'When a user turns on svc.retry.limit, what code reads that setting'; do
    N="$( qrun "--for=$twin" | lit )"
    if has "$N" 's="svc.retry.limit" shape="dotted"'; then ok "Q15 [G] paraphrase fires: $twin"; else no "Q15 paraphrase misses: $twin: ${N:0:200}"; fi
done
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$( qrun '--for=this field is required error' )" | xmllint --noout - 2>/dev/null && printf '%s' "$( qrun '--for=API_KEY zed.autoSave setting' --legend=full )" | xmllint --noout - 2>/dev/null; then ok "Q16 [P] xmllint well-formed (message fragment, try=)"; else no "Q16 not well-formed"; fi
fi
Q5b="$( qrun '--for=the value of the plan error' | lit )"
if has "$Q5b" 's="the value of the plan" shape="message"'; then ok "Q5b [G] twin: a message with two content words (the value of the plan) still fires"; else no "Q5b twin lost: ${Q5b:0:200}"; fi
Q4b="$( qrun '--for=the user settings file error' | lit )"
if has "$Q4b" 's="user settings file"' && has "$Q4b" 'in="ub"' && ! has "$Q4b" 'in="ua"'; then ok "Q4b [P] tries are ordered by content words: 'user settings file' (3) before 'the user settings' (2)"
else no "Q4b try order by content: ${Q4b:0:400}"; fi
Q17="$( qrun '--for=no.such.one no.such.two no.such.three no.such.four svc.dev.mode' )"
if ! has "$Q17" '<lit ' && has "$Q17" '<lit_capped scanned="4" skipped="1" next="--grep=svc.dev.mode"/>' && has "$Q17" 'not scanned'; then
    ok "Q17 [P] the walk is capped (4 literals scanned): a fifth key is not tried, and the answer says so (lit_capped scanned=4 skipped=1)"
else no "Q17 the candidate walk is not capped or not disclosed: $( grep -o '<lit_capped[^>]*>' <<<"$Q17" ) $( lit <<<"$Q17" | cut -c1-200 )"; fi
Q17b="$( qrun '--for=no.such.one no.such.two no.such.three no.such.four svc.dev.mode' | python3 -I -c 'import sys,re;s=sys.stdin.read();s=re.sub(r"<!-- ripwire for lit:.*?-->","",s,flags=re.S);print(re.sub(r"<lit_capped[^>]*/>","",s),end="")' )"
if [ "$Q17b" = "$( qoff '--for=no.such.one no.such.two no.such.three no.such.four svc.dev.mode' )" ]; then ok "Q17b [G] prefix identity: minus the disclosure the answer equals RIPWIRE_NO_LITERAL_ANCHOR=1"; else no "Q17b the ordinary answer moved"; fi
Q17c="$( qrun '--for=no.such.one no.such.two no.such.three svc.dev.mode' )"
if ! has "$Q17c" 'lit_capped'; then ok "Q17c [G] a fourth key within the cap, nothing skipped: no disclosure"; else no "Q17c disclosure without a cap"; fi
# CR pre-pass 44, card C2: the capped note is outside est_tokens like <lit> and its own legend says so
if has "$Q17" 'this note is not in est_tokens'; then ok "Q17d [P] the lit_capped legend says it is not in est_tokens"; else no "Q17d lit_capped legend silent on est_tokens: $( grep -o '<!-- ripwire for lit: lit_capped[^>]*>' <<<"$Q17" | cut -c1-300 )"; fi
# ── R (lane LITERAL-ANCHOR fix round 2; [P] arms are RED on c6aa775f): F1 escape/printf edges, F2 content floor, F4 file table, F5 legend, F6 cap ──
RF="$TMP/rfix"; mkdir -p "$RF/app"
python3 -I -c 'import sys
d=sys.argv[1]+"/app/"
w=lambda n,t: open(d+n,"w").write(t)
w("esc1.c","void a(void) {\n  puts(\"\\nDatabase connection refused\\n\");\n}\n")
w("esc2.go","package app\n\nfunc b() string {\n\treturn \"\\tcluster quorum lost\"\n}\n")
w("esc3.c","void c(char *s) {\n  printf(\"%sdisk quota exceeded\", s);\n}\n")
w("esc4.ts","export function wk() {\n  return \x60\\nworker pool drained\x60;\n}\n")
w("esc5.c","void e(void) {\n  puts(\"\\rbuffer overflow detected\");\n  puts(\"\\0nul byte seen\");\n  puts(\"\\aalarm bell stuck\");\n}\n")
w("esc6.c","void f(int n, double x, long j) {\n  printf(\"%dretry budget spent\", n);\n  printf(\"%5.2fmeter reading stale\", x);\n  printf(\"%ldjobs requeued twice\", j);\n}\n")
w("twin1.c","void g(void) {\n  puts(\"\\\\nfoo bar baz\");\n}\n")
w("twin2.c","void h(char *s) {\n  printf(\"%s: xdisk quota gone\", s);\n}\n")
w("kesc.ts","export function ke(c: any) {\n  c.log(\"\\nsvc.esc.limit exceeded\");\n  return cli(\"--svc.esc.flag\") + c.get(\"x-svc.esc.hy\");\n}\n")
w("emp.py","def chk(v):\n    raise ValueError(\"must not be empty\")\n")
w("dir.py","def chd(p):\n    raise OSError(\"not a directory\")\n")
w("ce.go","package app\n\nfunc ce() error {\n\treturn errors.New(\"cannot be empty\")\n}\n")
w("fw.py","def plan():\n    return \"the value of the plan, it is not the one\"\n")
names=["tasks.rake","page.astro","kernel.cu","kernel.cuh","shader.metal","deps.cljc","build.bb","view.phtml","logo.webp","loader.wasm","styles.less","main.vue","main.scala","app.jar","libfoo.so","api.acme.co","api.acme.app","svc.pkg.lua"]
w("names.py","def names():\n    return [" + ", ".join("\""+n+"\"" for n in names)+"]\n")
w("reg.ts","export function rg(r: any) {\n  r.register(\x27envoy.filters.http.lua\x27, 1);\n}\n")
w("other.ts","export function ot(c: any) {\n  return c.get(\x27svc.rf.key\x27);\n}\n")' "$RF"
rrun(){ ( cd "$RF" || exit 1; "$BIN" "$RF" --no-cache "$@" </dev/null 2>/dev/null ); }
roff(){ ( cd "$RF" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$RF" --no-cache "$@" </dev/null 2>/dev/null ); }
# F1: a word byte that is the letter of an escape (\n \t \r \0 \a) or of a printf verb (%s %d %5.2f %ld) right before the message is an edge
for m in 'Database connection refused' 'cluster quorum lost' 'disk quota exceeded' 'worker pool drained' 'buffer overflow detected' 'nul byte seen' 'alarm bell stuck' \
         'retry budget spent' 'meter reading stale' 'jobs requeued twice'; do
    R="$( rrun "--for=$m error" | lit )"
    if has "$R" "s=\"$m\" shape=\"message\"" && ! has "$R" 'frag=' && ! has "$R" 'longer=' && has "$R" 'k="string"'; then ok "R1 [P] escape/printf letter before the message is an edge, the whole text prints: $m"
    else no "R1 escape-led message lost: $m: ${R:0:300}"; fi
done
for near in 'foo bar baz error' 'disk quota gone error'; do
    N="$( rrun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( roff "--for=$near" )" ]; then ok "R1b [G] a real letter before the hit (even backslash run; a word) stays inside a longer word: $near"
    else no "R1b fired: $near: $( lit <<<"$N" | cut -c1-200 )"; fi
done
for k in svc.esc.limit svc.esc.flag; do
    R="$( rrun "--for=$k setting" | lit )"
    if has "$R" "s=\"$k\" shape=\"dotted\"" && ! has "$R" 'longer=' && has "$R" 'p="app/kesc.ts"'; then ok "R1c [P] a key after an escape letter or a double hyphen is an edge: $k"; else no "R1c key after an escape/dashes lost: $k: ${R:0:300}"; fi
done
R="$( rrun '--for=svc.esc.hy setting' )"
if ! has "$R" '<lit ' && [ "$R" = "$( roff '--for=svc.esc.hy setting' )" ]; then ok "R1d [G] x-svc.esc.hy (a hyphenated longer name) stays inside a longer name"; else no "R1d hyphenated name fired"; fi
# F2: the floor drops a fragment, not the whole text; a whole text with one content word passes when it ends in it
for m in 'must not be empty' 'not a directory' 'cannot be empty'; do
    R="$( rrun "--for=$m error" | lit )"
    if has "$R" "s=\"$m\" shape=\"message\"" && ! has "$R" 'frag='; then ok "R2 [P] a whole one-content-word message ending in its content word prints: $m"; else no "R2 whole message dropped by the floor: $m: ${R:0:300}"; fi
done
for near in 'the value of the error' 'it is not the error'; do
    N="$( rrun "--for=$near" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( roff "--for=$near" )" ]; then ok "R2b [G] a whole text ending in a function word stays out: $near"; else no "R2b fired: $near: $( lit <<<"$N" | cut -c1-200 )"; fi
done
# F4: the file/host refusal reads kLintExtRows (every indexed language's extension) and the asset table; a 4+ segment key is not a file
for f in tasks.rake page.astro kernel.cu kernel.cuh shader.metal deps.cljc build.bb view.phtml logo.webp loader.wasm styles.less main.vue main.scala app.jar libfoo.so api.acme.co api.acme.app svc.pkg.lua; do
    N="$( rrun "--for=$f setting" )"
    if ! has "$N" '<lit ' && [ "$N" = "$( roff "--for=$f setting" )" ]; then ok "R3 [P] file or host, no <lit and byte-identical: $f"; else no "R3 file or host fired: $f: $( lit <<<"$N" | cut -c1-200 )"; fi
done
R="$( rrun '--for=envoy.filters.http.lua setting' | lit )"
if has "$R" 's="envoy.filters.http.lua" shape="dotted"' && has "$R" 'p="app/reg.ts"'; then ok "R3b [P] a 4-segment key ending in a language extension (envoy.filters.http.lua) is a key"; else no "R3b envoy-style key refused: ${R:0:300}"; fi
R="$( rrun '--for=svc.rf.key tasks.rake setting' | lit )"
if has "$R" 's="svc.rf.key"' && ! has "$R" 'try='; then ok "R3c [P] try= counts only literals the task names as keys: tasks.rake is no literal, so svc.rf.key is the first"; else no "R3c try= after a refused file: ${R:0:300}"; fi
# F5: the legend clauses say what is printed
R="$( rrun '--for=svc.rf.key setting' )"
if ! has "$R" 'the earlier ones have no source site' && ! has "$R" 'two row slots kept for a quoted site outside any function' && iffHas "$R" ' try="' "$R" 'were not scanned' && has "$R" 'C #define'; then
    ok "R4 [P] legend: try= (present-only) says the earlier literals had no site or were not scanned; the slot clause names its limits"; else no "R4 legend clauses still overstate: $( grep -o 'try=N[^.]*' <<<"$R" | head -1 )"; fi
# ── X1-X3 ──
if [ "$A" = "$( run --for=APPTOOL_RENDER_MODE )" ]; then ok "X1 deterministic"; else no "X1 two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$A" | xmllint --noout - 2>/dev/null; then ok "X2 xmllint well-formed"; else no "X2 not well-formed"; fi
else ok "X2 SKIP: xmllint not installed"; fi
C="$( python3 -I -c 'import sys,re;m=re.search(r"<!-- ripwire for lit:(.*?)-->",sys.stdin.read(),re.S);print(m.group(1) if m else "MISSING")' <<<"$A" )"
if [ "$C" != "MISSING" ] && ! has "$C" '--'; then ok "X3 the lit legend comment holds no --"; else no "X3 legend comment missing or holds --"; fi

# ── Y1 (train 44): the changelog text states the shapes and the literal caps as the code has them. The numbers are read from the constants, so a
# moved cap fails here. The fragment folds into CHANGELOG.md at a release, so both are read (rc of the read checked: a missing file set is a FAIL). ──
Y_TXT="$( cat "$ROOT"/changelog.d/*.md "$ROOT"/CHANGELOG.md 2>/dev/null )"
Y_SRC="$ROOT/src/forliteral.h"
y_cap(){ sed -n "s/^inline constexpr std::size_t $1 *= *\([0-9][0-9]*\);.*/\1/p" "$Y_SRC"; }
Y_CAND="$( y_cap kForLiteralCandidates )"; Y_TRIES="$( y_cap kForLiteralMessageTries )"; Y_SLOTS="$( y_cap kForLiteralRegistrationRows )"; Y_SEG="$( y_cap kForLiteralFileMaxSegments )"
if [ -z "$Y_TXT" ] || [ -z "$Y_CAND" ] || [ -z "$Y_TRIES" ] || [ -z "$Y_SLOTS" ] || [ -z "$Y_SEG" ]; then
    no "Y1 could not read the changelog text or a cap constant (cand=$Y_CAND tries=$Y_TRIES slots=$Y_SLOTS seg=$Y_SEG)"
elif has "$Y_TXT" 'shape="dotted"' && has "$Y_TXT" 'shape="message"' && has "$Y_TXT" '<lit_capped scanned= skipped= next=>' \
     && has "$Y_TXT" "literal caps: $Y_CAND scans of a quoted span, CONST word or dotted key" && has "$Y_TXT" "$Y_TRIES scans for a message" \
     && has "$Y_TXT" "$Y_SLOTS row slots kept" && has "$Y_TXT" "$Y_SEG or more segments"; then
    ok "Y1 changelog names shape=dotted, shape=message, <lit_capped> and the caps ($Y_CAND, $Y_TRIES, $Y_SLOTS, $Y_SEG) as src/forliteral.h has them"
else
    no "Y1 the changelog text does not state the shapes, the disclosure or the caps (cand=$Y_CAND tries=$Y_TRIES slots=$Y_SLOTS seg=$Y_SEG)"
fi

# ── Z (CR 5725024918, thread 4433389581; [P] RED on 44c4c1ba): a CONST word repeated in the task is one candidate, one scan, one slot ──
ZF="$TMP/zfix"; mkdir -p "$ZF/app"
printf 'export const SVC_REAL_CONST = 7;\nexport function zf() { return SVC_REAL_CONST + 1; }\n' > "$ZF/app/c.ts"
Z1="$( cd "$ZF" || exit 1; "$BIN" "$ZF" --no-cache '--for=where is NO_SUCH_AAAA and NO_SUCH_AAAA and NO_SUCH_AAAA and NO_SUCH_AAAA and SVC_REAL_CONST used' </dev/null 2>/dev/null )"
if has "$Z1" 's="SVC_REAL_CONST"' && ! has "$Z1" 'lit_capped'; then ok "Z1 [P] four repeats of one CONST word cost one candidate slot: the fifth word is tried and nothing is reported skipped"
else no "Z1 repeated CONST words took the candidate slots: $( grep -o '<lit_capped[^>]*>' <<<"$Z1" ) $( lit <<<"$Z1" | cut -c1-160 )"; fi

# ── T (lane TABLE-CONST V2; [P] RED on base b8c31789, fixture built at runtime, never under a .gitignored path): shape="table", the last try of <lit>:
# a registration, table, compile-time or add-a-new word, or default/handler when a table row exists, reaches the sites of the identifier the task names. ──
TF="$TMP/tfix"; mkdir -p "$TF/internal/lang" "$TF/internal/funcs" "$TF/crates/cmd" "$TF/src/settings" "$TF/internal/lang_test" "$TF/src/gates"
cat > "$TF/internal/lang/functions.go" <<'GO'
package lang

func (s *Scope) Functions() map[string]Function {
	baseFunctions := map[string]Function{
		"abspath":  funcs.AbsPathFunc,
		"basename": funcs.BaseNameFunc,
		"concat":   funcs.ConcatFunc,
	}
	return baseFunctions
}
GO
cat > "$TF/internal/funcs/path.go" <<'GO'
package funcs

// the tablecomment_word stands in this comment only
var AbsPathFunc = Function{}
var BaseNameFunc = Function{}
var ConcatFunc = Function{}

func helper_user() int {
	x := unlisted_value + 1
	return x
}
func unlisted_value() int { return 1 }
GO
cat > "$TF/crates/cmd/ctx.rs" <<'RS'
use crate::Commands;
use other::{
    ImportedOnly,
    AnotherImport,
};
pub fn add_context() {
    bind_command! {
        Each,
        Filter,
        Map,
    };
}
pub struct Each;
pub struct Filter;
pub struct Map;
pub struct ImportedOnly;
pub struct AnotherImport;
impl_body!(HashJoin(HashJoinNode) => HashJoinBuilder);
pub struct HashJoinNode;
pub struct HashJoinBuilder;
for_all_params! {
    { barrier_interval_ms, u32, Some(1000_u32) },
    { checkpoint_frequency, u64, Some(1_u64) },
}
pub fn barrier_interval_ms() -> u32 { 1 }
pub fn checkpoint_frequency() -> u64 { 1 }
RS
cat > "$TF/src/settings/Settings.cpp" <<'CC'
#define COMMON_SETTINGS(DECLARE) \
    DECLARE(MaxThreads, max_threads, 0, R"(
The maximum number of threads.
)", 0) \
    DECLARE(MaxBlock, max_block_size, 65536, "block") \
    DECLARE(MinBlock, min_block_size, 1, "min")
int max_threads() { return 1; }
int max_block_size() { return 1; }
CC
cat > "$TF/src/gates/kube_features.go" <<'GO'
package gates

const FeatureAlpha = "FeatureAlpha"
const FeatureBeta = "FeatureBeta"

var defaultGates = map[string]Spec{
	FeatureAlpha: {
		Default: true,
	},
	FeatureBeta: {
		Default: false,
	},
}
GO
cat > "$TF/internal/lang_test/only_test.go" <<'GO'
package lang_test

func test_only_anchor() {}
var _ = test_only_anchor
GO
cat > "$TF/internal/funcs/plain.go" <<'GO'
package funcs

func dispatch_one() { dispatch_two() }
func dispatch_two() {}
GO
cat > "$TF/internal/funcs/keys.go" <<'GO'
package funcs

var _ = "svc.retry.limit"
var _ = "other.keyed_word"
func keyed_word() {}
GO
tr1(){ ( cd "$TF" || exit 1; "$BIN" "$TF" --no-cache "$@" </dev/null 2>/dev/null ); }
trf(){ ( cd "$TF" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$TF" --no-cache "$@" </dev/null 2>/dev/null ); }
lits(){ python3 -I -c 'import sys,re;s=sys.stdin.read();print("".join(re.findall(r"<lit [^>]*>.*?</lit>",s,re.S)))'; }

# T1 [P] a backticked sibling with an add-a-new word (`abspath`): the table row first, tbl= the opener, lines= the members after it
A="$( tr1 '--for=add a new function; use `abspath` as the model' )"; L="$( lits <<<"$A" )"
if has "$L" 's="abspath" shape="table"' && has "$L" 'p="internal/lang/functions.go" l="5"' && has "$L" 'tbl="baseFunctions := map[string]Function{"' && has "$L" 'lines="5-7"' && has "$L" 'funcs.BaseNameFunc'; then
    ok "T1 add-a-new + backticked sibling: the table row, its opener and the members after it"
else no "T1 table row wrong: ${L:0:500}"; fi
if has "$A" 'ripwire for lit: shape=table'; then ok "T1b the shape's legend clause rides"; else no "T1b no table legend"; fi
# T2 [P] a registration word + an identifier-shaped symbol word, no backticks; the Rust list row
A="$( tr1 '--for=where is HashJoinNode registered' )"; L="$( lits <<<"$A" )"
if has "$L" 's="HashJoinNode" shape="table"' && has "$L" 'tbl="item"' && has "$L" 'impl_body!(HashJoin(HashJoinNode)'; then ok "T2 macro row at top level: tbl=item, no sibling needed"
else no "T2 macro row wrong: ${L:0:400}"; fi
# T3 [P] default on a macro-table row: ClickHouse DECLARE shape
A="$( tr1 '--for=max_threads default' )"; L="$( lits <<<"$A" )"
if has "$L" 'shape="table"' && has "$L" 'DECLARE(MaxThreads, max_threads' && has "$L" 'tbl="#define COMMON_SETTINGS(DECLARE) \"'; then ok "T3 default + X-macro row over a raw-string description, tbl= the #define"; else no "T3 X-macro row wrong: ${L:0:400}"; fi
# T4 [P] default on a map table row, the entry's lines follow
A="$( tr1 '--for=FeatureAlpha feature gate default' )"; L="$( lits <<<"$A" )"
if has "$L" 'FeatureAlpha: {' && has "$L" 'Default: true' && has "$L" 'tbl="var defaultGates = map[string]Spec{"'; then ok "T4 default + map table row with its value"
else no "T4 map row wrong: ${L:0:400}"; fi
# T4b [P] a registry outside any function ranks before a table row inside one (a struct literal in a reader) and before path order
cat > "$TF/src/gates/a_reader.go" <<'GO'
package gates

func readers() []Opts {
	return []Opts{
		{Alpha: 1},
	}
}
func build() Opts {
	o := Opts{
		FeatureAlpha: true,
		Other:        false,
	}
	return o
}
GO
A="$( tr1 '--for=FeatureAlpha feature gate default' )"; L="$( lits <<<"$A" )"
FIRST="$( grep -o '<ls p="[^"]*"' <<<"$L" | sed -n 1p )"
if [ "$FIRST" = '<ls p="src/gates/kube_features.go"' ] && has "$L" 'a_reader.go'; then ok "T4b the top-level registry row first, the reader's literal after it"; else no "T4b order: $FIRST"; fi
# T4c [P] a call chain in backticks anchors on its last link
A="$( tr1 '--for=where does the default of `self.params.load().checkpoint_frequency()` live' )"; L="$( lits <<<"$A" )"
if has "$L" 's="checkpoint_frequency" shape="table"'; then ok "T4c the last link of a backticked call chain"; else no "T4c chain: ${L:0:200}"; fi
# T5 [P] Rust brace rows in a macro table
A="$( tr1 '--for=barrier_interval_ms default' )"; L="$( lits <<<"$A" )"
if has "$L" '{ barrier_interval_ms, u32' && has "$L" 'tbl="for_all_params! {"'; then ok "T5 a Rust macro table row"; else no "T5 brace row wrong: ${L:0:400}"; fi
# T6 [P] member list row beats nothing else; backticked `Each`, case kept
A="$( tr1 '--for=add a new command like `Each`' )"; L="$( lits <<<"$A" )"
if has "$L" 's="Each" shape="table"' && has "$L" 'tbl="bind_command! {"'; then ok "T6 member-list row"; else no "T6 member row wrong: ${L:0:400}"; fi
# T7 [P] exemplar: a plain word after like, an index symbol
A="$( tr1 '--for=add a new filter like concat' )"
if [ -z "$A" ] || has "$( lits <<<"$A" )" 'funcs.ConcatFunc' || has "$A" 's="concat"'; then no "T7a concat is no symbol: no anchor (near miss, not in index)"; else ok "T7a a plain word that is no index symbol does not anchor"; fi
A="$( tr1 '--for=add a new struct like Filter' )"; L="$( lits <<<"$A" )"
if has "$L" 's="Filter" shape="table"'; then ok "T7b a plain word after like that the index holds anchors"; else no "T7b no sibling: ${L:0:300}"; fi
# Near misses [G]
nomiss(){ local T="$1" W="$2"; local X; X="$( tr1 "--for=$1" )"; if [ -n "$X" ] && ! has "$( lits <<<"$X" )" 'shape="table"' && [ "$X" = "$( trf "--for=$1" )" ]; then ok "$W"; else no "$W: ${#X} B $( lits <<<"$X" | cut -c1-240 )"; fi; }
nomiss 'where is max_threads used' 'T8 no cue, an identifier whose only rows are weak (#define X-macro rows): no block, byte-identical to the switch off'
# T8b [P] G-STORED-B: no cue, but a strong row (a top-level macro row) prints, and only it
A="$( tr1 '--for=where is HashJoinNode used' )"; L="$( lits <<<"$A" )"
if has "$L" 's="HashJoinNode" shape="table"' && has "$L" 'tbl="item"' && has "$L" 'weak="'; then ok "T8b no cue: the top-level macro row alone, weak= counts the rest"; else no "T8b strong row: ${L:0:300}"; fi
nomiss 'register the widget' 'T9 a cue with a stop word and a plain word: no anchor'
nomiss 'add a new argument to HashJoinNode' 'T9b the word after to in an add-a-new task is the target, no anchor'
nomiss 'register no_such_symbol_here' 'T10 an identifier-shaped word that is no symbol: no anchor'
nomiss 'register `no_such_site_here`' 'T11 a backticked identifier with no site: no block, no claim'
nomiss 'register `test_only_anchor`' 'T12 a test-only site: no block (counts alone anchor nothing)'
nomiss 'register `tablecomment_word`' 'T13 a word in a comment only: no row, no block'
nomiss 'dispatch_one default' 'T14 default without a table row: no block'
nomiss 'register `internal/lang/functions.go`' 'T15 a backticked path is no anchor'
A="$( tr1 '--for=register self.keyed_word table' )"
if [ -n "$A" ] && ! has "$( lits <<<"$A" )" 's="self.keyed_word"'; then ok "T15b a self. chain does not anchor"; else no "T15b self. chain anchored"; fi
# T16 [G] a dotted key beside a cue stays the dotted shape, one element, no table
A="$( tr1 '--for=svc.retry.limit setting table keyed_word' )"; L="$( lits <<<"$A" )"
if has "$L" 'shape="dotted"' && ! has "$L" 'shape="table"'; then ok "T16 a dotted key beside a cue stays dotted"; else no "T16 shape wrong: ${L:0:300}"; fi
# T17 [P] an import list is no table row, but the anchor still has its site rows when the cue is a registration word
A="$( tr1 '--for=ImportedOnly default' )"
if [ -n "$A" ] && ! has "$( lits <<<"$A" )" 'shape="table"'; then ok "T17 an import list row is no table row"; else no "T17 import read as a table: $( lits <<<"$A" | cut -c1-300 )"; fi
# T18 [P] word edges: a hit inside a longer word is longer=, never a row
printf 'var eachWord = 1\nvar _ = "Eachly"\n' > "$TF/internal/funcs/w.go"
A="$( tr1 '--for=add a new command like `Each`' )"; L="$( lits <<<"$A" )"
if has "$L" 'longer=' && ! has "$L" 'Eachly'; then ok "T18 a hit inside a longer word is counted, not a row"; else no "T18 word edge: ${L:0:300}"; fi
# T19 [G] prefix identity and determinism and well-formed on a table answer
A="$( tr1 '--for=add a new function; use `abspath` as the model' )"; B="$( tr1 '--for=add a new function; use `abspath` as the model' )"; OFF="$( trf '--for=add a new function; use `abspath` as the model' )"
S="$( python3 -I -c 'import sys,re;s=sys.stdin.read();s=re.sub(r"<!-- ripwire for lit[^>]*?-->","",s,flags=re.S);s=re.sub(r"<lit [^>]*>.*?</lit>","",s,flags=re.S);print(s,end="")' <<<"$A" )"
if [ -n "$A" ] && [ "$S" = "$OFF" ]; then ok "T19a the answer minus the legend and <lit> is the switch-off answer"; else no "T19a prefix moved"; fi
if [ -n "$A" ] && [ "$A" = "$B" ]; then ok "T19b determinism"; else no "T19b two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then if printf '%s' "$A" | xmllint --noout - 2>/dev/null; then ok "T19c xmllint well-formed"; else no "T19c not well-formed"; fi; else ok "T19c SKIP: xmllint not installed"; fi
# T20 [P] several anchors: one <lit> each, the legend once
A="$( tr1 '--for=register `abspath` and `basename`' )"
n="$( grep -o '<lit s=' <<<"$A" | wc -l | tr -d ' ' )"; m="$( grep -o 'ripwire for lit: shape=table' <<<"$A" | wc -l | tr -d ' ' )"
if [ "$n" = "2" ] && [ "$m" = "1" ]; then ok "T20 two anchors: two elements, one legend"; else no "T20 n=$n legend=$m"; fi
# T21 [P] at most three anchors kept: the fourth is not scanned
A="$( tr1 '--for=register `abspath` `basename` `concat` `Each`' )"
if [ "$( grep -o '<lit s=' <<<"$A" | wc -l | tr -d ' ' )" = "3" ] && ! has "$A" 's="Each"'; then ok "T21 the anchor cap"; else no "T21 anchor cap: $( grep -o '<lit s="[^"]*"' <<<"$A" | tr '\n' ' ' )"; fi
# T22 [P] the byte cap: a row boundary, capped=1, next=, a later anchor counted in <lit_capped>; rows past the row limit disclose too
BF="$TMP/bfix"; mkdir -p "$BF/a"
python3 -I - "$BF/a" <<'PY'
import sys
d=sys.argv[1]
pad="x"*150
for f in range(40):
    with open(f"{d}/t{f}.go","w") as o:
        o.write("package a\n\nvar T%d = map[string]int{\n"%f)
        for i in range(30):
            o.write('\t"%s_%d": cap_anchor_one + cap_anchor_two, // %s\n'%(pad,i,""))
        o.write("}\n")
open(f"{d}/s.go","w").write("package a\n\nfunc cap_anchor_one() {}\nfunc cap_anchor_two() {}\nfunc cap_anchor_three() {}\nvar _ = cap_anchor_three\n")
PY
A="$( cd "$BF" || exit 1; "$BIN" "$BF" --no-cache '--for=register `cap_anchor_one` `cap_anchor_two` `cap_anchor_three`' </dev/null 2>/dev/null )"
CAPJ="$( python3 -I -c '
import sys,re
s=sys.stdin.read()
heads=re.findall(r"<lit s=\"([^\"]*)\"[^>]*?shown=\"(\d+)\"[^>]*?( capped=\"1\")?[^>]*?bytes=\"(\d+)\"",s)
tot=sum(int(h[3]) for h in heads)
for m in re.finditer(r"<lit [^>]*>(.*?)</lit>",s,re.S):
    body=m.group(1)
    assert body.count("<ls ")==body.count("</ls>")
print(len(heads),tot,sum(1 for h in heads if "capped" in h[2]))
' <<<"$A" )"
set -- $CAPJ
if [ "${1:-0}" -ge 1 ] && [ "${2:-99999}" -le 40000 ] && [ "${3:-0}" -ge 1 ] && has "$A" 'next="--grep=cap_anchor_one"'; then ok "T22 the row limit discloses ($2 B over $1 elements), capped=1, next="
else no "T22 byte cap: $CAPJ"; fi
if ! command -v xmllint >/dev/null 2>&1; then ok "T22b SKIP: xmllint not installed"
elif [ -n "$A" ] && printf '%s' "$A" | xmllint --noout - 2>/dev/null; then ok "T22b the capped answer is well-formed"; else no "T22b not well-formed"; fi
# T22c-e: paths long enough that two elements spend the 40 KB, and the third anchor has sites but no room
BL="$TMP/blong"; mkdir -p "$BL"
python3 -I - "$BL" <<'PY'
import os,sys
d=sys.argv[1]+"/"+"d"*90+"/"+"e"*90+"/"+"f"*90; os.makedirs(d)
for f in range(40):
    with open(f"{d}/t{f}.go","w") as o:
        o.write("package a\n\nvar T%d = map[string]int{\n"%f)
        for i in range(30):
            o.write('\t"%s_%d": cap_anchor_one + cap_anchor_two + cap_anchor_three,\n'%("x"*150,i))
        o.write("}\n")
open(f"{d}/s.go","w").write("package a\n\nfunc cap_anchor_one() {}\nfunc cap_anchor_two() {}\nfunc cap_anchor_three() {}\n")
PY
# AF1-fix (2026-11-18): two ~20 KB <lit> elements make this a two-page answer (src/forpages.h): the cap arms read the WHOLE answer
A="$( cd "$BL" || exit 1; "$BIN" "$BL" --no-cache '--for=register `cap_anchor_one` `cap_anchor_two` `cap_anchor_three`' --page-bytes=0 </dev/null 2>/dev/null )"
CAPJ="$( python3 -I -c '
import sys,re
s=sys.stdin.read()
h=re.findall(r"<lit s=\"[^\"]*\"[^>]*?shown=\"(\d+)\"[^>]*?bytes=\"(\d+)\"",s)
print(len(h),sum(int(x[1]) for x in h),min(int(x[0]) for x in h))
' <<<"$A" )"
set -- $CAPJ
if [ "${1:-0}" -eq 2 ] && [ "${2:-99999}" -le 40000 ] && [ "${3:-32}" -lt 32 ]; then ok "T22c the byte cap holds ($2 B over $1 elements), the last cut on a row boundary below the row limit"
else no "T22c byte cap: $CAPJ"; fi
if has "$A" '<lit_capped scanned="3" skipped="1"' && has "$A" 'next="--grep=cap_anchor_three"'; then ok "T22d an anchor with sites and no room left is counted by <lit_capped> with next="
else no "T22d later anchor unsaid: $( grep -o '<lit[_a-z]* [^>]*>' <<<"$A" | cut -c1-200 | tr '\n' ' ' )"; fi
if ! command -v xmllint >/dev/null 2>&1; then ok "T22e SKIP: xmllint not installed"
elif [ -n "$A" ] && printf '%s' "$A" | xmllint --noout - 2>/dev/null; then ok "T22e the capped answer is well-formed"; else no "T22e not well-formed"; fi
# T22f (fix round 3, C4; killed the byte-cap mutant T22c let survive): an element's own tag may take two elements past 39,200 B (cap - kForTableElementBytes),
# where cap - used - 800 would wrap. The pre-check must count the third anchor in <lit_capped>, never print it. The fixture is tuned by path depth until
# the first two elements land in the window; landing nowhere is red, so the arm cannot pass blind.
T22F=""
for P in 888 896 904 912 920; do
  BW="$TMP/bwin$P"; mkdir -p "$BW"
  python3 -I - "$BW" "$P" <<'PY'
import os,sys
d,P=sys.argv[1],int(sys.argv[2]); ld=d+"/"+"/".join(["q"*200]*(P//200))+("/"+"r"*(P%200) if P%200 else ""); os.makedirs(ld,exist_ok=True)
open(ld+"/a.go","w").write("package a\n\nvar TA = map[string]int{\n"+"".join('\t"%s_%d": bc_one,\n'%("a"*300,i) for i in range(40))+"}\n")
open(d+"/b.go","w").write("package a\n\nvar TB = map[string]int{\n"+"".join('\t"k%d": bc_two,\n'%i for i in range(400))+"}\n")
open(d+"/c.go","w").write("package a\n\nvar TC = map[string]int{\n\t\"k1\": bc_three,\n\t\"k2\": bc_three,\n}\n")
open(d+"/s.go","w").write("package a\n\nfunc bc_one() {}\nfunc bc_two() {}\nfunc bc_three() {}\n")
PY
  # AF1-fix (2026-11-18): a ~40 KB answer is paged (src/forpages.h); the window arm reads the WHOLE answer
  # Together these two locations exceed the room left when the fixture lands above 39,200 B.
  LongDoc="$BW/docs/$( printf '%0500d' 0 | fold -w 200 | paste -sd / - )"
  mkdir -p "$LongDoc"
  printf 'bc_one\nbc_one\n' > "$LongDoc/notes.md"
  A="$( cd "$BW" || exit 1; "$BIN" "$BW" --no-cache '--for=register `bc_one` `bc_two` `bc_three`' --page-bytes=0 </dev/null 2>/dev/null )"
  U="$( python3 -I -c '
import sys,re
s=sys.stdin.read(); el=[s.find("</lit>",m.start())+6-m.start() for m in re.finditer(r"<lit s=\"bc_(?:one|two)\"",s)]
print(sum(el) if len(el)==2 else 0)' <<<"$A" )"
  if [ "${U:-0}" -gt 39200 ]; then T22F="$P $U"; break; fi
done
if [ -n "$T22F" ] && has "$A" '<lit_capped scanned="2" skipped="1"' && has "$A" 'next="--grep=bc_three"' && ! has "$A" '<lit s="bc_three"'; then ok "T22f two elements at ${T22F#* } B (past 39,200): the third anchor is counted in <lit_capped>, not printed"
else no "T22f byte-cap window: landed=${T22F:-none} $( grep -o '<lit[_a-z]* s=\"[^\"]*\"\|<lit_capped[^>]*>' <<<"$A" | tr '\n' ' ' )"; fi
LB="$( lit <<<"$A" )"
if [ -n "$T22F" ] && [ "$U" -le 40000 ] && has "$LB" 's="bc_one"' && has "$LB" 'doc="2"' \
   && has "$LB" 'next="--grep=bc_one"' && ! has "$A" '<lo ' \
   && ! has "$A" 'lo: counted comment, test and doc hit'; then
    ok 'T22g [G] a counted location cannot displace table anchors at the shared byte cap'
else no 'T22g expected an over-budget doc location on the first table anchor'; fi
# Leave room for the first location and its legend before padding the second location's path.
# The check measures the actual remaining room with and without the second legend.
legendReserve=335
if [ -n "$T22F" ] && [ "$U" -lt "$((40000 - legendReserve))" ]; then
    : > "$LongDoc/notes.md"
    printf 'bc_one\n' > "$BW/docs/first.md"
    SecondDoc="docs/$( printf "%0*d" "$((40000 - U - legendReserve))" 0 | fold -w 200 | paste -sd / - )/second.md"
    mkdir -p "$BW/${SecondDoc%/*}"
    printf 'bc_two\n' > "$BW/$SecondDoc"
    PA="$( cd "$BW" || exit 1; "$BIN" "$BW" --no-cache '--for=register `bc_one` `bc_two` `bc_three`' --page-bytes=0 </dev/null 2>/dev/null )"
    if python3 -I -c '
import re, sys
xml = sys.stdin.buffer.read()
anchors = re.findall(rb"<lit s=\"bc_(?:one|two)\"[^>]*>.*?</lit>", xml, re.S)
legends = re.findall(rb"<!-- ripwire for lit: lo: .*?-->", xml)
second = b"<lo p=\"" + sys.argv[1].encode() + b"\" l=\"1\"/>"
used = sum(map(len, anchors + legends))
assert len(anchors) == 2 and len(legends) == 1
assert b"<lo p=\"docs/first.md\" l=\"1\"/>" in anchors[0]
assert b"doc=\"1\"" in anchors[1] and b"next=\"--grep=bc_two\"" in anchors[1] and b"<lo " not in anchors[1]
# Allow one byte for a possible extra digit in the bytes attribute.
assert used + len(second) + 1 <= 40000 < used + len(second) + len(legends[0])
' "$SecondDoc" <<<"$PA"; then
        ok 'T22j [G] the second location drops when its own legend exceeds the shared cap'
    else no 'T22j expected room for a second location but no room for its legend'; fi
else no 'T22j byte-cap fixture left too little room to test a second legend'; fi
TL="$TMP/table-location"
mkdir -p "$TL/docs"
printf 'package a\n\nconst flag_enabled = 1\nconst flag_disabled = 2\nvar Flags = map[string]int{"x": flag_enabled, "y": flag_disabled}\n' > "$TL/opts.go"
printf 'flag_enabled\nflag_disabled\n' > "$TL/docs/flags.md"
LA="$( "$BIN" "$TL" --no-cache '--for=register `flag_enabled`' </dev/null )" || no 'T22h table control: command failed'
LB="$( lit <<<"$LA" )"
if has "$LB" 's="flag_enabled" shape="table"' && has "$LB" 'doc="1"' && has "$LB" '<lo p="docs/flags.md" l="1"/>'; then
    ok 'T22h [P] a counted doc hit has a location when the table fits'
else no 'T22h expected a table location with space left in the byte budget'; fi
PL1="$( "$BIN" "$TL" --no-cache '--for=register `flag_enabled` `flag_disabled`' --page-bytes=350:1 </dev/null )"
for page in {2..12}; do
    PL="$( "$BIN" "$TL" --no-cache '--for=register `flag_enabled` `flag_disabled`' "--page-bytes=350:$page" </dev/null 2>/dev/null )" || break
    if has "$PL" '<lo p="docs/flags.md" l="2"/>'; then break; fi
done
if has "$PL1" 'page="1"' && ! has "$PL1" 'lo: counted comment, test and doc hit' && has "$PL" "page=\"$page\"" \
   && has "$PL" '<lit s="flag_disabled"' && has "$PL" '<lo p="docs/flags.md" l="2"/>' \
   && ! has "$PL" '<lo p="docs/flags.md" l="1"/>' && has "$PL" 'lo: counted comment, test and doc hit'; then
    ok 'T22i [P] a later table location carries its legend when the first page lacks it'
else no 'T22i a separate table location page did not carry its legend'; fi
if python3 -I -c '
import re, sys, xml.etree.ElementTree as ET
page = sys.stdin.buffer.read().rstrip(b"\n")
root = ET.fromstring(page)
locs = re.findall(rb"<lo p=\"[^\"]*\" l=\"[0-9]+\"/>", page)
legends = re.findall(rb"<!-- ripwire for lit: lo: .*?-->", page)
assert int(root.attrib["page"]) > 1 and root.find("./lit/lo") is not None
assert len(locs) == len(legends) == 1 and root.find("bodies") is None
markup = len(page) - sum(map(len, locs + legends))
assert int(root.attrib["est_tokens"]) == (4 * markup + 5) // 10
' <<<"$PL"; then
    ok 'T22k [P] a continuation prices its markup without the location and its legend'
else no 'T22k continuation charged the location or its legend'; fi
LD="$( "$BIN" "$TL" --legend-dict </dev/null )" || no 'T22l dictionary command failed'
newestCapture="$( ls -1 "$ROOT"/docs/captures/COMMANDS_showcase_*.md 2>/dev/null | LC_ALL=C sort | tail -1 )"
expectedDict="$( grep -m 1 -E '^ripwire legend dictionary ripwire\.dict/v1 dictv=[0-9a-f]{16} entries=[0-9]+$' "$newestCapture" )"
expectedVersion="${expectedDict#*dictv=}"; expectedVersion="${expectedVersion%% *}"
LP0="$( run --for=APPTOOL_BIG_FLAG --page-bytes=350:2 )"
expectedFooter="<about legend=\"ref\" have=\"page1\" dict=\"ripwire --legend-dict\" dictv=\"$expectedVersion\"/></ctx>"
if [ -n "$expectedDict" ] && [ "${LD%%$'\n'*}" = "$expectedDict" ] && ! has "$LD" 'lo: counted comment, test and doc hit' \
   && has "$LP0" 'page="2"' && ! has "$LP0" '<lo ' && [[ "$LP0" == *"$expectedFooter" ]]; then
    ok 'T22l [G] the inline location legend leaves the shared dictionary unchanged'
else no 'T22l the inline location legend entered the shared dictionary'; fi
for n in {1..20}; do printf 'var disabled%d = flag_disabled // %080d\n' "$n" 0; done >> "$TL/opts.go"
# 4800 B put later sources in reach when locations were dropped. At 3930 B the first location fits and the next source row is beyond the cut.
printf '%s\n' flag_enabled flag_disabled flag_disabled flag_disabled flag_disabled flag_disabled flag_disabled flag_disabled > "$TL/docs/flags.md"
LFirst="$( cd "$TL" && "$BIN" . --no-cache '--for=register `flag_enabled` `flag_disabled`' --page-bytes=3930:1 </dev/null )"
printf 'flag_enabled\nflag_disabled\n' > "$TL/docs/flags.md"
# 3000 B held the formerly leading legend. At 2800 B the page can show source rows while the locations and their legend continue.
LPrefix="$( run --for=APPTOOL_RENDER_MODE --page-bytes=2800:1 )"
qualifiedPrice='est_tokens= excludes lo rows and their legends;'
if has "$LFirst" 'page="1"' && has "$LFirst" '<lo p="docs/flags.md" l="1"/>' \
   && has "$LFirst" 'lo: counted comment, test and doc hit' && has "$LFirst" "$qualifiedPrice" && ! has "$LFirst" 'every byte of it' \
   && has "$LPrefix" 'page="1"' && has "$LPrefix" '<ls ' && ! has "$LPrefix" 'lo: counted comment, test and doc hit' && ! has "$LPrefix" '<lo ' \
   && has "$LPrefix" 'every byte of it' && ! has "$LPrefix" "$qualifiedPrice" \
   && has "$PL1" 'est_tokens= prices this page, every byte of it;' && ! has "$PL1" "$qualifiedPrice"; then
    ok 'T22m [P] the paging legend qualifies the token price only when the page carries locations or their legend'
else no 'T22m the paging legend does not match the delivered location markup'; fi

if RIPWIRE_PAGE_BUDGET=0 python3 -I - "$BIN" "$TL" <<'PY'
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

binary, root = sys.argv[1:]
docs = Path(root) / 'docs/flags.md'
original = docs.read_text()

def page(size, number=1):
    raw = subprocess.check_output(
        [binary, root, '--no-cache', '--for=register `flag_enabled` `flag_disabled`', f'--page-bytes={size}:{number}'],
        stdin=subprocess.DEVNULL,
    )
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    return ET.fromstring(raw, parser=parser)

def rows(pages, tag):
    return [(lit.attrib['s'], ET.tostring(row)) for p in pages for lit in p.findall('lit') for row in lit.findall(tag)]

def second_source(p):
    return p.find('./lit[@s="flag_disabled"]/ls') is not None

def children(pages, literal):
    return [ET.tostring(row) for p in pages for lit in p.findall('lit') if lit.get('s') == literal
            for row in lit if row.tag is not ET.Comment]

# Seven matches disable locations for each anchor. Find the first width that shows a source row for the second anchor in that control.
try:
    docs.write_text('flag_enabled\n' * 7 + 'flag_disabled\n' * 7)
    small, large = 350, 6000
    assert not second_source(page(small)) and second_source(page(large))
    while large - small > 1:
        middle = (small + large) // 2
        if second_source(page(middle)):
            large = middle
        else:
            small = middle
finally:
    docs.write_text(original)

size = large + 64
first = page(size)
anchor = first.find('./lit[@s="flag_enabled"]')
assert anchor is not None and anchor.find('ls') is not None, 'page 1 lost a source row to optional locations'
assert anchor.attrib['doc'] == '1' and anchor.attrib['next'] == '--grep=flag_enabled'
assert second_source(first), 'an earlier location blocked the second anchor on page 1'
count = int(first.attrib['pages'])
pages = [first] + [page(size, number) for number in range(2, count + 1)]
assert [(int(p.attrib['page']), int(p.attrib['pages'])) for p in pages] == [(n, count) for n in range(1, count + 1)]
whole = page(0)
roomy = page(20000)
assert rows(pages, 'ls') == rows([whole], 'ls')
locations = rows([whole], 'lo')
assert [literal for literal, _ in locations] == ['flag_enabled', 'flag_disabled']
assert rows(pages, 'lo') == locations, 'the page chain lost or reordered a location'
assert not rows([first], 'lo'), 'a deferred location appeared on page 1'
assert all('lo_omitted' not in p.attrib for p in pages)
for lit in whole.findall('lit'):
    assert children(pages, lit.attrib['s']) == children([whole], lit.attrib['s'])
    assert all(fragment.attrib == lit.attrib for p in pages for fragment in p.findall('lit') if fragment.get('s') == lit.get('s'))
has_legend = lambda p: any(node.tag is ET.Comment and 'lo: counted' in node.text for node in p.iter())
assert all(has_legend(p) == bool(rows([p], 'lo')) for p in pages)
assert rows([roomy], 'lo') == locations
PY
then ok 'T22n [P] page 1 favors a source match over optional locations and preserves the continuation';
else no 'T22n page 1 did not prioritize the source match or changed later evidence'; fi

# T22o: the plan before the location layout serves this answer whole. The layout with the moved legend needs 26 B more to do that.
# The core legend must be on: without it both plans serve the answer whole from the same size. The root path is in the answer, so
# the gate measures the distance from the whole answer to the smallest page size that serves it (1,919 B; 1,893 B with the defect).
if env -u RIPWIRE_NO_CORE_LEGEND RIPWIRE_PAGE_BUDGET=0 python3 -I - "$BIN" "$TL" <<'PY'
import subprocess
import sys

binary, root = sys.argv[1:]

def page(size):
    return subprocess.check_output(
        [binary, root, '--no-cache', '--for=register `flag_enabled` `flag_disabled`', f'--page-bytes={size}'],
        stdin=subprocess.DEVNULL,
    )

def paged(size):
    return b' pages="' in page(size)

small, large = 350, 20000
whole = page(large)
assert b'<lo ' in whole and paged(small) and not paged(large)
while large - small > 1:
    middle = (small + large) // 2
    if paged(middle):
        small = middle
    else:
        large = middle
assert page(large) == whole
assert len(whole) - large == 1919, f'the whole answer ({len(whole)} B) is served from {large} B: {len(whole) - large} B apart, expected 1919 B'
PY
then ok 'T22o [P] a location answer that fits one page stays whole';
else no 'T22o the location layout paged an answer that fits one page, or the fixture moved: measure the distance again'; fi

# ── T23-T29 (lane TABLE-CONST V2, fix round; [P] RED on e2df59ee): natural task wording, statements in function bodies, the capped note, silent anchors ──
NF="$TMP/nfix"; mkdir -p "$NF/py" "$NF/src" "$NF/rs" "$NF/go"
cat > "$NF/py/run.py" <<'PY'
def run_it(a):
    return lookup_user(a)


def lookup_user(a):
    return a


def caller_one():
    run_it(1)
    run_it(2)
    return lookup_user(3)
PY
cat > "$NF/src/more.py" <<'PY'
max_conn = 5


def print_it(x):
    return x


def check_value(a, b):
    return a == b


def dump():
    print_it("max_conn")
    print_it("max_conn_b")


def test_like():
    check_value(max_conn, 2)
    check_value(max_conn, 3)


def build():
    table = {
        "alpha_key": 1,
        "beta_key": 2,
    }
    return table
PY
cat > "$NF/src/f.c" <<'CC'
void log_info(const char *s);
void f(void) {
    log_info("abspath");
    log_info("basename");
}
CC
cat > "$NF/rs/t.rs" <<'RS'
fn table_size() -> usize { 3 }
fn build() {
    assert_eq!(table_size(), 3);
    assert_eq!(table_size(), 4);
}
RS
cat > "$NF/go/init.go" <<'GO'
package g

func init() {
	Register("go_key_one", handlerOne)
	Register("go_key_two", handlerTwo)
}
func handlerOne() {}
func handlerTwo() {}
GO
cat > "$NF/go/set.go" <<'GO'
package g

func decide(x int) {
	if x > 0 {
		v.Set(Opt{
			Name: "kw_one",
			Kind: "kw_two",
		})
	}
}

var SecretTable = map[string]string{ // aws
	"aws_key_one": "a",
	"aws_key_two": "b",
}
GO
nf1(){ ( cd "$NF" || exit 1; "$BIN" "$NF" --no-cache "$@" </dev/null 2>/dev/null ); }
# T23 [P] the neighbours of `add a new argument to run_it`: the function being changed is no table, whatever the preposition or the noun
bad=""
for T in 'add a new argument to the run_it function' 'add a new argument for run_it' 'add a new argument in run_it' 'add a new parameter on run_it' 'add new logging inside run_it' \
         'add another retry around run_it' 'add a new test for run_it' 'adding new tests for lookup_user' 'implement a new overload of run_it' 'add a new caller of run_it' \
         'add a new argument to run_it and lookup_user' 'run_it returns the wrong row from the table' 'fix register allocation in run_it' 'reduce compile time of run_it' \
         'the users table is empty when lookup_user runs' 'add a new argument to `run_it`'; do
    O="$( nf1 "--for=$T" )"
    if [ -z "$O" ] || has "$( lits <<<"$O" )" 'shape="table"'; then bad="$bad [$T]"; fi
done
if [ -z "$bad" ]; then ok "T23 [P] a bare identifier prints only beside a real table row: 16 natural phrasings of a change to a function, no block"; else no "T23 false fires:$bad"; fi
# T23b [G] twin: a bare identifier with a real table row (T2's macro row) and a backticked or like-named sibling still print
if has "$( lits <<<"$( nf1 '--for=register a new conn like max_conn' )" )" 's="max_conn" shape="table"'; then ok "T23b [G] a sibling named after like prints without a table row"; else no "T23b sibling lost"; fi
if has "$( lits <<<"$( tr1 '--for=where is HashJoinNode registered' )" )" 'tbl="item"'; then ok "T23c [G] a bare identifier with a real table row prints"; else no "T23c bare word with a row lost"; fi
# T24 [P] a statement in a function body is no table row, in any language: no tbl= on a same-callee call in a Python, C or Rust body, or in a Go init
A="$( nf1 '--for=register a new conn like max_conn' )"; L="$( lits <<<"$A" )"
if has "$L" 'print_it(' && has "$L" 'check_value(' && ! has "$L" 'tbl='; then ok "T24 [P] Python: same-callee calls in function bodies print as sites, with no tbl="; else no "T24 python body rows: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
A="$( nf1 '--for=register `abspath`' )"; L="$( lits <<<"$A" )"
if has "$L" 'log_info("abspath")' && ! has "$L" 'tbl='; then ok "T24b [P] C: a call statement in a function body, no tbl="; else no "T24b c body: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
A="$( nf1 '--for=register `table_size`' )"; L="$( lits <<<"$A" )"
if has "$L" 'assert_eq!(table_size()' && ! has "$L" 'tbl='; then ok "T24c [P] Rust: a macro statement in a function body, no tbl="; else no "T24c rust body: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
A="$( nf1 '--for=register `go_key_one`' )"; L="$( lits <<<"$A" )"
if has "$L" 'Register("go_key_one"' && ! has "$L" 'tbl='; then ok "T24d [P] Go: a call in init() is a statement, no tbl="; else no "T24d go init: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
A="$( nf1 '--for=register `kw_one`' )"; L="$( lits <<<"$A" )"
if has "$L" 'Name: "kw_one"' && ! has "$L" 'tbl='; then ok "T24g [P] a key row in an options literal passed to a call in a function body: its opener is a statement, no tbl="; else no "T24g call-argument literal: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
# T24h [P] an opener with a trailing line comment is still the opener: a top level table row never reads as no opener ("item")
A="$( nf1 '--for=register `aws_key_one`' )"; L="$( lits <<<"$A" )"
if has "$L" 'tbl="var SecretTable = map[string]string{ // aws"'; then ok "T24h [P] a trailing comment on the opener line: tbl= names the opener, not item"; else no "T24h opener with a comment: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
cat > "$NF/py/script.py" <<'PY'
from run import run_it
reg("top_py_one", 1)
reg("top_py_two", 2)
run_it(1)
run_it(2)
if __name__ == "__main__":
    reg("main_key_one", 1)
    reg("main_key_two", 2)
PY
# T24i [P] neighbours the review did not name: a statement under `if __name__ == "__main__":` is no top level row; calls OF the anchor are no rows of it
A="$( nf1 '--for=register `main_key_one`' )"; L="$( lits <<<"$A" )"
if has "$L" 'reg("main_key_one"' && ! has "$L" 'tbl='; then ok "T24i [P] an indented statement with no opener is no \"item\" row"; else no "T24i main block: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
O="$( nf1 '--for=add a new test for run_it' )"; O2="$( nf1 '--for=fix register allocation in run_it' )"
if [ -n "$O" ] && [ -n "$O2" ] && ! has "$( lits <<<"$O" )" 'shape="table"' && ! has "$( lits <<<"$O2" )" 'shape="table"'; then ok "T24j [P] top level calls of the anchor (run_it(1); run_it(2)) are no table: a bare word prints nothing"; else no "T24j script calls read as a table"; fi
A="$( nf1 '--for=register `run_it`' )"; L="$( lits <<<"$A" )"
if has "$L" 's="run_it"' && ! has "$L" 'tbl='; then ok "T24k [P] backticked: its call sites print, with no tbl="; else no "T24k callee rows: $( grep -o 'tbl="[^"]*"' <<<"$L" | tr '\n' ' ' )"; fi
A="$( nf1 '--for=register `top_py_one`' )"; L="$( lits <<<"$A" )"
if has "$L" 'tbl="item"'; then ok "T24l [G] twin: a top level registration call whose key is the anchor keeps tbl=item"; else no "T24l top level registration lost: ${L:0:200}"; fi
# T24e [G] twin: a data table inside a function keeps its opener (a dict literal assigned in a Python body)
A="$( nf1 '--for=register `alpha_key`' )"; L="$( lits <<<"$A" )"
if has "$L" 'tbl="table = {"'; then ok "T24e [G] twin: a dict literal in a function body keeps tbl= (its opener is an assignment)"; else no "T24e in-function table lost: ${L:0:300}"; fi
if has "$( lits <<<"$( tr1 '--for=add a new function; use `abspath` as the model' )" )" 'tbl="baseFunctions := map[string]Function{"'; then ok "T24f [G] twin: a Go map literal in a method keeps tbl="; else no "T24f go local map lost"; fi
# T25 [P] the capped note's legend is true when the skipped anchor WAS scanned and had sites (the byte cap), and still true for a walk that found none
# AF1-fix (2026-11-18): two ~20 KB <lit> elements make this a two-page answer (src/forpages.h): the cap arms read the WHOLE answer
A="$( cd "$BL" || exit 1; "$BIN" "$BL" --no-cache '--for=register `cap_anchor_one` `cap_anchor_two` `cap_anchor_three`' --page-bytes=0 </dev/null 2>/dev/null )"
if has "$A" '<lit_capped' && ! has "$A" 'none found a source site' && has "$A" 'no room'; then ok "T25 [P] the byte-cap skip is not described as 'none found a source site'"; else no "T25 legend: $( grep -o '<!-- ripwire for lit: lit_capped[^>]*>' <<<"$A" | cut -c1-400 )"; fi
# T26 [P] a fourth anchor is counted, never dropped silently; anchors with no site do not eat the slots of one that has
A="$( tr1 '--for=register `abspath` `basename` `concat` `Each`' )"
if [ "$( grep -o '<lit s=' <<<"$A" | wc -l | tr -d ' ' )" = "3" ] && has "$A" '<lit_capped scanned="3" skipped="1" next="--grep=Each"'; then ok "T26 [P] the fourth anchor: three scanned, one skipped, next= names it"; else no "T26 fourth anchor: $( grep -o '<lit_capped[^>]*>' <<<"$A" )"; fi
A="$( tr1 '--for=register `no_a_thing` `no_b_thing` `no_c_thing` `abspath`' )"
if has "$A" 's="abspath"' || ( has "$A" '<lit_capped' && has "$A" 'next="--grep=abspath"' ); then ok "T27 [P] anchors with no site never make a later one vanish: it prints or next= names it"; else no "T27 silent drop: $( grep -o '<lit[_a-z]* [^>]*>' <<<"$A" | cut -c1-160 | tr '\n' ' ' )"; fi

# T28-T37 (fix round 2; RED on 5bbee3cb where [P]): tbl= is an allowlist of proven openers, per language. Every arm first needs the anchor's own <lit>, so a crash or an empty answer is red.
AL="$TMP/allow"; mkdir -p "$AL/py" "$AL/web" "$AL/rs/src" "$AL/go" "$AL/cc" "$AL/java"
cat > "$AL/py/neg.py" <<'PY'
def compute(a, b):
    return a

y = compute(
    neg_py_call,
    other_a,
)
z = compute(
    neg_py_call,
    other_b,
)
compute(1, k=[
    "neg_py_kwarg",
    "other_c",
])
def inner():
    v = compute(
        neg_py_infn,
        other_d,
    )
    return v
with open("x") as f:
    compute(neg_py_with, 1)
    compute(neg_py_with, 2)
PY
cat > "$AL/py/pos.py" <<'PY'
PLAIN = {
    "pos_py_dict": 1,
    "other": 2,
}
NAMES = (
    "pos_py_tuple",
    "other",
)
TYPED: dict[str, int] = {
    "pos_py_typed": 1,
    "other": 2,
}
FROZEN = frozenset({
    "pos_py_frozen",
    "other",
})
OUTER = {
    "a": {
        "pos_py_nested": 1,
        "other": 2,
    },
}
EARLY = {
    "a": 1,
}
REAL = {  #real
    "pos_py_comment": 1,
    "other": 2,
}
def build():
    table = {
        "pos_py_infn": 1,
        "other": 2,
    }
    return table
PY
cat > "$AL/web/neg.ts" <<'TS'
declare const describe: any, app: any, createApp: any;
function log_it(x: any) { return x; }
function neg_ts_new() { return 1; }
function pos_ts_export() { return 1; }
class Hono<E> { constructor(o: any) {} }
const clone = new Hono<E>({
  neg_ts_new: 1,
  other: 2,
});
const made = createApp({
  neg_ts_app: 1,
  other: 2,
});
describe("x", () => {
  log_it(neg_ts_cb);
  log_it(neg_ts_cb);
  log_it({
    neg_ts_cbkey: 1,
    other: 2,
  });
});
app.get('/x', (req, res) => {
  log_it(neg_ts_route);
  log_it(neg_ts_route);
});
(function () {
  log_it(neg_ts_iife, 1);
  log_it(neg_ts_iife, 2);
})();
for (let i = 0; i < 1; i++) {
  neg_ts_for,
  other,
}
const mapped = [1, 2].map(x => {
  neg_ts_map: 1,
  other: 2,
});
export interface Options {
  neg_ts_iface: number;
  other: number;
}
export type T2 = {
  neg_ts_type: string;
  other: string;
};
class Field {
  neg_ts_field: number;
  other: number;
}
export type Long<
  A
> = {
  neg_ts_long: A;
  other: A;
};
TS
cat > "$AL/web/pos.ts" <<'TS'
export const EXPORTED = {
  pos_ts_export: 1,
  other: 2,
};
export default {
  pos_ts_default: 1,
  other: 2,
};
const ARR: Row[] = [
  { name: "pos_ts_arr", n: 1 },
  { name: "other", n: 2 },
];
const FROZEN = Object.freeze({
  pos_ts_frozen: 1,
  other: 2,
});
const MAP = new Map([
  ["pos_ts_map", 1],
  ["other", 2],
]);
export enum Kind {
  PosTsEnum,
  Other,
}
export const OPTS: Opt[] = [
  {
    pos_ts_deep: "x",
    other: 1,
  },
];
TS
cat > "$AL/rs/src/neg.rs" <<'RS'
pub struct MapState {
    neg_rs_field: u32,
    other: u32,
}
pub enum Change {
    New {
        neg_rs_variant: u32,
        other: u32,
    },
    Old,
}
impl MapState {
    fn wrapper(&self) {
        let w = wrap_it(
            neg_rs_arg,
            other,
        );
        assert_eq!(
            neg_rs_assert,
            other,
        );
    }
}
RS
cat > "$AL/rs/src/pos.rs" <<'RS'
pub const TABLE: &[(&str, u32)] = &[
    ("pos_rs_const", 1),
    ("other", 2),
];
pub static M: [Row; 2] = [
    Row { key: pos_rs_static, n: 1 },
    Row { key: other, n: 2 },
];
const L: Foo = Foo {
    pos_rs_struct: 1,
    other: 2,
};
fn fill() {
    bind_it! {
        PosRsMacro,
        Other,
    };
    let v = vec![
        pos_rs_vec,
        other,
    ];
    let f = Foo {
        neg_rs_lit: 1,
        other: 2,
    };
    let rows = [
        Item::Tab {
            neg_rs_nested: 1,
            other: 2,
        },
        Item::Tab {
            neg_rs_nested: 3,
            other: 4,
        },
    ];
}
RS
cat > "$AL/go/g.go" <<'GO'
package g

var Plain = map[string]string{ // aws
	"pos_go_map": "a",
	"other":      "b",
}
var Funcs = map[string]func() error{
	"pos_go_func": nil,
	"other":       nil,
}
var Conf = Options{
	PosGoStruct: 1,
	Other:       2,
}
var Gates = map[string]Spec{
	"a": {
		PosGoNested: 1,
		Other:       2,
	},
}

func build() []string {
	opt := res.Options{
		NegGoOpt: 1,
		Other:    2,
	}
	use(opt)
	return []string{
		"pos_go_ret",
		"other",
	}
}
GO
cat > "$AL/cc/t.cpp" <<'CC'
#include <array>
static const struct R first[] = {
    { "a", 1 },
};
static const struct R real_table[] = { /* the real table */
    { "pos_c_comment", 1 },
    { "other", 2 },
};
static const struct R allman[] =
{
    { "pos_c_allman", 1 },
    { "other", 2 },
};
static constexpr std::array<const char*, 2> kNames{
    "pos_cc_brace",
    "other",
};
constexpr auto kMore = std::to_array<const char*>( {
    "pos_cc_toarray",
    "other",
} );
struct Decl {
    neg_c_field: 1,
    other: 2,
};
void go() {
    instance = std::make_unique<Pool>(
        neg_cc_arg,
        other,
    );
}
wrap(first, {
    neg_cc_closed: 1,
    other: 2,
});
namespace ns {
    REGISTER_IT(pos_cc_ns);
    REGISTER_IT(other);
}
CC
cat > "$AL/cc/x.cpp" <<'CC'
static const char* decoy = R"(
)";
DECLARE_EARLY(UInt64, early_row, 1, R"(
closed text
)", 0)
#define SETTINGS(DECLARE) \
    DECLARE(UInt64, first_row, 1, R"(
text at column 0 (
)", 0) \
    DECLARE(UInt64, pos_cc_xmacro, 2, R"(
more text
)", 0) \

CC
cat > "$AL/java/J.java" <<'JV'
class J {
    static final String[] NAMES = new String[] {
        "pos_java_arr",
        "other",
    };
    static final Object M = List.of(
        "pos_java_listof",
        "other",
        "third"
    );
}
JV
alq(){ ( cd "$AL" || exit 1; "$BIN" "$AL" --no-cache "--for=$1" </dev/null 2>/dev/null ); }
alcheck(){ # anchor, then the tbl= the rows must carry, or - for none
    local L T
    L="$( lits <<<"$( alq "register \`$1\`" )" )"
    if ! has "$L" "s=\"$1\" shape=\"table\""; then printf '%s no <lit>; ' "$1"; return 1; fi
    T="$( grep -o ' tbl="[^"]*"' <<<"$L" | sed -e 's/^ tbl="//' -e 's/"$//' | sort -u | tr '\n' '|' )"
    if [ "$2" = "-" ]; then [ -z "$T" ] && return 0; else [ "$T" = "$2|" ] && return 0; fi
    printf '%s tbl=[%s]; ' "$1" "$T"; return 1
}
albatch(){ # label, then anchor/expected pairs
    local label="$1" msg=""; shift
    while [ "$#" -gt 1 ]; do msg="$msg$( alcheck "$1" "$2" )"; shift 2; done
    if [ -z "$msg" ]; then ok "$label"; else no "$label: $msg"; fi
}
albatch "T28 [P] M1 a call's arguments and an option literal are no table: py, ts, rust, c++, go" \
    neg_py_call - neg_py_kwarg - neg_py_infn - neg_ts_new - neg_ts_app - neg_rs_arg - neg_rs_assert - neg_cc_arg - NegGoOpt - neg_rs_lit - neg_rs_nested -
albatch "T29 [P] M2 code in a top level callback, block or iife is no table" \
    neg_ts_cb - neg_ts_cbkey - neg_ts_route - neg_ts_iife - neg_ts_for - neg_ts_map - neg_py_with -
albatch "T30 [P] M3 a declaration is no table: struct, enum variant fields, interface, type alias, class field, multi-line generic" \
    neg_rs_field - neg_rs_variant - neg_ts_iface - neg_ts_type - neg_ts_field - neg_ts_long - neg_c_field -
albatch "T31 [P] M4 a closer ends the walk: a row never names a closed table; a comment on the opener line; a raw string's lines are text" \
    pos_c_comment 'static const struct R real_table[] = { /* the real table */' pos_py_comment 'REAL = {  #real' neg_cc_closed - pos_cc_xmacro '#define SETTINGS(DECLARE) \'
albatch "T32 [P] M5 export and pub tables keep their opener" \
    pos_ts_export 'export const EXPORTED = {' pos_ts_default 'export default {' pos_rs_const 'pub const TABLE: &amp;[(&amp;str, u32)] = &amp;[' pos_rs_static 'pub static M: [Row; 2] = ['
albatch "T33 [G] twins, one proven shape per language: py dict, tuple, annotated, wrapper, nested; ts array, freeze, Map, enum, deep; rust struct, macro, vec; go map, func map, struct, nested, return; c++ brace init, to_array, Allman, namespace macro; java array, List.of" \
    pos_py_dict 'PLAIN = {' pos_py_tuple 'NAMES = (' pos_py_typed 'TYPED: dict[str, int] = {' pos_py_frozen 'FROZEN = frozenset({' pos_py_nested 'OUTER = {' pos_py_infn 'table = {' \
    pos_ts_arr 'const ARR: Row[] = [' pos_ts_frozen 'const FROZEN = Object.freeze({' pos_ts_map 'const MAP = new Map([' PosTsEnum 'export enum Kind {' pos_ts_deep 'export const OPTS: Opt[] = [' \
    pos_rs_struct 'const L: Foo = Foo {' PosRsMacro 'bind_it! {' pos_rs_vec 'let v = vec![' \
    pos_go_map 'var Plain = map[string]string{ // aws' pos_go_func 'var Funcs = map[string]func() error{' PosGoStruct 'var Conf = Options{' PosGoNested 'var Gates = map[string]Spec{' pos_go_ret 'return []string{' \
    pos_cc_brace 'static constexpr std::array&lt;const char*, 2&gt; kNames{' pos_cc_toarray 'constexpr auto kMore = std::to_array&lt;const char*&gt;( {' pos_c_allman 'static const struct R allman[] = {' pos_cc_ns 'item' \
    pos_java_arr 'static final String[] NAMES = new String[] {' pos_java_listof 'static final Object M = List.of('
# T34 [P] the false fire M1 made: a bare word whose only "row" is a call's option literal prints nothing; twin: a bare word with a real row prints
Q="$( alq 'add a new test for neg_ts_new' )"
if [ -n "$Q" ] && ! has "$Q" 'shape="table"'; then ok "T34 [P] a bare word beside an option literal only: no block"; else no "T34 false fire or empty answer: ${#Q} B"; fi
Q="$( alq 'where is pos_ts_export registered' )"
if has "$Q" 's="pos_ts_export" shape="table"' && has "$Q" 'tbl="export const EXPORTED = {"'; then ok "T34b [P] twin: a bare word with an exported table row prints"; else no "T34b bare word lost its row"; fi
# T35 [P] M6 past the rank cap: read= says how many sites were read; a bare anchor is named in <lit_capped>, never nothing; twin: under the cap, no read=
RK="$TMP/rk"; mkdir -p "$RK/aaa" "$RK/zzz"
{ printf 'def big_key():\n    return 1\n\ndef use():\n'; for i in $( seq 1 4302 ); do printf '    x%s = big_key() + %s\n' "$i" "$i"; done; } > "$RK/aaa/many.py"
printf 'REG = {\n    "big_key": 1,\n    "other": 2,\n}\nSMALL = {\n    "small_key": 1,\n    "other": 2,\n}\ndef small_key():\n    return 1\n' > "$RK/zzz/table.py"
rkq(){ ( cd "$RK" || exit 1; "$BIN" "$RK" --no-cache "--for=$1" </dev/null 2>/dev/null ); }
Q="$( rkq 'register a new key like big_key' )"
if has "$Q" 's="big_key" shape="table"' && has "$Q" 'read="4096"' && has "$Q" 'read=N: only the first N'; then ok "T35 [P] a firm anchor past the rank cap says read=4096"; else no "T35 read= missing: $( grep -o '<lit [^>]*>' <<<"$Q" | cut -c1-200 )"; fi
Q="$( rkq 'add a new test for big_key' )"
if has "$Q" '<lit_capped' && has "$Q" 'next="--grep=big_key"' && has "$Q" 'too many sites'; then ok "T35b [P] a bare anchor past the rank cap with no row read is named in <lit_capped>"; else no "T35b silent: ${#Q} B, $( grep -o '<lit[_a-z]* [^>]*>' <<<"$Q" | cut -c1-200 )"; fi
Q="$( rkq 'register a new key like small_key' )"
if has "$Q" 's="small_key" shape="table"' && ! has "$( grep -o '<lit [^>]*>' <<<"$Q" )" 'read='; then ok "T35c [G] twin: under the cap, no read="; else no "T35c read= on a small anchor"; fi
# T36 [P] M7 the only table row, in a secondary directory, past 32 other sites: it prints, first
W2="$TMP/w2"; mkdir -p "$W2/integration" "$W2/src" "$W2/lib"
printf 'REG = {\n    "w2_key": 1,\n    "other": 2,\n}\n' > "$W2/integration/reg.py"
{ printf 'def w2_key():\n    return 1\n\ndef use():\n'; for i in $( seq 1 42 ); do printf '    y%s = w2_key() + %s\n' "$i" "$i"; done; } > "$W2/src/a.py"
printf 'LIB = {\n    "w3_key": 1,\n    "other": 2,\n}\n' > "$W2/lib/own.py"; printf 'DOC = {\n    "w3_key": 1,\n    "other": 2,\n}\n' > "$W2/integration/doc.py"
w2q(){ ( cd "$W2" || exit 1; "$BIN" "$W2" --no-cache "--for=$1" </dev/null 2>/dev/null ); }
Q="$( w2q 'register a new key like w2_key' )"
if has "$( grep -m1 -o '<ls [^>]*>' <<<"$Q" )" 'tbl="REG = {"' && has "$Q" 'capped="1"'; then ok "T36 [P] table rows first: the only table row prints first, past the row cap"; else no "T36 table row lost: $( grep -m1 -o '<ls [^>]*>' <<<"$Q" | cut -c1-200 )"; fi
# T36b [G] among table rows the product's own still comes before a secondary path
Q="$( w2q 'register `w3_key`' )"
if has "$( grep -m1 -o '<ls [^>]*>' <<<"$Q" )" 'tbl="LIB = {"' && has "$Q" 'tbl="DOC = {"'; then ok "T36b [G] twin: among table rows, the product's own first"; else no "T36b secondary order: $( grep -o '<ls [^>]*>' <<<"$Q" | cut -c1-160 | tr '\n' ' ' )"; fi
# T37 [P on a removed redaction] the opener is raw source text: a credential on it is redacted; twin --no-redact keeps it verbatim, so the arm reads the attribute it means to
RAWK="AKIA""IOSFODNN7EXAMPLE"; RDX="$TMP/rdx"; mkdir -p "$RDX"
printf 'TOKS = {  # %s\n    "rd_key": 1,\n    "other": 2,\n}\n' "$RAWK" > "$RDX/t.py"
Q="$( cd "$RDX" || exit 1; "$BIN" "$RDX" --no-cache '--for=register `rd_key`' </dev/null 2>/dev/null )"; QN="$( cd "$RDX" || exit 1; "$BIN" "$RDX" --no-cache --no-redact '--for=register `rd_key`' </dev/null 2>/dev/null )"
if has "$Q" ' tbl="TOKS = {' && ! has "$Q" "$RAWK" && has "$QN" "tbl=\"TOKS = {  # $RAWK"; then ok "T37 [G] a credential on the opener line is redacted in tbl=; --no-redact keeps it"; else no "T37 opener redaction: $( grep -o ' tbl="[^"]*"' <<<"$Q" )"; fi
# T38 (fix round 3; killed the mutants call-in-fn and enum-any-row, which T24/T30 let survive): a call row in a list a function builds is a statement, no row;
# a struct variant of an enum is a declaration, no row. Twins: the same calls in a top level list, and unit variants, keep their opener. Each needs the anchor's <lit>.
MV="$TMP/mv"; mkdir -p "$MV"
printf 'def setup():\n    handlers = [\n        make("cf_key", 1),\n        make("other", 2),\n    ]\n    return handlers\n\ndef cf_key():\n    pass\n' > "$MV/a.py"
printf 'TOP = [\n    make("cg_key", 1),\n    make("other", 2),\n]\n\ndef cg_key():\n    pass\n' > "$MV/b.py"
printf 'pub enum Ev {\n    Plain,\n    EvKey { ev_key: u8, other: u8 },\n    Other { ev_key: u8, other: u8 },\n}\npub enum Ew {\n    ew_key,\n    other,\n}\nfn ev_key() {}\nfn ew_key() {}\n' > "$MV/ev.rs"
mvq(){ ( cd "$MV" || exit 1; "$BIN" "$MV" --no-cache "--for=$1" </dev/null 2>/dev/null ); }
Q="$( mvq 'register a new handler like `cf_key`' )"; Q2="$( mvq 'register a new handler like `cg_key`' )"
if has "$Q" 's="cf_key" shape="table"' && ! has "$Q" ' tbl="' && has "$Q2" 'tbl="TOP = ["'; then ok "T38 [P] calls in a list a function builds are statements, no tbl=; twin: the top level list keeps TOP = ["
else no "T38 call in a function list: $( grep -o '<ls [^>]*>' <<<"$Q$Q2" | cut -c1-160 | tr '\n' ' ' )"; fi
Q="$( mvq 'add a new event like `ev_key`' )"; Q2="$( mvq 'add a new event like `ew_key`' )"
if has "$Q" 's="ev_key" shape="table"' && ! has "$Q" ' tbl="' && has "$Q2" 'tbl="pub enum Ew {"'; then ok "T38b [P] an enum's struct variant is a declaration, no tbl=; twin: a unit variant keeps its enum"
else no "T38b enum variant: $( grep -o '<ls [^>]*>' <<<"$Q$Q2" | cut -c1-160 | tr '\n' ' ' )"; fi

# T39-T42 (fix round 4; RED on d23529d9 where [P]). Each alcheck first needs the anchor's own <lit>, so a crash or an empty answer is red.
mkdir -p "$AL/web4" "$AL/py4" "$AL/rs4/src" "$AL/go4" "$AL/cc4" "$AL/java4"
cat > "$AL/web4/arrow.ts" <<'TS'
export const normalizeLang = (
  n1_typed: string,
  options: DetectorOpts,
): string => {
  return n1_typed;
};
export const useThing = (
  n1_untyped,
  other_arrow,
) => {
  return n1_untyped + other_arrow;
};
const pick = (
  n1_local: string,
  other: number,
) => n1_local;
function n1_typed() {}
function n1_untyped() {}
function n1_local() {}
TS
cat > "$AL/web4/view.jsx" <<'JS'
export function View() {
  return (
    n1_jsx,
    other
  );
}
JS
cat > "$AL/web4/syms.js" <<'JS'
const {
  n2_sym,
  n2_other,
} = require('./symbols')
const  {
  n2_spaced,
  n2_other2,
} = require('./symbols')
JS
cat > "$AL/web4/symbols.js" <<'JS'
const keys = {
  n2_sym: Symbol('n2'),
  n2_other: Symbol('other'),
}
module.exports = keys
JS
cat > "$AL/web4/opts.ts" <<'TS'
export class Router {
  clone() {
    const opts = {
      n3_opt: this.n3_opt,
      strict: this.strict,
    };
    return new Router(opts);
  }
  make() {
    return {
      n3_ret: 1,
      strict: 2,
    };
  }
  n3_opt() {}
  n3_ret() {}
}
export const TOP_OPTS = {
  n3_top: 1,
  strict: 2,
};
TS
cat > "$AL/py4/t.py" <<'PY'
def build():
    pairs = (
        "n1_py_local_tuple",
        "other",
    )
    return pairs
PY
cat > "$AL/rs4/src/p.rs" <<'RS'
pub const PAIR: (u32, u32) = (
    n1_rs_tuple,
    other,
);
fn n1_rs_tuple() -> u32 { 1 }
RS
cat > "$AL/go4/p.go" <<'GO'
package p

var sum = (
	n1_go_paren,
	other)

func n1_go_paren() int { return 1 }
GO
cat > "$AL/cc4/p.c" <<'CC'
void fill(void) {
    static const char *names[] = {
        "n3_c_local",
        "other",
    };
}
CC
cat > "$AL/java4/S.java" <<'JV'
class S {
    static {
        register(n2_java_static);
        register(other);
    }
    static void n2_java_static() {}
}
JV
albatch "T39 [P] N1 \`= (\` holds data only in Python: a TS/JS arrow function's parameters (typed, untyped, local), a JSX return, a Rust tuple const and a Go parenthesised expression get no tbl=" \
    n1_typed - n1_untyped - n1_local - n1_jsx - n1_rs_tuple - n1_go_paren -
albatch "T39b [G] twins: a Python tuple keeps its opener, at top level (T33's NAMES = ( ) and in a function body" \
    pos_py_tuple 'NAMES = (' n1_py_local_tuple 'pairs = ('
Q="$( alq 'add a new option like n1_typed' )"
if [ -n "$Q" ] && ! has "$Q" ' tbl="'; then ok "T39c [P] natural wording (add a new option like X): no tbl= on an arrow function's parameters"; else no "T39c arrow parameters: ${#Q} B $( grep -o ' tbl="[^"]*"' <<<"$Q" | tr '\n' ' ' )"; fi
albatch "T40 [P] N2 a declaration names something before {: JS destructuring (const {, const  {) and a Java static initialiser are no Root opener" \
    n2_spaced - n2_java_static -
Q="$( alq 'register a new symbol like `n2_sym`' )"
if has "$Q" 's="n2_sym" shape="table"' && has "$( grep -m1 -o '<ls [^>]*>' <<<"$Q" )" 'tbl="const keys = {"' && ! has "$Q" 'tbl="const {"'; then ok "T40b [P] the registry ranks first; the destructuring import carries no tbl="
else no "T40b registry order: $( grep -o '<ls [^>]*>' <<<"$Q" | cut -c1-160 | tr '\n' ' ' )"; fi
albatch "T41 [P] N3 an object literal a TS/JS function builds (const opts = {, return {) is a call's options or a value, no tbl=" \
    n3_opt - n3_ret -
albatch "T41b [G] twins: a top level TS object, a Python dict and a C array in a function body keep their opener" \
    n3_top 'export const TOP_OPTS = {' pos_py_infn 'table = {' n3_c_local 'static const char *names[] = {'
# T42 [P] CodeRabbit: an anchor read for a table row that found none (too many sites) costs one scan, not two: three anchors after it still print
printf 'MORE = {\n    "rk_two": 1,\n    "rk_three": 2,\n    "rk_four": 3,\n}\ndef rk_two():\n    return 1\ndef rk_three():\n    return 1\ndef rk_four():\n    return 1\n' > "$RK/zzz/more.py"
Q="$( rkq 'add a new test for big_key like rk_two alongside rk_three following rk_four' )"
if has "$Q" '<lit_capped scanned="4" skipped="1" next="--grep=big_key"' && has "$Q" 's="rk_four"'; then ok "T42 [P] the unread anchor is one scan: three more anchors print, <lit_capped> scanned=4 skipped=1"
else no "T42 unread anchor counted twice: $( grep -o '<lit[_a-z]* [^>]*>' <<<"$Q" | cut -c1-120 | tr '\n' ' ' )"; fi

# ── D (lane LIT-SITE-DECOY; [P] RED on base 6bae81c6, fixture built at runtime): the sites are ordered by nearness to the answer above the block
# (its rows and bodies, and the literal's own source definitions: same file, same directory, one call away) and, when they do not all fit, the far
# ones are cut with a disclosed count (lit_cut=) and next= offers a grep follow-up. A CI, vendored or generated copy is no row beside a product site. ──
DF="$TMP/dfix"; mkdir -p "$DF/src/core" "$DF/src/fuzz/gen" "$DF/aaa/scripts" "$DF/zzz/far" "$DF/src/t1" "$DF/zzz/home" "$DF/static/js" "$DF/tests" "$DF/web/min"
cat > "$DF/src/core/settings.cpp" <<'CC'
#define COMMON_SETTINGS(DECLARE) \
    DECLARE(SlotCount, worker_slots, 0, "the worker slots") \
    DECLARE(QueueDepth, queue_depth, 16, "the queue depth") \
    DECLARE(MinRows, min_rows, 1, "min rows")
CC
cat > "$DF/src/core/settings.h" <<'CC'
struct CoreSettings {
    int slots;
};
int worker_slots(const CoreSettings& s) { return s.slots; }
int queue_depth() { return 16; }
int min_rows() { return 1; }
int near_knob() { return 1; }
CC
cat > "$DF/src/core/knobtable.cpp" <<'CC'
static std::unordered_map<std::string, int> coreKnobs = {
    {"near_knob", 3},
    {"core_knob", 4},
};
CC
{ for i in $( seq 1 40 ); do printf 'int near_reader_%s() { return getSetting("near_knob"); }\n' "$i"; done; } > "$DF/src/core/near.cpp"
printf 'int far_one() { return getSetting("near_knob"); }\n' > "$DF/zzz/far/one.cpp"
cat > "$DF/src/core/defaults.cpp" <<'CC'
int slotsDefault() {
    return lookupSetting("worker_slots");
}
int depthDefault() {
    return lookupSetting("queue_depth");
}
CC
cat > "$DF/src/fuzz/gen/session.cpp" <<'CC'
static std::unordered_map<std::string, int> fuzzSettings = {
    {"worker_slots", 1},
    {"min_rows", 2},
};
CC
cat > "$DF/aaa/scripts/ci_jobs.py" <<'PY'
WORKER_OVERRIDE = "worker_slots"
def run_job():
    return {"worker_slots": 4}
PY
# far readers: 40 one-line functions, so the 46 sites of worker_slots do not fit the 32 rows; far_knob's and home_knob's sites stand here too
{ for i in $( seq 1 40 ); do printf 'int far_reader_%s() { return getSetting("worker_slots") + getSetting("far_knob") + getSetting("home_knob"); }\n' "$i"; done; } > "$DF/zzz/far/readers.cpp"
cat > "$DF/zzz/far/knobs.cpp" <<'CC'
static std::unordered_map<std::string, int> farKnobs = {
    {"far_knob", 1},
    {"other_knob", 2},
};
CC
cat > "$DF/tests/knobs_test.cpp" <<'CC'
int far_knob() { return 1; }
int home_knob() { return 1; }
CC
cat > "$DF/src/t1/aux.cpp" <<'CC'
static std::unordered_map<std::string, int> auxKnobs = {
    {"home_knob", 1},
    {"aux_knob", 2},
};
CC
cat > "$DF/zzz/home/knobs.cpp" <<'CC'
static std::unordered_map<std::string, int> homeKnobs = {
    {"home_knob", 1},
    {"main_knob", 2},
};
static std::unordered_map<std::string, int> homeKnobsV2 = {
    {"home_knob", 3},
};
int readHomeA() { return getSetting("home_knob"); }
int readHomeB() { return getSetting("home_knob") + 1; }
int readHomeC() { return getSetting("home_knob") + 2; }
CC
cat > "$DF/static/js/pool.js" <<'JS'
function vendoredPool() { return config("ONLY_STATIC_KEY") + config("queue_depth"); }
JS
cat > "$DF/src/core/copy_settings.cpp" <<'CC'
#define COPY_SETTINGS(DECLARE) \
    DECLARE(Int, copy_knob, 3, "the copy knob")
CC
printf 'int copy_knob() { return 3; }\n' > "$DF/src/core/copy.h"
printf 'function copiedPool() { return config("copy_knob"); }\n' > "$DF/web/min/pool.js"   # a minified copy (vendor/ is pruned from the crawl)
dq(){ ( cd "$DF" || exit 1; "$BIN" "$DF" --no-cache "--for=$1" </dev/null 2>/dev/null ); }
rows(){ grep -o '<ls p="[^"]*" l="[0-9]*"' | sed 's/<ls p="//; s/" l="/:/; s/"$//'; }

A="$( dq 'worker_slots default' )"; L="$( lits <<<"$A" )"
first="$( rows <<<"$L" | head -1 )"
# D1 [P] proximity order: the table row near the answer's anchor (settings.h defines worker_slots) ranks before the fuzz table row the old string-first order put first
if [ "$first" = "src/core/settings.cpp:2" ]; then ok "D1 [P] the table row near the answer's anchor is the first row"; else no "D1 first row: $first"; fi
# D2 [P] the cap: 46 sites do not fit 32 rows and three stand near the anchor, so the far ones (another table, CI script, far readers) are cut and counted
n_far="$( rows <<<"$L" | grep -c -E '^(src/fuzz|aaa/|zzz/)' )"
if has "$L" 'src="46" shown="3" capped="1"' && has "$L" 'lit_cut="43"' && [ "$n_far" = "0" ] \
   && has "$L" '<ls p="src/core/defaults.cpp" l="2"' && has "$L" '<ls p="src/core/settings.h" l="4"'; then
    ok "D2 [P] capped: near rows only (settings.cpp, settings.h, defaults.cpp), lit_cut=43 counts the far ones"
else no "D2 cap: far rows=$n_far $( grep -o '<lit [^>]*>' <<<"$L" )"; fi
# D3 [P] both cut legends explain the grep follow-up. The default call prints these cut sites.
if has "$L" 'comment="0" test="0" doc="0"' && has "$A" 'vendored copies; next= lists all. -->'; then
    ok 'D3a the compact cut legend keeps its original bytes with zero other hits'
else no 'D3a the compact cut legend changed with zero other hits'; fi
printf 'worker_slots\n' > "$DF/manual.md"
A="$( dq 'worker_slots default' )"; L="$( lits <<<"$A" )"
G="$( cd "$DF" && "$BIN" "$DF" --no-cache --grep=worker_slots </dev/null 2>/dev/null )"
nleg="$( grep -o 'lit_cut=N sites not rows' <<<"$A" | wc -l | tr -d ' ' )"
FL="$( cd "$DF" && "$BIN" "$DF" --no-cache '--for=worker_slots default' --legend=full </dev/null 2>/dev/null )"
if [ "$nleg" = "1" ] && has "$A" "vendored copies. $literalGrepHint" && has "$L" 'doc="1"' && has "$L" 'next="--grep=worker_slots"' \
   && has "$G" 'src/fuzz/gen/session.cpp' && has "$G" 'aaa/scripts/ci_jobs.py' && has "$G" 'zzz/far/readers.cpp'; then
    ok "D3 [P] lit_cut legend once; next= --grep=worker_slots lists the cut sites (fuzz table, CI script, far readers)"
else no "D3 next line: legend x$nleg; grep ${#G} B"; fi
if has "$FL" 'lit_cut=N (printed when the cut moved a row): N read sites not rows' && has "$FL" "the reserve holds is kept. $literalGrepHint" \
   && ! has "$FL" 'lit_cut=N sites not rows'; then ok 'D3b [P] the full cut legend carries its own all-tier grep hint'
else no "D3b full legend: $( grep -o '<!-- ripwire for lit: [a-z ]*' <<<"$FL" | tr '\n' '|' )"; fi
rm "$DF/manual.md"
# D4 [P] an authored static/ file (Django's admin JS) is product code, not a copy: every site fits, so nothing is cut and its row stays (rv F6)
Q="$( lits <<<"$( dq 'queue_depth default' )" )"
if has "$Q" 's="queue_depth" shape="table"' && has "$Q" '<ls p="static/js/pool.js"' && ! has "$Q" 'lit_cut='; then ok "D4 [P] uncapped: the authored static/ row stays, nothing cut"
else no "D4 static row: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | tr '\n' ' ' )"; fi
# D4c [P] an uncapped block is only reordered: a minified copy (min/) stays a row, listed after the product rows, no lit_cut (rv F6, CR 4460661562)
Q="$( lits <<<"$( dq 'copy_knob default' )" )"
if [ "$( rows <<<"$Q" | tr '\n' ' ' )" = "src/core/copy_settings.cpp:2 src/core/copy.h:1 web/min/pool.js:1 " ] && ! has "$Q" 'lit_cut='; then ok "D4c [P] uncapped: the minified copy is listed last, not cut"
else no "D4c vendored uncapped: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | tr '\n' ' ' )"; fi
# D4b [G] twin: a literal met only in the static/ copy keeps its row (no product site to prefer)
Q="$( lits <<<"$( dq 'ONLY_STATIC_KEY' )" )"
if has "$Q" '<ls p="static/js/pool.js"' && ! has "$Q" 'lit_cut='; then ok "D4b [G] a literal only in static/ keeps its row, nothing cut"; else no "D4b static-only: ${Q:0:300}"; fi
# D5 [G] twin, unchanged: every site fits and stands near (queue_depth minus the static copy is D4); min_rows: two tables, all fit: both rows, no cut
Q="$( lits <<<"$( dq 'min_rows default' )" )"
if has "$Q" '<ls p="src/core/settings.cpp" l="4"' && has "$Q" '<ls p="src/fuzz/gen/session.cpp" l="3"' && ! has "$Q" 'lit_cut=' && ! has "$Q" 'read sites not rows'; then
    ok "D5 [G] all sites fit: both tables listed, no lit_cut, no cut legend"
else no "D5 uncapped twin: $( rows <<<"$Q" | tr '\n' ' ' )"; fi
# D5b [P] the order when every site fits: the table row near the answer's anchor (settings.cpp, beside settings.h's min_rows) before the far fuzz table row
if [ "$( rows <<<"$Q" | head -2 | tr '\n' ' ' )" = "src/core/settings.cpp:4 src/fuzz/gen/session.cpp:3 " ]; then ok "D5b [P] uncapped: the near table row is listed before the far one"
else no "D5b uncapped order: $( rows <<<"$Q" | tr '\n' ' ' )"; fi
# D6 [G] twin: nothing stands near the answer (far_knob is defined only in a test file) and one table: the capped block is the old one, no cut
Q="$( lits <<<"$( dq 'far_knob default' )" )"
want="$( { echo zzz/far/knobs.cpp:2; for i in $( seq 1 31 ); do echo "zzz/far/readers.cpp:$i"; done; } | tr '\n' ' ' )"
if has "$Q" 's="far_knob" shape="table"' && has "$Q" 'shown="32" capped="1"' && ! has "$Q" 'lit_cut=' && [ "$( rows <<<"$Q" | tr '\n' ' ' )" = "$want" ]; then
    ok "D6 [G] no anchor near and one table: the old 32 rows in the old order (the table row, then readers.cpp 1-31), no lit_cut"
else no "D6 unanchored twin: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -3 | tr '\n' ' ' )"; fi
# D8 [G] twin: the cut moved no row (the one far site stands past the 32 rows in the old order too): no lit_cut, no cut legend, the old rows
A8="$( dq 'near_knob default' )"; Q="$( lits <<<"$A8" )"
want="$( { echo src/core/knobtable.cpp:2; for i in $( seq 1 31 ); do echo "src/core/near.cpp:$i"; done; } | tr '\n' ' ' )"
if has "$Q" 'shown="32" capped="1"' && ! has "$Q" 'lit_cut=' && ! has "$A8" 'sites not rows' && [ "$( rows <<<"$Q" | tr '\n' ' ' )" = "$want" ]; then
    ok "D8 [G] a cut that moved no row is not said: the old 32 rows, no lit_cut, no cut legend"
else no "D8 silent cut: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -3 | tr '\n' ' ' )"; fi
# D7 [P] several tables, none near the answer, sites over the rows: the home table (the file holding the most TABLE rows of the literal) stays, the
# other table's row is cut; the home file sorts LAST in path order (zzz/home vs src/t1), so "first table in scan order" fails here (rv F5 mutant 2)
Q="$( lits <<<"$( dq 'home_knob default' )" )"
if has "$Q" '<ls p="zzz/home/knobs.cpp" l="2"' && has "$Q" '<ls p="zzz/home/knobs.cpp" l="6"' && ! has "$Q" '<ls p="src/t1/aux.cpp"' && has "$Q" 'lit_cut="1"'; then ok "D7 [P] two tables, none near: the home table file (2 table rows, sorts last) stays, the other table row is cut (lit_cut=1)"
else no "D7 home table: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi

# ── D9-D15 (fix round 1, rv-lit-site F1-F5 + CR; [P] RED on 8c7cf2011, fixtures built at runtime, one directory each) ──
EX="$TMP/dfx"; mkdir -p "$EX"
ex(){ ( cd "$EX/$1" || exit 1; "$BIN" "$EX/$1" --no-cache "--for=$2" </dev/null 2>/dev/null ); }
farreaders(){ for i in $( seq 1 40 ); do printf "int far_reader_%s() { return getSetting(\"%s\"); }\n" "$i" "$1"; done; }
# D9 [P] (rv F1) a lookup map in the answer's directory does not cut the declaration table: knob_x's DECLARE row (the default 4) stays a row
mkdir -p "$EX/d9/src/core" "$EX/d9/src/storage" "$EX/d9/zzz/far"
printf '#define COMMON_SETTINGS(DECLARE) \\\n    DECLARE(UInt64, knob_x, 4, "the knob x default") \\\n    DECLARE(UInt64, other_x, 1, "other")\n' > "$EX/d9/src/core/settings.cpp"
printf 'int StorageReader::readKnob(const Context& ctx) {\n    return ctx.getSetting("knob_x");\n}\nint knob_x(const Context& ctx) { return 0; }\n' > "$EX/d9/src/storage/StorageReader.cpp"
printf 'static std::unordered_map<std::string, int> storageOverrides = {\n    {"knob_x", 1},\n    {"other_y", 2},\n};\n' > "$EX/d9/src/storage/overrides.cpp"
farreaders knob_x > "$EX/d9/zzz/far/readers.cpp"
Q="$( lits <<<"$( ex d9 'knob_x default' )" )"
if has "$Q" '<ls p="src/core/settings.cpp" l="2"' && has "$Q" '<ls p="src/storage/overrides.cpp" l="2"' && ! has "$Q" 'zzz/far/readers.cpp'; then ok "D9 [P] a Dir-near map cuts no table: the DECLARE row and the overrides map both stay, the far readers are cut"
else no "D9 declaration table: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -5 | tr '\n' ' ' )"; fi
# D10 [P] (rv F2) the home table counts table rows, not every site: the alias-map file with three readers does not beat the declaration (a tie on
# rows: the #define list wins); the declaration row stays and the alias row is the one cut
mkdir -p "$EX/d10/src/core" "$EX/d10/src/engine" "$EX/d10/zzz/far"
printf '#define COMMON_SETTINGS(DECLARE) \\\n    DECLARE(UInt64, knob_y, 4, "the knob y default") \\\n    DECLARE(UInt64, other_y, 1, "other")\n' > "$EX/d10/src/core/settings.cpp"
printf 'static std::unordered_map<std::string, int> legacyAliases = {\n    {"knob_y", 7},\n    {"old_y", 2},\n};\nint engineA() { return getSetting("knob_y"); }\nint engineB() { return getSetting("knob_y") + 1; }\nint engineC() { return getSetting("knob_y") + 2; }\n' > "$EX/d10/src/engine/impl.cpp"
farreaders knob_y > "$EX/d10/zzz/far/readers.cpp"
Q="$( lits <<<"$( ex d10 'where is the `knob_y` default' )" )"
if has "$Q" '<ls p="src/core/settings.cpp" l="2"' && ! has "$Q" '<ls p="src/engine/impl.cpp" l="2"' && has "$Q" 'lit_cut="1"'; then ok "D10 [P] the busy alias-map file loses the home pick: the DECLARE row stays, the alias row is cut (lit_cut=1)"
else no "D10 home by table rows: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi
# D11 [P] (rv F3, MUST-FIX) a far registration keeps its reserve slot: register_default("feature.cache.enabled", True) is a row; lit_cut counts job readers only
mkdir -p "$EX/d11/src/config" "$EX/d11/src/jobs" "$EX/d11/src/ui"
printf 'register_default("feature.cache.enabled", True)\nregister_default("feature.cache.size", 128)\n' > "$EX/d11/src/config/registry.py"
printf 'class Toggle:\n    def enabled(self, cfg):\n        return cfg.get("feature.cache.enabled")\n' > "$EX/d11/src/ui/toggle.py"
for i in $( seq 1 70 ); do printf 'hooks.append(cfg.get("feature.cache.enabled"))\n' > "$EX/d11/src/jobs/job$i.py"; done
Q="$( lits <<<"$( ex d11 'what does feature.cache.enabled default to' )" )"
if has "$Q" '<ls p="src/config/registry.py" l="1"' && has "$Q" 'lit_cut="69"'; then ok "D11 [P] the far registration is a row (the reserve holds it); lit_cut=69 counts job readers only"
else no "D11 registration: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi
# D12 [P]+[G] (rv F5 mutant 1, CR review nitpick) one call away: useMode calls the answer's widgetMode from another directory and is kept; its twin
# noCall (no call) and the far readers are cut
mkdir -p "$EX/d12/src/widget" "$EX/d12/lib/b" "$EX/d12/lib/c" "$EX/d12/zzz/far"
printf 'int widgetMode() { return 2; }\n' > "$EX/d12/src/widget/mode.cpp"
printf 'int useMode() { return widgetMode() + getSetting("widget.mode"); }\n' > "$EX/d12/lib/b/caller.cpp"
printf 'int noCall() { return getSetting("widget.mode"); }\n' > "$EX/d12/lib/c/twin.cpp"
farreaders widget.mode > "$EX/d12/zzz/far/readers.cpp"
Q="$( lits <<<"$( ex d12 'widgetMode and the widget.mode setting' )" )"
if [ "$( rows <<<"$Q" | tr '\n' ' ' )" = "lib/b/caller.cpp:1 " ] && has "$Q" 'lit_cut="41"'; then ok "D12 [P] the one-call caller is kept, its no-call twin and the far readers are cut (lit_cut=41)"
else no "D12 one call: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi
# D13 [P] (rv F4) a body-match answer (its rows are the literal's own readers) lends no nearness: the readers are not all "near", the registration stays
mkdir -p "$EX/d13/src/config" "$EX/d13/src/jobs"
printf 'register_default("svc.retry.timeout", 30)\n' > "$EX/d13/src/config/registry.py"
mkdir -p "$EX/d13/src/net"; printf 'class Socket:\n    def timeout(self):\n        return 5\n    def apply(self, cfg):\n        return cfg.get("svc.retry.timeout")\n' > "$EX/d13/src/net/socket.py"
for i in $( seq 1 40 ); do printf 'def job_%s(cfg):\n    return cfg.get("svc.retry.timeout")\n' "$i" > "$EX/d13/src/jobs/job$i.py"; done
Q="$( lits <<<"$( ex d13 'what does svc.retry.timeout default to' )" )"
if has "$Q" '<ls p="src/config/registry.py" l="1"' && ! has "$Q" '<ls p="src/jobs/' && has "$Q" 'lit_cut="40"'; then ok "D13 [P] the job_N reader rows anchor nothing: the job readers are far and cut (lit_cut=40), the registration is listed"
else no "D13 self-referential: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi
# D14 [P] (rv F4) a hub is not one call from its callers: getSetting (fan-in 40 > kLitHubFanIn 16) is the answer's row, its 40 far callers are cut;
# the default beside it (same directory) stays
mkdir -p "$EX/d14/src/cfg" "$EX/d14/zzz/far"
printf 'int getSetting(const char* k) { return k[0]; }\n' > "$EX/d14/src/cfg/get.cpp"
printf 'int hubDefault() { return lookup("hub.knob"); }\n' > "$EX/d14/src/cfg/defaults.cpp"
farreaders hub.knob > "$EX/d14/zzz/far/readers.cpp"
Q="$( lits <<<"$( ex d14 'getSetting and the hub.knob setting' )" )"
if [ "$( rows <<<"$Q" | tr '\n' ' ' )" = "src/cfg/defaults.cpp:1 " ] && has "$Q" 'lit_cut="40"'; then ok "D14 [P] a hub anchor lends no one-call nearness: its 40 callers are cut, the Dir-near default stays"
else no "D14 hub: $( grep -o '<lit [^>]*>' <<<"$Q" ) $( rows <<<"$Q" | head -4 | tr '\n' ' ' )"; fi

# ── EXCERPT-ARM (forliteral-3 commit 2; [P] = red on 2562d9931): an <x> window that leaves out the head of the match arm or case holding its
# site starts at that head (at most 12 lines up), arm="1" and its legend clause say so; nothing else moves ──────────────────────────────────
EA="$TMP/excerptarm"; mkdir -p "$EA/src" "$EA/app"
cat > "$EA/src/rate.rs" <<'RS'
pub fn handle_it(target: u8, kind: u8) -> u32 {
    let reader = 1;
    match (target, kind) {
        (Target::Source, Kind::Source) => {
            let a = reader + 1;
            a
        }
        (Target::Table, Kind::Source) => {
            let table = lookup(reader);
            let check = table.size;
            let source_id = if let Some(id) = table.associated_source_id {
                id
            } else {
                bail("RUST_ARM_LIMIT is not for table without source")
            };
            source_id
        }
        _ => 0,
    }
}

pub fn far_arm(target: u8) -> u32 {
    match target {
        Target::Far => {
            let a1 = 1;
            let a2 = 2;
            let a3 = 3;
            let a4 = 4;
            let a5 = 5;
            let a6 = 6;
            let a7 = 7;
            let a8 = 8;
            let a9 = 9;
            let a10 = 10;
            let a11 = 11;
            let a12 = 12;
            bail("RUST_FAR_LIMIT is past the arm cap")
        }
        _ => 0,
    }
}

pub fn two_sites(target: u8) -> u32 {
    let x = 1;
    match target {
        Target::Two => {
            let v = pick_value();
            let w = v.width;
            log("RUST_TWO_LIMIT first");
            let z = w + 1;
            let q = z + 2;
            let r = q + 3;
            log("RUST_TWO_LIMIT second");
            r
        }
        _ => 0,
    }
}
RS
cat > "$EA/src/case.go" <<'GO'
package src

func dispatchCase(k int) int {
	switch k {
	case 1:
		return 1
	case 2:
		v := lookupThing()
		w := v.Field
		if w > 0 {
			return emit("GO_CASE_LIMIT reached")
		}
		return w
	}
	return 0
}
GO
cat > "$EA/app/branch.py" <<'PY'
def py_branch(x):
    a = 1
    if x == 1:
        return a
    elif x == 2:
        val = x.payload
        other = val + 1
        raise ValueError("PY_ELIF_LIMIT exceeded")
    b = 2
    c = 3
    return b + c


def py_if_only(x):
    a = 1
    b = 2
    if x:
        c = x.payload
        d = c + 1
        e = d + 1
        raise ValueError("PY_IF_LIMIT exceeded")
    f = 3
    g = 4
    return f + g
PY
cat > "$EA/src/cases.cpp" <<'CC'
int cpp_case(int k) {
    int r = 0;
    switch (k) {
    case 1:
        r = 1;
        break;
    case 2:
        r = table.width;
        r += 2;
        log("CPP_CASE_LIMIT hit");
        break;
    default:
        break;
    }
    return r;
}
CC
cat > "$EA/app/cb.js" <<'JS'
function jsCallback(items) {
  const a = 1;
  const b = 2;
  items.forEach(x => {
    const c = x.payload;
    const d = c + 1;
    const e = d + 1;
    throw new Error("JS_CB_LIMIT reached");
  });
  const f = 3;
  return f;
}
JS
cat > "$EA/app/objkey.js" <<'JS'
export function makeConfig(env) {
  const base = env.base;
  return {
    default: {
      a: 1,
      b: 2,
      c: 3,
      label: "JS_OBJ_KEY_LIMIT",
    },
    other: base,
  };
}

export function pickIt(kind) {
  const pre = 1;
  switch (kind) {
    case "x":
      return pre;
    default: {
      const one = 1;
      const two = 2;
      const three = 3;
      return "JS_SWITCH_DEFAULT_LIMIT" + one + two + three;
    }
  }
}
JS
cat > "$EA/app/aligned.go" <<'GO'
package app

func goAligned(k int) int {
	r := 0
	switch k {
	case 1:
		r = 1
	case 2:
		r = 2
	default:
		a := 1
		b := 2
		c := 3
		r = a + b + c
		log("GO_ALIGNED_DEFAULT_LIMIT")
	}
	return r
}
GO
cat > "$EA/app/casekey.js" <<'JS'
export function makeCaseConfig(env) {
  const base = env.base;
  return {
    case: {
      a: 1,
      b: 2,
      c: 3,
      label: "JS_CASE_KEY_LIMIT",
    },
    other: base,
  };
}
JS
cat > "$EA/app/Cb.cs" <<'CS'
class Cb {
  void Run(List<int> items) {
    var a = 1;
    var b = 2;
    items.ForEach(
        x => {
            var c = x + 1;
            var d = c + 1;
            var e = d + 1;
            var g = e + 1;
            var h = g + 1;
            Log("CS_CB_LIMIT reached");
        });
    var f = 3;
  }
}
CS
cat > "$EA/src/al.cpp" <<'CC'
int cppAligned(int k) {
    int r = 0;
    switch (k) {
    case 1:
        r = 1;
        break;
    default:
        r = 2;
        r += 3;
        r += 4;
        r += 5;
        log("CPP_ALIGNED_DEFAULT_LIMIT");
        break;
    }
    return r;
}
CC
ea(){ ( cd "$EA" || exit 1; "$BIN" "$EA" --no-cache "$@" </dev/null 2>/dev/null ); }
eaoff(){ ( cd "$EA" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$EA" --no-cache "$@" </dev/null 2>/dev/null ); }
xel(){ python3 -I -c 'import sys,re;s=sys.stdin.read();i=s.find("<lit ");m=re.search(r"<x [^>]*>.*?</x>",s[i:] if i>=0 else "",re.S);print(m.group(0) if m else "",end="")'; }
armx(){ local task="$1" want="$2" body="$3" label="$4"; local A; A="$( ea "--for=$task" )"; local rc=$?; local X; X="$( xel <<<"$A" )"
    if [ "$rc" -eq 0 ] && has "$X" "$want" && has "$X" 'arm="1"' && has "$X" "$body" && has "$A" 'x arm=1: a window starts at the head'; then ok "$label"
    else no "$label: rc=$rc $( grep -o '<x [^>]*>' <<<"$X" )"; fi; }
armx RUST_ARM_LIMIT 'l="1,8-19" of="1-20"' 'table.associated_source_id' 'E1 [P] Rust: a site in an else inside a tuple-pattern match arm: the window starts at the arm (rw-02 shape), the field read inside'
armx GO_CASE_LIMIT 'l="3,7-16" of="3-16"' 'w := v.Field' 'E2 [P] Go: a site in an if inside a switch case: the window starts at the case'
armx PY_ELIF_LIMIT 'l="1,5-11" of="1-11"' 'val = x.payload' 'E3 [P] Python: a site in an elif branch: the window starts at the elif'
armx CPP_CASE_LIMIT 'l="1,7-15" of="1-16"' 'r = table.width;' 'E4 [P] C++: a site in a brace-less case: the window starts at the case label'
armx RUST_TWO_LIMIT 'l="43,46-58" of="43-58"' 'let w = v.width;' 'E5 [P] two sites in one arm: one window from the arm head'
# CodeRabbit #560 (arm heads): a Go or C++ `default:` aligned with its `switch` header is an arm; a JS `case: {` object key and a C# callback `x => {` are not
armx GO_ALIGNED_DEFAULT_LIMIT 'l="3,10-18" of="3-18"' 'GO_ALIGNED_DEFAULT_LIMIT' 'E13 [P] Go: a default: label aligned with its switch header (gofmt) is an arm: the window starts at it'
armx CPP_ALIGNED_DEFAULT_LIMIT 'l="1,7-16" of="1-16"' 'CPP_ALIGNED_DEFAULT_LIMIT' 'E13b [P] C++: a default: label aligned with its switch header is an arm'
# near misses [G]: the old window, no arm=, no clause
noarm(){ local task="$1" want="$2" label="$3"; local A; A="$( ea "--for=$task" )"; local rc=$?; local X; X="$( xel <<<"$A" )"
    if [ "$rc" -eq 0 ] && has "$X" "$want" && ! has "$A" 'arm="1"' && ! has "$A" 'x arm=1'; then ok "$label"; else no "$label: rc=$rc $( grep -o '<x [^>]*>' <<<"$X" )"; fi; }
noarm RUST_FAR_LIMIT 'l="22,36-41" of="22-41"' 'E6 [G] an arm head 13 lines up is past the cap: the old window'
noarm PY_IF_LIMIT 'l="14,20-24" of="14-24"' 'E7 [G] an if block (no arm) above the window: the old window'
noarm JS_CB_LIMIT 'l="1,7-12" of="1-12"' 'E8 [G] a JS arrow callback is no arm: the old window'
noarm JS_CASE_KEY_LIMIT 'l="1,7-12" of="1-12"' 'E14 [P] a JS object literal key `case: {` is no arm (a label has an expression between case and the colon): the old window'
noarm CS_CB_LIMIT 'l="2,11-15" of="2-15"' 'E15 [P] a C# callback `x => {` on its own line (no match or switch above it) is no arm: the old window'
noarm JS_OBJ_KEY_LIMIT 'l="1,7-12" of="1-12"' 'E11 [P] a JS object literal key `default: {` is no arm (it heads no switch): the old window'
armx JS_SWITCH_DEFAULT_LIMIT 'l="14,19-26" of="14-26"' 'JS_SWITCH_DEFAULT_LIMIT' 'E12 [G] twin: a switch `default: {` stays an arm (the window starts at it)'
A1="$( ea --for=RUST_ARM_LIMIT )"; A2="$( ea --for=RUST_ARM_LIMIT )"
S1="$( python3 -I -c 'import sys,re;s=sys.stdin.read();s=re.sub(r"<!-- ripwire for lit[^>]*?-->","",s,flags=re.S);s=re.sub(r"<lit [^>]*>.*?</lit>","",s,flags=re.S);print(s,end="")' <<<"$A1" )"
if [ -n "$A1" ] && [ "$A1" = "$A2" ] && [ "$S1" = "$( eaoff --for=RUST_ARM_LIMIT )" ]; then ok "E9 [G] deterministic; the answer minus the block is the switch-off answer"; else no "E9 determinism or prefix moved"; fi
if command -v xmllint >/dev/null 2>&1; then if printf '%s' "$A1" | xmllint --noout - 2>/dev/null; then ok "E10 [G] well-formed"; else no "E10 not well-formed"; fi; else echo "  SKIP  E10 xmllint not installed"; fi
# BODY-ABOVE-CHECK [P]: body="above" only when the answer printed the owner's whole <b>. A hop row (<h l= p= n=>) beside a fold skip printed no
# body (rw-02 P1), and a truncated <b> (lines=1-87/115) stops before the site: both now serve the lit's own excerpt holding the site line
python3 -I - "$EA/app/rate.py" <<'PY'
import sys
lines=["def helper_a(x):","    return x + 1","","","def helper_b(x):","    return x * 2","","","def handle_big_rate(req):","    total = helper_a(req.size)"]
lines+=[f"    step_{i:03d} = helper_b(total + {i})  # padding the body so it is long" for i in range(110)]
lines+=['    if req.kind == "table":','        raise ValueError("BIG_RATE_LIMIT is not for table without source")',"    return total",""]
open(sys.argv[1],"w").write("\n".join(lines)+"\n")
PY
bodyab(){ local task="$1" label="$2"; local A; A="$( ea "--for=$task" )"; local rc=$?; local L; L="$( python3 -I -c 'import sys;s=sys.stdin.read();i=s.find("<lit ");print(s[i:s.find("</lit>",i)+6] if i>=0 else "")' <<<"$A" )"
    if [ "$rc" -eq 0 ] && has "$L" '<ls p="app/rate.py" l="122"' && ! has "$L" 'body="above"' && has "$L" '<x p="app/rate.py" n="handle_big_rate"' && has "$L" 'BIG_RATE_LIMIT is not for table'; then ok "$label"
    else no "$label: rc=$rc $( grep -o '<ls [^>]*>' <<<"$L" ) $( grep -o '<x [^>]*>' <<<"$L" )"; fi; }
bodyab 'How is the BIG_RATE_LIMIT check executed?' 'B1 [P] a hop row and a fold skip of the owner are no body above: the excerpt is served'
bodyab 'How is the BIG_RATE_LIMIT check in handle_big_rate executed?' 'B2 [P] a truncated <b> of the owner that stops before the site is no body above (neighbour): the excerpt is served'
printf 'def setup_small(r):\n    return r.check("SMALL_ABOVE_LIMIT")\n' > "$EA/app/small.py"
A="$( ea '--for=How does setup_small use SMALL_ABOVE_LIMIT?' )"
if has "$A" '<b t="fn" l="1" p="app/small.py" n="setup_small"' && has "$A" 'in="setup_small" ink="fn" body="above"'; then ok "B3 [G] twin: a whole <b> printed above still says body=above"; else no "B3 whole body above: $( grep -o '<ls [^>]*>' <<<"$A" )"; fi

# ── FLAG-SHAPE-LIT (forliteral-3 commit 3; [P] = red on 2562d9931): a `--flag` the task names anchors on the call that registers it (the whole
# quoted name), def= its default argument, and when that names a field, ld rows: the constant writes of the field, defaults first ────────────
FL="$TMP/flagfix"; mkdir -p "$FL/cmd/kubelet" "$FL/pkg/apis/fuzzer" "$FL/pkg/apis/v1beta1" "$FL/tool" "$FL/docs" "$FL/crates/cli/src"
cat > "$FL/cmd/kubelet/options.go" <<'GO'
package kubelet

// AddFlags registers the kubelet flags; see --max-pods in the docs.
func AddFlags(fs *FlagSet, c *Config) {
	fs.Int32Var(&c.MaxPods, "max-pods", c.MaxPods, "Number of Pods that can run on this Kubelet.")
	fs.Int32Var(&c.PodsPerCore, "max-pods-per-core", c.PodsPerCore, "Pods per core.")
	fs.StringVarP(&c.Mode, "run-mode", "r", c.Mode, "The run mode.")
	fs.StringVar(&c.Endpoint, "env-endpoint", os.Getenv("ENDPOINT"), "The endpoint.")
}

func usage() string {
	return "use --max-pods to cap the pods"
}
GO
cat > "$FL/pkg/apis/fuzzer/fuzzer.go" <<'GO'
package fuzzer

func Funcs(obj *Config) {
	obj.MaxPods = 110
	obj.Mode = "fuzz"
}
GO
cat > "$FL/pkg/apis/v1beta1/defaults.go" <<'GO'
package v1beta1

func SetDefaults_KubeletConfiguration(obj *Config) {
	if obj.MaxPods == 0 {
		obj.MaxPods = 110
	}
	if obj.Mode == "" {
		obj.Mode = DefaultRunMode
	}
}
GO
cat > "$FL/pkg/apis/v1beta1/zz_generated.conversion.go" <<'GO'
package v1beta1

func convert(in *Config, out *Config) {
	out.MaxPods = in.MaxPods
	out.Mode = in.Mode
}
GO
cat > "$FL/tool/cli.py" <<'PY'
import argparse
import click

DEFAULT_WORKERS = 4


def build_parser():
    parser = argparse.ArgumentParser()
    parser.add_argument("--workers", type=int, default=DEFAULT_WORKERS, help="worker count")
    parser.add_argument("--dry-run-all", action="store_true")
    return parser


@click.option("--log-level", default="info", help="the log level")
def main(log_level):
    return log_level
PY
cat > "$FL/docs/flags.md" <<'MD'
Use `--docs-only-flag` to tune it.
MD
cat > "$FL/crates/cli/src/args.rs" <<'RS'
pub struct Args {
    #[arg(long, default_value_t = 4)]
    pub clap_parallelism: usize,
}
RS
cat > "$FL/crates/cli/src/derive.rs" <<'RS'
pub struct Derive {
    #[arg(long = "derive-cache", default_value_t = 64)]
    pub cache_size: usize,
    #[clap(long = "derive-clap", default_value = "fast")]
    pub mode: String,
    #[structopt(long = "derive-stop", default_value = "7")]
    pub stop: String,
    #[serde(rename = "derive-serde", default = "9")]
    pub serde_field: String,
}

fn probe() {
    arg("derive-call", default = 5);
}
RS
mkdir -p "$FL/source/server" "$FL/aaa" "$FL/cmd/outfmt" "$FL/cmd/sq" "$FL/cmd/cache" "$FL/cmd/pkgvar" "$FL/pkg/other" "$FL/crates/nu"
cat > "$FL/tool/alias.py" <<'PY'
import argparse
import click


def build_alias_parser():
    parser = argparse.ArgumentParser()
    parser.add_argument("--alias-verbose", "-v", action="store_true", help="talk more")
    parser.add_argument("--alias-width", "-w", type=int, default=8, help="width")
    return parser


@click.option("--alias-dry", "-n", is_flag=True, help="do nothing")
def alias_main(alias_dry):
    return alias_dry
PY
cat > "$FL/crates/nu/sig.rs" <<'RS'
impl Command for Ls {
    fn signature(&self) -> Signature {
        Signature::build("ls").named("named-depth", SyntaxShape::Int, "how deep to recurse", Some('d'))
    }
}
RS
cat > "$FL/aaa/run.go" <<'GO'
package aaa

func StartTool() error {
	return exec.Command("tool", "--output-format", "yaml", "--quiet").Run()
}
GO
cat > "$FL/cmd/outfmt/outfmt.go" <<'GO'
package outfmt

func Register(fs *FlagSet, o *Options) {
	fs.StringVarP(&o.Output, "output-format", "o", "json", "Output format.")
}
GO
cat > "$FL/tool/words.py" <<'PY'
import argparse

__all__ = ["squeezeall", "other"]
ENCODINGS = {".Z": "squeezeall"}


def fail():
    raise ValueError("squeezeall")


def parse():
    p = argparse.ArgumentParser()
    p.add_argument("--squeezeall", "-s", action="store_true")
    return p
PY
cat > "$FL/source/server/tclap_impl.cc" <<'CC'
void TclapImpl::parse(int argc, const char* const* argv) {
  TCLAP::ValueArg<uint32_t> threads("", "workerthreads", "# of worker threads to run", false, 1, "uint32_t", cmd);
  TCLAP::SwitchArg quiet("q", "workerquiet", "Quiet mode", cmd, false);
  const char* other = "workerthreads is documented elsewhere";
}
CC
cat > "$FL/cmd/sq/sq.go" <<'GO'
package sq

var names = map[string]string{"a": "squeezego"}

func Reg(fs *FlagSet) {
	fs.Bool("squeezego", false, "Squeeze go output.")
}
GO
cat > "$FL/cmd/cache/cache.go" <<'GO'
package cache

type Options struct{ CacheSizing int }

func AddCacheFlags(fs *FlagSet, o *Options) {
	fs.IntVar(&o.CacheSizing, "cache-sizing", o.CacheSizing, "Cache size in MB.")
}

func SetCacheDefaults(o *Options) {
	if o.CacheSizing == 0 {
		o.CacheSizing = 256
	}
}
GO
cat > "$FL/pkg/other/other.go" <<'GO'
package other

type Other struct{ CacheSizing int }

func Apply(c *Other) {
	c.CacheSizing = DefaultCacheSizing
}

const DefaultCacheSizing = 128
GO
cat > "$FL/cmd/pkgvar/pv.go" <<'GO'
package pkgvar

var pvOpts = struct {
	PageLimit int
}{
	PageLimit: 500,
}

func init() {
	f.IntVar(&pvOpts.PageLimit, "page-limit", pvOpts.PageLimit, "Page limit.")
}
GO
cat > "$FL/source/server/options_impl.cc" <<'CC'
void OptionsImpl::parse(int argc, const char* const* argv) {
  TCLAP::ValueArg<uint32_t> concurrency("", "worker-concurrency", "# of worker threads to run", false, 1, "uint32_t", cmd);
  cmd.parse(argc, argv);
}
CC
# ── CodeRabbit #560: fixtures for the flag-shape fixes ──
mkdir -p "$FL/cmd/modes" "$FL/cmd/wr" "$FL/cmd/boosty"
cat > "$FL/tool/tidy.py" <<'PY'
import argparse


def check(cache):
    if cache.stale:
        raise RuntimeError("tidy cache is stale")


def build_tidy():
    p = argparse.ArgumentParser()
    p.add_argument("--tidy-cache", action="store_true")
    return p
PY
cat > "$FL/source/server/tclap_ws.cc" <<'CC'
void TclapWs::parse(int argc, const char* const* argv) {
  TCLAP::SwitchArg spaced ("s", "workerspaced", "Spaced mode", cmd, false);
}
CC
cat > "$FL/cmd/modes/modes.go" <<'GO'
package modes

func Reg(fs *FlagSet) {
	fs.String("backendmode", "cachemode", "Backend mode")
	fs.String("greetingtext", "hello world", "Greeting text.")
	fs.String("pairingtext", "key=value", "Pairing text.")
}
GO
cat > "$FL/cmd/boosty/boosty.cpp" <<'CC'
void Opts() {
  desc.add_options()("paren-close", po::value<std::string>()->default_value(")"), "paren close");
}
CC
cat > "$FL/tool/lookup.py" <<'PY'
def cfg(conf):
    return lookup("lk-pods", default=64)


def reg(p):
    p.add_argument("--lk-pods", type=int, default=
                   32)
PY
cat > "$FL/cmd/wr/wr.go" <<'GO'
package wr

type WrCfg struct{ WrLimit int }

func AddWr(fs *FlagSet, c *WrCfg) {
	fs.IntVar(&c.WrLimit, "wr-limit", c.WrLimit, "Limit.")
}

func SetWrDefaults(obj *WrCfg) {
	// obj.WrLimit = 999
	obj.WrLimit = 110 // the default
	other := "x"; obj.WrLimit = 120; other = "y"
	obj.WrLimit = "pre" + wrIn + "suf"
}

func AddSk(fs *FlagSet) {
	fs.Int("sk-limit", skCfg.SkLimit, "Skip limit.")
}
GO
fl(){ ( cd "$FL" || exit 1; "$BIN" "$FL" --no-cache "$@" </dev/null 2>/dev/null ); }
floff(){ ( cd "$FL" || exit 1; RIPWIRE_NO_LITERAL_ANCHOR=1 "$BIN" "$FL" --no-cache "$@" </dev/null 2>/dev/null ); }
flit(){ python3 -I -c 'import sys,re;print("".join(re.findall(r"<lit [^>]*>.*?</lit>",sys.stdin.read(),re.S)))'; }
lds(){ python3 -I -c 'import sys,re;print("\n".join(re.findall(r"<ld [^>]*>",sys.stdin.read())))'; }
flagarm(){ local task="$1" label="$2"; shift 2; local A; A="$( fl "--for=$task" )"; local rc=$?; local L; L="$( flit <<<"$A" )"; local w okk=1
    [ "$rc" -eq 0 ] || okk=0
    for w in "$@"; do case "$w" in !*) has "$L" "${w#!}" && okk=0;; *) has "$L" "$w" || okk=0;; esac; done
    if [ "$okk" = 1 ]; then ok "$label"; else no "$label: rc=$rc ${L:0:700}"; fi; }
flagarm 'kubelet --max-pods' 'F1 [P] Go pflag: the registration row, def= the bound field, ld = the SetDefaults_ write first, the fuzzer decoy after it, the copy never (k8s-05 shape)' \
    's="max-pods" shape="flag"' 'p="cmd/kubelet/options.go" l="5"' 'def="c.MaxPods"' 'writes="2"' \
    '<ld p="pkg/apis/v1beta1/defaults.go" l="5" in="SetDefaults_KubeletConfiguration"' 'p="pkg/apis/fuzzer/fuzzer.go"' '!in.MaxPods' 'src="1" shown="1"' 'mention="3"'
A="$( fl '--for=How does the kubelet use the --max-pods flag?' )"; FIRSTLD="$( lds <<<"$A" | sed -n 1p )"
if has "$FIRSTLD" 'pkg/apis/v1beta1/defaults.go'; then ok "F2 [P] natural wording: the defaults write ranks above the fuzzer write (path order would put the fuzzer first)"; else no "F2 ld order: $FIRSTLD"; fi
flagarm 'which default does --run-mode take' 'F3 [P] Go pflag shorthand form (StringVarP): def= skips the shorthand letter' 'def="c.Mode"' '<ld p="pkg/apis/v1beta1/defaults.go"' 'DefaultRunMode'
flagarm 'the --workers option default' 'F4 [P] Python argparse: default= a CONST word, def= says it, no field to chase (no writes=)' 's="workers" shape="flag"' 'def="DEFAULT_WORKERS"' '!writes="' '!<ld '
flagarm 'where is --log-level handled' 'F5 [P] Python click: default= a string' 's="log-level" shape="flag"' 'def="&quot;info&quot;"'
flagarm 'what does --dry-run-all do' 'F6 [P] a flag registered with no default: the row, no def=' 's="dry-run-all" shape="flag"' 'p="tool/cli.py"' '!def="'
flagarm 'kubelet --env-endpoint' 'F7 [P] a default that is a call (os.Getenv): def= quotes it, no field chase' 'def="os.Getenv(&quot;ENDPOINT&quot;)"' '!writes="' '!<ld '
flagarm 'envoy --worker-concurrency' 'F7b [P] C++ TCLAP ValueArg: the registration row; the description after the name is no default (no def=)' 's="worker-concurrency" shape="flag"' 'p="source/server/options_impl.cc" l="2"' '!def="'
# ── fix round 1 (rv-forliteral-3 F1, F2 and the <ld> owner): the default slot per flag API, the non-kebab site rule, the owner type of a write ──
lsrow(){ grep -o '<ls [^>]*>' <<<"$1"; }
A="$( fl '--for=what does --alias-verbose do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="alias-verbose" shape="flag"' && has "$L" 'p="tool/alias.py"' && ! has "$L" 'def="'; then ok "F14 [P] argparse alias after the name (\"-v\") is no default"; else no "F14 alias: ${L:0:400}"; fi
A="$( fl '--for=what does --alias-dry do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="alias-dry" shape="flag"' && has "$L" 'p="tool/alias.py"' && ! has "$L" 'def="'; then ok "F15 [P] click alias after the name (\"-n\") is no default"; else no "F15 click alias: ${L:0:400}"; fi
flagarm 'what does --alias-width do' 'F16 [G] twin: argparse alias, then default=8 on the same call: def=8' 's="alias-width" shape="flag"' 'def="8"'
A="$( fl '--for=what does --named-depth do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="named-depth" shape="flag"' && has "$L" 'p="crates/nu/sig.rs"' && ! has "$L" 'def="'; then ok "F17 [P] nushell .named(name, SyntaxShape, usage, short): the shape is no default (a Go flag call keeps def=, F1)"; else no "F17 named: ${L:0:400}"; fi
A="$( fl '--for=what does the --output-format flag default to' )"; L="$( flit <<<"$A" )"; LS="$( lsrow "$L" )"
if has "$L" 's="output-format" shape="flag"' && has "$( grep 'aaa/run.go' <<<"$LS" )" 'aaa/run.go' && ! has "$( grep 'aaa/run.go' <<<"$LS" )" 'def="' && has "$( grep 'cmd/outfmt/outfmt.go' <<<"$LS" )" 'def="&quot;json&quot;"'; then ok "F18 [P] an exec.Command invocation ranked before the registration: no def= on it, def=json on the StringVarP row"; else no "F18 invocation: $LS"; fi
A="$( fl '--for=what does the --squeezeall option do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="squeezeall" shape="flag"' && has "$L" 'src="1" shown="1"' && has "$L" "--squeezeall" && ! has "$L" '.Z' && ! has "$L" '__all__' && ! has "$L" 'ValueError'; then ok "F19 [P] a name with no inner hyphen: the dashed argparse site only, not a dict value, an __all__ entry or an error message"; else no "F19 non-kebab: ${L:0:500}"; fi
A="$( fl '--for=what does the --squeezego flag default to' )"; L="$( flit <<<"$A" )"
if has "$L" 's="squeezego" shape="flag"' && has "$L" 'src="1" shown="1"' && has "$L" 'p="cmd/sq/sq.go" l="6"' && has "$L" 'def="false"' && ! has "$L" 'l="3"'; then ok "F20 [P] a no-hyphen name as a flag call's argument (Bool(\"squeezego\", false, ...)) is a site with def=false; the map value is not"; else no "F20 flag call: ${L:0:500}"; fi
A="$( fl '--for=where does --cache-sizing get its default' )"; L="$( flit <<<"$A" )"
if has "$L" 'def="o.CacheSizing"' && has "$L" 'writes="1"' && has "$L" '<ld p="cmd/cache/cache.go" l="11"' && ! has "$L" 'p="pkg/other/other.go"'; then ok "F21 [P] ld rows: the write of the owner type (Options) only; a same-named field of another struct (Other) is no ld and no writes="; else no "F21 owner: $( grep -o '<ld [^>]*>' <<<"$L" ) $( grep -o 'writes="[0-9]*"' <<<"$L" )"; fi
A="$( fl '--for=what is the --page-limit default' )"; L="$( flit <<<"$A" )"
if has "$L" 'def="pvOpts.PageLimit"' && has "$L" 'writes="1"' && has "$L" '<ld p="cmd/pkgvar/pv.go" l="6" in="pvOpts" ink="var"'; then ok "F22 [G] twin: a package var of an anonymous struct (cockroach --page-size): its literal's write stays an ld row"; else no "F22 package var: ${L:0:500}"; fi
A="$( fl '--for=how does the kubelet use the --max-pods flag?' )"; L="$( flit <<<"$A" )"
if has "$L" 'writes="2"' && has "$L" '<ld p="pkg/apis/v1beta1/defaults.go"' && has "$L" '<ld p="pkg/apis/fuzzer/fuzzer.go"'; then ok "F23 [G] twin: both owner-typed writes (Config) are read: writes=2 as before"; else no "F23 owner twin: $( grep -o 'writes="[0-9]*"' <<<"$L" )"; fi
A="$( fl '--for=kubelet --max-pods' )"
if has "$A" 'shape="flag"' && has "$A" 'ld = a constant write' && ! has "$A" 'try=' && ! has "$A" "the task's Nth literal"; then ok "F24 [P] the flag legend clause carries no try=N sentence on a fire with no try="; else no "F24 try sentence present without try= (or no flag fire)"; fi
A="$( fl '--for=where is SQUEEZE_NOPE_CONST_X set and what does the --squeezego flag do' )"
if has "$A" 'shape="flag"' && has "$A" 'try="2"' && has "$A" "the task's Nth literal anchored"; then ok "F25 [G] twin: a flag lit that is the task's 2nd literal says try=\"2\" and its own sentence rides beside it"; else no "F25 try= twin: $( flit <<<"$A" | cut -c1-200 )"; fi
A="$( fl '--for=how does the --cache-sizing option work' )"
if has "$A" 'ld = a constant write' && has "$A" 'a name match, no type check' && has "$A" 'also an invocation or a lookup'; then ok "F26 [P] the flag legend: sites include invocations and lookups, ld is a name match of the owner type"; else no "F26 flag legend wording"; fi
A="$( fl '--for=what does the --workerthreads flag do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="workerthreads" shape="flag"' && has "$L" 'p="source/server/tclap_impl.cc" l="2"' && has "$L" 'src="1"' && ! has "$L" 'def="'; then ok "F27 [G] twin: a no-hyphen name as a TCLAP argument object's constructor (ValueArg<T> name(...), envoy --concurrency): a site, no def= (the description is no default)"; else no "F27 TCLAP: ${L:0:500}"; fi
A="$( fl '--for=what does the --workerquiet flag do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="workerquiet" shape="flag"' && has "$L" 'p="source/server/tclap_impl.cc" l="3"'; then ok "F28 [G] twin: SwitchArg quiet(...) (no template) is an argument object too"; else no "F28 SwitchArg: ${L:0:300}"; fi
# CodeRabbit #560 (flag shapes)
A="$( fl "--for=why does 'tidy cache is stale' error appear with the --tidy-cache flag" )"; L="$( flit <<<"$A" )"
if has "$L" 's="tidy cache is stale" shape="message"' && ! has "$L" 'shape="flag"'; then ok "F29 [P] a task naming an indexed message AND an indexed flag: the message block stays (the flag is tried after it, as before the flag shape existed)"; else no "F29 order: ${L:0:300}"; fi
A="$( fl '--for=what does the --tidy-cache flag do' )"; L="$( flit <<<"$A" )"
if has "$L" 's="tidy-cache" shape="flag"' && has "$L" 'p="tool/tidy.py"'; then ok "F29b [G] twin: the same flag alone is still a flag block"; else no "F29b flag alone: ${L:0:300}"; fi
flagarm 'what does the --workerspaced flag do' 'F30 [P] TCLAP SwitchArg spaced ("s", ...) (a blank between the object name and its paren) is an argument object: the registration is a site' 's="workerspaced" shape="flag"' 'p="source/server/tclap_ws.cc" l="2"'
flagarm 'what does the --backendmode flag do' 'F31b [G] twin: the name argument of the same call is a flag site, def= the string' 's="backendmode" shape="flag"' 'p="cmd/modes/modes.go" l="4"' 'def="&quot;cachemode&quot;"'
flagarm 'what does the --greetingtext flag do' 'F32 [P] a quoted default with a space ("hello world") in the default slot: def= says it' 's="greetingtext" shape="flag"' 'def="&quot;hello world&quot;"'
flagarm 'what does the --pairingtext flag do' 'F33 [P] a quoted default holding = ("key=value"): def= says it' 's="pairingtext" shape="flag"' 'def="&quot;key=value&quot;"'
flagarm 'what does the --paren-close flag do' 'F34 [P] boost default_value(")"): the paren in the string does not end the default' 's="paren-close" shape="flag"' 'def="&quot;)&quot;"'
flagarm 'what does the --lk-pods flag do' 'F35 [P] default=64 on a lookup() call is no flag default; the add_argument whose default= sits on the next line gives def=32 (no newline in it)' 's="lk-pods" shape="flag"' 'def="32"'
flagarm 'what does the --derive-cache flag do' 'F38 [P] clap derive #[arg(long = "derive-cache", default_value_t = 64)] defines a flag: def=64 (F35 took keyword defaults only from calls)' 's="derive-cache" shape="flag"' 'p="crates/cli/src/derive.rs"' 'def="64"'
flagarm 'what does the --derive-clap flag do' 'F38b [G] twin: #[clap(...)] attribute, a quoted default_value' 's="derive-clap" shape="flag"' 'def="&quot;fast&quot;"'
flagarm 'what does the --derive-stop flag do' 'F38c [G] twin: #[structopt(...)] attribute' 's="derive-stop" shape="flag"' 'def="&quot;7&quot;"'
flagarm 'what does the --derive-serde flag do' 'F38d [P] an attribute that is no flag definition (#[serde(rename = ..., default = ...)]) gives no def= (F35 intent holds)' 's="derive-serde"' '!def="'
flagarm 'what does the --derive-call flag do' 'F38e [P] a plain arg(...) call (no #[) is no flag definition: no def=' 's="derive-call"' '!def="'
A="$( fl '--for=what does the --wr-limit flag default to' )"; L="$( flit <<<"$A" )"
if has "$L" 'def="c.WrLimit"' && has "$L" 'writes="2"' && ! has "$L" '999' && ! has "$L" 'suf'; then ok "F36 [P] ld writes: a trailing comment and a second statement on the line keep the constants (110, 120); a commented-out write (999) and a concatenation are no writes"; else no "F36 writes: $( grep -o 'writes="[0-9]*"' <<<"$L" ) $( lds <<<"$A" )"; fi
A="$( fl '--for=what does the --sk-limit flag do' )"; L="$( flit <<<"$A" )"
if has "$L" 'def="skCfg.SkLimit"' && has "$L" 'floor="1"'; then ok "F37 [P] def= names a field whose receiver type is unknown (no write scan ran): the writes= zero is not a total, floor=1"; else no "F37 skipped scan: ${L:0:400}"; fi
# legend: the flag clause rides only on a flag fire
A="$( fl '--for=kubelet --max-pods' )"
if has "$A" 'shape=flag a flag the task names' && has "$A" 'writes=N'; then ok "F8 [P] the flag legend clause rides on the fire"; else no "F8 flag legend missing"; fi
# near misses [G]: byte-identical to the switch off
flagnomiss(){ local X; X="$( fl "--for=$1" )"; local rc=$?; if [ "$rc" -eq 0 ] && [ -n "$X" ] && ! has "$( flit <<<"$X" )" 'shape="flag"' && [ "$X" = "$( floff "--for=$1" )" ]; then ok "$2"; else no "$2: rc=$rc $( flit <<<"$X" | cut -c1-300 )"; fi; }
flagnomiss 'how is --docs-only-flag used' 'F9 [G] a flag named only in docs: no block'
flagnomiss 'how is --no-such-flag-here set' 'F10 [G] a flag with no site: no block'
flagnomiss 'how is --clap-parallelism set' 'F11 [G] a Rust clap field (no quoted name): no block (not covered: the long name is the field)'
flagnomiss 'what does --workers do' 'F12 [G] --name with no inner hyphen and no flag/option word after it: no flag'
flagnomiss 'set the max pods for the kubelet' 'F13 [G] no flag token: no block'
flagnomiss 'what does the --cachemode flag do' 'F31 [P] a default value (fs.String("backendmode", "cachemode", ...)) is no flag name: no flag block'

[ "$fail" -eq 0 ] && echo "forliteralcheck: OK" || echo "forliteralcheck: FAILED"
exit "$fail"
