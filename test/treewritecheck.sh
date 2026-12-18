#!/usr/bin/env bash
# treewritecheck.sh — a gate must never leave the checkout changed, and the sequential runner proves it per gate.
#
# WHY (2026-12-18). docs/limits_build.py rewrote README.md's cap-inventory sentence on any run that was neither --check nor --root, so
# limitstablecheck (A) and (G) — which render into their own mktemp — rewrote README.md whenever it lagged the counts snapshot. The
# parallel runner's sampler (test/pargates.py, "shared-tree tripwire") had nothing to see on a synced tree, and test/regression.sh,
# the authoritative sequential list, had no tripwire at all. The generator now writes README only beside the committed document
# (limitstablecheck (N)); this gate holds the runner side:
#   (A) test/lib/treewrite.sh works, in a throwaway repository: an untracked file and a modified tracked file are both named, a run
#       that writes nothing names nothing, and a directory git cannot answer for is a non-zero snapshot (disarmed), never "clean".
#   (B) test/regression.sh sources it and its absorb loop snapshots before and after every gate, failing on a new line, and says so
#       when the tripwire is disarmed.
#   (C) mutation control: the absorb loop with the after-snapshot comparison removed no longer satisfies (B).
#
# Usage: test/treewritecheck.sh [BIN]   ($1 is the binary by house convention; this gate does not run it)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # inherited GIT_DIR / GIT_WORK_TREE must not redirect the fixture repository
LIB="$ROOT/test/lib/treewrite.sh"
REG="$ROOT/test/regression.sh"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -f "$LIB" ] || { echo "treewritecheck: no test/lib/treewrite.sh"; exit 2; }
# shellcheck source=lib/treewrite.sh
. "$LIB"

# ── (A) the helpers, on a throwaway repository ────────────────────────────────────────────────────────
R="$TMP/repo"
mkdir -p "$R" && ( cd "$R" && git init -q . && git config user.email x@y && git config user.name x \
    && printf 'a\n' > tracked.txt && git add tracked.txt && git commit -q -m base ) || { echo "treewritecheck: fixture repo failed"; exit 2; }
treeSnap "$R" "$TMP/s0" || no "(A) treeSnap refused a real repository"
treeSnap "$R" "$TMP/s1"
if [ -z "$( treeNew "$TMP/s0" "$TMP/s1" )" ]; then
    ok "(A) no write: nothing named"
else
    no "(A) no write, yet treeNew named: $( treeNew "$TMP/s0" "$TMP/s1" )"
fi
printf 'x\n' > "$R/stray.txt"
treeSnap "$R" "$TMP/s2"
case "$( treeNew "$TMP/s1" "$TMP/s2" )" in
    *'?? stray.txt'*) ok "(A) an untracked file left behind is named (?? stray.txt)" ;;
    *) no "(A) an untracked file left behind was NOT named: [$( treeNew "$TMP/s1" "$TMP/s2" )]" ;;
esac
printf 'b\n' >> "$R/tracked.txt"
treeSnap "$R" "$TMP/s3"
case "$( treeNew "$TMP/s2" "$TMP/s3" )" in
    *' M tracked.txt'*) ok "(A) a tracked file rewritten in place is named ( M tracked.txt) — the README.md shape" ;;
    *) no "(A) a tracked file rewritten in place was NOT named: [$( treeNew "$TMP/s2" "$TMP/s3" )]" ;;
esac
mkdir -p "$TMP/norepo"
if GIT_CEILING_DIRECTORIES="$TMP" treeSnap "$TMP/norepo" "$TMP/s4"; then
    no "(A) a directory outside any repository snapshotted as clean — a disarmed tripwire would pass every writer"
else
    ok "(A) outside a repository the snapshot is non-zero (disarmed), never a clean tree"
fi

# ── (B) the sequential runner uses it, per gate ───────────────────────────────────────────────────────
# loopBody FILE — the absorb loop's body: from the `; do` that ends THE ABSORB LIST to its `done`
loopBody(){ awk '/^    ; do$/ { on = 1; next } on && /^done$/ { exit } on { print }' "$1"; }
holds()
{   # holds FILE — the shape (B) asserts; prints the first missing piece, nothing when all hold
    grep -qE '^\. "\$ROOT/test/lib/treewrite\.sh"' "$1" || { echo "regression.sh does not source test/lib/treewrite.sh"; return; }
    local body; body="$( loopBody "$1" )"
    [ -n "$body" ] || { echo "no absorb loop body found (the '    ; do' ... 'done' shape moved)"; return; }
    local before run after
    before="$( printf '%s\n' "$body" | grep -nE 'treeSnap "\$ROOT" "\$TMP/tw\.before"' | head -1 | cut -d: -f1 )"
    run="$(    printf '%s\n' "$body" | grep -nE 'bash "\$ROOT/test/\$_g\.sh"' | head -1 | cut -d: -f1 )"
    after="$(  printf '%s\n' "$body" | grep -nE 'treeSnap "\$ROOT" "\$TMP/tw\.after"' | tail -1 | cut -d: -f1 )"
    [ -n "$before" ] && [ -n "$run" ] && [ -n "$after" ] || { echo "the loop lacks a before-snapshot, the gate run or an after-snapshot"; return; }
    [ "$before" -lt "$run" ] && [ "$run" -lt "$after" ] || { echo "the snapshots do not bracket the gate run (before=$before run=$run after=$after)"; return; }
    printf '%s\n' "$body" | grep -qE 'treeNew "\$TMP/tw\.before" "\$TMP/tw\.after"' || { echo "the loop never compares the two snapshots"; return; }
    printf '%s\n' "$body" | grep -qE 'no "absorb gate \(\$_g\.sh left the checkout changed' || { echo "a new line is not a FAIL naming the gate"; return; }
    grep -qE 'tree tripwire: DISARMED' "$1" || { echo "a disarmed tripwire is not disclosed"; return; }
}
why="$( holds "$REG" )"
if [ -z "$why" ]; then
    ok "(B) test/regression.sh snapshots the checkout around every absorb gate and fails one that leaves a new line"
else
    no "(B) $why"
fi

# ── (C) mutation control: (B) can go red ──────────────────────────────────────────────────────────────
grep -vE 'treeSnap "\$ROOT" "\$TMP/tw\.after"' "$REG" > "$TMP/reg.mut"
why="$( holds "$TMP/reg.mut" )"
if [ -n "$why" ]; then
    ok "(C) mutation control: without the after-snapshot (B) reds ($why)"
else
    no "(C) mutation control: (B) still holds with the after-snapshot removed — it cannot go red"
fi

[ $fail -eq 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
