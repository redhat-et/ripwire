#!/usr/bin/env bash
# gitspawncheck.sh — GIT-SPAWN-DIET-2: every one-shot CLI verb asks each per-process git fact once, and the diet moves no byte.
#
# WHY THIS FILE EXISTS. A verb's wall time on a loaded machine is roughly (git children started one after another) x (the
# cost of one exec through /bin/sh and git's launcher); L4 measured each spawn 5-35x slower under load. A logging shim on
# the ripwire tree (2026-12-02) found the same questions asked over and over inside one process: `rev-parse --verify
# --quiet HEAD` three times in --edit-check and --merge-scout, `rev-parse --is-shallow-repository` twice in five verbs,
# `status --porcelain` twice in --merge-scout, HEAD's committer epoch (`log -1 --format=%ct HEAD`) three times in
# --quality-delta, and the warm snapshot's git-inputs child twice in a cold --for. QD-SPAWN-DIET (#980) answered them
# once per process for --quality-delta only (src/gitcallmemo.h); this lane arms that memo for every one-shot CLI run.
#
# THE COUNT. RIPWIRE_STATS prints `ripwire: stats <verb> git_spawns=N` (the verb without its dashes; the bare map is
# `map`): every child the run started, counted at the os::popen / os::system seam. Each child is a shell running git (the
# warm snapshot's `rev-parse && config --list` is ONE child running two gits), so N never exceeds the git runs a PATH
# shim logs.
#
# ARMS (a dirty fixture: main + a two-commit branch `feat`, one tracked edit, one untracked file)
#   (P) PRECONDITION, per verb: the stats line is printed cold AND warm, cold N >= 1 and the shim saw >= 1 git run, and
#       N <= the shim's count — a missing line or a counter that never moves makes every bound vacuous.
#   (A) THE BOUND, per verb, cold and warm: N <= the cap in the table below. Red on lane/qd-spawn-diet 3381450a4: no
#       stats line outside --quality-delta (and the shim counts exceed the caps for every verb with a repeat).
#   (B) THE CONTROL, per verb: RIPWIRE_NO_GIT_MEMO=1 runs every git question as before. Its stdout and exit code must be
#       BYTE-IDENTICAL to the diet's, cold and warm; and for every verb with a repeated question its N must exceed the
#       cold or the warm cap (so the bound can fail).
#   (K) THE OLD KILL SWITCH. RIPWIRE_NO_QD_GIT_MEMO=1 (#980's name) still turns the memo off: same N and bytes as (B),
#       and more children than the diet.
#   (F) A FOLD GIT REFUSES. A shim fails exactly the folded `rev-parse --is-shallow-repository --show-prefix --verify`:
#       the run must fall back to the questions' own commands and answer byte-identically to the control (at= kept).
#   (W) A CACHE INSIDE THE WORK TREE: the status memo stands down (the run's own writes could show in a second status), so
#       --merge-scout asks status twice like the control, and answers byte-identically.
#   (S) THE LONG-LIVED SERVER sees the work tree move. One --mcp process answers quality_delta on a clean tree, then an
#       untracked file appears and the same process answers again: the second at= must carry +dirty. A server never
#       arms the memo, so a remembered `status --porcelain` cannot outlive a change under it (qdspawncheck (F) holds
#       the same for a HEAD move).
#
# Usage: bash test/gitspawncheck.sh [ripwire-binary]   (or RIPWIRE_BIN=…; the positional argument wins)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
[ -x "$BIN" ] || { echo "gitspawncheck: no binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" gitspawncheck   # a binary that cannot run fails every arm: stop before them
echo "gitspawncheck: BIN=$BIN ($( "$BIN" --version 2>/dev/null | head -1 ))"   # status: a label for the log; (P) proves the binary runs
command -v git >/dev/null 2>&1 || { echo "gitspawncheck: git missing (gate cannot run)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "gitspawncheck: python3 missing (gate cannot run)"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REALGIT="$( command -v git )"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

mkdir -p "$TMP/shim"
cat > "$TMP/shim/git" <<EOF
#!/bin/sh
printf '%s\n' "\$*" >> "\${GS_GITLOG:-/dev/null}"
exec "$REALGIT" "\$@"
EOF
chmod +x "$TMP/shim/git"

# ─── the fixture ─────────────────────────────────────────────────────────────────────────────────────────────────────
FX="$TMP/fx"
mkdir -p "$FX/sub"
(
    cd "$FX" && git init -q . && git checkout -q -b main && git config user.email x@y && git config user.name x || exit 1   # a failed mkdir/cd must not commit into the caller's repo
    printf 'int alpha( int x ) { return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\n' > a.c
    printf 'def f(x):\n    return x + 1\n\ndef g(x):\n    return f(x) * 2\n' > sub/b.py
    printf 'from sub.b import g\n\ndef test_g():\n    assert g(1) == 4\n' > test_b.py
    git add . && git commit -qm init
    printf 'int alpha( int x ) { return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\nint eps( int q ) { return beta( q ); }\n' > a.c
    git commit -qam second
    git checkout -qb feat
    printf 'def f(x):\n    return x + 2\n\ndef g(x):\n    return f(x) * 2\n' > sub/b.py && git commit -qam feat1
    printf 'int alpha( int x ) { return x + 3; }\nint beta( int x ) { return alpha( x ) * 2; }\nint eps( int q ) { return beta( q ); }\n' > a.c && git commit -qam feat2
    git checkout -q main
    printf 'int alpha( int x ) { if( x > 3 ) { return x - 1; } return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\nint eps( int q ) { return beta( q ); }\n' > a.c
    printf 'scratch\n' > notes.txt
) >/dev/null 2>&1
# Back-date every work-tree file an hour, then let git refresh its index: a file written in the same second as a cache or the
# index is "racy" and gets re-read, which moves a warm run's count by a child or two from run to run (#980 saw it too).
python3 -c 'import os, sys, time
t = time.time() - 3600
for d, dirs, files in os.walk( sys.argv[1] ):
    dirs[:] = [ x for x in dirs if x != ".git" ]
    for f in files: os.utime( os.path.join( d, f ), ( t, t ) )' "$FX"
[ "$( git -C "$FX" status --porcelain | wc -l | tr -d ' ' )" = 2 ] || { no "fixture: expected one tracked edit and one untracked file"; exit 1; }
# Back-dating moves mtime but not ctime, and the warm snapshot records no TREE while any file's (or the index's) ctime is
# younger than two seconds before its crawl (warmsnap.h kRacySlackNs). The first verbs ran inside that window and left
# their prime run to record, so their warm count moved by the snapshot's git-inputs child. Wait the window out once.
sleep 3

# The verbs, their argument, and the cap on git_spawns cold / warm: the diet's count on this fixture, the same in every run once
# the racy window is waited out (above). A verb marked `rep` asks at least one question twice without the memo, so (B) requires
# its control to exceed a cap (cold or warm: a cold --for records the warm snapshot's git inputs twice, its warm run asks
# nothing twice).
# qd 16/10 -> 18/12 (train-072, #988 x #989): CHECK-DEFAULTS' unscanned_langs= on the working-tree form asks git which files
# differ from HEAD (diff --name-only HEAD) and which are untracked (ls-files --others --exclude-standard) — two NEW questions,
# each asked once, and only when the tree is not HEAD's (this fixture is dirty). Nothing the diet removed came back.
# qd 18/12 -> 19/13 (DONE-VERDICT): the dirty tree's <verdict> row reads the working tree's hunks vs HEAD once
# (diff --unified=0 HEAD), shared by its changed-file mask and its test-gate fold; a clean tree and a gating answer skip it.
#   verb       stats-name     argument                       cold warm rep
VERBS='map        map            -                              3    1    -
for        for            --for=add_a_parameter_to_alpha 8    1    rep
callers    callers        --callers=alpha                2    0    -
situ       situ           --situ                         11   9    rep
testgate   test-gate      --test-gate                    8    6    rep
hotspots   hotspots       --hotspots                     7    5    rep
cochange   cochange       --cochange                     7    5    rep
owners     owners         --owners                       6    4    rep
editcheck  edit-check     --edit-check=alpha             7    2    rep
prcontext  pr-context     --pr-context                   10   8    rep
mergescout merge-scout    --merge-scout=feat             13   11   rep
handoff    handoff        --handoff                      12   10   rep
qd         quality-delta  --quality-delta                19   13   rep'

# run TAG HOME ARG [env...] — one CLI run on the fixture with the shim in front; leaves TAG.{out,err,rc,log}
run(){
    local tag=$1 home=$2 arg=$3; shift 3
    [ "$arg" = - ] && arg=
    arg=${arg//_/ }
    mkdir -p "$home"; : > "$TMP/$tag.log"
    ( cd "$FX" && env "$@" PATH="$TMP/shim:$PATH" GS_GITLOG="$TMP/$tag.log" HOME="$home" TMPDIR="$home/" RIPWIRE_STATS=1 \
          "$BIN" . ${arg:+"$arg"} > "$TMP/$tag.out" 2> "$TMP/$tag.err"; echo $? > "$TMP/$tag.rc" )
}
# n TAG NAME — the git_spawns the stats line printed for verb NAME ("" when the line is missing)
n(){ sed -n "s/^ripwire: stats $2 git_spawns=\([0-9]*\)\$/\1/p" "$TMP/$1.err" | tail -1; }
shimn(){ wc -l < "$TMP/$1.log" | tr -d ' '; }
same(){   # same A B what — stdout and exit code byte-identical
    if cmp -s "$TMP/$1.out" "$TMP/$2.out" && [ "$( cat "$TMP/$1.rc" )" = "$( cat "$TMP/$2.rc" )" ]; then ok "$3: stdout + exit $( cat "$TMP/$1.rc" ) byte-identical to the control"
    else no "$3: answer differs from the control"; diff "$TMP/$1.out" "$TMP/$2.out" | head -5; echo "     rc $( cat "$TMP/$1.rc" ) vs $( cat "$TMP/$2.rc" )"; fi
}

while read -r tag name arg capc capw rep; do
    [ -n "$tag" ] || continue
    echo "  -- $tag ($arg)"
    # warm = the THIRD run on one HOME: a second run may still record the warm snapshot the first left unwritten, which
    # moves its count by one child from run to run (the snapshot's git inputs), so it primes and is not measured
    run "$tag-c" "$TMP/h-$tag" "$arg"; run "$tag-p" "$TMP/h-$tag" "$arg"; run "$tag-w" "$TMP/h-$tag" "$arg"
    run "$tag-cc" "$TMP/hc-$tag" "$arg" RIPWIRE_NO_GIT_MEMO=1; run "$tag-cp" "$TMP/hc-$tag" "$arg" RIPWIRE_NO_GIT_MEMO=1
    run "$tag-cw" "$TMP/hc-$tag" "$arg" RIPWIRE_NO_GIT_MEMO=1
    c=$( n "$tag-c" "$name" ); w=$( n "$tag-w" "$name" ); cc=$( n "$tag-cc" "$name" ); cw=$( n "$tag-cw" "$name" )
    # (P)
    if [ -n "$c" ] && [ -n "$w" ] && [ -n "$cc" ] && [ -n "$cw" ] && [ "$c" -ge 1 ] && [ "$( shimn "$tag-c" )" -ge 1 ] \
       && [ "$c" -le "$( shimn "$tag-c" )" ] && [ "$w" -le "$( shimn "$tag-w" )" ]; then
        ok "P: $tag stats line seen (cold $c <= shim $( shimn "$tag-c" ), warm $w <= shim $( shimn "$tag-w" ))"
    else
        no "P: $tag premise failed — stats cold='$c' warm='$w' control cold='$cc' warm='$cw', shim cold=$( shimn "$tag-c" ) warm=$( shimn "$tag-w" ) (a vacuous count proves nothing)"
        continue
    fi
    # (A)
    if [ "$c" -le "$capc" ]; then ok "A: $tag cold git_spawns=$c <= $capc"; else no "A: $tag cold git_spawns=$c > $capc"; sed 's/^/       /' "$TMP/$tag-c.log"; fi
    if [ "$w" -le "$capw" ]; then ok "A: $tag warm git_spawns=$w <= $capw"; else no "A: $tag warm git_spawns=$w > $capw"; sed 's/^/       /' "$TMP/$tag-w.log"; fi
    # (B)
    if [ "$rep" = rep ]; then
        if [ "$cc" -gt "$capc" ] || [ "$cw" -gt "$capw" ]; then ok "B: $tag control git_spawns cold $cc / warm $cw exceeds a cap ($capc / $capw): the bound can fail"
        else no "B: $tag control git_spawns cold $cc / warm $cw exceeds neither cap ($capc / $capw) — the bound proves nothing"; fi
    fi
    same "$tag-c" "$tag-cc" "B: $tag cold"
    same "$tag-w" "$tag-cw" "B: $tag warm"
done <<< "$VERBS"

# ─── (K) the old kill switch ─────────────────────────────────────────────────────────────────────────────────────────
run k-c "$TMP/hk" --edit-check=alpha RIPWIRE_NO_QD_GIT_MEMO=1; run k-p "$TMP/hk" --edit-check=alpha RIPWIRE_NO_QD_GIT_MEMO=1
run k-w "$TMP/hk" --edit-check=alpha RIPWIRE_NO_QD_GIT_MEMO=1
kw=$( n k-w edit-check ); ew=$( n editcheck-cw edit-check ); dw=$( n editcheck-w edit-check )
if [ -n "$kw" ] && [ -n "$dw" ] && [ "$kw" = "$ew" ] && [ "$kw" -gt "$dw" ]; then
    ok "K: RIPWIRE_NO_QD_GIT_MEMO=1 warm git_spawns=$kw = RIPWIRE_NO_GIT_MEMO=1's, > the diet's $dw"
    same k-w editcheck-cw "K: edit-check warm under the old switch"
else
    no "K: RIPWIRE_NO_QD_GIT_MEMO=1 warm git_spawns='$kw', RIPWIRE_NO_GIT_MEMO=1's '$ew', the diet's '$dw' (the old switch must turn the memo off)"
fi

# ─── (F) a fold git refuses ──────────────────────────────────────────────────────────────────────────────────────────
# A git that refuses the FOLDED rev-parse (here a shim failing exactly that spelling; in the field, a git that does not know
# one of its flags) must not cost the run its HEAD: each question then asks its own command, so the answer is the
# control's, byte for byte, at= stamp included.
mkdir -p "$TMP/foldshim"
cat > "$TMP/foldshim/git" <<EOF
#!/bin/sh
case " \$* " in *" --is-shallow-repository --show-prefix --verify "*) exit 1;; esac
printf '%s\n' "\$*" >> "\${GS_GITLOG:-/dev/null}"
exec "$REALGIT" "\$@"
EOF
chmod +x "$TMP/foldshim/git"
for t in f fc; do
    e=; [ $t = fc ] && e=RIPWIRE_NO_GIT_MEMO=1
    mkdir -p "$TMP/h$t"; : > "$TMP/$t.log"
    ( cd "$FX" && env $e PATH="$TMP/foldshim:$PATH" GS_GITLOG="$TMP/$t.log" HOME="$TMP/h$t" TMPDIR="$TMP/h$t/" RIPWIRE_STATS=1 \
          "$BIN" . --hotspots > "$TMP/$t.out" 2> "$TMP/$t.err"; echo $? > "$TMP/$t.rc" )
done
fat=$( sed -n 's/.* at="\([^"]*\)".*/\1/p' "$TMP/f.out" | head -1 )
if [ -n "$fat" ] && grep -q 'rev-parse --is-shallow-repository$' "$TMP/f.log"; then
    ok "F: the refused fold fell back to its own questions (at=\"$fat\")"
    same f fc "F: --hotspots under a git that refuses the fold"
else
    no "F: under a git that refuses the fold the answer has at='$fat' and the run asked: $( tr '\n' '|' < "$TMP/f.log" )"
fi

# ─── (W) a cache inside the work tree ────────────────────────────────────────────────────────────────────────────────
# With TMPDIR (so the cache, the snapshot and --merge-scout's archives) inside the tree and not ignored, the run's own writes
# can change what a second `status --porcelain` says, so the memo must stand down for status: --merge-scout asks it twice, as
# the control does, and answers byte-identically (each arm on its own copy of the fixture, the cache at the same place).
for t in w wc; do
    rm -rf "$TMP/fx-$t"; cp -R "$FX" "$TMP/fx-$t"; mkdir -p "$TMP/fx-$t/cachehome"
    e=; [ $t = wc ] && e=RIPWIRE_NO_GIT_MEMO=1
    : > "$TMP/$t.log"
    ( cd "$TMP/fx-$t" && env $e PATH="$TMP/shim:$PATH" GS_GITLOG="$TMP/$t.log" HOME="$TMP/fx-$t/cachehome" TMPDIR="$TMP/fx-$t/cachehome/" \
          RIPWIRE_STATS=1 "$BIN" . --merge-scout=feat > "$TMP/$t.out" 2> "$TMP/$t.err"; echo $? > "$TMP/$t.rc" )
done
ws=$( grep -c 'status --porcelain' "$TMP/w.log" ); wcs=$( grep -c 'status --porcelain' "$TMP/wc.log" )
if [ "$ws" -ge 2 ] && [ "$ws" = "$wcs" ]; then
    ok "W: cache inside the tree: --merge-scout asked status $ws times, as the control did"
    same w wc "W: --merge-scout with the cache inside the tree"
else
    no "W: cache inside the tree: --merge-scout asked status $ws times, the control $wcs (the memo must stand down)"
fi

# ─── (S) the long-lived server sees the work tree move ───────────────────────────────────────────────────────────────
S="$TMP/s"; mkdir -p "$S"
( cd "$S" && git init -q . && git config user.email x@y && git config user.name x \
  && printf 'int alpha( int x ) { return x + 1; }\n' > a.c && git add . && git commit -qm init ) >/dev/null 2>&1
python3 - "$BIN" "$S" "$TMP/hs" <<'PY'
import json, os, subprocess, sys
BIN, REPO, HOME = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs( HOME, exist_ok=True )
env = dict( os.environ, HOME=HOME, TMPDIR=HOME + "/" )
p = subprocess.Popen( [ BIN, "--mcp" ], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=env, text=True )
def call( i, msg ):
    p.stdin.write( json.dumps( msg ) + "\n" ); p.stdin.flush()
    while True:
        line = p.stdout.readline()
        if not line: return None
        r = json.loads( line )
        if r.get( "id" ) == i: return r
def qd( i ):
    r = call( i, { "jsonrpc": "2.0", "id": i, "method": "tools/call", "params": { "name": "quality_delta", "arguments": { "path": REPO } } } )
    txt = "".join( c.get( "text", "" ) for c in r[ "result" ][ "content" ] )
    return json.loads( txt ).get( "at" ) or ""
call( 1, { "jsonrpc": "2.0", "id": 1, "method": "initialize" } )
at1 = qd( 2 )
with open( os.path.join( REPO, "untracked.txt" ), "w" ) as f: f.write( "new\n" )
at2 = qd( 3 )
p.stdin.close(); p.wait()
ok1 = bool( at1 ) and "+dirty" not in at1
ok2 = bool( at2 ) and at2.endswith( "+dirty" ) and at2.split( "+" )[ 0 ] == at1.split( "+" )[ 0 ]
print( ( "  PASS  " if ok1 else "  FAIL  " ) + "S: the clean tree answers at=%s (no +dirty)" % at1 )
print( ( "  PASS  " if ok2 else "  FAIL  " ) + "S: after an untracked file appears the SAME server answers at=%s" % at2 )
sys.exit( 0 if ok1 and ok2 else 1 )
PY
[ $? -eq 0 ] || fail=1

[ $fail -eq 0 ] && echo "gitspawncheck: PASS" || echo "gitspawncheck: FAIL"
exit $fail
