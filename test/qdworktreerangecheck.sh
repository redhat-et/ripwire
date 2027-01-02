#!/usr/bin/env bash
# qdworktreerangecheck.sh — #1064 (field report on py2apk): --quality-delta=BASE.. compares BASE against the WORKING TREE.
#
# WHY. An empty right side used to mean HEAD, so BASE.. was BASE..HEAD: uncommitted edits were invisible (stale_tree=1 said so)
# and a multi-commit branch needed commit -> check -> amend for every fix. BASE.. now reads the files on disk, the way the bare
# form does, against BASE's tree; A..B stays commit-to-commit and ..B stays HEAD..B. --dmm shares the parser and reads the same.
#
# One repo: commit BASE (two small functions), commit a complexity regression in alpha_score, then an UNCOMMITTED one in
# beta_score.
#   (p) premise: BASE..HEAD (both sides given) reports alpha_score's complexity row and not beta_score's — the commit pair.
#   (a) BASE.. reports BOTH complexity rows, baseline="worktree-range", worktree_base= the full BASE sha, at= present, no
#       stale_tree=, exit 2.
#   (b) the bare form still reports beta_score only (HEAD is its floor), and ..HEAD is still HEAD..HEAD (empty, exit 0).
#   (c) --json BASE.. carries "worktree_base"; --legend=full defines baseline="worktree-range"; compact defines worktree_base=.
#   (d) --dmm=BASE.. scores the working tree (target="working-tree").
#   (e) refusals: an unknown BASE.. names the token (exit 1); --scope=diff beside BASE.. is refused (exit 1).
#   (f) CR #1069: on a clean tree --quality-delta=HEAD.. --ignore-tests reports nothing (exit 0): its floor drops the tests the
#       judged working tree dropped, so a function called only from a test is not "newly dead".
#   (g) CR #1069: --dmm=HEAD.. --ignore-tests and the bare --dmm --ignore-tests on a clean tree move no volume (the base side
#       drops the test units too), available="0".
#   (h) CR #1069: the done verdict of BASE.. covers the commits after BASE: a tested function changed in a commit after BASE
#       and an uncommitted edit to an untested one gives tests="1", not pass with tests="0".
# RED-FIRST: (a1-a3), (c), (d) and (e2) FAIL on base 24e1fcbc8 (BASE.. was BASE..HEAD there); (p), (a4), (b) and (e1) pass on both.
# (f), both (g) arms and (h) FAIL on ca85839c5 (the floor and the dmm base kept the tests; the verdict diffed against HEAD).
#
# Usage: test/qdworktreerangecheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdworktreerangecheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  qdworktreerangecheck (git not available)"; exit 0; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdworktreerangecheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

R="$TMP/repo"; mkdir -p "$R/pkg"
# write <alpha branches> <beta branches>: two functions whose cyclomatic complexity grows with the branch count
write(){ python3 - "$R/pkg/m.py" "$1" "$2" <<'PY'
import sys
path, a, b = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
out = []
for name, k in (("alpha_score", a), ("beta_score", b)):
    out.append(f"def {name}(x, y):\n    total = 0\n")
    for i in range(k):
        out.append(f"    if x == {i} and y > {i}:\n        total += {i} * y\n    elif x < {i} or y == {i}:\n        total -= {i}\n")
    out.append("    return total\n\n\n")
out.append("print(alpha_score(1, 2), beta_score(3, 4))\n")
open(path, "w").write("".join(out))
PY
}
write 1 1
( cd "$R" || exit 1; git init -q && "${G[@]}" add . && "${G[@]}" commit -qm base ) || { no "fixture: base commit"; exit 1; }
BASE="$( git -C "$R" rev-parse HEAD )"
write 14 1
"${G[@]}" -C "$R" commit -qam "regress alpha_score" || { no "fixture: regression commit"; exit 1; }
write 14 14   # the uncommitted regression

# row <doc> <kind> <sym>: is there an <r> row of that kind on that symbol
row(){ printf '%s' "$1" | grep -q "<r kind=\"$2\" sym=\"$3\""; }
qd(){ "$BIN" "$R" --no-cache "$@" 2>"$TMP/err"; }

# (p) the commit pair is unchanged
o="$( qd --quality-delta="$BASE..HEAD" --legend=compact )"; rc=$?
if row "$o" complexity alpha_score && ! row "$o" complexity beta_score && [ "$rc" -eq 2 ]; then ok "(p) BASE..HEAD: alpha_score's committed regression only (exit $rc)"; else no "(p) BASE..HEAD rc=$rc: $o"; fi

# (a) BASE.. reads the working tree
o="$( qd --quality-delta="$BASE.." --legend=compact )"; rc=$?
if row "$o" complexity alpha_score && row "$o" complexity beta_score; then ok "(a1) BASE..: the committed AND the uncommitted regression"; else no "(a1) BASE.. rows: $o"; fi
if printf '%s' "$o" | grep -q "baseline=\"worktree-range\"" && printf '%s' "$o" | grep -q "worktree_base=\"$BASE\""; then ok "(a2) baseline=\"worktree-range\" worktree_base= the full BASE sha"; else no "(a2) root: $o"; fi
if printf '%s' "$o" | grep -q ' at="' && ! printf '%s' "$o" | grep -q 'stale_tree=' && ! grep -q 'stale_tree' "$TMP/err"; then ok "(a3) at= present, no stale_tree= (the answer IS the files on disk)"; else no "(a3) $o / $(cat "$TMP/err")"; fi
if [ "$rc" -eq 2 ]; then ok "(a4) exit 2: a gating row"; else no "(a4) exit $rc"; fi

# (b) the other spellings keep their meaning
o="$( qd --quality-delta --legend=compact )"
if row "$o" complexity beta_score && ! row "$o" complexity alpha_score; then ok "(b1) bare --quality-delta: HEAD is the floor (beta_score only)"; else no "(b1) bare: $o"; fi
o="$( qd --quality-delta=..HEAD --legend=compact )"; rc=$?
if printf '%s' "$o" | grep -q 'baseline="ref-pair"' && printf '%s' "$o" | grep -q 'regressions="0"' && [ "$rc" -eq 0 ]; then ok "(b2) ..HEAD is still HEAD..HEAD (empty, exit 0)"; else no "(b2) rc=$rc: $o"; fi

# (c) the JSON twin and both legends
o="$( qd --quality-delta="$BASE.." --json )"
if printf '%s' "$o" | grep -q "\"worktree_base\":\"$BASE\""; then ok "(c1) --json carries \"worktree_base\""; else no "(c1) json: $o"; fi
o="$( qd --quality-delta="$BASE.." --legend=full )"
if printf '%s' "$o" | grep -q 'baseline=\\\?"worktree-range\\\?" means'; then ok "(c2) --legend=full defines baseline=\"worktree-range\""; else no "(c2) full legend lacks the worktree-range sentence"; fi
o="$( qd --quality-delta="$BASE.." --legend=compact )"
if printf '%s' "$o" | grep -q 'worktree_base=: the A.. form'; then ok "(c3) the compact legend defines worktree_base="; else no "(c3) compact legend lacks worktree_base="; fi

# (d) --dmm shares the parser
o="$( qd --dmm="$BASE.." )"
if printf '%s' "$o" | grep -q 'target="working-tree"'; then ok "(d) --dmm=BASE.. scores the working tree"; else no "(d) dmm: $o"; fi

# (e) refusals
qd --quality-delta=no_such_ref_1064.. >/dev/null; rc=$?
if [ "$rc" -eq 1 ] && grep -q "'no_such_ref_1064' does not resolve" "$TMP/err"; then ok "(e1) an unknown BASE.. names the token (exit 1)"; else no "(e1) rc=$rc: $(cat "$TMP/err")"; fi
qd --quality-delta="$BASE.." --scope=diff >/dev/null; rc=$?
if [ "$rc" -eq 1 ] && grep -q -- "--scope=diff scopes to the working tree's changes against HEAD" "$TMP/err"; then ok "(e2) --scope=diff beside BASE.. is refused (exit 1)"; else no "(e2) rc=$rc: $(cat "$TMP/err")"; fi

# (f)-(h): a second repo — helper() is called only from a test; beta() is untested and called from pkg/other.py's main block
R2="$TMP/repo2"; mkdir -p "$R2/pkg" "$R2/tests"
printf 'def helper(x):\n    return x + 1\n' >"$R2/pkg/core.py"
printf 'def beta(y):\n    return y * 2\n\n\nif __name__ == "__main__":\n    print(beta(3))\n' >"$R2/pkg/other.py"
printf 'from pkg.core import helper\n\n\ndef test_helper():\n    assert helper(1) == 2\n' >"$R2/tests/test_core.py"
( cd "$R2" || exit 1; git init -q && "${G[@]}" add . && "${G[@]}" commit -qm base ) || { no "fixture: repo2 base commit"; exit 1; }
BASE2="$( git -C "$R2" rev-parse HEAD )"
qd2(){ "$BIN" "$R2" --no-cache "$@" 2>"$TMP/err"; }

# (f) the A.. floor under --ignore-tests
o="$( qd2 --quality-delta=HEAD.. --ignore-tests --legend=compact )"; rc=$?
if printf '%s' "$o" | grep -q 'baseline="worktree-range"' && printf '%s' "$o" | grep -q 'regressions="0"' && [ "$rc" -eq 0 ]; then
    ok "(f) clean tree, HEAD.. --ignore-tests: no regression, exit 0 (the floor drops the tests too)"
else no "(f) rc=$rc: $o"; fi

# (g) the dmm base under --ignore-tests
for spec in "--dmm=HEAD.." "--dmm"; do
    o="$( qd2 "$spec" --ignore-tests )"
    if printf '%s' "$o" | grep -q 'available="0"' && printf '%s' "$o" | grep -q 'bad="0"'; then ok "(g) clean tree, $spec --ignore-tests: no volume moved"; else no "(g) $spec --ignore-tests: $o"; fi
done

# (h) the done verdict reads the commits after BASE
sed 's/return x + 1/return x + 1  # tuned/' "$R2/pkg/core.py" >"$TMP/core.py" && cp "$TMP/core.py" "$R2/pkg/core.py"
"${G[@]}" -C "$R2" commit -qam "touch helper" || { no "fixture: repo2 second commit"; exit 1; }
sed 's/return y \* 2/return y * 3/' "$R2/pkg/other.py" >"$TMP/other.py" && cp "$TMP/other.py" "$R2/pkg/other.py"
o="$( qd2 --quality-delta="$BASE2.." --legend=compact )"
if printf '%s' "$o" | grep -q '<verdict v="warn" tests="1"'; then ok "(h) BASE.. verdict: the tested function committed after BASE is in its change set (tests=\"1\")"; else no "(h) verdict: $( printf '%s' "$o" | grep -o '<verdict[^>]*>' )"; fi

exit "$fail"
