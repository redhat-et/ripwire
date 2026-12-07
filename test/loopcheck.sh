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
#   (E) scaling: four generated inputs at S and 4S (S sibling loops; nesting 16 vs 64; S functions; one line of S tokens):
#       the kind's own cost (ON minus OFF; instructions retired where /usr/bin/time -l reports them, else CPU time) at 4S is
#       <= 6x its cost at S. Premise: every run exits 0 with a count, and the looping shapes print rows at S. Each repo runs
#       once before it is measured, so no arm pays a fresh repo's first-run git work.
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
cost()  # cost DIR [flags] -> instructions retired (or milliseconds of CPU, prefixed c)
{
    local dir=$1; shift
    if /usr/bin/time -l true 2>&1 | grep -q 'instructions retired'; then
        ( cd "$dir" && /usr/bin/time -l env -u RIPWIRE_QUALITY_OFF HOME="$TMP/home" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact --quality-kinds=super-linear "$@" ) 2>&1 >/dev/null \
            | awk '/instructions retired/ { print $1 }'   # status: a failed run prints no count, which the verdict reads as bad
    else   # no instruction counter (Linux): CPU time, best of 3 -- a parallel runner's wall clock is not the work (TIMING-ARMS-CPU)
        local best='' r ms
        for _ in 1 2 3; do
            r=$( python3 "$ROOT/test/lib/caprun.py" 300 --cwd "$dir" --stdout /dev/null --stderr /dev/null --clock cpu -- \
                env -u RIPWIRE_QUALITY_OFF HOME="$TMP/home" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact --quality-kinds=super-linear "$@" 2>&1 | tail -1 )
            case "$r" in "rc=0 ms="*) ms=${r##* ms=} ;; *) return 0 ;; esac   # status: a run that did not finish prints no count, which the verdict reads as bad
            if [ -z "$best" ] || [ "$ms" -lt "$best" ]; then best=$ms; fi
        done
        echo "c$best"
    fi
}
for spec in siblings:400 nesting:16 functions:400 oneline:20000; do
    shape=${spec%%:*}; s=${spec##*:}; big=$(( s * 4 ))
    gen "$shape" "$s" "$TMP/scale_${shape}_s/x"; gen "$shape" "$big" "$TMP/scale_${shape}_b/x"
    mkrepo "$TMP/scale_${shape}_rs" "$TMP/scale_${shape}_s/x"; mkrepo "$TMP/scale_${shape}_rb" "$TMP/scale_${shape}_b/x"
    qd "$TMP/scale_${shape}_rs" "$TMP/scale_${shape}.xml" --quality-kinds=super-linear
    # warm the 4S repo too: the first run in a fresh repo pays one-time git work (measured 4.9e9 vs 0.5e9 instructions on the
    # same 1600-loop input), which would be charged to whichever arm ran first
    qd "$TMP/scale_${shape}_rb" "$TMP/scale_${shape}_b.xml" --quality-kinds=super-linear
    n_scale=$( rows "$TMP/scale_${shape}.xml" | grep -c . )
    case "$shape" in oneline) want_rows=0 ;; *) want_rows=1 ;; esac
    if [ "$( cat "$TMP/scale_${shape}.xml.rc" )" != 0 ] || [ "$( cat "$TMP/scale_${shape}_b.xml.rc" )" != 0 ] || { [ "$want_rows" = 1 ] && [ "$n_scale" = 0 ]; }; then
        no "(E) scaling $shape S=$s: both inputs must run (rc S $( cat "$TMP/scale_${shape}.xml.rc" ), 4S $( cat "$TMP/scale_${shape}_b.xml.rc" )) and, for this shape, print rows ($n_scale): a premise for the cost ratio"
    fi
    on_s=$( cost "$TMP/scale_${shape}_rs" ); off_s=$( cost "$TMP/scale_${shape}_rs" --quality-off=super-linear )
    on_b=$( cost "$TMP/scale_${shape}_rb" ); off_b=$( cost "$TMP/scale_${shape}_rb" --quality-off=super-linear )
    verdict=$( python3 -I -c 'import sys
if any(not x.lstrip("c").isdigit() or int(x.lstrip("c")) == 0 for x in sys.argv[1:5]):
    print("bad (no cost measured: a run failed or printed no count) %s" % " ".join(sys.argv[1:5])); sys.exit(0)
v = [int(x.lstrip("c") or 0) for x in sys.argv[1:5]]
unit = "cpu-ms" if sys.argv[1].startswith("c") else "instructions"
ks, kb = max(v[0] - v[1], 1), max(v[2] - v[3], 1)
floor = 0.05 * v[0]   # a kind cost under 5 % of the run at S is noise (instruction counts and CPU time both move that much run to run): judge the 4S run against that floor instead
ratio = kb / max(ks, floor)
print("%s %.2f %s S=%d/%d 4S=%d/%d" % ("ok" if ratio <= 6 else "bad", ratio, unit, v[0], v[1], v[2], v[3]))' "$on_s" "$off_s" "$on_b" "$off_b" )
    case "$verdict" in
        ok*) ok "(E) scaling $shape S=$s vs 4S=$big: the kind's cost grows ${verdict#ok } (ON/OFF), <= 6x" ;;
        *)   no "(E) scaling $shape S=$s vs 4S=$big: the kind's cost grows ${verdict#bad } (ON/OFF), > 6x" ;;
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
