#!/usr/bin/env bash
# qdspawncheck.sh — QD-SPAWN-DIET: the bare --quality-delta starts at most 13 git children warm, and the diet moves no byte.
#
# WHY THIS FILE EXISTS. L4 wave 2b (2026-12-02) saw four --quality-delta calls pass an agent's 120 s Bash limit on restic
# and jq. The machine was oversubscribed and every command ran 5-35x slower, but qd was the verb that crossed the limit,
# because its main thread was a SERIAL chain of 18-21 git children warm and 21-23 cold (plus a tar), each one popen'd
# through /bin/sh and the xcrun shim: wall ~ spawns x cost-per-spawn. Five of them were the same `rev-parse --verify HEAD`.
# This gate pins the count and proves the diet changes no answer.
#
# THE COUNT. RIPWIRE_STATS prints `ripwire: stats quality-delta git_spawns=N`: every child process the run started,
# counted at the os::popen / os::system seam. On this path each child is a shell running git (the HEAD archive and its
# tar extract are ONE pipe; warmsnap's `rev-parse && config --list` is one child running two gits), so arm A bounds both
# N and the git runs a PATH shim logged, and requires N <= that log.
#
# ARMS
#   (P) PRECONDITION. A PATH shim in front of git must see the run's children (>= 1) and the stats line must be there
#       with N >= 1 — a shim the children never reach, or a counter that never moves, makes every bound vacuous.
#   (A) THE BOUND, a dirty fixture (one tracked edit, one untracked file): cold (fresh cache) <= 15, warm <= 13, for both
#       N and the shim's git runs. Red on main d46e04e80: no stats line; the shim logged 17 cold, 14 warm. The diet
#       left 14 / 12; DONE-VERDICT spends one more: the dirty-tree verdict row's `diff --unified=0 HEAD`, run once and
#       shared by its changed-file mask and its test-gate fold.
#   (B) THE CONTROL. RIPWIRE_NO_QD_GIT_MEMO=1 runs the old serial path (no memo, no fold, no early archive): its warm N
#       must exceed the warm bound (the bound can fail), and its stdout and exit code must be BYTE-IDENTICAL to the diet's, cold
#       and warm.
#   (C) THE DIRTY BIT. The at= stamp's +dirty is taken from the tracked diff when that diff already said "differs", and
#       from `status --porcelain` otherwise. Clean tree: no +dirty. Untracked file only: +dirty. Tracked edit: +dirty.
#       Each answer byte-identical to the control's.
#   (D) A SUBDIRECTORY ROOT (the folded rev-parse carries --show-prefix): byte-identical to the control.
#   (E) THE CACHE INSIDE THE TREE (TMPDIR under the repo): the early HEAD archive must not start (the crawl would see
#       it); byte-identical to the control.
#   (F) THE LONG-LIVED SERVER. One --mcp process answers quality_delta, then the repository commits (HEAD moves) and
#       edits again, and the same process answers again: the second at= must name the NEW HEAD. The memo is armed only
#       in a one-shot CLI --quality-delta, so nothing it holds can outlive a HEAD move in a server.
#
# Usage: bash test/qdspawncheck.sh [ripwire-binary]   (or RIPWIRE_BIN=…; the positional argument wins)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
[ -x "$BIN" ] || { echo "qdspawncheck: no binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdspawncheck   # a binary that cannot run fails every arm: stop before them
echo "qdspawncheck: BIN=$BIN ($( "$BIN" --version 2>/dev/null | head -1 ))"
command -v git >/dev/null 2>&1 || { echo "qdspawncheck: git missing (gate cannot run)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "qdspawncheck: python3 missing (gate cannot run)"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REALGIT="$( command -v git )"
fail=0
COLD_MAX=15; WARM_MAX=13   # the diet's 14 / 12, plus DONE-VERDICT's one hunk diff
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

mkdir -p "$TMP/shim"
cat > "$TMP/shim/git" <<EOF
#!/bin/sh
printf '%s\n' "\$*" >> "\${QD_GITLOG:-/dev/null}"
exec "$REALGIT" "\$@"
EOF
chmod +x "$TMP/shim/git"

mkrepo(){   # mkrepo DIR — a committed C + Python repo with a sub/ directory
    mkdir -p "$1/sub"
    ( cd "$1" && git init -q . && git config user.email x@y && git config user.name x \
      && printf 'int alpha( int x ) { return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\n' > a.c \
      && printf 'def f(x):\n    return x + 1\n\ndef g(x):\n    return f(x) * 2\n' > sub/b.py \
      && git add . && git commit -qm init ) >/dev/null 2>&1
}
dirty_tracked(){ printf 'int alpha( int x ) { if( x > 3 ) { return x - 1; } return x + 1; }\nint beta( int x ) { return alpha( x ) * 2; }\nint gamma( int y ) { return beta( y ); }\n' > "$1/a.c"; }

# run TAG DIR HOME [env...] — one CLI --quality-delta with the shim in front; leaves TAG.{out,err,rc,log,n}
run(){
    local tag=$1 dir=$2 home=$3; shift 3
    mkdir -p "$home"; : > "$TMP/$tag.log"
    ( cd "$dir" && env "$@" PATH="$TMP/shim:$PATH" QD_GITLOG="$TMP/$tag.log" HOME="$home" TMPDIR="$home/" RIPWIRE_STATS=1 \
          "$BIN" . --quality-delta --legend=compact > "$TMP/$tag.out" 2> "$TMP/$tag.err"; echo $? > "$TMP/$tag.rc" )
    sed -n 's/^ripwire: stats quality-delta git_spawns=\([0-9]*\).*/\1/p' "$TMP/$tag.err" | tail -1 > "$TMP/$tag.n"
}
n(){ cat "$TMP/$1.n"; }
shimn(){ wc -l < "$TMP/$1.log" | tr -d ' '; }
same(){   # same A B what — stdout and exit code byte-identical
    if cmp -s "$TMP/$1.out" "$TMP/$2.out" && [ "$( cat "$TMP/$1.rc" )" = "$( cat "$TMP/$2.rc" )" ]; then ok "$3: stdout + exit $(cat "$TMP/$1.rc") byte-identical to the control"
    else no "$3: answer differs from the control"; diff "$TMP/$1.out" "$TMP/$2.out" | head -5; echo "     rc $(cat "$TMP/$1.rc") vs $(cat "$TMP/$2.rc")"; fi
}

# ─── (P) + (A) ───────────────────────────────────────────────────────────────────────────────────────────────────────
mkrepo "$TMP/a"; dirty_tracked "$TMP/a"; printf 'scratch\n' > "$TMP/a/notes.txt"
run a-cold "$TMP/a" "$TMP/ha"
run a-warm "$TMP/a" "$TMP/ha"
c=$( n a-cold ); w=$( n a-warm )
if [ "$( shimn a-cold )" -ge 1 ] && [ -n "$c" ] && [ "$c" -ge 1 ] && [ -n "$w" ] && [ "$w" -ge 1 ]; then
    ok "P: the shim saw $( shimn a-cold ) git children cold and the stats line counted $c"
else
    no "P: premise failed — shim=$( shimn a-cold ) stats_cold='${c}' stats_warm='${w}' (a vacuous count proves nothing)"; exit 1
fi
for t in a-cold a-warm; do
    [ "$( n $t )" -le "$( shimn $t )" ] && ok "A: ${t#a-} git_spawns=$( n $t ) <= the $( shimn $t ) git runs the shim logged" \
                                        || no "A: ${t#a-} git_spawns=$( n $t ) counts more children than the shim saw git runs ($( shimn $t ))"
done
[ "$c" -le $COLD_MAX ] && [ "$( shimn a-cold )" -le $COLD_MAX ] && ok "A: cold git_spawns=$c, git runs $( shimn a-cold ), both <= $COLD_MAX" \
                || { no "A: cold git_spawns=$c / git runs $( shimn a-cold ) > $COLD_MAX"; cat "$TMP/a-cold.log"; }
[ "$w" -le $WARM_MAX ] && [ "$( shimn a-warm )" -le $WARM_MAX ] && ok "A: warm git_spawns=$w, git runs $( shimn a-warm ), both <= $WARM_MAX" \
                || { no "A: warm git_spawns=$w / git runs $( shimn a-warm ) > $WARM_MAX"; cat "$TMP/a-warm.log"; }

# ─── (B) the control ─────────────────────────────────────────────────────────────────────────────────────────────────
run b-cold "$TMP/a" "$TMP/hb" RIPWIRE_NO_QD_GIT_MEMO=1
run b-warm "$TMP/a" "$TMP/hb" RIPWIRE_NO_QD_GIT_MEMO=1
bw=$( n b-warm )
[ -n "$bw" ] && [ "$bw" -gt $WARM_MAX ] && ok "B: the control's warm git_spawns=$bw > $WARM_MAX (the bound can fail)" \
                                 || no "B: the control's warm git_spawns='$bw' is not > $WARM_MAX — the bound proves nothing"
same a-cold b-cold "B: cold"
same a-warm b-warm "B: warm"

# ─── (C) the dirty bit ───────────────────────────────────────────────────────────────────────────────────────────────
mkrepo "$TMP/c"
for st in clean untracked tracked; do
    case $st in untracked) printf 'x\n' > "$TMP/c/new.txt";; tracked) rm -f "$TMP/c/new.txt"; dirty_tracked "$TMP/c";; esac
    run "c-$st" "$TMP/c" "$TMP/hc"; run "c-$st-ctl" "$TMP/c" "$TMP/hc" RIPWIRE_NO_QD_GIT_MEMO=1
    at=$( sed -n 's/.* at="\([^"]*\)".*/\1/p' "$TMP/c-$st.out" )
    case $st in clean) want=0;; *) want=1;; esac
    case $at in *+dirty*) got=1;; *) got=0;; esac
    if [ -n "$at" ] && [ "$got" = "$want" ]; then ok "C: $st tree -> at=\"$at\""; else no "C: $st tree -> at=\"$at\" (want dirty=$want)"; fi
    same "c-$st" "c-$st-ctl" "C: $st"
done

# ─── (D) a subdirectory root ─────────────────────────────────────────────────────────────────────────────────────────
printf 'def f(x):\n    if x > 2:\n        return x - 1\n    return x + 1\n\ndef g(x):\n    return f(x) * 2\n' > "$TMP/c/sub/b.py"
run d "$TMP/c/sub" "$TMP/hd"; run d-ctl "$TMP/c/sub" "$TMP/hd2" RIPWIRE_NO_QD_GIT_MEMO=1
same d d-ctl "D: subdirectory root (cold)"

# ─── (E) the cache inside the work tree ──────────────────────────────────────────────────────────────────────────────
mkrepo "$TMP/e"; dirty_tracked "$TMP/e"; printf '/cachehome/\n' > "$TMP/e/.gitignore"
run e "$TMP/e" "$TMP/e/cachehome/1"; run e-ctl "$TMP/e" "$TMP/e/cachehome/2" RIPWIRE_NO_QD_GIT_MEMO=1
same e e-ctl "E: cache directory inside the tree (cold)"

# ─── (F) the long-lived server ───────────────────────────────────────────────────────────────────────────────────────
mkrepo "$TMP/f"; dirty_tracked "$TMP/f"
python3 - "$BIN" "$TMP/f" "$TMP/hf" <<'PY'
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
    return json.loads( txt ).get( "at" )
def head():
    return subprocess.run( [ "git", "-C", REPO, "rev-parse", "HEAD" ], capture_output=True, text=True ).stdout.strip()
call( 1, { "jsonrpc": "2.0", "id": 1, "method": "initialize" } )
h1, at1 = head(), qd( 2 )
subprocess.run( [ "git", "-C", REPO, "commit", "-qam", "second" ], check=True )
with open( os.path.join( REPO, "a.c" ), "a" ) as f: f.write( "int delta( int z ) { return z; }\n" )
h2, at2 = head(), qd( 3 )
p.stdin.close(); p.wait()
ok1 = bool( at1 ) and at1.startswith( h1[ :9 ] )
ok2 = bool( at2 ) and at2.startswith( h2[ :9 ] ) and h1 != h2
print( ( "  PASS  " if ok1 else "  FAIL  " ) + "F: first call at=%s names HEAD %s" % ( at1, h1[ :9 ] ) )
print( ( "  PASS  " if ok2 else "  FAIL  " ) + "F: after a commit the SAME server answers at=%s, the new HEAD %s" % ( at2, h2[ :9 ] ) )
sys.exit( 0 if ok1 and ok2 else 1 )
PY
[ $? -eq 0 ] || fail=1

[ $fail -eq 0 ] && echo "qdspawncheck: PASS" || echo "qdspawncheck: FAIL"
exit $fail
