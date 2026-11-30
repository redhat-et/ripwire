#!/usr/bin/env bash
# costlyreachcheck.sh — gate for the shared reach module (src/reach.h, src/reach_cpp.h; COSTLY-REACH part 1). The module has no
# rows, no facet and no flag: --quality-delta builds it only when RW_REACH_DUMP names a file (or "-" for stderr) and appends
# one text dump per snapshot. This gate reads that dump.
#
#   summary arms   — C1-C12 and C1n (the design's reduced shapes) and one reduced fixture per strict stage-0 site: the
#                    summary of each loop's callee (costly classes, the parameters S its costly inputs derive from, hops and
#                    the via chain, guarded / capped / recursive, pass and write masks) and the call fact from the loop
#                    (bound over a certain edge, its argument records). Whether a site PRINTS is part 2's rule (rows), not
#                    asserted here; each fixture's comment names the stage-0 label.
#   premise arm    — counts summaries, costly summaries, call facts and certain bindings over every fixture and FAILs on
#                    zero; counts the dropped uncertain site (C11) and the site past the hop cap (C10).
#   OFF arm        — the switch is the environment variable (part 1 has no argv switch: no cli flag by design). Unset: no
#                    dump is written and stdout is byte-identical to the run with it set (the dump never reaches stdout).
#
# Usage:  bash test/costlyreachcheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/fixtures/reach"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "  SKIP  costlyreachcheck (git not available)"; exit 0; }
[ -f "$FIX/common.h" ] || { echo "  FAIL  costlyreachcheck: no fixtures at $FIX"; exit 1; }
unset RW_REACH_DUMP

WORK="$( mktemp -d )" || { echo "  FAIL  costlyreachcheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  costlyreachcheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "costlyreachcheck: BIN=$BIN  (temp corpora)"

# ── harness: each fixture is its own git repo (its main.cpp + common.h); one qd run with the dump on ─────────────────────
prep(){   # NAME → $WORK/NAME, committed
    local d="$WORK/$1"
    mkdir -p "$d" && cp "$FIX/common.h" "$d/" && cp "$FIX/$1/"*.cpp "$d/" \
        && ( cd "$d" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm base ) >/dev/null 2>&1
}
run_on(){   # NAME → $WORK/NAME.dump, .out, .rc
    local d="$WORK/$1"
    ( cd "$d" && RW_REACH_DUMP="$WORK/$1.dump" "$BIN" . --quality-delta --no-cache >"$WORK/$1.out" 2>"$WORK/$1.err"; echo $? >"$WORK/$1.rc" )
}
FIXTURES="$( cd "$FIX" && ls -d */ | tr -d / )"
n=0
for f in $FIXTURES; do
    prep "$f" || { no "$f: fixture repo could not be created"; continue; }
    run_on "$f" &
    n=$(( n + 1 ))
    [ $(( n % 6 )) = 0 ] && wait
done
wait
for f in $FIXTURES; do
    rc="$( cat "$WORK/$f.rc" )"
    if { [ "$rc" = 0 ] || [ "$rc" = 2 ]; } && grep -q '<quality-delta ' "$WORK/$f.out" && grep -q '^reach v1 ' "$WORK/$f.dump" 2>/dev/null; then
        :
    else
        no "$f: the delta run failed or wrote no dump (rc=$rc) — no assertion below reads it"
    fi
done

# ── summary arms ──────────────────────────────────────────────────────────────────────────────────────────────────
checks=0
fn_is(){   # FIX NAME TOKEN... : the fn line of NAME carries every " TOKEN"
    local fx="$1" name="$2"; shift 2
    local line; line="$( awk -v n="$name" '$1 == "fn" && $3 == n' "$WORK/$fx.dump" 2>/dev/null | head -1 )"
    checks=$(( checks + 1 ))
    [ -n "$line" ] || { no "$fx: no summary for $name"; return; }
    local t miss=""
    for t in "$@"; do case "$line " in *" $t"*) ;; *) miss="$miss $t" ;; esac; done
    if [ -z "$miss" ]; then ok "$fx: $name $*"; else no "$fx: $name lacks$miss — got: $line"; fi
}
call_is(){   # FIX CALLER CALLEE TOKEN... : the call fact CALLER > CALLEE carries every " TOKEN"
    local fx="$1" caller="$2" callee="$3"; shift 3
    local line; line="$( awk -v c="$caller" -v e="$callee" '$1 == "call" && $3 == c && $5 == e' "$WORK/$fx.dump" 2>/dev/null | head -1 )"
    checks=$(( checks + 1 ))
    [ -n "$line" ] || { no "$fx: no call fact $caller > $callee"; return; }
    local t miss=""
    for t in "$@"; do case "$line " in *" $t"*) ;; *) miss="$miss $t" ;; esac; done
    if [ -z "$miss" ]; then ok "$fx: $caller > $callee $*"; else no "$fx: $caller > $callee lacks$miss — got: $line"; fi
}

echo "── design shapes C1-C12"
fn_is   c1  lexicalScanText costly=file-read hops=1 'in=0x01[ing]' guarded=0 capped=0
fn_is   c1  lexicalScores   costly=file-read hops=2 'in=0x01[ing]' 'pass=0x09[ing,q]' 'via=lexicalScanText>readWholeFile ' prim=fopen@readWholeFile
call_is c1  runEval lexicalScores bind=certain over=1 'args=01/param,'
fn_is   c1n readCorpus       costly=file-read hops=1 'in=0x01[ing]'
fn_is   c1n lexicalScores    costly=- 'pass=0x03[texts,q]'
fn_is   c1n lexicalScanTexts costly=-
call_is c1n runEval lexicalScores bind=certain 'args=01/-,'
fn_is   c2  countMatches costly=regex-build hops=0 'in=0x02[pattern]' 'via=- ' prim=regex@countMatches
fn_is   c3  gitRepoToplevel costly=spawn hops=1 'in=0x01[dir]' 'via=gitCommandLines '
call_is c3  probeAll gitRepoToplevel bind=certain 'args=02/param '
fn_is   c4  gitResolveCommitSha costly=spawn 'in=0x03[root,ref]'
call_is c4  badRefs gitResolveCommitSha bind=certain 'args=01/param,02/- '
fn_is   c5  loadConfig costly=file-read hops=0 'in=0x01[path]' prim=ifstream@loadConfig
fn_is   c5  dispatch   costly=file-read hops=1 'in=0x02[policy]'
call_is c5  serve dispatch bind=certain 'args=00/-,01/param '
fn_is   c6  runWorker costly=file-read 'in=0x03[shared,t]' 'write=0x01[shared]'
call_is c6  startPool runWorker bind=certain
fn_is   c7  loadFile   costly=file-read guarded=0
fn_is   c7  configText costly=file-read guarded=1
fn_is   c7  textOf     costly=file-read guarded=1
fn_is   c7  textOrLoad costly=file-read guarded=1
fn_is   c7  sizes      costly=-
call_is c7  configText loadFile bind=certain guarded=1
fn_is   c8  readText costly=file-read 'in=0x01[p]'
call_is c8  firstReadable readText bind=certain 'args=01/- '
fn_is   c9  drainQueue costly=file-read 'in=0x01[queue]' 'write=0x01[queue]'
call_is c9  rounds drainQueue bind=certain 'args=01/param '
fn_is   c10 stepA costly=file-read hops=4 'via=stepB>stepC>stepD>stepE ' prim=fopen@stepE
fn_is   c10 stepB hops=3
fn_is   c11 DiskSource::load costly=file-read 'in=0x81[key,state]'
fn_is   c11 MemSource::load  costly=-
fn_is   c12 walkNode costly=file-read capped=1 rec=1 'in=0xff['
call_is c12 walkNode walkNode bind=self
call_is c12 walkAll walkNode bind=certain

echo "── the 14 strict stage-0 sites (l3.tsv ripsrc INV with a named invariant parameter)"
for fx in s-eval-737 s-eval-753 s-skilleval-789; do
    fn_is "$fx" lexicalScores costly=file-read hops=2 'in=0x01[ing]' 'pass=0x09[ing,q]' 'via=lexicalScanText>readWholeFile '
done
call_is s-eval-737      runEval        lexicalScores bind=certain 'args=01/param,'
call_is s-eval-753      runEvalPhrases lexicalScores bind=certain 'args=01/param,'
call_is s-skilleval-789 rankRows       lexicalScores bind=certain 'args=01/param,'
fn_is   s-verbs_change-1307 computeLensRanking 'costly=file-read|spawn' 'in=0x01[d]'
call_is s-verbs_change-1307 laneRanking computeLensRanking bind=certain 'args=01/param,02/- '
fn_is   s-partition-540 renderMaskedBundle costly=file-read hops=1 'in=0x01[ctx]' 'via=findClones '
call_is s-partition-540 renderAll renderMaskedBundle bind=certain 'args=01/param,'
fn_is   s-binstale-187 lastTouchingCommit costly=spawn 'in=0x03[root,path]'
call_is s-binstale-187 staleBinaries lastTouchingCommit bind=certain 'args=01/param,02/- '
fn_is   s-gitmine-1016 gitRepoToplevel costly=spawn 'in=0x01[dir]'
call_is s-gitmine-1016 firstRepoTop gitRepoToplevel bind=certain 'args=01/- '
fn_is   s-mcp-2722 runBatchSub costly=file-read hops=2 'in=0x01[path]'
call_is s-mcp-2722 runBatch runBatchSub bind=certain 'args=01/param,'
fn_is   s-mcpserver-662 dispatchMcpLine costly=file-read 'in=0x10[policy]'
fn_is   s-mcpserver-662 serveLoop partial=1
call_is s-mcpserver-662 serveLoop dispatchMcpLine bind=certain over=1
for fx in s-crossref-2413 s-mergescout-435; do
    fn_is "$fx" gitResolveCommitSha costly=spawn hops=2 'in=0x03[root,ref]' 'via=popenTrimmed>gitCommandLines '
done
call_is s-crossref-2413  badRefs    gitResolveCommitSha bind=certain 'args=01/param,02/- '
call_is s-mergescout-435 resolveAll gitResolveCommitSha bind=certain 'args=01/param,02/- '
fn_is   s-ingest_parsepool-612 parseTree costly=parse hops=0 'in=0x02[src]' prim=ts_parser_parse_string@parseTree
fn_is   s-ingest_parsepool-612 measureHealthAdoptingMemberMacroReparse costly=parse hops=1 'in=0x04[bytes]' 'write=0x10[macroWork]'
call_is s-ingest_parsepool-612 healthAll measureHealthAdoptingMemberMacroReparse bind=certain
fn_is   s-resolve-3413 readConfigBytes costly=file-read hops=0 'in=0x01[path]'
call_is s-resolve-3413 workspaceRoot readConfigBytes bind=certain 'args=01/- '
fn_is   s-wrap-639 scanSkillFileChecked costly=file-read hops=0 'in=0x01[path]' prim=ifstream@scanSkillFileChecked
call_is s-wrap-639 scanSkills scanSkillFileChecked bind=certain 'args=01/- '

# ── premise arm: what the arms above saw, FAIL on zero ──────────────────────────────────────────────────────────────
echo "── premise"
fns=$( cat "$WORK"/*.dump 2>/dev/null | grep -c '^fn ' )
costly=$( cat "$WORK"/*.dump 2>/dev/null | grep '^fn ' | grep -vc ' costly=- ' )
facts=$( cat "$WORK"/*.dump 2>/dev/null | grep -c '^call ' )
certain=$( cat "$WORK"/*.dump 2>/dev/null | grep -c '^call .* bind=certain ' )
dropped=$( grep -c '^call .* > load bind=\(ambiguous\|name\|split\|noedge\) ' "$WORK/c11.dump" 2>/dev/null )
pastcap=$( grep '^fn ' "$WORK/c10.dump" 2>/dev/null | grep -c ' hops=[4-7] ' )
echo "  saw: summaries=$fns costly=$costly call_facts=$facts certain=$certain c11_dropped=$dropped c10_past_cap=$pastcap checks=$checks"
if [ "${fns:-0}" -gt 0 ] && [ "${costly:-0}" -gt 0 ]; then
    ok "summaries seen ($fns, $costly costly)"
else
    no "zero summaries or zero costly summaries — the module did not run"
fi
if [ "${facts:-0}" -gt 0 ] && [ "${certain:-0}" -gt 0 ]; then
    ok "call facts seen ($facts, $certain bound certain)"
else
    no "zero call facts or zero certain bindings"
fi
if [ "${dropped:-0}" -ge 1 ]; then
    ok "C11: the uncertain site is dropped and counted ($dropped)"
else
    no "C11: no dropped site counted"
fi
if [ "${pastcap:-0}" -ge 1 ]; then
    ok "C10: summaries past the hop cap counted ($pastcap)"
else
    no "C10: no summary past the hop cap"
fi
if [ "$checks" -ge 60 ]; then
    ok "summary arms ran $checks checks"
else
    no "summary arms ran only $checks checks"
fi

# ── OFF arm: unset = no dump, stdout byte-identical either way ─────────────────────────────────────────────────────
echo "── OFF arm (switch: RW_REACH_DUMP; part 1 has no argv switch)"
before="$( cksum <"$WORK/c1.dump" 2>/dev/null )"
( cd "$WORK/c1" && env -u RW_REACH_DUMP "$BIN" . --quality-delta --no-cache >"$WORK/off.out" 2>"$WORK/off.err"; echo $? >"$WORK/off.rc" )
offrc="$( cat "$WORK/off.rc" )"
echo "  effective switch: ON RW_REACH_DUMP=$WORK/c1.dump (rc=$( cat "$WORK/c1.rc" )), OFF unset (rc=$offrc)"
if { [ "$offrc" = 0 ] || [ "$offrc" = 2 ]; } && grep -q '<quality-delta ' "$WORK/off.out" && cmp -s "$WORK/off.out" "$WORK/c1.out"; then
    ok "OFF: stdout byte-identical to the ON run ($( wc -c <"$WORK/off.out" | tr -d ' ' ) B)"
else
    no "OFF: stdout differs from the ON run, or the OFF run failed (rc=$offrc)"
fi
if [ "$( cksum <"$WORK/c1.dump" 2>/dev/null )" != "$before" ] || grep -q '^reach v1 ' "$WORK/off.out" "$WORK/off.err" \
   || [ -n "$( find "$WORK/c1" -newer "$WORK/c1.rc" -type f ! -path '*/.git/*' 2>/dev/null )" ]; then
    no "OFF: a dump was written with the switch unset"
else
    ok "OFF: no dump with the switch unset; ON dump holds $( grep -c '^fn ' "$WORK/c1.dump" ) summaries"
fi

[ "$fail" = 0 ] && echo "costlyreachcheck: PASS" || echo "costlyreachcheck: FAIL"
exit "$fail"
