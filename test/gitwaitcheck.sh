#!/usr/bin/env bash
# gitwaitcheck.sh — GIT-WAIT: a one-shot --html starts its git questions beside the ingest, so the page waits for about ONE
# git child instead of five in a row, and answers byte-identically.
#
# WHY. On a loaded machine each git child costs seconds (process spawn itself measured 1.7-2.8 s at load 13-18), and --html
# asked its questions serially on the main thread after the graph: HEAD's sha and `status --porcelain` for the at= stamp
# (htmlProvenanceFor → stampAt), HEAD's committer epoch and the churn `git log`, and `rev-parse --show-toplevel` for the
# churn's path offset. llm-d's warm --html spent 98 % of its main thread waiting on them (git_spawns=5). The fix starts them
# where a --for starts its own: the STAMP record (gitstampcache.h) answers the small questions on a warm tree, the early
# status probe (gitstamp.h DirtyPrefetch) and the churn walk's git half (gitmine.h gitChurnTally) run on workers.
#
# THE OBSERVABLES.
#   * git_spawns: RIPWIRE_STATS' `ripwire: stats <verb> git_spawns=N` (--html is the map's own path: verb `map`).
#   * the CRITICAL PATH: a PATH shim in front of git sleeps GW_SLEEP seconds per child and logs each child's start and end.
#     The critical-path count is the longest chain of children each of which started after the previous one ENDED — the
#     children the run had to wait for one after another. Two children started together count once; five in a row count
#     five. The sleep makes the shape visible on any machine (a child's own runtime is milliseconds on a quiet box).
#
# ARMS (a fixture repo: three commits, an untracked file for the dirty states; warm = the THIRD run on one cache dir)
#   (P) PREMISE, per verb: the stats line is printed, the shim saw >= 1 child, and the chain was computed over >= 1 child —
#       a count of zero judges nothing.
#   (A) THE BOUND, warm --html: git_spawns <= 2 and critical path <= 1. RED on 10dce33a3: 5 spawns, a chain of 5.
#   (F) THE GUARD, warm --for: git_spawns <= 1 and critical path <= 1 (unchanged by this lane; it must stay so).
#   (I) IDENTITY: stdout and the exit code of --for, --html and --hotspots are byte-identical to the SERIAL control
#       (RIPWIRE_TEST_GITWAIT_MUTANT=serial: the probes run inline, as before), cold and warm, on a clean tree and a dirty
#       one; with RIPWIRE_GITWAIT_BASEBIN set, also to that binary's (the page's VERSION line, which names the binary, aside).
#   (W) --html=FILE INSIDE THE WORK TREE: the page file is created before the stamp's status runs, so at= must read +dirty,
#       exactly as the serial control's (the early probe must stand down there).
#   (M) MUTATION CONTROL: under RIPWIRE_TEST_GITWAIT_MUTANT=serial the (A) bound must FAIL — the bound can catch a
#       re-serialized probe.
#
# Usage: bash test/gitwaitcheck.sh [ripwire-binary]   (or RIPWIRE_BIN=…; the positional argument wins)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
[ -x "$BIN" ] || { echo "gitwaitcheck: no binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" gitwaitcheck   # a binary that cannot run fails every arm: stop before them
BASEBIN="${RIPWIRE_GITWAIT_BASEBIN:-}"
echo "gitwaitcheck: BIN=$BIN ($( "$BIN" --version 2>/dev/null | head -1 ))${BASEBIN:+ BASEBIN=$BASEBIN}"   # status: a label for the log
command -v git >/dev/null 2>&1 || { echo "gitwaitcheck: git missing (gate cannot run)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "gitwaitcheck: python3 missing (gate cannot run)"; exit 2; }
command -v perl >/dev/null 2>&1 || { echo "gitwaitcheck: perl missing (gate cannot run)"; exit 2; }
TMP="$( cd "$( mktemp -d )" && pwd -P )"; trap 'rm -rf "$TMP"' EXIT
REALGIT="$( command -v git )"
SLEEP="${GW_SLEEP:-2}"   # well above a loaded machine's spawn jitter between two children started together
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

# The shim: one line per git child, "<start> <end> <args>". Perl, so both times are read inside the shim's own process (a
# clock child per timestamp added its own spawn jitter, which on a loaded machine split two children started together).
mkdir -p "$TMP/shim"
cat > "$TMP/shim/git" <<EOF
#!/usr/bin/env perl
use strict; use warnings; use Time::HiRes qw( time sleep );
my \$t0 = time;
sleep( \$ENV{GW_SLEEP} // 0 );
my \$rc = system( '$REALGIT', @ARGV );
my \$t1 = time;
if( open( my \$log, '>>', \$ENV{GW_GITLOG} // '/dev/null' ) ) { printf \$log "%.3f %.3f %s\\n", \$t0, \$t1, join( ' ', @ARGV ); close \$log; }
exit( \$rc == -1 ? 127 : ( \$rc & 127 ) ? 128 + ( \$rc & 127 ) : \$rc >> 8 );
EOF
chmod +x "$TMP/shim/git"

# ─── the fixture ─────────────────────────────────────────────────────────────────────────────────────────────────────
FX="$TMP/fx"
mkdir -p "$FX/sub"
(
    cd "$FX" && git init -q . && git checkout -q -b main && git config user.email x@y && git config user.name x && git config commit.gpgsign false || exit 1   # a failed mkdir/cd must not commit into the caller's repo
    printf 'int alpha( int x ) { return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\n' > a.c
    printf 'def f(x):\n    return x + 1\n\ndef g(x):\n    return f(x) * 2\n' > sub/b.py
    git add . && git commit -qm init
    printf 'int alpha( int x ) { return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\nint eps( int q ) { return beta( q ); }\n' > a.c
    git commit -qam second
    printf 'def f(x):\n    return x + 2\n\ndef g(x):\n    return f(x) * 2\n' > sub/b.py && git commit -qam third
) >/dev/null 2>&1
# Back-date the work tree an hour and refresh the index: a file written in the same second as the index is racy and re-read,
# which moves a warm count (gitspawncheck does the same).
python3 -c 'import os, sys, time
t = time.time() - 3600
for d, dirs, files in os.walk( sys.argv[1] ):
    dirs[:] = [ x for x in dirs if x != ".git" ]
    for f in files: os.utime( os.path.join( d, f ), ( t, t ) )' "$FX"
git -C "$FX" status --porcelain >/dev/null 2>&1
[ "$( git -C "$FX" log --oneline | wc -l | tr -d ' ' )" = 3 ] && [ -z "$( git -C "$FX" status --porcelain )" ] || { no "fixture: expected three commits and a clean tree"; exit 1; }
sleep 3   # the warm snapshot records no tree while a ctime is younger than two seconds (warmsnap.h kRacySlackNs)

# run TAG BIN HOME ARG [env...] — one CLI run on the fixture behind the shim; leaves TAG.{out,err,rc,log}
run(){
    local tag=$1 bin=$2 home=$3 arg=$4; shift 4
    arg=${arg//_/ }
    mkdir -p "$home"; : > "$TMP/$tag.log"
    ( cd "$FX" && env "$@" PATH="$TMP/shim:$PATH" GW_GITLOG="$TMP/$tag.log" GW_SLEEP="$SLEEP" HOME="$home" TMPDIR="$home/" RIPWIRE_STATS=1 \
          "$bin" . "$arg" > "$TMP/$tag.out" 2> "$TMP/$tag.err"; echo $? > "$TMP/$tag.rc" )
}
# warm TAG BIN ARG [env...] — cold (TAG-c), a prime and the measured warm run (TAG-w), all on one fresh cache dir
warm(){
    local tag=$1 bin=$2 arg=$3; shift 3
    run "$tag-c" "$bin" "$TMP/h-$tag" "$arg" "$@"; run "$tag-p" "$bin" "$TMP/h-$tag" "$arg" "$@"; run "$tag-w" "$bin" "$TMP/h-$tag" "$arg" "$@"
}
n(){ sed -n "s/^ripwire: stats $2 git_spawns=\([0-9]*\)\$/\1/p" "$TMP/$1.err" | tail -1; }
shimn(){ wc -l < "$TMP/$1.log" | tr -d ' '; }
# chain TAG — the critical-path count: the longest run of children each starting after the previous one ended
chain(){ python3 - "$TMP/$1.log" <<'PY'
import sys
iv = sorted( ( float( a ), float( b ) ) for a, b, *_ in ( l.split( ' ', 2 ) for l in open( sys.argv[1] ) if l.strip() ) )
best = [ 1 ] * len( iv )
for j in range( len( iv ) ):
    for i in range( j ):
        if iv[i][1] <= iv[j][0]: best[j] = max( best[j], best[i] + 1 )
print( max( best ) if best else 0 )
PY
}
# bound TAG NAME VERB CAPSPAWN CAPCHAIN — (P) then the bound; returns 1 when the bound fails (so (M) can expect it)
bound(){
    local tag=$1 name=$2 what=$3 caps=$4 capc=$5 s c
    s=$( n "$tag" "$name" ); c=$( chain "$tag" )
    if [ -z "$s" ] || [ "$( shimn "$tag" )" -lt 1 ] || [ "$c" -lt 1 ]; then
        echo "P-FAIL $what premise: stats='$s' shim=$( shimn "$tag" ) chain=$c (a vacuous count proves nothing)"; return 2
    fi
    echo "P-OK $what: judged $( shimn "$tag" ) git children (stats git_spawns=$s, critical path $c)"
    if [ "$s" -le "$caps" ] && [ "$c" -le "$capc" ]; then echo "OK $what git_spawns=$s <= $caps, critical path $c <= $capc"; return 0; fi
    echo "BAD $what git_spawns=$s (cap $caps), critical path $c (cap $capc)"; sed 's/^/LOG        /' "$TMP/$tag.log"; return 1
}
report(){ while IFS= read -r line; do case $line in P-OK*|OK*) ok "${line#* }";; LOG*) printf '%s\n' "${line#LOG}";; *) no "${line#* }";; esac; done; }
same(){   # same A B what [filter] — stdout and exit code byte-identical (filter: drop the page's VERSION line)
    local fa="$TMP/$1.out" fb="$TMP/$2.out"
    if [ "${4:-}" = noversion ]; then grep -v '^const VERSION = ' "$fa" > "$fa.nv"; grep -v '^const VERSION = ' "$fb" > "$fb.nv"; fa="$fa.nv"; fb="$fb.nv"; fi
    if [ -s "$fa" ] && cmp -s "$fa" "$fb" && [ "$( cat "$TMP/$1.rc" )" = "$( cat "$TMP/$2.rc" )" ]; then
        ok "I: $3: stdout ($( wc -c < "$fa" | tr -d ' ' ) B) + exit $( cat "$TMP/$1.rc" ) byte-identical"
    else no "I: $3: answer differs (or is empty)"; diff "$fa" "$fb" | head -5; echo "     rc $( cat "$TMP/$1.rc" ) vs $( cat "$TMP/$2.rc" )"; fi
}

# ─── (A) + (F): the bounds ───────────────────────────────────────────────────────────────────────────────────────────
echo "  -- warm runs (shim sleep ${SLEEP}s per child)"
warm html "$BIN" --html
warm for "$BIN" --for=how_beta_calls_alpha
# report runs in THIS shell (a pipeline would run it in a subshell and lose its FAILs)
report < <( bound html-w map "A: warm --html" 2 1 )
report < <( bound for-w for "F: warm --for" 1 1 )

# ─── (M): the mutation control ───────────────────────────────────────────────────────────────────────────────────────
warm mhtml "$BIN" --html RIPWIRE_TEST_GITWAIT_MUTANT=serial
mres=$( bound mhtml-w map "M: warm --html, serial mutant" 2 1 ); mrc=$?
if [ $mrc -eq 1 ]; then ok "M: the serial mutant breaks the (A) bound: $( printf '%s\n' "$mres" | sed -n 's/^BAD //p' )"
else no "M: the serial mutant was not caught (rc=$mrc): $( printf '%s\n' "$mres" | tail -1 )"; fi

# ─── (I): identity, clean then dirty ─────────────────────────────────────────────────────────────────────────────────
GW_SLEEP_SAVED=$SLEEP; SLEEP=0   # identity needs no slow children
for state in clean dirty; do
    [ $state = dirty ] && printf 'scratch\n' > "$FX/notes.txt"
    for v in html:--html for:--for=how_beta_calls_alpha hot:--hotspots; do
        t=${v%%:*}; a=${v#*:}
        warm "i$state$t" "$BIN" "$a"
        warm "c$state$t" "$BIN" "$a" RIPWIRE_TEST_GITWAIT_MUTANT=serial
        same "i$state$t-c" "c$state$t-c" "$state cold $a vs the serial control"
        same "i$state$t-w" "c$state$t-w" "$state warm $a vs the serial control"
        if [ -n "$BASEBIN" ]; then
            warm "b$state$t" "$BASEBIN" "$a"
            same "i$state$t-c" "b$state$t-c" "$state cold $a vs the base binary" noversion
            same "i$state$t-w" "b$state$t-w" "$state warm $a vs the base binary" noversion
        fi
    done
    at=$( sed -n 's/^const AT = "\(.*\)";$/\1/p' "$TMP/i${state}html-w.out" )
    want=; [ $state = dirty ] && want=+dirty
    case $at in *+dirty) got=+dirty;; *) got=;; esac
    if [ -n "$at" ] && [ "$got" = "$want" ]; then ok "I: $state warm --html page stamp AT=\"$at\""; else no "I: $state warm --html page stamp AT=\"$at\" (want ${want:-no} +dirty)"; fi
done
rm -f "$FX/notes.txt"

# ─── (W): --html=FILE inside the work tree ───────────────────────────────────────────────────────────────────────────
for t in w wc; do
    e=; [ $t = wc ] && e=RIPWIRE_TEST_GITWAIT_MUTANT=serial
    rm -f "$FX/page.html"
    run "$t" "$BIN" "$TMP/h-w$t" --html=page.html $e
    mv "$FX/page.html" "$TMP/$t.out" 2>/dev/null
done
wat=$( sed -n 's/^const AT = "\(.*\)";$/\1/p' "$TMP/w.out" )
case $wat in
    *+dirty) ok "W: --html=page.html inside the tree stamps AT=\"$wat\" (the page file the run created is in the porcelain)";;
    *) no "W: --html=page.html inside the tree stamps AT=\"$wat\" (want +dirty: the early probe must stand down)";;
esac
same w wc "W: --html=page.html inside the tree vs the serial control"
SLEEP=$GW_SLEEP_SAVED

[ $fail -eq 0 ] && echo "gitwaitcheck: PASS" || echo "gitwaitcheck: FAIL"
exit $fail
