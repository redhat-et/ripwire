#!/usr/bin/env bash
# qdfilewalkcheck.sh — QD-SPEED-2: --quality-delta's per-file passes run in ONE walk that reads each file once (quality.h
# Facts::gather, FileWalk) on a worker pool (src/qdfilewalk.h), and the answer is the separate-pass answer byte for byte.
#
# THE CHANGE. Each per-file pass (code lines + move identities, raw-body hashes, defect sites, public surface, the
# register-macro scan, trailing defaults, similar-argument runs) used to read every file again. The walk reads each file
# once and runs every wanted pass on it, on up to 8 workers; each visit writes only its file's slots and the merges walk
# them in file order on one thread.
#
# THE FIXTURE. A generated tree of 928 files over C, C++, Python, Bash, Markdown and TypeScript, written so every walked
# pass has work: enum switches with a missing arm and unchecked status calls (defect-shape), printf arity mismatches,
# GoogleTest-registered functions (the register-macro scan), trailing defaults and runs of same-typed parameters,
# near-duplicate bodies (clones, move identities), exported and header surface (public API), count-drift prose, and a
# linear search inside a loop (super-linear).
#
# THE ARMS (each compared on stdout + rc; every arm runs in its own cache directory):
#   P   PREMISE + READ ONCE: the default clean-tree call ran exactly one walk (`quality-file-walk walks=1`) that read
#       every tracked file exactly once (files_read = tracked files: the fixture gives every file a reading pass), and
#       the kill switch ran none (walks=0): a compare of two runs that both took one path proves nothing.
#   B   BESIDE THE WALK: two whole-tree scans read their own files, the C-family enum and name tables and the super-linear
#       loop sites. At 8 workers each runs on the workers (pooled_tables=, pooled_loops=: one count
#       per scan, so one that goes back to this thread is seen), and none did under the kill switch, at one worker, under the
#       M limit or on a tree too small to start a thread. The edited tree reports super-linear rows from many files.
#   S   WALK vs SEPARATE PASSES: RIPWIRE_QD_SERIAL=1 (the kill switch: every pass reads its own files, as before the
#       change) equals the default — on a clean tree (identity basis, text and --json), with an untracked file (identity
#       basis with a baseline mask), and with tracked edits (archived-HEAD basis, first and second call); and a second
#       default clean-tree run equals the first.
#   C   COUNTS: each whole-tree value still runs once per call (quality-pass-runs code_loc=1 public_api=1 defect_sites=1
#       macro_ids=1 on the clean tree), walked as separate.
#   D   DETERMINISM: RIPWIRE_QD_WORKERS=1, 2 and 8 each equal the kill switch, three runs at 8; workers= reads back the count.
#   M   MEMORY: a limit below the default (RIPWIRE_MAX_MEMORY=512M) walks on one worker, and equals the kill switch.
# Wall time is never asserted.
#
# Usage:  bash test/qdfilewalkcheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/qdfilewalkcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "qdfilewalkcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REPO="$TMP/repo"; mkdir -p "$REPO" "$TMP/home"
export HOME="$TMP/home"

python3 - "$REPO" <<'PY' || { echo "fixture generation failed"; exit 2; }
import os, sys
root = sys.argv[1]
def put(rel, text):
    p = os.path.join(root, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").write(text)
for d in range(8):
    for k in range(16):
        n = d * 16 + k
        put(f"c/m{d}/status{k}.h", f"enum mode{n} {{ MODE{n}_A, MODE{n}_B, MODE{n}_C }};\nint check{n}( int a, int b, int c );\n")
        put(f"c/m{d}/status{k}.c", f"""#include <stdio.h>
#include "status{k}.h"
int write_all{n}( int fd );
int check{n}( int a, int b, int c )
{{
    write_all{n}( a );
    printf( "%d %d\\n", a );
    return a + b + c;
}}
int pick{n}( enum mode{n} m, int x )
{{
    switch( m )
    {{
        case MODE{n}_A: return x + {n};
        case MODE{n}_B: return x * 2;
    }}
    return x;
}}
int sum{n}( const int* v, int count, int limit )
{{
    int total = 0;
    for( int i = 0; i < count; ++i )
    {{
        if( v[i] > 0 && v[i] < limit ) {{ total += v[i]; }}
        else if( v[i] == limit ) {{ total += limit / 2; }}
    }}
    return total;
}}
""")
        put(f"cpp/m{d}/scan{k}.cpp", f"""#include <algorithm>
#include <vector>
int dedup{n}( const std::vector<int>& v )
{{
    std::vector<int> w;
    for( int x : v )
    {{
        if( std::find( w.begin(), w.end(), x + {n} ) == w.end() ) {{ w.push_back( x + {n} ); }}
    }}
    return int( w.size() );
}}
""")
        put(f"cpp/m{d}/w{k}.cpp", f"""#include <string>
#include <cstdio>
#define TEST( a, b ) void a##_##b()
TEST( Suite{n}, Works ) {{ }}
static int scale{n}( int x, int y, int z, int w = 3 ) {{ return x * y + z - w; }}
int scale{n}( double x ) {{ return int( x ); }}
std::string name{n}( const std::string& a, const std::string& b ) {{ char buf[ 8 ]; std::snprintf( buf, sizeof( buf ), "%s %s", a.c_str() ); return a + b + buf; }}
int loop{n}( const int* v, int count, int limit )
{{
    int total = 0;
    for( int i = 0; i < count; ++i )
    {{
        if( v[i] > 0 && v[i] < limit ) {{ total += v[i] * {k + 2}; }}
        else if( v[i] == limit ) {{ total += limit / 2; }}
    }}
    return total;
}}
""")
        put(f"py/m{d}/mod{k}.py", f"""import subprocess

def run{n}(cmd, retries=3, quiet=False):
    subprocess.call(cmd)
    return "%s %s" % (cmd,)

def total{n}(values, limit, scale=2):
    acc = 0
    for v in values:
        if v > 0 and v < limit:
            acc += v * scale
        elif v == limit:
            acc += limit // 2
    return acc

class Box{n}:
    def size(self, w, h, d=1):
        return w * h * d
""")
        put(f"sh/m{d}/t{k}.sh", f"""#!/usr/bin/env bash
pick{n}() {{
    case "$1" in
        a) echo one ;;
        b) echo two ;;
    esac
}}
r=$( pick{n} "$1" )
echo "$r"
""")
        if k % 4 == 0:
            put(f"docs/m{d}/kinds{k}.md", f"# Kinds {n}\n\nThe three modes are A, B and C.\n\n## Usage\n\nCall `check{n}` first.\n")
        put(f"ts/m{d}/s{k}.ts", f"""export function area{n}(w: number, h: number, d: number = 1): number {{
  return w * h * d;
}}
export class Shape{n} {{
  grow(by: number): number {{
    let acc = 0;
    for (let i = 0; i < by; i++) {{
      if (i % 2 === 0) {{ acc += i * {k + 1}; }} else {{ acc -= 1; }}
    }}
    return acc;
  }}
}}
""")
PY
git -C "$REPO" init -q && git -C "$REPO" add -A \
  && git -C "$REPO" -c user.name=t -c user.email=t@t commit -qm seed || { echo "git fixture failed"; exit 2; }
echo "  INFO  fixture: $( git -C "$REPO" ls-files | wc -l | tr -d ' ' ) tracked files"

# run TAG STATE [ENV=VALUE ...] [-- ARGS] — one --quality-delta call (no ARGS: --legend=compact) in its own cache dir; out/err/rc in $TMP/STATE.TAG.*
run(){
    local tag="$1" st="$2"; shift 2
    local envs=(); while [ "$#" -gt 0 ] && [ "$1" != -- ]; do envs+=( "$1" ); shift; done; [ "$#" -gt 0 ] && shift
    local args=( "$@" ); [ "${#args[@]}" -eq 0 ] && args=( --legend=compact )   # --legend applies to the XML answer only
    mkdir -p "$TMP/cache-$tag"
    ( cd "$REPO" && export TMPDIR="$TMP/cache-$tag" XDG_CACHE_HOME="$TMP/cache-$tag" RIPWIRE_STATS=1 ${envs[@]+"${envs[@]}"} \
        && "$BIN" . --quality-delta "${args[@]}" > "$TMP/$st.$tag.out" 2> "$TMP/$st.$tag.err" ); echo $? > "$TMP/$st.$tag.rc"
}
answered(){ grep -q '<quality-delta\|"baseline":' "$TMP/$1.out" && [ "$( cat "$TMP/$1.rc" )" -le 2 ]; }
walkf(){ sed -n "s/.*ripwire: quality-file-walk.* $2=\([0-9][0-9]*\).*/\1/p" "$TMP/$1.err" | tail -1; }
passf(){ sed -n "s/.*ripwire: quality-pass-runs.* $2=\([0-9][0-9]*\).*/\1/p" "$TMP/$1.err" | tail -1; }
same(){   # A B NAME — stdout + rc byte-identical, both answered
    if ! answered "$1" || ! answered "$2"; then no "$3: a compared call did not answer (rc $( cat "$TMP/$1.rc" ) / $( cat "$TMP/$2.rc" ))"
    elif cmp -s "$TMP/$1.out" "$TMP/$2.out" && cmp -s "$TMP/$1.rc" "$TMP/$2.rc"; then ok "$3: stdout + rc byte-identical ($( wc -c < "$TMP/$1.out" | tr -d ' ' ) B, rc $( cat "$TMP/$1.rc" ))"
    else no "$3: the answer differs"; diff "$TMP/$1.out" "$TMP/$2.out" | head -6 | sed 's/^/    /'; fi
}

# ── clean tree: P, S, C, D, M ─────────────────────────────────────────────────────────────────────────────
run ser clean RIPWIRE_QD_SERIAL=1
run thr clean
w="$( walkf clean.thr walks )"; fr="$( walkf clean.thr files_read )"; ws="$( walkf clean.ser walks )"
files="$( git -C "$REPO" ls-files | wc -l | tr -d ' ' )"
if [ "${w:-0}" = 1 ] && [ "$files" -ge 100 ] && [ "${fr:-0}" = "$files" ]; then ok "P: the default call walked once, each file read once (walks=$w files_read=$fr of $files files)"
else no "P: want one walk reading each of the $files files once (walks=${w:-absent} files_read=${fr:-absent})"; fi
echo "  INFO  default worker count here: $( walkf clean.thr workers )"
if [ "${ws:-x}" = 0 ]; then ok "P: the kill switch ran no walk (walks=0)"; else no "P: the kill switch walked (walks=${ws:-absent}, want 0)"; fi
rows="$( grep -o '<r ' "$TMP/clean.ser.out" | wc -l | tr -d ' ' )"
echo "  INFO  clean tree: $rows row(s), rc $( cat "$TMP/clean.ser.rc" )"
same clean.thr clean.ser "S clean (text)"
for pf in code_loc public_api defect_sites macro_ids; do
    a="$( passf clean.thr $pf )"; b="$( passf clean.ser $pf )"
    if [ "$a" = 1 ] && [ "$b" = 1 ]; then ok "C: $pf=1 walked and separate"; else no "C: $pf walked=${a:-absent} separate=${b:-absent} (want 1 and 1)"; fi
done
run serj clean RIPWIRE_QD_SERIAL=1 -- --json
run thrj clean -- --json
same clean.thrj clean.serj "S clean (--json)"
run thr2 clean
same clean.thr2 clean.thr "S clean (text), second run"
for n in 1 2 8; do
    run "w$n" clean "RIPWIRE_QD_WORKERS=$n"
    same "clean.w$n" clean.ser "D workers=$n"
    got="$( walkf "clean.w$n" workers )"
    if [ "$got" = "$n" ]; then ok "D: workers=$n read back"; else no "D: asked for $n workers, the walk reports ${got:-absent}"; fi
done
pooled(){ printf '%s %s' "$( walkf "$1" pooled_tables )" "$( walkf "$1" pooled_loops )"; }   # "<tables> <loop sites>": how often each scan started threads
for tag in ser w1; do
    got="$( pooled "clean.$tag" )"
    if [ "$got" = "0 0" ]; then ok "B: $tag ran no scan on the workers"; else no "B: $tag reports pooled tables and loops '$got' (want 0 0)"; fi
done
got="$( pooled clean.w8 )"
if [ "$got" = "1 2" ]; then ok "B: at 8 workers each scan beside the walk ran on them"; else no "B: at 8 workers pooled tables and loops are '$got' (want 1 2: the tables once, the loop sites once per side)"; fi
SMALL="$TMP/small"; mkdir -p "$SMALL"; cp "$REPO/cpp/m0/scan0.cpp" "$REPO/cpp/m0/scan1.cpp" "$SMALL/"
git -C "$SMALL" init -q && git -C "$SMALL" add . && git -C "$SMALL" -c user.name=t -c user.email=t@t commit -qm init
( REPO="$SMALL"; run w8 small RIPWIRE_QD_WORKERS=8 ); got="$( pooled small.w8 )"
if [ "$got" = "0 0" ]; then ok "B: a tree of one claim starts no thread at 8 workers, and is not counted"; else no "B: a tree of one claim reports pooled tables and loops '$got' at 8 workers (want 0 0)"; fi
for r in 2 3; do run "w8r$r" clean RIPWIRE_QD_WORKERS=8; same "clean.w8r$r" clean.w8 "D workers=8 run $r"; done
run mem clean RIPWIRE_MAX_MEMORY=512M
same clean.mem clean.ser "M a 512M limit"
got="$( walkf clean.mem workers )"
if [ "$got" = 1 ]; then ok "M: a limit below the default walks on one worker"; else no "M: under RIPWIRE_MAX_MEMORY=512M the walk reports workers=${got:-absent} (want 1)"; fi
got="$( pooled clean.mem )"
if [ "$got" = "0 0" ]; then ok "B: a limit below the default ran no scan on the workers"; else no "B: under RIPWIRE_MAX_MEMORY=512M pooled tables and loops are '$got' (want 0 0)"; fi

# ── untracked file: identity basis with a baseline mask ─────────────────────────────────────────────
printf 'int untracked_helper( int z, int y, int x )\n{\n    printf( "%%d\\n" );\n    return z - 1;\n}\n' > "$REPO/c/untracked.c"
run ser untr RIPWIRE_QD_SERIAL=1
run thr untr
same untr.thr untr.ser "S untracked file"
rm -f "$REPO/c/untracked.c"

# ── tracked edits: archived-HEAD basis, the second call reads the HEAD side from its cache ──────────────
python3 - "$REPO" <<'PY' || { echo "fixture edit failed"; exit 2; }
import sys, os
r = sys.argv[1]
p = os.path.join(r, "c/m3/status5.c"); t = open(p).read()
open(p, "w").write(t.replace("return x * 2;", "return x * 2;\n        case MODE53_C: if( x > 3 ) { if( x > 9 ) { return x; } } return 0;"))
p = os.path.join(r, "py/m1/mod2.py"); t = open(p).read()
open(p, "w").write(t + "\ndef extra18(a, b, c, d, e=1):\n    if a:\n        if b:\n            if c:\n                return d\n    return '%s %s' % (a,)\n")
p = os.path.join(r, "cpp/m0/w0.cpp"); t = open(p).read()
open(p, "w").write(t.replace("total += limit / 2;", "total += limit / 3;"))
for n in range(0, 128, 3):   # one more loop around the search in a third of the scan files: new super-linear sites in every directory
    p = os.path.join(r, f"cpp/m{n // 16}/scan{n % 16}.cpp"); t = open(p).read()
    open(p, "w").write(t.replace("    for( int x : v )\n", "    for( int y : v ) for( int x : v )\n"))
PY
for k in 1 2; do
    run ser "mod$k" RIPWIRE_QD_SERIAL=1
    run thr "mod$k"
    same "mod$k.thr" "mod$k.ser" "S tracked edits, call $k"
done
run w8 mod2 RIPWIRE_QD_WORKERS=8
same mod2.w8 mod2.ser "B tracked edits at 8 workers"
n="$( grep -o '<r [^>]*kind="super-linear"' "$TMP/mod2.ser.out" | wc -l | tr -d ' ' )"
if [ "$n" -ge 8 ]; then ok "B: premise: the edited tree reports $n super-linear rows"; else no "B: premise: the edited tree reports $n super-linear rows (want 8 or more)"; fi
if grep -q '<r ' "$TMP/mod2.ser.out"; then ok "S: premise — the edited tree reports rows ($( grep -o '<r ' "$TMP/mod2.ser.out" | wc -l | tr -d ' ' ))"
else no "S: premise — the edited tree reported no row: the compare saw no finding"; fi

if [ "$fail" -ne 0 ]; then echo "qdfilewalkcheck: FAIL"; exit 1; fi
echo "qdfilewalkcheck: OK"
exit 0
