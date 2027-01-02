#!/usr/bin/env bash
# qdtransientcheck.sh — gate for QD-TRANSIENT (quality.h materializeCommitTreeRetried / materializeCommitTreeOutcome,
# verbs_quality.h refPairUnavailable).
#
# Under machine load one `git archive`, `tar` or `sh` child of --quality-delta=A..B can fail (fork EAGAIN, ENOSPC, process
# limits) and the user's own rerun succeeds. The range form retries the tree ONCE after a short pause, and when it still
# fails names the step and its exit status instead of the partial-clone advice (DISCLOSE is compiled out of Release, so
# before this every cause printed the same partial-clone line). A `git` shim on PATH stands in for the failing child:
#
#   (a) the shim fails the FIRST `git archive` (exit 128, no bytes): the pair still answers (exit 0 or 2, a
#       `<quality-delta ` document), and RIPWIRE_STATS says it retried (retry=1 why=archive rc=128). Red before the fix:
#       exit 1 with the partial-clone text;
#   (b) premise: the shim fired (its marker exists) — a gate whose shim never ran proves nothing;
#   (c) the shim fails EVERY `git archive`: exit 1, the line names `git archive` and its exit status 128, says it tried
#       twice, and never says "partial clone"; the shim fired exactly twice for that tree;
#   (d) a blobless clone whose base blobs are absent: the partial-clone advice is printed, unchanged, and no retry;
#   (e) the eviction invariant (EVICT-RACE stage 0): a loop deleting every ripwire-*.bin / *.cache in the private cache
#       while the pair runs: 10/10 answers cached, and 10/10 with --no-cache.
#
# Usage:  bash test/qdtransientcheck.sh          (BIN=build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
[ -x "$BIN" ] || { echo "qdtransientcheck: no binary at $BIN" >&2; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdtransientcheck   # a binary that cannot run fails every arm: stop before them
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
WORK="$( mktemp -d "${TMPDIR:-/tmp}/qdtransient.XXXXXX" )"
DELETER=""
cleanup(){ [ -n "$DELETER" ] && kill "$DELETER" 2>/dev/null; rm -rf "$WORK"; }
trap cleanup EXIT
REALGIT="$( command -v git )"

# the fixture: two commits of a small Python file, the second one worse
FX="$WORK/fx"; mkdir -p "$FX/src"
git_(){ "$REALGIT" -C "$FX" -c user.name=t -c user.email=t@t "$@"; }
printf 'def helper(x):\n    return x + 1\n\ndef main():\n    return helper(2)\n' > "$FX/src/a.py"
if ! { git_ init -q && git_ add -A && git_ commit -qm base; }; then no "fixture: base commit"; fi
printf 'def helper(x):\n    if x > 0:\n        if x > 1:\n            if x > 2:\n                return x\n    return x + 1\n\ndef main():\n    return helper(2)\n' > "$FX/src/a.py"
if ! git_ commit -qam target; then no "fixture: target commit"; fi

# the shim: QDT_MODE=first fails the first `git archive` (marker absent), QDT_MODE=always fails every one; each failure
# appends a line to the marker. Everything else passes through to the real git.
SHIM="$WORK/shim"; mkdir -p "$SHIM"
cat > "$SHIM/git" <<EOF
#!/bin/bash
for a in "\$@"; do
  if [ "\$a" = archive ]; then
    if [ "\${QDT_MODE:-}" = always ] || { [ "\${QDT_MODE:-}" = first ] && [ ! -s "\$QDT_MARK" ]; }; then
      echo fired >> "\$QDT_MARK"; echo "fatal: simulated transient failure" >&2; exit 128
    fi
    break
  fi
done
exec "$REALGIT" "\$@"
EOF
chmod +x "$SHIM/git"

# pair <tag> <repo> [VAR=value…] -- <args…>: stdout/stderr/rc in $WORK/<tag>.{out,err,rc}; a private TMPDIR and HOME per tag
pair(){
    local tag="$1" repo="$2"; shift 2
    local envs=()
    while [ "$#" -gt 0 ] && [ "$1" != "--" ]; do envs+=( "$1" ); shift; done
    shift
    mkdir -p "$WORK/home-$tag" "$WORK/tmp-$tag"
    ( cd "$repo" && env HOME="$WORK/home-$tag" TMPDIR="$WORK/tmp-$tag" RIPWIRE_STATS=1 ${envs[@]+"${envs[@]}"} \
        "$BIN" . --quality-delta=HEAD~1..HEAD "$@" > "$WORK/$tag.out" 2> "$WORK/$tag.err" )
    echo $? > "$WORK/$tag.rc"
}
rc(){ cat "$WORK/$1.rc"; }
answered(){ { [ "$( rc "$1" )" = 0 ] || [ "$( rc "$1" )" = 2 ]; } && grep -q '<quality-delta ' "$WORK/$1.out"; }
fired(){ [ -f "$1" ] && wc -l < "$1" | tr -d ' ' || echo 0; }

# (a) + (b)
pair first "$FX" PATH="$SHIM:$PATH" QDT_MODE=first QDT_MARK="$WORK/mark-first" -- --no-cache
if answered first && grep -q '^ripwire: stats qd-materialize retry=1 why=archive rc=128$' "$WORK/first.err"; then
    ok "(a) one failed git archive: the pair answers (rc $( rc first )) after one retry (why=archive rc=128)"
else
    no "(a) one failed git archive: rc $( rc first ), stderr: $( grep -v '^ripwire: \(stats\|cache-stats\|memory\)' "$WORK/first.err" | head -c 400 )"
fi
if [ "$( fired "$WORK/mark-first" )" = 1 ]; then ok "(b) premise: the shim failed exactly one git archive"; else no "(b) premise: the shim failed $( fired "$WORK/mark-first" ) git archive(s), want 1"; fi

# (c)
pair always "$FX" PATH="$SHIM:$PATH" QDT_MODE=always QDT_MARK="$WORK/mark-always" -- --no-cache
line="$( grep 'could not materialize' "$WORK/always.err" )"
if [ "$( rc always )" = 1 ] && printf '%s' "$line" | grep -q 'could not materialize the tree at [0-9a-f]*: git archive exited 128 (tried twice;' \
   && ! grep -qi 'partial clone' "$WORK/always.err" && [ "$( fired "$WORK/mark-always" )" = 2 ]; then
    ok "(c) every git archive fails: exit 1, names git archive and its status, tried twice ($( fired "$WORK/mark-always" ) archives), no partial-clone advice"
else
    no "(c) persistent failure: rc $( rc always ), archives $( fired "$WORK/mark-always" ), line: $line"
fi

# (d) a blobless clone of the fixture: the base tree's blobs are absent, so the pre-check refuses before any archive
BARE="$WORK/bare.git"; "$REALGIT" clone -q --bare "$FX" "$BARE" && "$REALGIT" -C "$BARE" config uploadpack.allowFilter true
CL="$WORK/cl"; "$REALGIT" clone -q --filter=blob:none --no-checkout "file://$BARE" "$CL" 2>/dev/null && "$REALGIT" -C "$CL" checkout -q HEAD 2>/dev/null
pair partial "$CL" GIT_NO_LAZY_FETCH=1 -- --no-cache
if [ "$( rc partial )" = 1 ] && grep -q 'could not materialize or parse the tree at [0-9a-f]* (on a partial clone, its blobs may be absent: ripwire never downloads them; to fetch them yourself, run `git archive [0-9a-f]* >/dev/null` in that repository, then rerun)$' "$WORK/partial.err" \
   && ! grep -q 'qd-materialize retry' "$WORK/partial.err"; then
    ok "(d) partial clone: today's advice, unchanged, and no retry"
else
    no "(d) partial clone: rc $( rc partial ), stderr: $( grep -v '^ripwire: \(stats\|cache-stats\|memory\)' "$WORK/partial.err" | head -c 400 )"
fi

# (e) a deleter of every cache blob runs for the whole of 10 cached and 10 --no-cache pairs
mkdir -p "$WORK/tmp-chaos/ripwire"
( while :; do find "$WORK/tmp-chaos/ripwire" \( -name 'ripwire-*.bin' -o -name 'ripwire-*.cache' \) -delete 2>/dev/null; done ) &
DELETER=$!
for mode in cached nocache; do
    good=0
    for i in 1 2 3 4 5 6 7 8 9 10; do
        extra=(); [ "$mode" = nocache ] && extra=( --no-cache )
        ( cd "$FX" && env HOME="$WORK/home-chaos" TMPDIR="$WORK/tmp-chaos" "$BIN" . --quality-delta=HEAD~1..HEAD ${extra[@]+"${extra[@]}"} > "$WORK/chaos.out" 2> "$WORK/chaos.err" )
        echo $? > "$WORK/chaos.rc"
        answered chaos && good=$(( good + 1 ))
    done
    if [ "$good" = 10 ]; then ok "(e) $mode, every cache blob deleted while it runs: 10/10 answers"; else no "(e) $mode under the deleter: $good/10 answers"; fi
done
kill "$DELETER" 2>/dev/null; wait "$DELETER" 2>/dev/null; DELETER=""

if [ "$fail" = 0 ]; then echo "qdtransientcheck: PASS"; else echo "qdtransientcheck: FAIL"; fi
exit "$fail"
