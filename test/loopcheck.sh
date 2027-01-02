#!/usr/bin/env bash
# loopcheck.sh — gate for the fifteenth --quality-delta kind, super-linear (stage 1: one function's own loops, the C/C++
# table; report-only). The kind names work a loop repeats over a container that can grow: a search, a count or an inner
# loop on each trip of an enclosing loop over the same or a growing container. The order is N^k (src/order.h); the row is
#   <r kind="super-linear" sym= p= call= why="N^2: outer x inner; what repeats (T1|T2)" sev="minor" .../>
#
# Fixtures: test/loopfix/<lang>/<id>/site.{h,c} + expect.tsv (`order<TAB>class<TAB>note`), the site's line marked
# with a SITE comment. order is an order token (a row with that token, at the SITE line), `-` (no super-linear row in the
# file) or `?` (stage 2 decides: printed, not scored). TEMPLATE/ARMS.txt lists the ten synthetic arms every table carries.
#
# Arms:
#   (A) per language: every positive has its row (order token, SITE line), every look-alike has none; the PREMISE fails on
#       zero positives or zero look-alikes seen (a gate that read nothing is not a pass).
#   (B) report-only: no super-linear row gates (gating=), carries fix=, or moves the exit code off 0.
#   (C) kill switch: --quality-off=super-linear prints no super-linear row and equals the RIPWIRE_QUALITY_OFF run byte for
#       byte; super-linear:<lang> turns off that language only. With RIPWIRE_BASE_BIN (a build without the kind) the OFF
#       run's --json document over the fixtures, all kinds, is byte-identical to the base binary's.
#   (D) red on base: P5 is the pre-#868 text of src/quality.h defectSitesOf and has a row; L13 is its fixed twin and has
#       none. With RIPWIRE_BASE_BIN the base binary prints no super-linear row on the fixtures.
#   (E) scaling: four generated inputs at S and 4S (S sibling loops; nesting 16 vs 64; S functions; one line of S tokens).
#       (E) count: the loop reader's own work as a COUNT (loop_reads= on the test-only qscan line, every token it looked at)
#       at 4S is <= 5x the count at S (linear work reads 4.00x; a quadratic 16x; nesting, quadratic in the depth by design,
#       <= 17x). Exact and identical on every host, so this is the strict verdict. Premise: the line is there and the count
#       at S is nonzero.
#       (E) time: the kind's whole cost (ON minus OFF; instructions retired where /usr/bin/time -l reports a nonzero count,
#       else CPU time; the minimum of interleaved rounds) at 4S is <= 6x its cost at S in instructions, <= 12x in CPU time,
#       a ratio over the bound re-measured before it fails. CPU time on a shared runner read 6-9x for this linear work
#       (LOOPCHECK-E-FLAKE), so there it is the backstop for gross growth outside the reader, not the strict verdict.
#       A cost at S under the noise floor re-measures one size up (S=4S, 4S=16S; not nesting) and is then judged against
#       the floor. Premise: the warm runs exit 0 and the looping shapes print rows at S; a measured run that cannot finish
#       after retries and a size up FAILs as no cost measured. Each repo runs once before it is measured, so no arm pays a
#       fresh repo's first-run git work. LOOPCHECK_CLOCK=cpu forces CPU time.
#   (F) self-check: the kind's own engine (src/order.h, src/loopfacts.h, src/looplang*.h) prints no row.
#   (G) the cache and the sidecar: a run cached with the kind OFF, then ON, prints the uncached rows; a pinned sidecar records
#       `superlinearon 1` and a new site against it prints; a sidecar without that line (written before the kind) prints none.
#   (H) --quality-off= refuses a name outside its closed list (a typo would leave the kind on with exit 0).
#
# usage: bash test/loopcheck.sh [path/to/ripwire]      RIPWIRE_BASE_BIN=/path/to/base/ripwire adds the base arms
set -u
ROOT=$( cd "$( dirname "$0" )/.." && pwd )
. "$ROOT/test/lib/clean-env.sh"
BIN=${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
FIX=$ROOT/test/loopfix
TMP=$( mktemp -d "${TMPDIR:-/tmp}/loopcheck.XXXXXX" )
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"
fails=0
ok() { echo "PASS $*"; }
no() { echo "FAIL $*"; fails=$(( fails + 1 )); }
[ -x "$BIN" ] || { echo "FAIL loopcheck: no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" loopcheck   # a binary that cannot run fails every arm: stop before them

# One repository per run: a seed commit, then the given files as one commit, so every site is new.
mkrepo()   # mkrepo DIR SRCDIR...
{
    local dir=$1; shift
    rm -rf "$dir"; mkdir -p "$dir"
    git -C "$dir" init -q
    echo seed >"$dir/SEED.md"
    git -C "$dir" add SEED.md
    git -C "$dir" -c user.name=t -c user.email=t@t -c commit.gpgsign=false commit -q -m seed
    local s
    for s in "$@"; do cp -R "${s%/}" "$dir/"; done
    git -C "$dir" add -A
    git -C "$dir" -c user.name=t -c user.email=t@t -c commit.gpgsign=false commit -q -m change
}
qd()       # qd DIR OUT [flags...]   — the range form, so only the selected kinds run; exit code to OUT.rc
{
    local dir=$1 out=$2; shift 2
    ( cd "$dir" && env -u RIPWIRE_QUALITY_OFF HOME="$TMP/home" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact "$@" ) >"$out" 2>"$out.err"   # status: written to $out.rc, which every caller compares
    echo $? >"$out.rc"
}
rows() { grep -o '<r kind="super-linear"[^>]*>' "$1" || true; }

# ── (A) (B) (D) per language ─────────────────────────────────────────────────────────────────────────────────────
for langdir in "$FIX"/*/; do
    lang=$( basename "$langdir" )
    [ "$lang" = TEMPLATE ] && continue
    repo=$TMP/repo_$lang
    mkrepo "$repo" "$langdir"*/
    qd "$repo" "$TMP/$lang.xml" --quality-kinds=super-linear
    echo "-- $lang: $BIN . --quality-delta=HEAD~1..HEAD --quality-kinds=super-linear (rc $( cat "$TMP/$lang.xml.rc" ))"
    rows "$TMP/$lang.xml" | sed 's/^/   /'
    python3 -I - "$repo" "$TMP/$lang.xml" "$lang" >"$TMP/$lang.verdict" <<'PY'
import html, os, re, sys
repo, doc, lang = sys.argv[1:4]
text = open(doc).read()
rows = re.findall(r'<r kind="super-linear"[^>]*>', text)
def attr(r, a):
    m = re.search(' ' + a + r'="([^"]*)"', r)
    return html.unescape(m.group(1)) if m else ''
pos = neg = posOk = negOk = 0
for ident in sorted(os.listdir(repo)):
    d = os.path.join(repo, ident)
    if not os.path.isdir(d) or ident.startswith('.'):
        continue
    order, cls, note = open(os.path.join(d, 'expect.tsv')).read().split('\n')[1].split('\t')
    src = [f for f in os.listdir(d) if f.startswith('site.')][0]
    lines = open(os.path.join(d, src)).read().split('\n')
    site = next((i + 1 for i, l in enumerate(lines) if 'SITE' in l and ('//' in l or '/*' in l)), 0)
    mine = [r for r in rows if attr(r, 'p').startswith(ident + '/')]
    got = ', '.join('%s %s' % (attr(r, 'p'), attr(r, 'why').split(':')[0]) for r in mine) or 'no row'
    if order == '?':
        print('INFO (A) %s %s/%s [%s] stage 2 decides: %s' % (lang, ident, src, cls, got))
    elif order == '-':
        neg += 1
        good = not mine
        negOk += good
        print('%s (A) %s look-alike %s [%s] prints no row: %s' % ('PASS' if good else 'FAIL', lang, ident, cls, got))
    else:
        pos += 1
        good = any(attr(r, 'p') == '%s/%s:%d' % (ident, src, site) and attr(r, 'why').split(':')[0] == order for r in mine)
        posOk += good
        print('%s (A) %s positive %s [%s] has the %s row at line %d: %s' % ('PASS' if good else 'FAIL', lang, ident, cls, order, site, got))
print('%s (A) %s premise: %d positives and %d look-alikes seen (0 of either fails)' % ('PASS' if pos and neg else 'FAIL', lang, pos, neg))
print('INFO (A) %s positives %d/%d, look-alikes clean %d/%d' % (lang, posOk, pos, negOk, neg))
bad = [r for r in rows if ' gating="1"' in r or ' fix=' in r]
print('%s (B) %s report-only: %d rows, none gating, none with fix=' % ('PASS' if rows and not bad else 'FAIL', lang, len(rows)))
PY
    [ $? = 0 ] || no "(A) $lang the fixture verifier exited non-zero (a verifier that stops part-way is never a pass)"
    cat "$TMP/$lang.verdict"
    fails=$(( fails + $( grep -c '^FAIL' "$TMP/$lang.verdict" ) ))
    if [ "$( cat "$TMP/$lang.xml.rc" )" = 0 ]; then ok "(B) $lang exit 0 (report-only rows never move it)"; else no "(B) $lang exit $( cat "$TMP/$lang.xml.rc" ), want 0"; fi

    # (C) the kill switch, argv and env, the kind and the language
    qd "$repo" "$TMP/$lang.off.xml" --quality-kinds=super-linear --quality-off=super-linear
    ( cd "$repo" && RIPWIRE_QUALITY_OFF=super-linear HOME="$TMP/home" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact --quality-kinds=super-linear ) >"$TMP/$lang.env.xml" 2>/dev/null || no "(C) $lang the RIPWIRE_QUALITY_OFF run exited $?"
    qd "$repo" "$TMP/$lang.offlang.xml" --quality-kinds=super-linear "--quality-off=super-linear:$lang"
    qd "$repo" "$TMP/$lang.offother.xml" --quality-kinds=super-linear "--quality-off=super-linear:rs"
    for _r in off offlang offother; do
        [ "$( cat "$TMP/$lang.$_r.xml.rc" )" = 0 ] || no "(C) $lang the $_r run exited $( cat "$TMP/$lang.$_r.xml.rc" ) (a crash prints no row: never a pass)"
    done
    grep -q '<quality-delta ' "$TMP/$lang.env.xml" || no "(C) $lang the RIPWIRE_QUALITY_OFF run printed no quality-delta document"
    n_off=$( rows "$TMP/$lang.off.xml" | grep -c . ); n_on=$( rows "$TMP/$lang.xml" | grep -c . )
    if [ "$n_on" -gt 0 ] && [ "$n_off" = 0 ]; then ok "(C) $lang --quality-off=super-linear: $n_on rows ON, 0 OFF"; else no "(C) $lang --quality-off=super-linear: $n_on ON, $n_off OFF"; fi
    if cmp -s "$TMP/$lang.off.xml" "$TMP/$lang.env.xml"; then ok "(C) $lang argv OFF == RIPWIRE_QUALITY_OFF=super-linear, byte for byte"; else no "(C) $lang argv OFF differs from the env OFF"; fi
    grep -q '<quality-delta ' "$TMP/$lang.offlang.xml" || no "(C) $lang the --quality-off=super-linear:$lang run printed no quality-delta document"
    n_lang=$( rows "$TMP/$lang.offlang.xml" | grep -c . )
    if [ "$n_lang" = 0 ]; then ok "(C) $lang --quality-off=super-linear:$lang: 0 rows"; else no "(C) $lang --quality-off=super-linear:$lang still prints $n_lang rows"; fi
    if cmp -s "$TMP/$lang.xml" "$TMP/$lang.offother.xml"; then ok "(C) $lang --quality-off=super-linear:rs leaves the $lang rows byte-identical"; else no "(C) $lang another language's OFF moved the $lang document"; fi
    if [ -n "${RIPWIRE_BASE_BIN:-}" ] && [ -x "${RIPWIRE_BASE_BIN}" ]; then
        qd "$repo" "$TMP/$lang.allon.json" --json --quality-off=super-linear
        ( cd "$repo" && HOME="$TMP/home" "$RIPWIRE_BASE_BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact --json ) >"$TMP/$lang.base.json" 2>/dev/null   # status: an all-kind run may exit 2 on gating rows; the arm compares its bytes with the head OFF run, which shares the exit
        if cmp -s "$TMP/$lang.allon.json" "$TMP/$lang.base.json"; then ok "(C) $lang OFF --json (all kinds) is byte-identical to RIPWIRE_BASE_BIN"; else no "(C) $lang OFF --json differs from RIPWIRE_BASE_BIN"; fi
        grep -q 'super-linear' "$TMP/$lang.base.json" && no "(D) $lang the base binary prints super-linear" || ok "(D) $lang red on base: the base binary prints no super-linear row"
    else
        echo "INFO (C)(D) $lang base arms skipped: RIPWIRE_BASE_BIN not set"
    fi
done
if grep -q 'PASS (A) cpp positive P5 ' "$TMP/cpp.verdict" && grep -q 'PASS (A) cpp look-alike L13 ' "$TMP/cpp.verdict"; then ok "(D) red on base: the pre-#868 defectSitesOf (P5) has its row, the fixed twin (L13) none"; else no "(D) P5 / L13 pair"; fi

# ── (E) scaling ──────────────────────────────────────────────────────────────────────────────────────────────────
gen()   # gen SHAPE N DIR
{
    mkdir -p "$3"
    python3 -I - "$1" "$2" "$3/gen.h" <<'PY'
import sys
shape, n, path = sys.argv[1], int(sys.argv[2]), sys.argv[3]
out = ['#include <algorithm>', '#include <vector>']
if shape == 'siblings':
    out.append('int f( std::vector<int>& v, std::vector<int>& w ) {\n    int s = 0;')
    for i in range(n):
        out.append('    for( int x : v ) { if( std::find( w.begin(), w.end(), x + %d ) == w.end() ) { w.push_back( x ); } }' % i)
    out.append('    return s;\n}')
elif shape == 'nesting':
    out.append('class C { std::vector<int> xs_; int f(); };\nint C::f() {\n    int s = 0;')
    for i in range(n):
        out.append('    ' * (i + 1) + 'for( int a%d : xs_ ) {' % i)
    out.append('    ' * (n + 1) + 's += a0;')
    for i in reversed(range(n)):
        out.append('    ' * (i + 1) + '}')
    out.append('    return s;\n}')
elif shape == 'functions':
    for i in range(n):
        out.append('int f%d( std::vector<int>& v ) { std::vector<int> w; for( int x : v ) { if( std::find( w.begin(), w.end(), x ) == w.end() ) { w.push_back( x ); } } return int( w.size() ); }' % i)
else:   # oneline: one function on one line, n statements
    out.append('int f( std::vector<int>& v ) { int s = 0; ' + ' '.join('s += v[%d];' % (i % 7) for i in range(n)) + ' for( int x : v ) { s += x; } return s; }')
open(path, 'w').write('\n'.join(out) + '\n')
PY
}
# The counter: instructions retired where /usr/bin/time -l reports a NONZERO count (a macOS VM prints the line with 0, which
# read as "no cost measured" on the macOS CI legs), else CPU time. LOOPCHECK_CLOCK=cpu forces CPU time (to rehearse the
# Linux path on a Mac).
clock=cpu
if [ "${LOOPCHECK_CLOCK:-}" != cpu ] && [ "$( /usr/bin/time -l true 2>&1 | awk '/instructions retired/ { print $1 }' )" -gt 0 ] 2>/dev/null; then clock=instructions; fi
# scale CLOCK SMALLREPO BIGREPO LAST -> one verdict line: ok|bad|floor|nocost TEXT
# The bound is 6x in instructions and 12x in CPU time: on CI the CPU-time ratio of this kind's linear work (4.0x in
# instructions and in loop_reads) read 6.08x, 7.39x and 8.38x (LOOPCHECK-E-FLAKE; the S cost under-measured on a shared
# runner), so a 6x CPU bound failed unrelated PRs. The strict verdict is the (E) count arm; this one catches gross growth.
# The kind's cost at a size is ON minus OFF. Each of the four runs (S ON, S OFF, 4S ON, 4S OFF) is repeated in interleaved
# rounds and the MINIMUM kept (noise only adds work: a contended core, a cold cache); a ratio over the bound is re-measured with as
# many rounds again before it reads bad, so one slow round cannot fail the arm and a real quadratic (16x) still does.
# A kind cost at S under the floor (CPU: 40 ms or 5 % of the run; instructions: 5 % of the run; either way at least the
# host's own spread at S, median minus minimum of the ON and of the OFF samples, added) is noise, so a ratio over
# it means nothing (LOOPCHECK-E: CI read 16 -> 98 cpu-ms as 6.1x and 6 -> 57 as 9.5x): that reads `floor` and the caller
# re-measures one size up; at the LAST size the 4S cost is judged against the floor and the line says so. A run that
# measured nothing (a counter that reads 0) falls back to CPU time; a run that did not finish reads `nocost`.
scale()
{
    python3 -I - "$1" "$BIN" "$TMP/home" "$2" "$3" "$4" <<'PY'
import os, resource, subprocess, sys
clock, binp, home, small, big, last = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6] == "1"
env = dict(os.environ); env.pop("RIPWIRE_QUALITY_OFF", None); env["HOME"] = home
args = [binp, ".", "--quality-delta=HEAD~1..HEAD", "--no-cache", "--legend=compact", "--quality-kinds=super-linear"]
runs = ((small, False), (small, True), (big, False), (big, True))
names = ("S ON", "S OFF", "4S ON", "4S OFF")

transient = []   # runs that exited non-zero and then finished on a retry: named on the verdict line, never silent
def run(d, off):   # -> (count, None) or (None, why); a run that exits non-zero is retried twice before it reads as no cost
    for attempt in range(3):
        v, why = run_once(d, off)
        if why is None or why.startswith("TIMEOUT"):
            break
        if attempt < 2:
            transient.append(why)
    return v, why

def run_once(d, off):
    cmd = args + (["--quality-off=super-linear"] if off else [])
    if clock == "instructions":
        cmd = ["/usr/bin/time", "-l"] + cmd
    r0 = resource.getrusage(resource.RUSAGE_CHILDREN)
    try:
        p = subprocess.run(cmd, cwd=d, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=300)
    except subprocess.TimeoutExpired:
        return None, "TIMEOUT after 300 s"
    r1 = resource.getrusage(resource.RUSAGE_CHILDREN)
    if p.returncode != 0:
        said = [l for l in p.stderr.decode(errors="replace").splitlines() if l.strip() and "instructions retired" not in l]
        return None, "exit %d%s" % (p.returncode, ": " + said[-1][:300] if said else "")
    if clock == "instructions":
        for line in p.stderr.decode(errors="replace").splitlines():
            if "instructions retired" in line:
                return int(line.split()[0]), None
        return 0, None
    return round(((r1.ru_utime - r0.ru_utime) + (r1.ru_stime - r0.ru_stime)) * 1000), None

best = [None] * 4
seen = [[] for _ in range(4)]   # every sample: the spread at S is part of the floor
def rounds(n):
    global clock
    for k in range(n):
        order = range(4) if k % 2 == 0 else reversed(range(4))   # alternate the order: no run always goes first
        for i in order:
            v, why = run(*runs[i])
            if why:
                print("nocost (the %s run did not finish: %s, in %s)" % (names[i], why, runs[i][0])); sys.exit(0)
            if v <= 0 and clock == "instructions":   # a counter that reads 0: fall back to CPU time and start over
                clock = "cpu"; best[:] = [None] * 4; seen[:] = [[] for _ in range(4)]; return rounds(5)
            if v <= 0:
                print("nocost (the %s run measured %d %s, in %s)" % (names[i], v, clock, runs[i][0])); sys.exit(0)
            best[i] = v if best[i] is None else min(best[i], v)
            seen[i].append(v)
    return n

reps = rounds(3 if clock == "instructions" else 5)
def judge():
    on_s, off_s, on_b, off_b = best
    ks, kb = on_s - off_s, on_b - off_b
    spread = sum(sorted(x)[len(x) // 2] - min(x) for x in seen[:2])   # a noisy host (a loaded laptop, mixed cores) widens the floor
    floor = max(0.05 * on_s, 40 if clock == "cpu" else 0, spread)
    unit = "cpu-ms" if clock == "cpu" else "instructions"
    ratio = kb / max(ks, floor)
    text = "%.2f %s S=%d/%d 4S=%d/%d (ON/OFF, min of %%d)" % (ratio, unit, on_s, off_s, on_b, off_b)
    return ks < floor, ratio, text, floor
under, ratio, text, floor = judge()
limit = 6 if clock == "instructions" else 12
if ratio > limit:   # confirm before failing: as many rounds again, minima pooled
    reps += rounds(reps)
    under, ratio, text, floor = judge()
    limit = 6 if clock == "instructions" else 12   # the confirmation may have fallen back to CPU time: its bound, not the counter's
text = text % reps
if transient:
    text += ", %d run(s) exited non-zero and finished on a retry (last: %s)" % (len(transient), transient[-1])
if under and not last:
    print("floor " + text); sys.exit(0)
if under:
    text += ", the kind's cost at S under the %d floor: 4S judged against the floor" % floor
print(("ok " if ratio <= limit else "bad ") + text + ", bound %dx" % limit)
PY
}
# warm DIR OUT: a repo's first run, with the count arm's counter on. A non-zero exit is retried twice, as scale() retries
# its measured runs (a loaded host showed one silent exit 1 here), and each retry is named with the run's last stderr line.
warm()
{
    local t
    for t in 1 2 3; do
        RIPWIRE_TEST_QUALITY_SCAN_COUNTERS=1 qd "$1" "$2" --quality-kinds=super-linear
        [ "$( cat "$2.rc" )" = 0 ] && return 0
        [ "$t" -lt 3 ] && echo "INFO (E) the warm run in ${1##*/} exited $( cat "$2.rc" ) (attempt $t: $( grep -v '^ *$' "$2.err" | tail -1 | cut -c1-200 )); retrying"
    done
    return 0   # status: the caller reads $2.rc (the premise check names a run that never finished)
}
reads_of() { sed -n 's/.*ripwire: qscan .* loop_reads=\([0-9][0-9]*\).*/\1/p' "$1" | tail -1; }   # the count arm's counter, '' when absent
# nesting does not go a size up: its cost is quadratic in the DEPTH by design (each loop reads its enclosing loops; 64 -> 256
# measured 9.5x in instructions), and a 256-deep nest is no real input. At 16 vs 64 it is judged against the floor.
# SHAPE:S:UP:CMAX — CMAX bounds the count arm: 5x for the linear shapes (each reads exactly 4.00x), 17x for nesting, whose
# reads are quadratic in the depth by design (13.2x at 16 -> 64; a cubic would read 64x).
for spec in siblings:400:1:5 nesting:16:0:17 functions:400:1:5 oneline:20000:1:5; do
    shape=${spec%%:*}; rest=${spec#*:}; s=${rest%%:*}; rest=${rest#*:}; up=${rest%%:*}; cmax=${rest#*:}; big=$(( s * 4 ))
    for n in "$s" "$big"; do
        gen "$shape" "$n" "$TMP/scale_${shape}_$n/x"; mkrepo "$TMP/scale_${shape}_r$n" "$TMP/scale_${shape}_$n/x"
    done
    warm "$TMP/scale_${shape}_r$s" "$TMP/scale_${shape}.xml"
    # warm the 4S repo too: the first run in a fresh repo pays one-time git work (measured 4.9e9 vs 0.5e9 instructions on the
    # same 1600-loop input), which would be charged to whichever arm ran first. Both warm runs carry the count arm's counter.
    warm "$TMP/scale_${shape}_r$big" "$TMP/scale_${shape}_b.xml"
    n_scale=$( rows "$TMP/scale_${shape}.xml" | grep -c . )
    case "$shape" in oneline) want_rows=0 ;; *) want_rows=1 ;; esac
    if [ "$( cat "$TMP/scale_${shape}.xml.rc" )" != 0 ] || [ "$( cat "$TMP/scale_${shape}_b.xml.rc" )" != 0 ] || { [ "$want_rows" = 1 ] && [ "$n_scale" = 0 ]; }; then
        no "(E) scaling $shape S=$s: both inputs must run (rc S $( cat "$TMP/scale_${shape}.xml.rc" ), 4S $( cat "$TMP/scale_${shape}_b.xml.rc" )) and, for this shape, print rows ($n_scale): a premise for the cost ratio"
    fi
    # (E) count: the reader's work at 4S over S, from the two warm runs (no extra run); exact, so no rounds and no floor
    c_s=$( reads_of "$TMP/scale_${shape}.xml.err" ); c_b=$( reads_of "$TMP/scale_${shape}_b.xml.err" )
    if [ -z "$c_s" ] || [ -z "$c_b" ] || [ "$c_s" = 0 ]; then
        no "(E) count $shape S=$s: no loop_reads= at S ('$c_s') or 4S ('$c_b') under RIPWIRE_TEST_QUALITY_SCAN_COUNTERS=1: a premise for the count ratio"
    else
        c_ratio=$( awk -v a="$c_s" -v b="$c_b" 'BEGIN { printf "%.2f", b / a }' )
        if awk -v a="$c_s" -v b="$c_b" -v m="$cmax" 'BEGIN { exit !( b <= m * a ) }'; then
            ok "(E) count $shape S=$s vs 4S=$big: the loop reader's reads grow ${c_ratio}x ($c_s -> $c_b), <= ${cmax}x"
        else
            no "(E) count $shape S=$s vs 4S=$big: the loop reader's reads grow ${c_ratio}x ($c_s -> $c_b), > ${cmax}x"
        fi
    fi
    verdict=$( scale "$clock" "$TMP/scale_${shape}_r$s" "$TMP/scale_${shape}_r$big" $(( 1 - up )) )
    if [ "$up" = 1 ] && { [ "${verdict%% *}" = floor ] || [ "${verdict%% *}" = nocost ]; }; then   # one size up: S becomes the warmed 4S repo
        echo "     (E) $shape S=$s: ${verdict}; re-measuring at S=$big vs 4S=$(( big * 4 ))"
        s=$big; big=$(( s * 4 ))
        gen "$shape" "$big" "$TMP/scale_${shape}_$big/x"; mkrepo "$TMP/scale_${shape}_r$big" "$TMP/scale_${shape}_$big/x"
        warm "$TMP/scale_${shape}_r$big" "$TMP/scale_${shape}_c.xml"
        verdict=$( scale "$clock" "$TMP/scale_${shape}_r$s" "$TMP/scale_${shape}_r$big" 1 )
    fi
    case "$verdict" in
        ok*)     ok "(E) time $shape S=$s vs 4S=$big: the kind's cost grows ${verdict#ok }" ;;
        nocost*) no "(E) time $shape S=$s vs 4S=$big: no cost measured ${verdict#nocost }: a premise for the cost ratio" ;;
        *)       no "(E) time $shape S=$s vs 4S=$big: the kind's cost grows ${verdict#bad }: over the bound" ;;
    esac
done

# ── (G) the cache and the pinned baseline ────────────────────────────────────────────────────────────────────────
# A snapshot cached with the kind off is never read by a run with it on (the qsnap key folds the kill switch); a pinned
# sidecar records `superlinearon 1`, and one without it (written before the kind) judges no super-linear row.
cache_home=$TMP/cachehome; mkdir -p "$cache_home"
( cd "$TMP/repo_cpp" && HOME="$cache_home" "$BIN" . --quality-delta=HEAD~1..HEAD --legend=compact --quality-kinds=super-linear --quality-off=super-linear ) >"$TMP/cache.off.xml" 2>/dev/null || no "(G) the cached OFF run exited $?"
( cd "$TMP/repo_cpp" && HOME="$cache_home" "$BIN" . --quality-delta=HEAD~1..HEAD --legend=compact --quality-kinds=super-linear ) >"$TMP/cache.on.xml" 2>/dev/null || no "(G) the cached ON run exited $?"
n_cache=$( rows "$TMP/cache.on.xml" | grep -c . ); n_nocache=$( rows "$TMP/cpp.xml" | grep -c . )
if [ "$n_nocache" -gt 0 ] && [ "$n_cache" = "$n_nocache" ]; then ok "(G) cached OFF then ON: $n_cache rows, as the uncached run"; else no "(G) cached OFF then ON: $n_cache rows, uncached $n_nocache"; fi
pin=$TMP/pinrepo
mkrepo "$pin" "$FIX/TEMPLATE"
( cd "$pin" && HOME="$cache_home" "$BIN" . --quality-baseline --no-cache ) >/dev/null 2>&1 || no "(G) --quality-baseline exited $?"
if grep -q '^superlinearon 1$' "$pin/.ripwire_quality_baseline" 2>/dev/null; then ok "(G) a pinned sidecar records superlinearon 1"; else no "(G) the pinned sidecar has no superlinearon line"; fi
cp -R "$FIX/cpp/P1" "$pin/P1"
( cd "$pin" && HOME="$cache_home" "$BIN" . --quality-delta --no-cache --legend=compact ) >"$TMP/pin.on.xml" 2>/dev/null || no "(G) the pinned-sidecar run exited $?"
n_pin=$( rows "$TMP/pin.on.xml" | grep -c . )
if [ "$n_pin" -gt 0 ]; then ok "(G) a new site against the pinned sidecar prints its row ($n_pin)"; else no "(G) no row for a new site against the pinned sidecar"; fi
grep -v '^superlinearon ' "$pin/.ripwire_quality_baseline" >"$TMP/old.sidecar" && cp "$TMP/old.sidecar" "$pin/.ripwire_quality_baseline"
( cd "$pin" && HOME="$cache_home" "$BIN" . --quality-delta --no-cache --legend=compact ) >"$TMP/pin.old.xml" 2>/dev/null || no "(G) the pre-kind-sidecar run exited $?"
n_old=$( rows "$TMP/pin.old.xml" | grep -c . )
if grep -q '<quality-delta ' "$TMP/pin.old.xml" && [ "$n_old" = 0 ]; then
    ok "(G) a sidecar without superlinearon (written before the kind) judges no row"
else
    no "(G) a pre-kind sidecar printed $n_old super-linear rows (every existing site would read as new)"
fi

# ── (H) the kill switch refuses an unknown name ──────────────────────────────────────────────────────────────────
( cd "$TMP/repo_cpp" && HOME="$TMP/home" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --quality-off=superlinear ) >/dev/null 2>"$TMP/bad.err"   # status: compared on the next line (rc_bad, want 1)
rc_bad=$?
if [ "$rc_bad" = 1 ] && grep -q 'quality-off' "$TMP/bad.err"; then ok "(H) --quality-off=superlinear (a typo) is refused, exit 1"; else no "(H) a misspelled --quality-off= name: exit $rc_bad"; fi

# ── (F) self-check ───────────────────────────────────────────────────────────────────────────────────────────────
mkdir -p "$TMP/self/src"
cp "$ROOT/src/order.h" "$ROOT/src/loopfacts.h" "$ROOT"/src/looplang*.h "$TMP/self/src/"
mkrepo "$TMP/selfrepo" "$TMP/self/src"
qd "$TMP/selfrepo" "$TMP/self.xml" --quality-kinds=super-linear
n_self=$( rows "$TMP/self.xml" | grep -c . )
n_files=$( ls "$TMP/selfrepo/src" | grep -c . )
if [ "$n_files" -ge 4 ] && [ "$n_self" = 0 ] && [ "$( cat "$TMP/self.xml.rc" )" = 0 ]; then
    ok "(F) self-check: the engine's own $n_files files print no super-linear row"
else
    no "(F) self-check: $n_self rows on the engine's own $n_files files (rc $( cat "$TMP/self.xml.rc" ))"; rows "$TMP/self.xml" | sed 's/^/   /'
fi

if [ "$fails" -gt 0 ]; then
    echo "loopcheck: $fails FAILED"
    exit 1
fi
echo "loopcheck: all arms passed"
