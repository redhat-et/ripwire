#!/usr/bin/env bash
# qdmetricfixcheck.sh — gate for QD-METRIC-FIXES: seven places where a complexity number, a quality-delta row or its
# legend said something the code did not do. Each section is one fix, written red-first against the main binary.
#
#   §1 BRACELESS NESTING — `if (a) if (b) if (c) x;` was read as an else-if chain (ccx 3, nest 1) because the walk took
#      ANY if whose parent is an if as an else-if. An else-if is the parent's ALTERNATIVE; a braceless body is its
#      CONSEQUENCE and nests (SonarSource: ccx 6, nest 3, exactly the braced form). Asserted per language whose grammar
#      allows a braceless body (C, C++, Objective-C, CUDA, Java, JavaScript, TypeScript, C#, PHP, Dart, Kotlin), and in
#      Bash, whose then-body statements are the if's own children. The
#      twin negative: a real `else if` chain stays flat (ccx 3, nest 1) in every one of them that flattens it, and in
#      Go, Swift and Rust, whose bodies always take braces.
#   §2 CYCLOMATIC default: — McCabe counts decisions: a switch with N case labels and a default: has N+1 paths and N
#      decisions, so `default:` adds nothing (the comment on isDecisionType always said so; the code counted it in
#      C/C++/Objective-C/CUDA and C#). cx of a two-case switch with default = 1 + 2 = 3, the same as without it;
#      ev stays <= cx (essential complexity mirrors the decision predicate).
#   §3 PLACEHOLDER ORIGIN — origin="new-symbol" on a row whose symbol EXISTED at the baseline was false. A TODO added
#      to an existing function now carries no origin and is sev="minor" (report-only: the kind still never gates);
#      a TODO in a new function keeps origin="new-symbol". Both exit 0.
#   §4 ONE CLONE, ONE ROW — new-clone-of-reused-helper's filters are a superset of duplication's, so every reuse row
#      co-fired a duplication row on the same group. The reuse row (the stronger claim: a reused helper was copied)
#      is kept and now carries the group's tokens=; the duplication row on that group is not printed. The negative:
#      a clone with no reused helper still gives its duplication row.
#   §5 ONE LINE, ONE ROW — `cmp … && ok … || no …` named one line as zero-evidence AND borrowed-verdict. The line
#      gets the zero-evidence row (an arm that cannot fail outranks a misreported PASS write); a borrowed-verdict
#      line no other facet names still gets its row.
#   §6 WORDING — the unhandled-arm legend says a range chain is not checked; docs/COMMANDS.md says the complexity
#      kind's ccx is SonarSource-style cognitive complexity and cyclomatic cx is not a quality-delta kind.
#
# Every absence is read off a run that SUCCEEDED (rc 0 or 2 with its root element), and every negative arm counts
# what it saw and FAILs on zero. Operates in temp dirs; the repo is never touched.
#
# Usage:  bash test/qdmetricfixcheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdmetricfixcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  qdmetricfixcheck (git not available)"; exit 0; }

WORK="$( mktemp -d )" || { echo "  FAIL  qdmetricfixcheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  qdmetricfixcheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "qdmetricfixcheck: BIN=$BIN  (temp corpora)"

# ── harness ─────────────────────────────────────────────────────────────────────────────────────────────
# metrics DIR → "file name cx ccx nest ev" per function/method, off a --metrics run that must succeed.
metrics(){
    local out rc
    out="$( cd "$1" && "$BIN" . --metrics --no-cache 2>/dev/null )"; rc=$?
    if [ "$rc" != 0 ] || ! printf '%s' "$out" | grep -q '<r schema="ripwire.metrics/v1"'; then
        no "--metrics in $1 failed (rc=$rc)"
        return 1
    fi
    printf '%s' "$out" | tr '<' '\n' | awk '
        /^f p="/ { split( $0, a, "\"" ); file = a[2] }
        /^s t="(fn|method)" / {
            n = ""; cx = "-"; ccx = "-"; nest = 0; ev = 1
            if( match( $0, / n="[^"]*"/ ) )    { n = substr( $0, RSTART + 4, RLENGTH - 5 ) }
            if( match( $0, / cx="[0-9]+"/ ) )   { cx = substr( $0, RSTART + 5, RLENGTH - 6 ) }
            if( match( $0, / ccx="[0-9]+"/ ) )  { ccx = substr( $0, RSTART + 6, RLENGTH - 7 ) }
            if( match( $0, / nest="[0-9]+"/ ) ) { nest = substr( $0, RSTART + 7, RLENGTH - 8 ) }
            if( match( $0, / ev="[0-9]+"/ ) )   { ev = substr( $0, RSTART + 5, RLENGTH - 6 ) }
            print file, n, cx, ccx, nest, ev
        }'
}
field(){ awk -v f="$2" -v n="$3" -v c="$4" '$1 == f && $2 == n { print $c; exit }' "$1"; }   # TABLE FILE NAME COLUMN

# repo DIR — a git repo whose base commit is the current contents of DIR/base, with DIR/after copied over it uncommitted.
mkrepo(){
    local d="$WORK/$1"
    mkdir -p "$d/repo" && cp -R "$d/base/." "$d/repo/" \
        && git -C "$d/repo" init -q && git -C "$d/repo" -c user.email=t@t -c user.name=t add -A \
        && git -C "$d/repo" -c user.email=t@t -c user.name=t commit -qm base \
        && cp -R "$d/after/." "$d/repo/" || no "could not build the fixture repo $1"
}
QD_OUT=""; QD_RC=99; QD_OK=0
qd(){    # NAME → QD_OUT, QD_RC, QD_OK
    QD_OUT="$( cd "$WORK/$1/repo" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"   # full: the row legends §3 and §6 read
    QD_RC=$?
    QD_OK=0
    if { [ "$QD_RC" = 0 ] || [ "$QD_RC" = 2 ]; } && printf '%s' "$QD_OUT" | grep -q '<quality-delta '; then
        QD_OK=1
    else
        no "the delta run in $1 failed (rc=$QD_RC) — no assertion below reads an absence off it"
    fi
}
rows(){ printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r kind="'; }

# ── §1 braceless nesting, §2 cyclomatic default: ────────────────────────────────────────────────────────
M="$WORK/metrics"; mkdir -p "$M"
CFAM='int braced(int a,int b,int c){int x=0; if(a){ if(b){ if(c){ x=1; } } } return x;}
int braceless(int a,int b,int c){int x=0; if(a) if(b) if(c) x=1; return x;}
int chain(int a,int b,int c){int x=0; if(a) x=1; else if(b) x=2; else if(c) x=3; return x;}
int mixed(int a,int b,int c){int x=0; if(a) if(b) x=1; else if(c) x=2; return x;}
int sw(int a){switch(a){case 1: return 1; case 2: return 2; default: return 0;}}
int swnd(int a){switch(a){case 1: return 1; case 2: return 2;} return 0;}'
for f in a.c b.cpp c.m d.cu; do printf '%s\n' "$CFAM" > "$M/$f"; done
cat > "$M/E.java" <<'EOF'
class E {
int braced(int a,int b,int c){int x=0; if(a>0){ if(b>0){ if(c>0){ x=1; } } } return x;}
int braceless(int a,int b,int c){int x=0; if(a>0) if(b>0) if(c>0) x=1; return x;}
int chain(int a,int b,int c){int x=0; if(a>0) x=1; else if(b>0) x=2; else if(c>0) x=3; return x;}
}
EOF
cat > "$M/f.js" <<'EOF'
function braced(a,b,c){let x=0; if(a){ if(b){ if(c){ x=1; } } } return x;}
function braceless(a,b,c){let x=0; if(a) if(b) if(c) x=1; return x;}
function chain(a,b,c){let x=0; if(a) x=1; else if(b) x=2; else if(c) x=3; return x;}
EOF
cp "$M/f.js" "$M/g.ts"
cat > "$M/H.cs" <<'EOF'
class H {
int braced(int a,int b,int c){int x=0; if(a>0){ if(b>0){ if(c>0){ x=1; } } } return x;}
int braceless(int a,int b,int c){int x=0; if(a>0) if(b>0) if(c>0) x=1; return x;}
int chain(int a,int b,int c){int x=0; if(a>0) x=1; else if(b>0) x=2; else if(c>0) x=3; return x;}
int sw(int a){switch(a){case 1: return 1; case 2: return 2; default: return 0;}}
int swnd(int a){switch(a){case 1: return 1; case 2: return 2;} return 0;}
}
EOF
cat > "$M/i.php" <<'EOF'
<?php
function braced($a,$b,$c){$x=0; if($a){ if($b){ if($c){ $x=1; } } } return $x;}
function braceless($a,$b,$c){$x=0; if($a) if($b) if($c) $x=1; return $x;}
function chain($a,$b,$c){$x=0; if($a) $x=1; else if($b) $x=2; else if($c) $x=3; return $x;}
EOF
cat > "$M/j.dart" <<'EOF'
int braced(a,b,c){var x=0; if(a){ if(b){ if(c){ x=1; } } } return x;}
int braceless(a,b,c){var x=0; if(a) if(b) if(c) x=1; return x;}
int chain(a,b,c){var x=0; if(a) x=1; else if(b) x=2; else if(c) x=3; return x;}
EOF
cat > "$M/k.kt" <<'EOF'
fun braced(a: Boolean, b: Boolean, c: Boolean): Int { var x = 0; if (a) { if (b) { if (c) { x = 1 } } }; return x }
fun braceless(a: Boolean, b: Boolean, c: Boolean): Int { var x = 0; if (a) if (b) if (c) x = 1; return x }
EOF
cat > "$M/l.go" <<'EOF'
package p
func chain(a, b, c bool) int { x := 0; if a { x = 1 } else if b { x = 2 } else if c { x = 3 }; return x }
EOF
cat > "$M/m.swift" <<'EOF'
func chain(a: Bool, b: Bool, c: Bool) -> Int { var x = 0; if a { x = 1 } else if b { x = 2 } else if c { x = 3 }; return x }
EOF
cat > "$M/n.rs" <<'EOF'
fn chain(a: bool, b: bool, c: bool) -> i32 { let mut x = 0; if a { x = 1 } else if b { x = 2 } else if c { x = 3 }; x }
EOF
cat > "$M/o.sh" <<'EOF'
nested() {
    if [ "$1" = a ]
    then
        if [ "$2" = b ]; then echo x; fi
    fi
}
EOF
T="$WORK/metrics.tsv"
metrics "$M" > "$T"

echo "-- §1 braceless nesting"
langs=0
for f in a.c b.cpp c.m d.cu E.java f.js g.ts H.cs i.php j.dart k.kt; do
    bc="$( field "$T" "$f" braced 4 )";    bn="$( field "$T" "$f" braced 5 )"
    lc="$( field "$T" "$f" braceless 4 )"; ln="$( field "$T" "$f" braceless 5 )"
    if [ -z "$bc" ] || [ -z "$lc" ]; then
        no "§1 $f: braced/braceless not both indexed (braced ccx='$bc', braceless ccx='$lc')"
        continue
    fi
    langs=$(( langs + 1 ))
    if [ "$bc" = 6 ] && [ "$bn" = 3 ] && [ "$lc" = 6 ] && [ "$ln" = 3 ]; then
        ok "§1 $f: braceless if-if-if scores the braced form (ccx 6, nest 3)"
    else
        no "§1 $f: braced ccx=$bc nest=$bn, braceless ccx=$lc nest=$ln (want 6/3 both)"
    fi
done
[ "$langs" -ge 11 ] || no "§1 only $langs of 11 languages had both functions indexed"
# Bash: an if inside a then-body is a direct child of the outer if_statement (no block node between), so it was
# read as an else-if too. if +1, nested if +2 = ccx 3, nest 2.
oc="$( field "$T" o.sh nested 4 )"; on="$( field "$T" o.sh nested 5 )"
if [ "$oc" = 3 ] && [ "$on" = 2 ]; then
    ok "§1 o.sh: an if inside a Bash then-body nests (ccx 3, nest 2)"
else
    no "§1 o.sh: nested ccx='$oc' nest='$on' (want 3/2)"
fi

echo "-- §1 negative: an else-if chain stays flat"
flat=0
for f in a.c b.cpp c.m d.cu E.java f.js g.ts H.cs i.php j.dart l.go m.swift n.rs; do
    cc="$( field "$T" "$f" chain 4 )"; cn="$( field "$T" "$f" chain 5 )"
    if [ -z "$cc" ]; then
        no "§1 $f: chain not indexed"
        continue
    fi
    flat=$(( flat + 1 ))
    if [ "$cc" = 3 ] && [ "$cn" = 1 ]; then
        ok "§1 $f: if / else if / else if stays flat (ccx 3, nest 1)"
    else
        no "§1 $f: else-if chain ccx=$cc nest=$cn (want 3/1)"
    fi
done
[ "$flat" -ge 13 ] || no "§1 only $flat of 13 else-if chains were indexed"
# `if(a) if(b) x=1; else if(c) x=2;` — the else binds to the INNER if: if +1, nested if +2, its else-if +1 = 4, nest 2.
mixed=0
for f in a.c b.cpp c.m d.cu; do
    mc="$( field "$T" "$f" mixed 4 )"; mn="$( field "$T" "$f" mixed 5 )"
    [ -n "$mc" ] && mixed=$(( mixed + 1 ))
    if [ "$mc" = 4 ] && [ "$mn" = 2 ]; then
        ok "§1 $f: a braceless if whose else-if binds to it (ccx 4, nest 2)"
    else
        no "§1 $f: mixed ccx=$mc nest=$mn (want 4/2)"
    fi
done
[ "$mixed" -ge 4 ] || no "§1 only $mixed of 4 mixed shapes were indexed"

echo "-- §2 cyclomatic default:"
sws=0
for f in a.c b.cpp c.m d.cu H.cs; do
    sc="$( field "$T" "$f" sw 3 )"; se="$( field "$T" "$f" sw 6 )"; nc="$( field "$T" "$f" swnd 3 )"
    if [ -z "$sc" ] || [ -z "$nc" ]; then
        no "§2 $f: sw/swnd not indexed"
        continue
    fi
    sws=$(( sws + 1 ))
    if [ "$sc" = 3 ] && [ "$nc" = 3 ]; then
        ok "§2 $f: default: is no decision (cx 3 with and without it)"
    else
        no "§2 $f: two-case switch cx=$sc with default:, $nc without (want 3/3)"
    fi
    if [ "$se" -le "$sc" ]; then
        ok "§2 $f: ev=$se <= cx=$sc"
    else
        no "§2 $f: ev=$se > cx=$sc (essential complexity must stay within cyclomatic)"
    fi
done
[ "$sws" -ge 5 ] || no "§2 only $sws of 5 switch pairs were indexed"

# ── §3 placeholder origin ──────────────────────────────────────────────────────────────────────────────
echo "-- §3 placeholder origin"
P="$WORK/ph"; mkdir -p "$P/base" "$P/after"
cat > "$P/base/sync.py" <<'EOF'
def sync(items):
    done = []
    for it in items:
        done.append(it.upper())
    return done

sync(["a"])
EOF
cat > "$P/after/sync.py" <<'EOF'
def sync(items):
    done = []
    for it in items:
        # TODO: retry failed items
        done.append(it.upper())
    return done

def fresh(items):
    # TODO: write this
    return items

sync(["a"])
fresh(["b"])
EOF
mkrepo ph
qd ph
old="$( rows | grep 'kind="placeholder" sym="sync"' )"
new="$( rows | grep 'kind="placeholder" sym="fresh"' )"
if [ -n "$old" ] && ! printf '%s' "$old" | grep -q 'origin=' && printf '%s' "$old" | grep -q 'sev="minor"' && ! printf '%s' "$old" | grep -q 'gating='; then
    ok "§3 a TODO in an existing function: no origin, sev=\"minor\", not gating"
else
    no "§3 existing-symbol placeholder row wrong: '$old'"
fi
if [ -n "$new" ] && printf '%s' "$new" | grep -q 'origin="new-symbol"' && ! printf '%s' "$new" | grep -q 'gating='; then
    ok "§3 a TODO in a new function keeps origin=\"new-symbol\""
else
    no "§3 new-symbol placeholder row wrong: '$new'"
fi
if [ "$QD_RC" = 0 ] && printf '%s' "$QD_OUT" | grep -q 'gating="0"'; then
    ok "§3 placeholder rows never gate (rc 0, gating=0)"
else
    no "§3 rc=$QD_RC on a placeholder-only change"
fi
if printf '%s' "$QD_OUT" | grep -q "on one that existed at the baseline it is sev=\"minor\""; then
    ok "§3 the placeholder legend says why an existing-symbol row is minor"
else
    no "§3 the placeholder legend does not explain the existing-symbol row"
fi

# ── §4 one clone, one row ──────────────────────────────────────────────────────────────────────────────
echo "-- §4 reuse subsumes duplication"
R="$WORK/reuse"; mkdir -p "$R/base" "$R/after"
cat > "$R/base/stats.cpp" <<'EOF'
#include <vector>
int sumEven(const std::vector<int>& v)
{
    int total = 0;
    for (int x : v) {
        if (x % 2 == 0) total += x;
    }
    return total;
}
int a() { return sumEven({1}); }
int b() { return sumEven({2}) * 2; }
int c() { return 3 - sumEven({3}); }
int main() { return a() + b() + c(); }
EOF
cp "$R/base/stats.cpp" "$R/after/stats.cpp"
python3 -I - "$R/after/stats.cpp" <<'EOF'
import sys
p = sys.argv[1]
s = open(p).read()
s = s.replace("int a()", "int sumOdd(const std::vector<int>& v)\n{\n    int total = 0;\n    for (int x : v) {\n        if (x % 2 == 1) total += x;\n    }\n    return total;\n}\nint a()", 1)
s = s.replace("c(); }", "c() + sumOdd({4}); }")
open(p, "w").write(s)
EOF
mkrepo reuse
qd reuse
reuseRow="$( rows | grep 'kind="new-clone-of-reused-helper"' )"
dupRow="$( rows | grep 'kind="duplication"' )"
if [ -n "$reuseRow" ] && printf '%s' "$reuseRow" | grep -q 'tokens="[0-9]' && printf '%s' "$reuseRow" | grep -q 'gating="1"'; then
    ok "§4 the reuse row is kept, gating, with the group's tokens="
else
    no "§4 reuse row wrong: '$reuseRow'"
fi
if [ "$QD_OK" = 1 ] && [ -z "$dupRow" ]; then
    ok "§4 no duplication row for the group the reuse row names"
else
    no "§4 duplication co-fired: '$dupRow'"
fi
if printf '%s' "$QD_OUT" | grep -q 'regressions="1"'; then
    ok "§4 one clone counts one regression"
else
    no "§4 header: $( printf '%s' "$QD_OUT" | grep -o '<quality-delta [^>]*>' | grep -o 'regressions="[0-9]*"' )"
fi
D="$WORK/dup"; mkdir -p "$D/base" "$D/after"
printf 'int main() { return 0; }\n' > "$D/base/stats.cpp"
cat > "$D/after/stats.cpp" <<'EOF'
#include <vector>
int sumEven(const std::vector<int>& v)
{
    int total = 0;
    for (int x : v) {
        if (x % 2 == 0) total += x;
    }
    return total;
}
int sumOdd(const std::vector<int>& v)
{
    int total = 0;
    for (int x : v) {
        if (x % 2 == 1) total += x;
    }
    return total;
}
int main() { return sumEven({1}) + sumOdd({4}); }
EOF
mkrepo dup
qd dup
dupn="$( rows | grep -c 'kind="duplication"' )"
if [ "$dupn" = 1 ] && ! rows | grep -q 'kind="new-clone-of-reused-helper"'; then
    ok "§4 negative: a clone with no reused helper keeps its duplication row (saw $dupn)"
else
    no "§4 negative: duplication rows=$dupn: $( rows )"
fi

# ── §5 one line, one row ───────────────────────────────────────────────────────────────────────────────
echo "-- §5 zero-evidence outranks borrowed-verdict on one line"
Z="$WORK/ze"; mkdir -p "$Z/base/test" "$Z/after/test"
HDR="$( cat <<'EOF'
#!/usr/bin/env bash
BIN="${1:?}"
fail=0
ok(){ printf "  PASS  %s\n" "$*"; }
no(){ printf "  FAIL  %s\n" "$*"; fail=1; }
EOF
)"
printf '%s\n' "$HDR" > "$Z/base/test/detcheck.sh"
printf '%s\n' "$HDR" > "$Z/base/test/runcheck.sh"
{ printf '%s\n' "$HDR"
  printf '%s\n' '"$BIN" --list >"$TMPDIR/a.txt" 2>/dev/null || no "run a failed"'
  printf '%s\n' '"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null || no "run b failed"'
  printf '%s\n' 'cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "differs"'; } > "$Z/after/test/detcheck.sh"
{ printf '%s\n' "$HDR"
  printf '%s\n' '"$BIN" --version >/dev/null 2>&1 && ok "version runs" || no "version fails"'; } > "$Z/after/test/runcheck.sh"
mkrepo ze
qd ze
zeRow="$( rows | grep 'defect="zero-evidence"' | grep 'p="test/detcheck.sh:' )"
bvDet="$( rows | grep 'defect="borrowed-verdict"' | grep 'p="test/detcheck.sh:' )"
bvRun="$( rows | grep 'defect="borrowed-verdict"' | grep 'p="test/runcheck.sh:' )"
if [ -n "$zeRow" ]; then
    ok "§5 the cmp line keeps its zero-evidence row"
else
    no "§5 no zero-evidence row on the cmp line: $( rows )"
fi
if [ "$QD_OK" = 1 ] && [ -z "$bvDet" ]; then
    ok "§5 the same line carries no borrowed-verdict row"
else
    no "§5 borrowed-verdict co-fired on the zero-evidence line: '$bvDet'"
fi
if [ -n "$bvRun" ]; then
    ok "§5 negative: a borrowed-verdict line no other facet names keeps its row"
else
    no "§5 negative: the plain borrowed-verdict line lost its row: $( rows )"
fi

# ── §6 wording ─────────────────────────────────────────────────────────────────────────────────────────
echo "-- §6 wording"
U="$WORK/ua"; mkdir -p "$U/base" "$U/after"
printf 'def price(plan):\n    if plan == "free":\n        return 0\n    else:\n        raise ValueError(plan)\n\nprice("pro")\n' > "$U/base/plan.py"
printf 'def price(plan):\n    if plan == "free":\n        return 0\n    elif plan == "pro":\n        return 20\n\nprice("pro")\n' > "$U/after/plan.py"
mkrepo ua
qd ua
if rows | grep -q 'defect="unhandled-arm"' && printf '%s' "$QD_OUT" | grep -q 'a chain of range tests (score >= 90 ... elif score >= 80: only equality against a closed set is read)'; then
    ok "§6 the unhandled-arm legend discloses that range chains are not checked"
else
    no "§6 unhandled-arm legend lacks the range disclosure (row: $( rows | grep -c unhandled-arm ))"
fi
if grep -qi "the complexity kind's ccx is SonarSource-style cognitive complexity" "$ROOT/docs/COMMANDS.md" \
   && grep -q "cyclomatic cx is not a quality-delta kind" "$ROOT/docs/COMMANDS.md"; then
    ok "§6 docs/COMMANDS.md names ccx as cognitive complexity and cx as outside quality-delta"
else
    no "§6 docs/COMMANDS.md lacks the ccx / cx statement"
fi

[ "$fail" = 0 ] && echo "qdmetricfixcheck: OK" || echo "qdmetricfixcheck: FAIL"
exit "$fail"
