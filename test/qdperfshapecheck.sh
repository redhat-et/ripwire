#!/usr/bin/env bash
# qdperfshapecheck.sh — --quality-delta's perf-shape kind (the fifteenth): a HINT row for a shape the change added inside a
# symbol it wrote. One rule today, deprecated-call. (src/perfshape.h, quality.h perfShapeCountsBySym, qdkind_perfshape.h)
#
#   test/qdperfshapecheck.sh
#   RIPWIRE_BIN=asan/ripwire test/qdperfshapecheck.sh
#
# THE CONTRACT THIS GATE PINS.
#   (K) the binary names perf-shape among its kinds (an unknown --quality-kinds value is refused naming every kind).
#   (A) a body that gains a call to an in-repo definition marked deprecated makes ONE row: kind="perf-shape"
#       rule="deprecated-call", was="0" now="1", why= naming the callee — in each of eight languages, by that language's
#       own marker: C++ [[deprecated]], Python @deprecated and a body-level DeprecationWarning warn, Java @Deprecated,
#       TypeScript JSDoc @deprecated, Rust #[deprecated], Go `// Deprecated:`, C# [Obsolete], Swift @available(*, deprecated).
#   (H) the row is a hint: sev="minor" in a symbol that existed, origin="new-symbol" in a new one; gating="0" and exit 0.
#   (N) no row for: a caller the change did not touch whose CALLEE the change marked (N1); a name with one marked and one
#       unmarked definition (N2); a rewritten body whose deprecated calls did not grow (N3); a Python function that warns
#       DeprecationWarning only under an `if` (N4); a deprecated function calling a deprecated helper (N5); a definition
#       directly under a one-line marked prototype, which is that prototype's marker and not its own (N6); a function whose
#       docstring shows the warn, or whose default-argument string spells a marker (N7); a function one of whose PARAMETERS
#       carries the marker inside the signature (N8: 148 of 414 whole-tree hits on angular before the signature read was
#       narrowed to the text before the name and after the parameter list); a method call on a VALUE that shares a deprecated
#       free function's name, and a Python function that warns only after doing work (N9: on cpython, 22 and 2 of 50 sampled); a
#       table entry called by a literal key, `t["oldTs"]( x )`, that shares a deprecated free function's name (N10, #375).
#   (M) a deprecated free function called through an imported module (`a.old_py( x )` after `import a`, `a["oldTs"]( x )` in TypeScript) IS a row.
#   (L) an answer with a perf-shape row defines rule= in its own legend, full and compact.
#   (R) --quality-delta=A..B over the same two commits reports the same perf-shape rows as the working-tree form.
#   (S) --quality-kinds=perf-shape alone reports them too.
# Every negative arm is read against a positive one in the SAME answer, so an empty answer cannot pass it.
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # the throwaway fixture repos must not answer from an inherited GIT_DIR / agent home
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )" || { echo "mktemp failed"; exit 2; }
[ -n "$TMP" ] && [ -d "$TMP" ] || { echo "mktemp gave no directory"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }

# ── (K) the kind exists ────────────────────────────────────────────────────────────────────────
mkdir -p "$TMP/empty"
( cd "$TMP/empty" && TMPDIR="$TMP/" "$BIN" . --quality-delta=A..B --quality-kinds=__no_such_kind__ --no-cache > "$TMP/ko" 2> "$TMP/ke" < /dev/null ); rc=$?
if [ "$rc" = 1 ] && grep -q 'perf-shape' "$TMP/ke"; then ok "(K) the binary names perf-shape among its kinds"
else no "(K) perf-shape is not a kind of this binary: rc=$rc stderr: $( head -c 300 "$TMP/ke" )"; fi

# ── the fixture: one repo, two commits ───────────────────────────────────────────────────────────────
F="$TMP/repo"; mkdir -p "$F"; cd "$F" || exit 2
git init -q . && git config user.email t@example.invalid && git config user.name t || { echo "git init failed"; exit 2; }

cat > a.cpp <<'EOF'
[[deprecated( "use newCpp" )]] int oldCpp( int x )
{
    return x + 1;
}
int newCpp( int x )
{
    return x + 2;
}
int useCpp( int x )
{
    return newCpp( x );
}
int lateMarkedCpp( int x )
{
    return x * 3;
}
int untouchedCpp( int x )
{
    return lateMarkedCpp( x );
}
[[deprecated]] int twinCpp( int x )
{
    return x;
}
int steadyCpp( int x )
{
    return oldCpp( x ) + 1;
}
[[deprecated]] int oldWrapperCpp( int x )
{
    return x;
}
[[deprecated]] int protoCpp( int x );
int healthyCpp( int x )
{
    return x - 1;
}
int useHealthyCpp( int x )
{
    return x;
}
EOF
cat > b.cpp <<'EOF'
int twinCpp( long x )
{
    return int( x );
}
int useTwinCpp( int x )
{
    return x;
}
EOF
cat > a.py <<'EOF'
import warnings
from typing_extensions import deprecated


@deprecated("use new_py")
def old_py(x):
    return x + 1


def old_warn_py(x):
    warnings.warn("old_warn_py is going away",
                  DeprecationWarning, stacklevel=2)
    return x + 1


def arg_warn_py(x, legacy=None):
    if legacy is not None:
        warnings.warn("legacy= is going away", DeprecationWarning)
    return x + 1


def new_py(x):
    return x + 2


def use_py(x):
    return new_py(x)


def use_warn_py(x):
    return new_py(x)


def use_arg_py(x):
    return new_py(x)


def doc_warn_py(x):
    """Old usage, kept for the reader:

    warnings.warn("doc_warn_py", DeprecationWarning)
    """
    return x + 3


def str_arg_py(x, msg="@deprecated"):
    return x + 4


def use_text_py(x):
    return new_py(x)


@deprecated("use int.to_bytes")
def to_bytes(x):
    return bytes(x)


def late_warn_py(x):
    try:
        return int(x)
    except TypeError:
        pass
    warnings.warn("pass an int", DeprecationWarning)
    return 0


def use_recv_py(n):
    return new_py(n)
EOF
cat > m.py <<'EOF'
import a


def use_mod_py(x):
    return x
EOF
cat > A.java <<'EOF'
public class A {
    /** @deprecated use newJava */
    @Deprecated
    static int oldJava(int x) {
        return x + 1;
    }
    static int newJava(int x) {
        return x + 2;
    }
    static int useJava(int x) {
        return newJava(x);
    }
}
EOF
cat > a.ts <<'EOF'
/**
 * Adds one.
 * @deprecated use newTs
 */
export function oldTs(x: number): number {
    return x + 1;
}
export function newTs(x: number): number {
    return x + 2;
}
export function useTs(x: number): number {
    return newTs(x);
}
export function paramTs(info: {
    /** @deprecated this option is no longer read */
    legacy?: string;
    value: number;
}): number {
    return info.value;
}
export function useParamTs(x: number): number {
    return x;
}
export function useKeyTs(t: { [k: string]: (x: number) => number }, x: number): number {
    return x;
}
EOF
cat > m.ts <<'EOF'
import * as a from "./a";
export function useModKeyTs(x: number): number {
    return x;
}
EOF
cat > a.rs <<'EOF'
#[deprecated(since = "1.2.0", note = "use new_rs")]
pub fn old_rs(x: i32) -> i32 {
    x + 1
}
pub fn new_rs(x: i32) -> i32 {
    x + 2
}
pub fn use_rs(x: i32) -> i32 {
    new_rs(x)
}
EOF
cat > a.go <<'EOF'
package a

// OldGo adds one.
//
// Deprecated: use NewGo.
func OldGo(x int) int {
	return x + 1
}

// NewGo adds two.
func NewGo(x int) int {
	return x + 2
}

// UseGo calls one of them.
func UseGo(x int) int {
	return NewGo(x)
}
EOF
cat > A.cs <<'EOF'
using System;
public static class ACs
{
    [Obsolete("use NewCs")]
    public static int OldCs(int x)
    {
        return x + 1;
    }
    public static int NewCs(int x)
    {
        return x + 2;
    }
    public static int UseCs(int x)
    {
        return NewCs(x);
    }
}
EOF
cat > a.swift <<'EOF'
@available(*, deprecated, message: "use newSwift")
func oldSwift(_ x: Int) -> Int {
    return x + 1
}
func newSwift(_ x: Int) -> Int {
    return x + 2
}
func useSwift(_ x: Int) -> Int {
    return newSwift(x)
}
EOF
git add -A && git commit -q -m base || { echo "base commit failed"; exit 2; }
BASE="$( git rev-parse HEAD )"

# the change
python3 - <<'PY' || { echo "fixture edit failed"; exit 2; }
import re
def sub( path, old, new ):
    t = open( path ).read(); assert t.count( old ) == 1, ( path, old ); open( path, 'w' ).write( t.replace( old, new ) )
# (A) each language's caller gains the deprecated call
sub( 'a.cpp', 'int useCpp( int x )\n{\n    return newCpp( x );', 'int useCpp( int x )\n{\n    return newCpp( x ) + oldCpp( x );' )
sub( 'a.py', 'def use_py(x):\n    return new_py(x)', 'def use_py(x):\n    return new_py(x) + old_py(x)' )
sub( 'a.py', 'def use_warn_py(x):\n    return new_py(x)', 'def use_warn_py(x):\n    return new_py(x) + old_warn_py(x)' )
sub( 'A.java', 'return newJava(x);', 'return newJava(x) + oldJava(x);' )
sub( 'a.ts', 'return newTs(x);', 'return newTs(x) + oldTs(x);' )
sub( 'a.rs', '    new_rs(x)\n', '    new_rs(x) + old_rs(x)\n' )
sub( 'a.go', 'return NewGo(x)\n}', 'return NewGo(x) + OldGo(x)\n}' )
sub( 'A.cs', 'return NewCs(x);', 'return NewCs(x) + OldCs(x);' )
# two statements: Swift extraction keeps no call reference for the right operand of `+` (a recall gap of ingest's, not this kind's)
sub( 'a.swift', 'return newSwift(x)\n}', 'let y = oldSwift(x)\n    return newSwift(x) + y\n}' )
# (H) a NEW symbol that calls a deprecated one
open( 'a.cpp', 'a' ).write( 'int brandNewCpp( int x )\n{\n    return oldCpp( x ) * 2;\n}\n' )
# (N1) the change marks a callee; its caller untouchedCpp is not edited
sub( 'a.cpp', 'int lateMarkedCpp( int x )', '[[deprecated]] int lateMarkedCpp( int x )' )
# (N2) a call to a name with one marked and one unmarked definition
sub( 'b.cpp', 'int useTwinCpp( int x )\n{\n    return x;', 'int useTwinCpp( int x )\n{\n    return twinCpp( x );' )
# (N3) a rewritten body whose deprecated calls did not grow
sub( 'a.cpp', 'return oldCpp( x ) + 1;', 'return oldCpp( x ) + 7;' )
# (N4) a call to a function that warns only under an if
sub( 'a.py', 'def use_arg_py(x):\n    return new_py(x)', 'def use_arg_py(x):\n    return new_py(x) + arg_warn_py(x)' )
# (N6) a call to a definition that sits directly under a one-line marked prototype
sub( 'a.cpp', 'int useHealthyCpp( int x )\n{\n    return x;', 'int useHealthyCpp( int x )\n{\n    return healthyCpp( x );' )
# (N7) calls to a function whose DOCSTRING shows the warn, and to one whose default-argument STRING holds a marker
sub( 'a.py', 'def use_text_py(x):\n    return new_py(x)', 'def use_text_py(x):\n    return doc_warn_py(x) + str_arg_py(x)' )
# (N8) a call to a function whose PARAMETER carries the marker
sub( 'a.ts', 'export function useParamTs(x: number): number {\n    return x;', 'export function useParamTs(x: number): number {\n    return paramTs({value: x});' )
# (N9) a METHOD call on a value that shares a deprecated free function's name, and a call to a function that warns late
sub( 'a.py', 'def use_recv_py(n):\n    return new_py(n)', 'def use_recv_py(n):\n    return n.to_bytes(4, "big") + bytes(late_warn_py(n))' )
# (N10) the same with the name as a literal key: the table's own function, not the deprecated one of that name (#375)
sub( 'a.ts', 'x: number): number {\n    return x;\n}\n', 'x: number): number {\n    return t["oldTs"](x);\n}\n' )
# (M) a deprecated free function called through an imported module, by a dotted name and by a literal key
sub( 'm.ts', 'return x;', 'return a["oldTs"](x);' )
sub( 'm.py', 'def use_mod_py(x):\n    return x', 'def use_mod_py(x):\n    return a.old_py(x)' )
# (N5) a deprecated function gains a call to a deprecated helper
sub( 'a.cpp', '[[deprecated]] int oldWrapperCpp( int x )\n{\n    return x;', '[[deprecated]] int oldWrapperCpp( int x )\n{\n    return oldCpp( x );' )
PY

run(){ ( cd "$F" && TMPDIR="$TMP/" "$BIN" . "$@" --no-cache < /dev/null ); }
run --quality-delta > "$TMP/wt.xml" 2> "$TMP/wt.err"; wtrc=$?
run --quality-delta --legend=compact > "$TMP/wtc.xml" 2> "$TMP/wtc.err"

# rows: "sym-tail|rule|was|now|sev|origin|why"
rows(){ python3 - "$1" <<'PY'
import re, sys
t = open( sys.argv[1], encoding = 'utf-8', errors = 'replace' ).read()
for m in re.finditer( r'<r\b[^>]*\bkind="perf-shape"[^>]*>', t ):
    a = dict( re.findall( r'([\w-]+)="([^"]*)"', m.group( 0 ) ) )
    sym = re.split( r'[:.#/ ]+', a.get( 'sym', '' ) )[-1]
    print( '|'.join( [ sym, a.get( 'rule', '' ), a.get( 'was', '' ), a.get( 'now', '' ), a.get( 'sev', '' ), a.get( 'origin', '' ), a.get( 'why', '' ) ] ) )
PY
}
rows "$TMP/wt.xml" | sort > "$TMP/wt.rows"

# ── (A) one row per language ───────────────────────────────────────────────────────────────────
for pair in use_mod_py:old_py useModKeyTs:oldTs useCpp:oldCpp use_py:old_py use_warn_py:old_warn_py useJava:oldJava useTs:oldTs use_rs:old_rs UseGo:OldGo UseCs:OldCs useSwift:oldSwift; do
    sym="${pair%%:*}"; callee="${pair##*:}"
    line="$( grep "^${sym}|" "$TMP/wt.rows" )"
    if [ "$line" = "${sym}|deprecated-call|0|1|minor||${callee}" ]; then ok "(A) ${sym} gained a call to deprecated ${callee}: one hint row naming it"
    else no "(A) ${sym} -> ${callee}: want '${sym}|deprecated-call|0|1|minor||${callee}', got '${line}'"; fi
done

# ── (H) a hint, never a gate ───────────────────────────────────────────────────────────────────
line="$( grep '^brandNewCpp|' "$TMP/wt.rows" )"
if [ "$line" = "brandNewCpp|deprecated-call|0|1||new-symbol|oldCpp" ]; then ok "(H) a new symbol's row carries origin=new-symbol"
else no "(H) brandNewCpp: want 'brandNewCpp|deprecated-call|0|1||new-symbol|oldCpp', got '${line}'"; fi
hdr="$( grep -o '<quality-delta[^>]*>' "$TMP/wt.xml" | head -1 )"
if [ "$wtrc" = 0 ] && printf '%s' "$hdr" | grep -q 'gating="0"'; then ok "(H) exit 0 and gating=\"0\": no perf-shape row gates"
else no "(H) perf-shape rows must not gate: exit $wtrc, header: $( printf '%s' "$hdr" | head -c 400 ) stderr: $( head -c 200 "$TMP/wt.err" )"; fi

# ── (N) the negatives, each beside the positive rows above ─────────────────────────────────────────────────
npos=$( wc -l < "$TMP/wt.rows" | tr -d ' ' )
for neg in "N1:untouchedCpp:an untouched caller whose callee the change marked" "N2:useTwinCpp:a name with a marked and an unmarked definition" \
           "N3:steadyCpp:a rewritten body whose deprecated calls did not grow" "N4:use_arg_py:a Python warn under an if" \
           "N5:oldWrapperCpp:a deprecated function calling a deprecated helper" \
           "N6:useHealthyCpp:a definition directly under a one-line marked prototype" \
           "N7:use_text_py:a marker spelled only inside a docstring or a default-argument string" \
           "N8:useParamTs:a marker on a parameter inside the signature, not on the function" \
           "N9:use_recv_py:a method call on a value sharing a deprecated free function's name, and a function that warns after doing work" \
           "N10:useKeyTs:a table entry called by a literal key that shares a deprecated free function's name"; do
    tag="${neg%%:*}"; rest="${neg#*:}"; sym="${rest%%:*}"; what="${rest#*:}"
    if [ "$npos" -ge 12 ] && ! grep -q "^${sym}|" "$TMP/wt.rows"; then ok "(${tag}) no row for ${what} (${sym}), beside ${npos} positive rows"
    else no "(${tag}) ${what}: ${sym} must make no row, and the answer must hold the 12 positive ones (it holds ${npos}): $( grep "^${sym}|" "$TMP/wt.rows" )"; fi
done
if [ "$npos" = 12 ]; then ok "(N) exactly the 12 expected perf-shape rows"; else no "(N) want exactly 12 perf-shape rows, got ${npos}: $( tr '\n' ' ' < "$TMP/wt.rows" )"; fi

# ── (L) the legend defines rule= ─────────────────────────────────────────────────────────────────
for leg in wt:full wtc:compact; do
    f="${leg%%:*}"; name="${leg##*:}"
    lead="$( python3 - "$TMP/$f.xml" <<'PY'
import re, sys
t = open( sys.argv[1], encoding = 'utf-8', errors = 'replace' ).read()
first = re.search( r'<quality-delta\b', t )   # the root element: everything ahead of it is the legend
print( t[: first.start() ] if first else '' )
PY
)"
    if printf '%s' "$lead" | grep -q 'rule=' && printf '%s' "$lead" | grep -q 'deprecated-call'; then ok "(L) the ${name} legend defines rule= and deprecated-call ahead of the rows"
    else no "(L) the ${name} legend does not define rule= / deprecated-call ahead of the first row"; fi
done

# ── (R) the ref-range form, (S) the selector ───────────────────────────────────────────────────────
( cd "$F" && git add -A && git commit -q -m change ) || { echo "change commit failed"; exit 2; }
run "--quality-delta=${BASE}..HEAD" > "$TMP/rg.xml" 2> "$TMP/rg.err"
rows "$TMP/rg.xml" | sort > "$TMP/rg.rows"
if [ -s "$TMP/rg.rows" ] && cmp -s "$TMP/wt.rows" "$TMP/rg.rows"; then ok "(R) --quality-delta=A..B reports the same ${npos} perf-shape rows"
else no "(R) the ref-range rows differ from the working-tree rows: $( diff "$TMP/wt.rows" "$TMP/rg.rows" | head -8 | tr '\n' ' ' ) stderr: $( head -c 200 "$TMP/rg.err" )"; fi
run "--quality-delta=${BASE}..HEAD" --quality-kinds=perf-shape > "$TMP/sel.xml" 2> "$TMP/sel.err"
rows "$TMP/sel.xml" | sort > "$TMP/sel.rows"
if [ -s "$TMP/sel.rows" ] && cmp -s "$TMP/wt.rows" "$TMP/sel.rows"; then ok "(S) --quality-kinds=perf-shape alone reports the same rows"
else no "(S) the selected-kind rows differ: $( diff "$TMP/wt.rows" "$TMP/sel.rows" | head -8 | tr '\n' ' ' ) stderr: $( head -c 200 "$TMP/sel.err" )"; fi

if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "SOME FAILED"; fi
exit "$fail"
