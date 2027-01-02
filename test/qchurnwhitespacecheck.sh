#!/usr/bin/env bash
# qchurnwhitespacecheck.sh — gate for QD-CHURN-WHITESPACE (r1204, finding C1 of the quality-metrics sweep): a commit that
# changes only WHITESPACE in a symbol's lines is not a rewrite, so it must neither add to nor hide the short-horizon-churn
# kind's gating count (the 2+ COMMITTED in-window rewrites of the edited lines, quality.h churnEditWindowCommitCount).
#
# Why: arXiv:2611.21784 (Rahman et al., 2026) measured 18.8% of follow-up content modifications as whitespace-only. The
# count is read from `git blame` over HEAD, and a plain blame attributes a re-indented line to the re-indent commit —
# so a formatter pass both MANUFACTURED a second in-window "rewrite" (arm W) and MASKED two real ones behind a single
# formatting commit (arm M). The fix is `blame -w`: the same one spawn per hunk, attribution read through whitespace.
#
# Fixtures (one temp repo per arm, commit dates pinned; the window is 14 days back from HEAD's committer time):
#   W  inflation: A writes f() 30 days before HEAD (outside the window); B edits line 4 in-window; C re-indents line 3
#      only. The working edit rewrites lines 3-4. Real in-window rewrites of those lines: ONE (B) -> row informational.
#   M  masking:   A writes f() in-window; B edits line 4; C re-indents ALL of f(). Working edit rewrites lines 3-4.
#      Real in-window writes of those lines: TWO (A, B) -> the row gates, exactly as it does with no re-indent (arm R).
#   R  control:   arm W with C a CONTENT edit of line 3 instead of a re-indent -> two real rewrites -> gates. Both
#      binaries must agree here: the fix moves only rows a whitespace-only commit decided.
#   P  Python: a re-indent that moves a line into an if-block is a REWRITE there; -w is per-language and Python is out.
#   S  spawn parity: RIPWIRE_STATS=1 git_spawns= is identical on M and R (the fix adds no git process). M carries the
#      whitespace-only commit, R does not; both rows gate, so the answer's <verdict> takes the same branch on both
#      (DONE-VERDICT: a non-gating dirty answer reads the tree's hunks once more, a gating one does not — W vs R would
#      measure that branch, not the whitespace path). The arm asserts that premise and a non-zero count on each side.
#
# Out of scope, pinned so a later change is a decision (not drift): the per-FILE window count that is gate 1 and the
# row's now= value counts commits from `git log --raw` (no content read; the walk's fast path), so a whitespace-only
# commit still counts there, and in --hotspots churn= / --rank-by=churn. Arm F pins that now= on W is 2.
# Usage:  test/qchurnwhitespacecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire test/qchurnwhitespacecheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qchurnwhitespacecheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }

WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "qchurnwhitespacecheck: BIN=$BIN"

HEADT=1780000000                     # HEAD's committer epoch; the window floor is HEADT - 14 days
OLD=$(( HEADT - 30 * 86400 ))        # outside the window
IN1=$(( HEADT - 3 * 86400 ))         # inside
IN2=$(( HEADT - 2 * 86400 ))
IN3=$HEADT

commit_at(){ # REPO EPOCH MSG
    GIT_AUTHOR_DATE="@$2 +0000" GIT_COMMITTER_DATE="@$2 +0000" git -C "$1" commit -qam "$3"
}
# f() body lines: 3 = a, 4 = b (1-based, the line numbers the arms talk about)
write_f(){ # FILE INDENT_A INDENT_B A_VAL B_VAL
    printf 'int f( void )\n{\n%sint a = %s;\n%sint b = %s;\n    return a + b;\n}\n' "$2" "$4" "$3" "$5" > "$1"
}
mkrepo(){ # NAME EPOCH_A  -> echoes path; an out-of-window root commit (the window reference needs one), then A writes f()
    local r="$WORK/$1"; mkdir -p "$r"
    git -C "$r" init -q; git -C "$r" config user.email dev@x.com; git -C "$r" config user.name Dev
    printf 'int g( void ) { return 0; }\n' > "$r/b.c"; git -C "$r" add -A
    GIT_AUTHOR_DATE="@$(( OLD - 86400 )) +0000" GIT_COMMITTER_DATE="@$(( OLD - 86400 )) +0000" git -C "$r" commit -qm root
    write_f "$r/a.c" '    ' '    ' 1 2
    git -C "$r" add -A
    GIT_AUTHOR_DATE="@$2 +0000" GIT_COMMITTER_DATE="@$2 +0000" git -C "$r" commit -qm A
    echo "$r"
}
working_edit(){ write_f "$1/a.c" '    ' '    ' 5 6; }   # rewrites lines 3-4 (re-indent undone too: a content edit)

W="$( mkrepo W "$OLD" )"
write_f "$W/a.c" '    ' '    ' 1 3;    commit_at "$W" "$IN2" B   # B: content edit of line 4
write_f "$W/a.c" '        ' '    ' 1 3; commit_at "$W" "$IN3" C   # C: line 3 re-indented, nothing else
working_edit "$W"

M="$( mkrepo M "$IN1" )"
write_f "$M/a.c" '    ' '    ' 1 3;         commit_at "$M" "$IN2" B
write_f "$M/a.c" '        ' '        ' 1 3; commit_at "$M" "$IN3" C   # C: both lines re-indented
working_edit "$M"

R="$( mkrepo R "$OLD" )"
write_f "$R/a.c" '    ' '    ' 1 3; commit_at "$R" "$IN2" B
write_f "$R/a.c" '    ' '    ' 9 3; commit_at "$R" "$IN3" C          # C: a CONTENT edit of line 3
working_edit "$R"

# P  Python (indentation is structure): arm W's shape, but C moves line 4 INTO the if-block by re-indenting it — a real
#    rewrite. -w is not applied to Python (blameIgnoresWhitespace), so B and C both count -> the row gates.
P="$WORK/P"; mkdir -p "$P"
git -C "$P" init -q; git -C "$P" config user.email dev@x.com; git -C "$P" config user.name Dev
printf 'def g():\n    return 0\n' > "$P/b.py"; git -C "$P" add -A
GIT_AUTHOR_DATE="@$(( OLD - 86400 )) +0000" GIT_COMMITTER_DATE="@$(( OLD - 86400 )) +0000" git -C "$P" commit -qm root
write_py(){ printf 'def f(x):\n    if x:\n        a = %s\n%sb = %s\n    return a + b\n' "$1" "$2" "$3" > "$P/a.py"; }
write_py 1 '    ' 2; git -C "$P" add -A
GIT_AUTHOR_DATE="@$OLD +0000" GIT_COMMITTER_DATE="@$OLD +0000" git -C "$P" commit -qm A
write_py 3 '    ' 2;     commit_at "$P" "$IN2" B          # B: content edit of line 3
write_py 3 '        ' 2; commit_at "$P" "$IN3" C          # C: line 4 re-indented into the if-block (semantic)
write_py 5 '    ' 6                                       # working edit rewrites lines 3-4

# row REPO -> the short-horizon-churn <r .../> element for f, or empty
row(){ "$BIN" "$1" --quality-delta --legend=compact 2>/dev/null \
         | tr '>' '\n' | grep '<r kind="short-horizon-churn" sym="f"' | head -1; }
RW="$( row "$W" )"; RM="$( row "$M" )"; RR="$( row "$R" )"; RP="$( row "$P" )"
echo "  W: ${RW:-<none>}"; echo "  M: ${RM:-<none>}"; echo "  R: ${RR:-<none>}"; echo "  P: ${RP:-<none>}"

# W: a re-indent is not a second rewrite -> the row is informational (churn self, no gating attribute)
if [ -n "$RW" ] && printf '%s' "$RW" | grep -q 'churn="self"' && ! printf '%s' "$RW" | grep -q 'gating="1"'; then
    ok "W: a whitespace-only commit does not count as an in-window rewrite (row informational)"
else
    no "W: whitespace-only commit counted toward the gating rewrite count: ${RW:-<no row>}"
fi
# M: a re-indent does not hide the two real writes underneath it -> gates
if printf '%s' "$RM" | grep -q 'gating="1"'; then
    ok "M: a re-indent does not mask two real in-window writes (row gates)"
else
    no "M: a re-indent masked the real in-window writes: ${RM:-<no row>}"
fi
# R: control — two content rewrites gate, before and after the fix
if printf '%s' "$RR" | grep -q 'gating="1"'; then
    ok "R: two in-window content rewrites still gate (control)"
else
    no "R: control row lost its gate: ${RR:-<no row>}"
fi
# P: Python keeps plain blame — a re-indent that moves a line into a block is a rewrite and counts
if printf '%s' "$RP" | grep -q 'gating="1"'; then
    ok "P: a Python re-indent (block structure) still counts as a rewrite (row gates)"
else
    no "P: a Python re-indent was read through as whitespace: ${RP:-<no row>}"
fi
# F: pinned scope boundary — the per-file window count (now=) still counts the re-indent commit
if printf '%s' "$RW" | grep -q 'now="2"'; then
    ok "F: per-file window count (now=) still counts commits, whitespace-only included (out of scope, pinned)"
else
    no "F: per-file window count changed: ${RW:-<no row>}"
fi
# S: no new git process — the same blame, one flag more
# --no-cache: a warm run's count depends on what earlier runs left in the cache (and a detached snapshot prefetch can
# land between two runs), so both arms are counted from the same cold state; the comparison is W vs R, one binary.
spawns(){ RIPWIRE_STATS=1 "$BIN" "$1" --quality-delta --legend=compact --no-cache 2>&1 >/dev/null \
            | grep -oE 'git_spawns=[0-9]+' | head -1; }
# the <verdict> row's v= (empty on a binary without one): M and R must agree, or the count compares two verdict branches
verdict(){ "$BIN" "$1" --quality-delta --legend=compact --no-cache 2>/dev/null | grep -oE '<verdict v="[a-z]+"' | head -1 | cut -d'"' -f2; }
SM="$( spawns "$M" )"; SR="$( spawns "$R" )"; VM="$( verdict "$M" )"; VR="$( verdict "$R" )"
if [ "$VM" != "$VR" ]; then
    no "S: premise — M and R take different verdict branches (M=${VM:-none} R=${VR:-none}), so their spawn counts are not comparable"
elif [ "${SM#git_spawns=}" -gt 0 ] 2>/dev/null && [ "$SM" = "$SR" ]; then
    ok "S: git process starts identical on M (whitespace-only commit) and R ($SM, verdict ${VM:-none})"
else
    no "S: git process starts differ, missing or zero (M=${SM:-none} R=${SR:-none})"
fi

[ "$fail" -eq 0 ] && { echo "qchurnwhitespacecheck: PASS"; exit 0; }
echo "qchurnwhitespacecheck: FAIL"; exit 1
