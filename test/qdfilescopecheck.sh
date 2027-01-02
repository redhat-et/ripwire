#!/usr/bin/env bash
# qdfilescopecheck.sh — #939 (reported and bisected by @pt-act): the dead-code kind of --quality-delta read a file-scope call
# as evidence by its BARE NAME across every language, so a Bash top-level command `Go` kept the C++ methods a::Twin::Go and
# b::Twin::Go alive. When an edit to an unrelated, degraded-parse .sh dropped that phantom command, both methods gated as
# preexisting-worse dead code on files the diff never touched. The evidence (quality.h topLevelCalleeNameHashes, read by
# uncalledBody) is now keyed by language family (fileScopeCalleeKey: langFamilyOf, the rule langCompatible gives the call graph).
#
# Every arm is a two-commit range, `--quality-delta=HEAD~1..HEAD`, built under mktemp:
#   (A) #939, clean script: twins + a bash script whose top-level `Go now` the head commit removes -> no Twin::Go row, gating="0".
#       Premise (A2): the same range with a bash function `Go` beside it DOES report that bash function dead — the removed line
#       was read as a file-scope call, so (A) cannot pass on a fixture whose script holds no call at all.
#   (B) #939, degraded parse: the script is the shape from test/archhonestcheck.sh that loses quote sync, so `Go` inside a
#       quoted string reads as a command. Premise: --skipped says why="degraded-parse", and (B2) the bash function `Go` reads dead
#       once the head commit removes those lines (the phantom call is real to the parser). No Twin::Go row, gating="0".
#   (C) same-family file-scope calls still keep helpers alive: Bash (a function called only from another script's top level),
#       C++ (a function called only from a file-scope static initializer), Python (a def called only at module scope). The head
#       commit removes that only call, and the helper must then read dead: a count of zero rows FAILS (the base side kept it alive).
#   (D) cross-family negative: a bash top-level `helper` no longer keeps a same-named C++ function alive. The head commit removes
#       the C++ function's last C++ caller, and the C++ helper must read dead (a pre-#939 binary reports nothing here).
#
#   RIPWIRE_BIN=build/ripwire bash test/qdfilescopecheck.sh   # red on a pre-#939 binary: (A) and (B) gate 2, (D) reads 0 rows
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"                       # the fixtures are git repos: no inherited GIT_DIR or agent home
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdfilescopecheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdfilescopecheck: BIN=$BIN"

# put PATH TEXT: write TEXT (printf %b escapes) to PATH under the current fixture, creating directories
put(){ mkdir -p "$( dirname "$1" )"; printf '%b' "$2" > "$1"; }
commit(){ git add -A >/dev/null && git -c user.name=t -c user.email=t@t commit -qm "$1"; }
# qd R: the range answer for the fixture repo R's last commit; its exit status lands in R/qd.rc
qd(){
    local rc=0
    ( cd "$1" || exit 99; "$BIN" . --quality-delta=HEAD~1..HEAD --legend=compact > qd.out 2> qd.err ) || rc=$?
    printf '%s\n' "$rc" > "$1/qd.rc"
}
gating(){ grep -o '<quality-delta [^>]*>' "$1/qd.out" | head -1 | grep -o ' gating="[0-9]*"' | grep -o '[0-9]*'; }
# deadRows R PATTERN: the number of dead-code rows whose p= path matches the extended regex PATTERN
deadRows(){ sed 's/<r /\n<r /g' "$1/qd.out" | grep '^<r kind="dead-code"' | grep -cE " p=\"$2"; }
newRepo(){ local r="$TMP/$1"; mkdir -p "$r"; ( cd "$r" && git init -q . ); printf '%s' "$r"; }

twins(){
    put src/twin_a.cc 'namespace a { struct Twin { int Go(int x); }; int Twin::Go(int x) { return x; } }\nstruct Hook { int (a::Twin::*cb)(int); };\nstatic Hook kA = { &a::Twin::Go };\nint fire_twin(a::Twin* t, Hook* h) { return (t->*h->cb)(1) + (*t.*kA.cb)(2); }\n'
    put src/twin_b.cc 'namespace b { struct Twin { int Go(int x); }; int Twin::Go(int x) { return x * 2; } }\n'
}

# ── (A) #939, a clean three-line script ─────────────────────────────────────────────────────────────────
R="$( newRepo a )"; ( cd "$R" && twins && put scripts/run.sh '#!/bin/bash\necho start\nGo now\n' && commit base \
    && put scripts/run.sh '#!/bin/bash\necho start\n' && commit head ); qd "$R"
twinA="$( deadRows "$R" 'src/twin_' )"; gA="$( gating "$R" )"
if [ "$( cat "$R/qd.rc" )" = 0 ] && [ "$twinA" = 0 ] && [ "$gA" = 0 ]; then ok "(A) a removed bash \`Go now\` moves no C++ Twin::Go row (gating=$gA)"
else no "(A) rc=$( cat "$R/qd.rc" ) twin rows=$twinA gating=$gA: $( head -c 600 "$R/qd.out" )"; fi

R="$( newRepo a2 )"; ( cd "$R" && twins && put scripts/lib.sh 'Go() {\n  echo "$1"\n}\n' \
    && put scripts/run.sh '#!/bin/bash\n. ./lib.sh\necho start\nGo now\n' && commit base \
    && put scripts/run.sh '#!/bin/bash\n. ./lib.sh\necho start\n' && commit head ); qd "$R"
shA2="$( deadRows "$R" 'scripts/lib.sh' )"; twinA2="$( deadRows "$R" 'src/twin_' )"
if [ "$shA2" -ge 1 ] && [ "$twinA2" = 0 ]; then ok "(A2) premise: the removed line was a file-scope call — bash Go reads dead ($shA2 row), Twin::Go does not"
else no "(A2) premise: bash Go rows=$shA2 (want >=1), Twin::Go rows=$twinA2 (want 0): $( head -c 600 "$R/qd.out" )"; fi

# ── (B) #939, the degraded-parse script it was found on ─────────────────────────────────────────────────
# Three lines of main's test/archhonestcheck.sh (as of ace637eed), minimized line by line while the phantom `Go` survived: the
# Python line outside its heredoc starts the error, and recovery reads the `Go` inside the last line's quoted ok "…" as a command.
degradedShape(){ cat <<'SH'
rows=re.findall(r'\{ \.lang = Lang::(\w+)(.*?) \},\n',table,re.S)
sq(){ sed -E 's#path="[^"]*/(a|b)"#path="\1"#' ; }
if printf '%s' "$rg" | grep -q 'zone="unknown"' && printf '%s' "$rg" | grep -q 'no_file_edges="go"'; then ok "(B) Go module unknown in the same tree"; else no "(B) Go module: $rg"; fi
SH
}
R="$( newRepo b )"; ( cd "$R" && twins && put scripts/lib.sh 'Go() {\n  echo "$1"\n}\n' && degradedShape > scripts/check.sh \
    && commit base && printf '#!/bin/bash\necho start\n' > scripts/check.sh && commit head ); qd "$R"
dg="$( cd "$R" && git checkout -q HEAD~1 && "$BIN" . --skipped 2>/dev/null | grep -c 'p="scripts/check.sh"[^>]*why="[^"]*degraded-parse' )"
( cd "$R" && git checkout -q - )
shB="$( deadRows "$R" 'scripts/lib.sh' )"; twinB="$( deadRows "$R" 'src/twin_' )"
if [ "$dg" -ge 1 ]; then ok "(B) premise: the base script parses degraded"; else no "(B) premise: scripts/check.sh is not degraded-parse — the arm would test a clean parse"; fi
if [ "$shB" -ge 1 ]; then ok "(B2) premise: the degraded parse reads a phantom \`Go\` call (bash Go dead once it is gone, $shB row)"
else no "(B2) premise: no phantom Go call in the degraded script (bash Go rows=0): $( head -c 600 "$R/qd.out" )"; fi
if [ "$twinB" = 0 ]; then ok "(B) the phantom bash \`Go\` moves no C++ Twin::Go row"; else no "(B) Twin::Go rows=$twinB: $( head -c 600 "$R/qd.out" )"; fi

# ── (C) same-family file-scope calls still keep the helper alive ───────────────────────────────────────
R="$( newRepo cb )"; ( cd "$R" && put lib/helpers.sh 'bump_it() {\n  echo "$(( $1 + 1 ))"\n}\n' \
    && put bin/run.sh '#!/bin/bash\n. ../lib/helpers.sh\nbump_it 3\necho done\n' && commit base \
    && put bin/run.sh '#!/bin/bash\n. ../lib/helpers.sh\necho done\n' && commit head ); qd "$R"
n="$( deadRows "$R" 'lib/helpers.sh' )"
if [ "$n" -ge 1 ]; then ok "(C) Bash: a function called only from another script's top level stays alive until that call goes ($n row)"
else no "(C) Bash: bump_it never read alive at base (0 rows on removing its only call): $( head -c 600 "$R/qd.out" )"; fi

R="$( newRepo cc )"; ( cd "$R" && put src/seed.cc 'int seed_it() { return 41 + 1; }\n' \
    && put src/use.cc 'int seed_it();\nstatic int kSeed = seed_it();\nint get_seed() { return kSeed; }\nint main() { return get_seed(); }\n' && commit base \
    && put src/use.cc 'static int kSeed = 42;\nint get_seed() { return kSeed; }\nint main() { return get_seed(); }\n' && commit head ); qd "$R"
n="$( deadRows "$R" 'src/seed.cc' )"
if [ "$n" -ge 1 ]; then ok "(C) C++: a function called only from a file-scope initializer stays alive until that call goes ($n row)"
else no "(C) C++: seed_it never read alive at base (0 rows on removing its only call): $( head -c 600 "$R/qd.out" )"; fi

R="$( newRepo cp )"; ( cd "$R" && put pkg/__init__.py '' && put pkg/warm.py 'def warm_cache(n):\n    return n * 2\n' \
    && put pkg/boot.py 'from pkg.warm import warm_cache\n\nwarm_cache(3)\nREADY = True\n' && commit base \
    && put pkg/boot.py 'from pkg.warm import warm_cache\n\nREADY = True\n' && commit head ); qd "$R"
n="$( deadRows "$R" 'pkg/warm.py' )"
if [ "$n" -ge 1 ]; then ok "(C) Python: a def called only at module scope stays alive until that call goes ($n row)"
else no "(C) Python: warm_cache never read alive at base (0 rows on removing its only call): $( head -c 600 "$R/qd.out" )"; fi

# ── (D) cross-family negative: a bash top-level `helper` keeps no C++ helper alive ──────────────────────
R="$( newRepo d )"; ( cd "$R" && put scripts/run.sh '#!/bin/bash\nhelper() {\n  echo hi\n}\nhelper\n' \
    && put src/h.cc 'static int helper() { return 7; }\nint use_helper() { return helper(); }\n' && commit base \
    && put src/h.cc 'static int helper() { return 7; }\nint use_helper() { return 7; }\n' && commit head ); qd "$R"
n="$( deadRows "$R" 'src/h.cc' )"; sh="$( deadRows "$R" 'scripts/run.sh' )"
if [ "$n" -ge 1 ] && [ "$sh" = 0 ]; then ok "(D) C++ helper reads dead once its last C++ caller goes, though bash calls a \`helper\` at top level ($n row); the bash one stays alive"
else no "(D) C++ helper rows=$n (want >=1), bash helper rows=$sh (want 0): $( head -c 600 "$R/qd.out" )"; fi

if [ "$fail" = 0 ]; then echo "qdfilescopecheck: PASS"; exit 0; fi
echo "qdfilescopecheck: FAIL"; exit 1
