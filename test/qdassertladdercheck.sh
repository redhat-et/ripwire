#!/usr/bin/env bash
# qdassertladdercheck.sh — Q3 ASSERTION-STRENGTH LADDER gate (src/qdassertladder.h): --quality-delta's <asserts> section grades each
# new test function, and each existing one the change rewrote, by its strongest assertion (strong / weak / mock-only / trivial / none,
# per a framework table), against base_below=, the same grading of the tree's untouched tests. Report-only: never a row, never gating.
#
# The fixture: Python (pytest asserts, unittest, mock), Go (testing's if/t.Errorf), Rust (#[test] with assert_eq!/assert!) tests, every
# one new or rewritten except tests/test_base.py's two (one strong, one weak: base_below=0.50 over base_n=2).
#   (A) every judged test below strong is a row with the grade and via= the table predicts (11 rows)
#   (B) the counts: judged=15 strong=4 weak=6 mock_only=1 trivial=3 none=1
#   (C) changed=1 on the one rewritten test (test_old_strong lost its comparison) and on no new one
#   (D) base_below=0.50 base_n=2
#   (E) report-only: giving test_none a strong assert moves no root count and not the exit status; it leaves the rows
#       (a body unlike any baseline one: `assert add(1, 2) == 3` would read as test_old_strong MOVED, an untouched test)
#   (F) rows in path order, numerically by line (test_calc.py:5 before :11)
#   (G) legend: the full legend defines the section, the compact legend judged= and via=
#   (H) the --json twin carries the section
#   (I) determinism: two runs byte-identical
# A second repo (#1072 CodeRabbit), its own counts so (A)-(I) stay put:
#   (J) overloads are judged per definition: C# TestValue(int)/TestValue(string) share one quality key; rewriting one leaves the other
#       untouched (graded in base_n, never changed="1"), and a TestAdd(string) added beside an unchanged TestAdd(int) is new (no changed=)
#   (K) grouping parentheses are unwrapped: `assert (a == b)` is strong, `assert (1 == 1)` trivial
#   (L) a Python assert ends at a top-level `;`: `assert ready; same = a == b` is weak
#   (M) testify's TestingT argument is skipped: assert.Equal(t, 1, 1) is trivial, assert.True(t, a == b) strong
#   (N) test attributes are the definition's own: a first Java @Test method (annotation inside its span) is graded; a helper after a
#       short @Test / #[test] method is not
# Usage: test/qdassertladdercheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdassertladdercheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdassertladdercheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )
attr(){ printf '%s' "$1" | sed -nE "s/.* $2=\"([^\"]*)\".*/\1/p"; }

R="$TMP/repo"; mkdir -p "$R/tests" "$R/pkg" "$R/src"
printf 'def add(a, b):\n    return a + b\n' >"$R/pkg/calc.py"
printf 'from pkg.calc import add\n\ndef test_old_strong():\n    assert add(1, 2) == 3\n' >"$R/tests/test_calc.py"
printf 'from pkg.calc import add\n\ndef test_base_strong():\n    assert add(2, 3) == 5\n\ndef test_base_weak():\n    assert add(2, 3)\n' >"$R/tests/test_base.py"
"${G[@]}" -C "$R" init -q && "${G[@]}" -C "$R" add -A && "${G[@]}" -C "$R" commit -qm base
cat >"$R/tests/test_calc.py" <<'EOF'
from pkg.calc import add
import unittest
from unittest import mock

def test_old_strong():
    assert add(1, 2)

def test_strong_eq():
    assert add(2, 2) == 4, "sum"

def test_weak_none():
    r = add(1, 1)
    assert r is not None

def test_weak_len():
    xs = [add(1, 1)]
    assert len(xs) > 0

def test_trivial():
    assert 1 == 1

def test_mock_only():
    m = mock.Mock()
    m(1)
    m.assert_called_once_with(1)

def test_none():
    add(1, 2)

class TestCalc(unittest.TestCase):
    def test_unittest_strong(self):
        self.assertEqual(add(1, 2), 3)

    def test_unittest_weak(self):
        self.assertTrue(add(1, 2))

    def test_unittest_trivial(self):
        self.assertEqual(1, 1)
EOF
cat >"$R/pkg/calc_test.go" <<'EOF'
package pkg

import "testing"

func Add(a, b int) int { return a + b }

func TestAddStrong(t *testing.T) {
	if got := Add(1, 2); got != 3 {
		t.Errorf("got %d", got)
	}
}

func TestAddWeak(t *testing.T) {
	err := error(nil)
	if err != nil {
		t.Fatal(err)
	}
}
EOF
cat >"$R/src/lib.rs" <<'EOF'
pub fn add(a: i32, b: i32) -> i32 { a + b }

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn adds_strong() {
        assert_eq!(add(1, 2), 3);
    }
    #[test]
    fn adds_weak() {
        assert!(add(1, 2) > 0);
    }
    #[test]
    fn adds_trivial() {
        assert!(true);
    }
}
EOF

run(){ ( cd "$R" && "$BIN" . --quality-delta "$@" ); }
run --legend=full >"$TMP/full" 2>"$TMP/err"; rc=$?
sec="$( grep -oE '<asserts [^>]*>' "$TMP/full" )"
grep -oE '<ta [^>]*/>' "$TMP/full" >"$TMP/rows"
row(){ grep "n=\"$1\"" "$TMP/rows"; }

# (A)
want='TestAddWeak:weak:Fatal adds_weak:weak:assert adds_trivial:trivial:assert test_weak_none:weak:assert test_weak_len:weak:assert
test_trivial:trivial:assert test_mock_only:mock-only:assert_called_once_with test_none:none: test_unittest_weak:weak:assertTrue
test_unittest_trivial:trivial:assertEqual test_old_strong:weak:assert'
bad=""; nwant=0
for w in $want; do
    nwant=$(( nwant + 1 ))
    n="${w%%:*}"; rest="${w#*:}"; g="${rest%%:*}"; v="${rest#*:}"; r="$( row "$n" )"
    if [ -z "$r" ] || [ "$( attr "$r" grade )" != "$g" ] || [ "$( attr "$r" via )" != "$v" ]; then bad="$bad $n(want $g/$v, got '${r:-none}')"; fi
done
if [ -z "$bad" ] && [ "$( wc -l <"$TMP/rows" | tr -d ' ' )" = "$nwant" ]; then
    ok "(A) the $nwant tests below strong are rows with the predicted grade= and via= (Python, unittest, mock, Go, Rust)"
else no "(A) rows wrong:$bad; $( wc -l <"$TMP/rows" | tr -d ' ' ) rows, want $nwant (rc=$rc, stderr $( head -c 300 "$TMP/err" ))"; fi

# (B)
if [ "$( attr "$sec" judged )" = 15 ] && [ "$( attr "$sec" strong )" = 4 ] && [ "$( attr "$sec" weak )" = 6 ] && [ "$( attr "$sec" mock_only )" = 1 ] \
   && [ "$( attr "$sec" trivial )" = 3 ] && [ "$( attr "$sec" none )" = 1 ]; then
    ok "(B) judged=15 strong=4 weak=6 mock_only=1 trivial=3 none=1"
else no "(B) want judged=15 strong=4 weak=6 mock_only=1 trivial=3 none=1; got '${sec:-none}'"; fi

# (C)
if [ "$( grep -c 'changed="1"' "$TMP/rows" )" = 1 ] && [ "$( attr "$( row test_old_strong )" changed )" = 1 ]; then
    ok "(C) changed=1 on the rewritten test_old_strong alone"
else no "(C) want changed=1 on test_old_strong only; got $( grep 'changed=' "$TMP/rows" | tr '\n' ' ' )"; fi

# (D)
if [ "$( attr "$sec" base_below )" = 0.50 ] && [ "$( attr "$sec" base_n )" = 2 ]; then
    ok "(D) base_below=0.50 over base_n=2 (the untouched test_base.py: one strong, one weak)"
else no "(D) want base_below=0.50 base_n=2; got '${sec:-none}'"; fi

# (E)
sed -i.bak 's/^    add(1, 2)$/    assert add(3, 4) == 7/' "$R/tests/test_calc.py" && rm -f "$R/tests/test_calc.py.bak"
run --legend=full >"$TMP/strong" 2>/dev/null; rc2=$?
rootof(){ grep -oE '<quality-delta [^>]*>' "$1" | head -1; }
a="$( rootof "$TMP/full" )"; b="$( rootof "$TMP/strong" )"
if [ "$rc" = "$rc2" ] && [ "$( attr "$a" regressions )" = "$( attr "$b" regressions )" ] && [ "$( attr "$a" gating )" = "$( attr "$b" gating )" ] \
   && ! grep -q 'n="test_none"' "$TMP/strong" && [ "$( attr "$( grep -oE '<asserts [^>]*>' "$TMP/strong" )" strong )" = 5 ]; then
    ok "(E) report-only: regressions=$( attr "$a" regressions ) gating=$( attr "$a" gating ) rc=$rc either way; test_none graded strong left the rows"
else no "(E) a grade moved a root count or the exit status, or the regrade did not land: rc $rc vs $rc2; '$a' vs '$b'"; fi
sed -i.bak 's/^    assert add(3, 4) == 7$/    add(1, 2)/' "$R/tests/test_calc.py" && rm -f "$R/tests/test_calc.py.bak"

# (F)
order="$( grep -oE 'p="tests/test_calc.py:[0-9]+"' "$TMP/rows" | head -2 | tr '\n' ' ' )"
if [ "$order" = 'p="tests/test_calc.py:5" p="tests/test_calc.py:11" ' ]; then ok "(F) rows ordered by path, then line as a number"; else no "(F) row order: $order"; fi

# (G)
run --legend=compact >"$TMP/compact" 2>/dev/null
if grep -q 'asserts grades the new test functions' "$TMP/full" && grep -q 'judged=' "$TMP/compact" && grep -q 'via=' "$TMP/compact"; then
    ok "(G) the full legend defines the section; the compact legend defines judged= and via="
else no "(G) a legend is missing the asserts definitions"; fi

# (H)
run --json >"$TMP/json" 2>/dev/null
if grep -q '"asserts":{"judged":15,"strong":4,' "$TMP/json" && grep -q '"n":"test_none","grade":"none"}' "$TMP/json" && grep -q '"n":"test_old_strong","grade":"weak","via":"assert","changed":1}' "$TMP/json"; then
    ok "(H) the --json twin carries the section and its rows"
else no "(H) --json lacks the asserts section: $( grep -o '"asserts".\{0,200\}' "$TMP/json" | head -1 )"; fi

# (I)
run --legend=full >"$TMP/again" 2>/dev/null
if cmp -s "$TMP/full" "$TMP/again"; then ok "(I) deterministic: two runs byte-identical"; else no "(I) two runs differ"; fi

# ── second repo: (J)-(N) ──
R2="$TMP/repo2"; mkdir -p "$R2/cs" "$R2/tests" "$R2/pkg" "$R2/src/test/java/demo" "$R2/src"
cat >"$R2/cs/ValueTests.cs" <<'EOF'
using Xunit;
public class ValueTests
{
    [Fact]
    public void TestValue(int a)
    {
        Assert.Equal(a, 1);
    }

    [Fact]
    public void TestValue(string s)
    {
        Assert.Equal(s, "x");
    }
}
EOF
cat >"$R2/cs/AddTests.cs" <<'EOF'
using Xunit;
public class AddTests
{
    [Fact]
    public void TestAdd(int a)
    {
        Assert.Equal(a, 2);
    }
}
EOF
printf 'def add(a, b):\n    return a + b\n' >"$R2/pkg/calc.py"
"${G[@]}" -C "$R2" init -q && "${G[@]}" -C "$R2" add -A && "${G[@]}" -C "$R2" commit -qm base
sed -i.bak 's/Assert.Equal(s, "x");/Assert.NotNull(s);/' "$R2/cs/ValueTests.cs" && rm -f "$R2/cs/ValueTests.cs.bak"
cat >"$R2/cs/AddTests.cs" <<'EOF'
using Xunit;
public class AddTests
{
    [Fact]
    public void TestAdd(int a)
    {
        Assert.Equal(a, 2);
    }

    [Fact]
    public void TestAdd(string s)
    {
        Assert.NotNull(s);
    }
}
EOF
cat >"$R2/tests/test_more.py" <<'EOF'
from pkg.calc import add

def test_paren_strong():
    assert (add(1, 2) == 3)

def test_paren_trivial():
    assert (1 == 1)

def test_semicolon_weak():
    ready = add(1, 2)
    assert ready; same = add(1, 2) == 3
EOF
cat >"$R2/pkg/more_test.go" <<'EOF'
package pkg

import (
	"testing"

	"github.com/stretchr/testify/assert"
)

func TestTestifyTrivial(t *testing.T) {
	assert.Equal(t, 1, 1)
}

func TestTestifyStrong(t *testing.T) {
	a, b := 1, 2
	assert.True(t, a == b)
}
EOF
cat >"$R2/src/test/java/demo/CalcTest.java" <<'EOF'
package demo;

import org.junit.jupiter.api.Test;

class CalcTest {
    @Test
    void calculates() {
        assertNotNull(new Object());
    }

    @Test
    void a() { assertNotNull(1); }

    void helperOne() {
        int x = 1;
    }
}
EOF
cat >"$R2/src/lib.rs" <<'EOF'
pub fn add(a: i32, b: i32) -> i32 { a + b }

#[cfg(test)]
mod tests {
    #[test]
    fn t1() { assert!(true); }
    fn helper_two() { let _x = 1; }
}
EOF
( cd "$R2" && "$BIN" . --quality-delta --legend=compact ) >"$TMP/r2" 2>"$TMP/r2err"
sec2="$( grep -oE '<asserts [^>]*>' "$TMP/r2" )"
grep -oE '<ta [^>]*/>' "$TMP/r2" >"$TMP/rows2"
row2(){ grep "n=\"$1\"" "$TMP/rows2"; }
gv(){ r="$( row2 "$1" )"; printf '%s/%s/%s' "$( attr "$r" grade )" "$( attr "$r" via )" "$( attr "$r" changed )"; }

# (J)
if [ "$( grep -c 'n="TestValue"' "$TMP/rows2" )" = 1 ] && [ "$( gv TestValue )" = "weak/NotNull/1" ] && [ "$( gv TestAdd )" = "weak/NotNull/" ] \
   && [ "$( attr "$sec2" base_n )" = 2 ] && [ "$( attr "$sec2" base_below )" = 0.00 ]; then
    ok "(J) overloads judged per definition: the rewritten TestValue(string) alone is changed=1, the added TestAdd(string) is new, base_n=2"
else no "(J) want one TestValue row weak/NotNull/1, TestAdd weak/NotNull/new, base_n=2 base_below=0.00; got TestValue=$( gv TestValue ) TestAdd=$( gv TestAdd ) '${sec2:-none}' (stderr $( head -c 300 "$TMP/r2err" ))"; fi

# (K)
if [ -z "$( row2 test_paren_strong )" ] && [ "$( gv test_paren_trivial )" = "trivial/assert/" ]; then
    ok "(K) grouping parentheses unwrapped: assert (a == b) strong, assert (1 == 1) trivial"
else no "(K) want test_paren_strong no row, test_paren_trivial trivial; got '$( row2 test_paren_strong )' and $( gv test_paren_trivial )"; fi

# (L)
if [ "$( gv test_semicolon_weak )" = "weak/assert/" ]; then ok "(L) a Python assert ends at a top-level ;"
else no "(L) want test_semicolon_weak weak/assert; got $( gv test_semicolon_weak )"; fi

# (M)
if [ "$( gv TestTestifyTrivial )" = "trivial/Equal/" ] && [ -z "$( row2 TestTestifyStrong )" ]; then
    ok "(M) testify's t argument skipped: assert.Equal(t, 1, 1) trivial, assert.True(t, a == b) strong"
else no "(M) want TestTestifyTrivial trivial/Equal and TestTestifyStrong no row; got $( gv TestTestifyTrivial ) and '$( row2 TestTestifyStrong )'"; fi

# (N)
if [ "$( gv calculates )" = "weak/assertNotNull/" ] && [ "$( gv a )" = "weak/assertNotNull/" ] && [ -z "$( row2 helperOne )" ] \
   && [ "$( gv t1 )" = "trivial/assert/" ] && [ -z "$( row2 helper_two )" ]; then
    ok "(N) test attributes are the definition's own: the first @Test calculates graded, helperOne / helper_two after a short test are not"
else no "(N) want calculates and a weak/assertNotNull, t1 trivial, no helperOne/helper_two; got calculates=$( gv calculates ) a=$( gv a ) t1=$( gv t1 ) helperOne='$( row2 helperOne )' helper_two='$( row2 helper_two )'"; fi

# (J-N) totals: judged = TestValue(string) TestAdd(string), 3 Python, 2 Go, calculates a t1; strong = test_paren_strong TestTestifyStrong
if [ "$( attr "$sec2" judged )" = 10 ] && [ "$( attr "$sec2" strong )" = 2 ] && [ "$( attr "$sec2" weak )" = 5 ] && [ "$( attr "$sec2" trivial )" = 3 ] \
   && [ "$( attr "$sec2" none )" = 0 ] && [ "$( wc -l <"$TMP/rows2" | tr -d ' ' )" = 8 ]; then ok "(J-N) judged=10 strong=2 weak=5 trivial=3 none=0, 8 rows below strong"
else no "(J-N) want judged=10 strong=2 weak=5 trivial=3 none=0 and 8 rows; got '${sec2:-none}', $( wc -l <"$TMP/rows2" | tr -d ' ' ) rows: $( tr '\n' ' ' <"$TMP/rows2" )"; fi

[ "$fail" = 0 ] && echo "qdassertladdercheck: PASS" || echo "qdassertladdercheck: FAIL"
exit "$fail"
