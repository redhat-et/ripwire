#!/usr/bin/env bash
# apisurfacelangcheck.sh — the api-surface kind of --quality-delta reads each language's own PUBLIC surface (publicapi.h).
#
# Before this gate the kind read C/C++ headers only (.h .hpp .hh .hxx): a Python, TypeScript, Rust, Go, Java, Kotlin, C#, Swift,
# Ruby, PHP, Lua, Elixir, Dart, GDScript or Clojure change to an exported signature made no row, and nothing said so. Each arm
# below is one language in its own repo:
#   positive  a PUBLIC def that existed at the base grows two parameters  -> one api-surface contract-change row
#             a def that was not public becomes public (where the language can spell that on one key) -> a flip row
#             a NEW public def                                             -> api-new-surface= counts it, no row
#   negative  the same edits on a def the language keeps private (`_x`, `pub(crate)`, no `export`, `internal`, `private`,
#             `fileprivate`, `local`, `defp`, `defn-`, Ruby private sections, Go lower-case, an `internal/` directory (Go, Java), `package main`, Rust src/bin/ and main.rs, a member of a
#             private type, a nested def, a test file) -> nothing
#   gating    a major row gates where the language's row says rowsGate (C family, TS/JS, C#); elsewhere it is sev="minor"
# Premise check: every positive arm counts the rows it saw and FAILs on zero, so a fixture that stops indexing cannot pass blind.
# A language whose surface the kind does not read is named on the root (api-unread=); a tree without one carries no attribute.
# Usage:  RIPWIRE_BIN=build/ripwire bash test/apisurfacelangcheck.sh   (positional binary also accepted)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" apisurfacelangcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  apisurfacelangcheck (git not available)"; exit 0; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "apisurfacelangcheck: BIN=$BIN"

# rows OUT: every api-surface row of a delta document, one per line
apirows(){ printf '%s' "$1" | tr '>' '\n' | grep '<r kind="api-surface"'; }
newsurface(){ printf '%s' "$1" | grep -oE 'api-new-surface="[0-9]+"' | head -1 | grep -oE '[0-9]+'; }

# repo NAME: a fresh repo under $WORK; the caller writes the base files, then `base NAME`, then the head files, then `delta NAME`
repo(){ mkdir -p "$WORK/$1"; ( cd "$WORK/$1" && git init -q && git config user.email t@t && git config user.name t && git config commit.gpgsign false ); }
base(){ ( cd "$WORK/$1" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 ); }
delta(){ ( cd "$WORK/$1" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null ); }

# check LANG OUT "pos1 pos2 ..." "neg1 neg2 ..." NEWCOUNT GATES — a positive name must own a row (sym= ends with it), a negative none.
# GATES 1: every positive row (each a major change: a flip or +2 parameters) carries gating="1"; 0: each is sev="minor" and none gates.
check(){
    local lang="$1" out="$2" pos="$3" neg="$4" want_new="$5" gates="$6" seen=0 n r
    for n in $pos; do
        r="$( apirows "$out" | grep -E "sym=\"([^\"]*[:.])?$n\"" )"
        if [ -n "$r" ]; then seen=$(( seen + 1 )); ok "$lang: public $n has an api-surface row"
        else no "$lang: public $n has NO api-surface row"; apirows "$out" | sed 's/^/        /'; fi
        if [ -z "$r" ]; then :
        elif [ "$gates" = 1 ] && printf '%s' "$r" | grep -q 'gating="1"'; then ok "$lang: $n's row gates"
        elif [ "$gates" = 0 ] && printf '%s' "$r" | grep -q 'sev="minor"' && ! printf '%s' "$r" | grep -q 'gating='; then ok "$lang: $n's row is sev=\"minor\", report-only"
        else no "$lang: $n's row gating is not what the language's row says (GATES=$gates): $r"; fi
    done
    # a crashed or silent binary prints no row: the absence arms below would pass blind, so they are not judged at all
    [ "$seen" -gt 0 ] || { no "$lang: premise — the positive arm saw zero rows; its negative, count and api-unread arms are not judged"; return 0; }
    for n in $neg; do
        r="$( apirows "$out" | grep -E "sym=\"([^\"]*[:.])?$n\"" )"
        if [ -z "$r" ]; then ok "$lang: non-public $n has no row"; else no "$lang: non-public $n has a row: $r"; fi
    done
    if [ "$( newsurface "$out" )" = "$want_new" ]; then ok "$lang: api-new-surface=\"$want_new\" (the new public def, not the new private one)"
    else no "$lang: api-new-surface is \"$( newsurface "$out" )\", expected \"$want_new\""; fi
    if printf '%s' "$out" | grep -q 'api-unread='; then no "$lang: a covered language is named in api-unread="
    else ok "$lang: no api-unread= on a covered tree"; fi
}

# ── Python: a leading underscore is private (a dunder is protocol, public); a module with __all__ lists its API ──
repo py; P="$WORK/py"; mkdir -p "$P/pkg"
cat > "$P/pkg/mod.py" <<'EOF'
__all__ = ["listed", "Klass", "fresh"]
def listed(a, b): return a
def flip(a, b): return a
def _hidden(a, b): return a
def unlisted(a, b): return a
class Klass:
    def __init__(self, a): self.a = a
    def meth(self, a): return a
    def _priv(self, a): return a
EOF
cat > "$P/pkg/plain.py" <<'EOF'
def open_fn(a, b): return a
def _closed(a, b): return a
def outer(a):
    def inner(x, y): return x
    return inner(a, a)
class _Hidden:
    def meth2(self, a): return a
EOF
mkdir -p "$P/tests"; printf 'def helper_t(a, b): return a\n' > "$P/tests/test_mod.py"   # a test file is no package's API
base py
cat > "$P/pkg/mod.py" <<'EOF'
__all__ = ["listed", "Klass", "fresh", "flip"]
def listed(a, b, c, d): return a
def flip(a, b): return a
def _hidden(a, b, c, d): return a
def unlisted(a, b, c, d): return a
def fresh(a): return a
def _fresh_private(a): return a
class Klass:
    def __init__(self, a, b, c): self.a = a
    def meth(self, a, b, c): return a
    def _priv(self, a, b, c): return a
EOF
cat > "$P/pkg/plain.py" <<'EOF'
def open_fn(a, b, c, d): return a
def _closed(a, b, c, d): return a
def outer(a):
    def inner(x, y, z, w): return x
    return inner(a, a, a, a)
class _Hidden:
    def meth2(self, a, b, c): return a
EOF
printf 'def helper_t(a, b, c, d): return a\n' > "$P/tests/test_mod.py"
check python "$( delta py )" "listed flip __init__ meth open_fn" "_hidden unlisted _priv _closed inner meth2 helper_t" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero
# the full legend says why a Python row is sev="minor" (present only when such a row is)
LF="$( cd "$P" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"   # status: a crash prints no clause, which FAILs below
if printf '%s' "$LF" | grep -q 'is sev="minor" whatever its size'; then ok "legend: the report-only clause rides with a minor-by-language row"
else no "legend: the report-only clause is missing"; fi
# the same decision's other reader: the --for unused table's public rows (Verdict::declared)
U="$( cd "$P" && "$BIN" . --no-cache --for="which public functions in pkg/plain.py are unused" 2>/dev/null )"   # status: a crash prints no table, and the open_fn arm FAILs
if printf '%s' "$U" | grep -q '<u n="open_fn"'; then ok "unused table: open_fn is a public row"; else no "unused table: open_fn missing: $U"; fi
# the absence arms are judged only when the table printed its positive row (a crash prints no table, and would pass them blind)
printf '%s' "$U" | grep -q '<u n="open_fn"' && for n in meth2 _closed inner; do
    if printf '%s' "$U" | grep -q "<u n=\"$n\""; then no "unused table: non-public $n is a public row"; else ok "unused table: non-public $n is no public row"; fi
done

# ── TypeScript / JavaScript: `export`, an export list, a .d.ts declaration; members of an exported class unless private/# ──
repo ts; T="$WORK/ts"; mkdir -p "$T/src"
cat > "$T/src/m.ts" <<'EOF'
export function exp(a: number, b: number): number { return a; }
function loc(a: number, b: number): number { return a; }
function flip(a: number, b: number): number { return a; }
function listed(a: number, b: number): number { return a; }
export { listed };
export class Box {
  pub(a: number) { return a; }
  protected prot(a: number) { return a; }
  private priv(a: number) { return a; }
  #hash(a: number) { return a; }
}
class Inner { m(a: number) { return a; } }
EOF
cat > "$T/src/j.js" <<'EOF'
export function jsExp(a, b) { return a; }
function jsLoc(a, b) { return a; }
EOF
printf 'exports.cjsExp = function (a, b) { return a; };\n' > "$T/src/c.js"   # CommonJS: exports.NAME is an export
printf 'declare function dts(a: number): number;\n' > "$T/src/g.d.ts"   # a declaration file is all surface
base ts
cat > "$T/src/m.ts" <<'EOF'
export function exp(a: number, b: number, c: number, d: number): number { return a; }
function loc(a: number, b: number, c: number, d: number): number { return a; }
export function flip(a: number, b: number): number { return a; }
function listed(a: number, b: number, c: number, d: number): number { return a; }
export { listed };
export function fresh(a: number): number { return a; }
function freshLocal(a: number): number { return a; }
export class Box {
  pub(a: number, b: number, c: number) { return a; }
  protected prot(a: number, b: number, c: number) { return a; }
  private priv(a: number, b: number, c: number) { return a; }
  #hash(a: number, b: number, c: number) { return a; }
}
class Inner { m(a: number, b: number, c: number) { return a; } }
EOF
cat > "$T/src/j.js" <<'EOF'
export function jsExp(a, b, c, d) { return a; }
function jsLoc(a, b, c, d) { return a; }
EOF
printf 'exports.cjsExp = function (a, b, c, d) { return a; };\n' > "$T/src/c.js"
printf 'declare function dts(a: number, b: number, c: number): number;\n' > "$T/src/g.d.ts"
check typescript "$( delta ts )" "exp flip listed pub prot jsExp dts cjsExp" "loc priv #hash m jsLoc" 1 1   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Rust: `pub` in a crate with a library target; pub(crate)/pub(super) and a binary-only crate are not API ──
repo rs; R="$WORK/rs"; mkdir -p "$R/lib/src" "$R/app/src"
printf '[package]\nname = "lib"\nversion = "0.1.0"\n' > "$R/lib/Cargo.toml"
printf '[package]\nname = "app"\nversion = "0.1.0"\n' > "$R/app/Cargo.toml"
cat > "$R/lib/src/lib.rs" <<'EOF'
pub fn pub_free(a: i32, b: i32) -> i32 { a + b }
pub(crate) fn crate_free(a: i32, b: i32) -> i32 { a + b }
fn priv_free(a: i32, b: i32) -> i32 { a + b }
fn flip(a: i32, b: i32) -> i32 { a + b }
pub struct Pt { x: i32 }
impl Pt {
    pub fn pub_m(&self, a: i32) -> i32 { a }
    fn priv_m(&self, a: i32) -> i32 { a }
}
EOF
cat > "$R/app/src/main.rs" <<'EOF'
pub fn bin_pub(a: i32, b: i32) -> i32 { a + b }
fn main() { bin_pub(1, 2); }
EOF
# a module of a binary-only crate (no src/lib.rs, no [lib]): `pub` reaches only that program, never a consumer
printf 'pub fn app_pub(a: i32, b: i32) -> i32 { a + b }\n' > "$R/app/src/util.rs"
mkdir -p "$R/lib/src/bin"   # a library crate's own binary targets: src/bin/*.rs and src/main.rs are programs, not its API
printf 'pub fn tool_pub(a: i32, b: i32) -> i32 { a + b }\nfn main() { tool_pub(1, 2); }\n' > "$R/lib/src/bin/tool.rs"
printf 'pub fn main_pub(a: i32, b: i32) -> i32 { a + b }\nfn main() { main_pub(1, 2); }\n' > "$R/lib/src/main.rs"
base rs
cat > "$R/lib/src/lib.rs" <<'EOF'
pub fn pub_free(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b + c + d }
pub(crate) fn crate_free(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b + c + d }
fn priv_free(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b + c + d }
pub fn flip(a: i32, b: i32) -> i32 { a + b }
pub fn fresh(a: i32) -> i32 { a }
fn fresh_private(a: i32) -> i32 { a }
pub struct Pt { x: i32 }
impl Pt {
    pub fn pub_m(&self, a: i32, b: i32, c: i32) -> i32 { a + b + c }
    fn priv_m(&self, a: i32, b: i32, c: i32) -> i32 { a + b + c }
}
EOF
cat > "$R/app/src/main.rs" <<'EOF'
pub fn bin_pub(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b + c + d }
fn main() { bin_pub(1, 2, 3, 4); }
EOF
printf 'pub fn app_pub(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b }\n' > "$R/app/src/util.rs"
printf 'pub fn tool_pub(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b }\nfn main() { tool_pub(1, 2, 3, 4); }\n' > "$R/lib/src/bin/tool.rs"
printf 'pub fn main_pub(a: i32, b: i32, c: i32, d: i32) -> i32 { a + b }\nfn main() { main_pub(1, 2, 3, 4); }\n' > "$R/lib/src/main.rs"
check rust "$( delta rs )" "pub_free flip pub_m" "crate_free priv_free priv_m bin_pub app_pub tool_pub main_pub" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Go: a capitalised name, outside internal/ and outside package main ──
repo go; G="$WORK/go"; mkdir -p "$G/pkg" "$G/internal/x" "$G/cmd/tool"
cat > "$G/pkg/a.go" <<'EOF'
package pkg
type T struct{}
func Exported(a int, b int) int { return a }
func unexported(a int, b int) int { return a }
func (t *T) Method(a int) int { return a }
func (t *T) method(a int) int { return a }
EOF
printf 'package x\nfunc Hidden(a int, b int) int { return a }\n' > "$G/internal/x/b.go"
printf 'package main\nfunc Helper(a int, b int) int { return a }\nfunc main() { Helper(1, 2) }\n' > "$G/cmd/tool/main.go"
base go
cat > "$G/pkg/a.go" <<'EOF'
package pkg
type T struct{}
func Exported(a int, b int, c int, d int) int { return a }
func unexported(a int, b int, c int, d int) int { return a }
func (t *T) Method(a int, b int, c int) int { return a }
func (t *T) method(a int, b int, c int) int { return a }
func Fresh(a int) int { return a }
func freshPrivate(a int) int { return a }
EOF
printf 'package x\nfunc Hidden(a int, b int, c int, d int) int { return a }\n' > "$G/internal/x/b.go"
printf 'package main\nfunc Helper(a int, b int, c int, d int) int { return a }\nfunc main() { Helper(1, 2, 3, 4) }\n' > "$G/cmd/tool/main.go"
# FLOOR (not this kind): a Go method's parameter count reads its receiver list `(t *T)`, so Method's growth moves no arity.
check go "$( delta go )" "Exported" "unexported method Hidden Helper" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Java: public/protected members of a public type; an interface's members are public ──
repo java; J="$WORK/java"; mkdir -p "$J/src"
cat > "$J/src/A.java" <<'EOF'
public class A {
    public int pub(int a, int b) { return a; }
    protected int prot(int a, int b) { return a; }
    int pkg(int a, int b) { return a; }
    private int priv(int a, int b) { return a; }
    private int flip(int a, int b) { return a; }
}
class B { public int bm(int a, int b) { return a; } }
EOF
printf 'public interface I {\n    default int dm(int a, int b) { return a; }\n}\n' > "$J/src/I.java"
mkdir -p "$J/src/internal"   # the JVM convention: an internal/ package is no consumer's API
printf 'public class H { public int hid(int a, int b) { return a; } }\n' > "$J/src/internal/H.java"
base java
cat > "$J/src/A.java" <<'EOF'
public class A {
    public int pub(int a, int b, int c, int d) { return a; }
    protected int prot(int a, int b, int c, int d) { return a; }
    int pkg(int a, int b, int c, int d) { return a; }
    private int priv(int a, int b, int c, int d) { return a; }
    public int flip(int a, int b) { return a; }
    public int fresh(int a) { return a; }
    private int freshPrivate(int a) { return a; }
}
class B { public int bm(int a, int b, int c, int d) { return a; } }
EOF
printf 'public interface I {\n    default int dm(int a, int b, int c, int d) { return a; }\n}\n' > "$J/src/I.java"
printf 'public class H { public int hid(int a, int b, int c, int d) { return a; } }\n' > "$J/src/internal/H.java"
check java "$( delta java )" "pub prot flip dm" "pkg priv bm hid" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Kotlin: public by default; private and internal are not API; protected is ──
repo kt; K="$WORK/kt"; mkdir -p "$K/src"
cat > "$K/src/K.kt" <<'EOF'
fun topPub(a: Int, b: Int): Int = a
internal fun topInt(a: Int, b: Int): Int = a
private fun topPriv(a: Int, b: Int): Int = a
private fun kflip(a: Int, b: Int): Int = a
open class K {
    fun km(a: Int): Int = a
    protected fun kq(a: Int): Int = a
    private fun kp(a: Int): Int = a
}
private class PK { fun pkm(a: Int): Int = a }
EOF
base kt
cat > "$K/src/K.kt" <<'EOF'
fun topPub(a: Int, b: Int, c: Int, d: Int): Int = a
internal fun topInt(a: Int, b: Int, c: Int, d: Int): Int = a
private fun topPriv(a: Int, b: Int, c: Int, d: Int): Int = a
fun kflip(a: Int, b: Int): Int = a
fun kfresh(a: Int): Int = a
private fun kfreshPrivate(a: Int): Int = a
open class K {
    fun km(a: Int, b: Int, c: Int): Int = a
    protected fun kq(a: Int, b: Int, c: Int): Int = a
    private fun kp(a: Int, b: Int, c: Int): Int = a
}
private class PK { fun pkm(a: Int, b: Int, c: Int): Int = a }
EOF
check kotlin "$( delta kt )" "topPub kflip km kq" "topInt topPriv kp pkm" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── C#: public/protected (and protected internal) members of a public type; internal, private protected, default are not ──
repo cs; C="$WORK/cs"; mkdir -p "$C/src"
cat > "$C/src/C.cs" <<'EOF'
public class C {
    public int Pub(int a, int b) { return a; }
    protected internal int ProtInt(int a, int b) { return a; }
    private protected int PrivProt(int a, int b) { return a; }
    internal int Int(int a, int b) { return a; }
    int Def(int a, int b) { return a; }
    private int Flip(int a, int b) { return a; }
}
class D { public int Dm(int a, int b) { return a; } }
EOF
base cs
cat > "$C/src/C.cs" <<'EOF'
public class C {
    public int Pub(int a, int b, int c, int d) { return a; }
    protected internal int ProtInt(int a, int b, int c, int d) { return a; }
    private protected int PrivProt(int a, int b, int c, int d) { return a; }
    internal int Int(int a, int b, int c, int d) { return a; }
    int Def(int a, int b, int c, int d) { return a; }
    public int Flip(int a, int b) { return a; }
    public int Fresh(int a) { return a; }
    private int FreshPrivate(int a) { return a; }
}
class D { public int Dm(int a, int b, int c, int d) { return a; } }
EOF
check csharp "$( delta cs )" "Pub ProtInt Flip" "PrivProt Int Def Dm" 1 1   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Swift: public/open; internal (the default), fileprivate and private are not ──
repo swift; S="$WORK/swift"; mkdir -p "$S/src"
cat > "$S/src/S.swift" <<'EOF'
public func swPub(a: Int, b: Int) -> Int { return a }
func swInt(a: Int, b: Int) -> Int { return a }
fileprivate func swFp(a: Int, b: Int) -> Int { return a }
func sflip(a: Int, b: Int) -> Int { return a }
open class Op {
    open func so(a: Int) -> Int { return a }
    func si(a: Int) -> Int { return a }
    func mflip(a: Int) -> Int { return a }
}
EOF
base swift
cat > "$S/src/S.swift" <<'EOF'
public func swPub(a: Int, b: Int, c: Int, d: Int) -> Int { return a }
func swInt(a: Int, b: Int, c: Int, d: Int) -> Int { return a }
fileprivate func swFp(a: Int, b: Int, c: Int, d: Int) -> Int { return a }
public func sflip(a: Int, b: Int) -> Int { return a }
public func sfresh(a: Int) -> Int { return a }
private func sfreshPrivate(a: Int) -> Int { return a }
open class Op {
    open func so(a: Int, b: Int, c: Int) -> Int { return a }
    func si(a: Int, b: Int, c: Int) -> Int { return a }
    open func mflip(a: Int) -> Int { return a }
}
EOF
# FLOOR (not this kind): a Swift function's parameter count reads 0 (its parameters sit under the declaration, no list node), so
# swPub's and so's growth moves no arity; a Swift row is a visibility flip.
check swift "$( delta swift )" "sflip mflip" "swInt swFp si" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── CUDA and Metal (both indexed as C++): a .cuh is a header; a Metal kernel/vertex/fragment function is an entry point ──
repo gpu; U="$WORK/gpu"; mkdir -p "$U/src"
printf '__device__ inline float dev(float x, float y) { return x; }\n' > "$U/src/k.cuh"
printf 'static void hostHelper(int a, int b) {}\n__global__ void kern(float* a) { hostHelper(1, 2); }\n' > "$U/src/k.cu"
printf 'static float helper(float x, float y) { return x; }\nkernel void addk(device float* a, uint id) { a[id] = helper(1, 2); }\n' > "$U/src/k.metal"
base gpu
printf '__device__ inline float dev(float x, float y, float z, float w) { return x; }\n__device__ inline float devFresh(float x) { return x; }\n' > "$U/src/k.cuh"
printf 'static void hostHelper(int a, int b, int c, int d) {}\n__global__ void kern(float* a) { hostHelper(1, 2, 3, 4); }\n' > "$U/src/k.cu"
printf 'static float helper(float x, float y, float z, float w) { return x; }\nkernel void addk(device float* a, uint id, uint n, uint m) { a[id] = helper(1, 2, 3, 4); }\n' > "$U/src/k.metal"
check cuda-metal "$( delta gpu )" "dev addk" "hostHelper helper" 1 1   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero
# ── Ruby: public by default; `private def x`, and a member after a line holding only private/protected (until `public`), are not ──
repo rb; B="$WORK/rb"; mkdir -p "$B/lib"
cat > "$B/lib/k.rb" <<'EOF'
class K
  def pubm(a, b)
    a
  end
  private def inl(a, b)
    a
  end
  private def rflip(a, b)
    a
  end
  protected
  def secq(a, b)
    a
  end
  public
  def reop(a, b)
    a
  end
end
class _Z
end
def toprb(a, b)
  a
end
private def toppriv(a, b)
  a
end
EOF
base rb
cat > "$B/lib/k.rb" <<'EOF'
class K
  def pubm(a, b, c, d)
    a
  end
  private def inl(a, b, c, d)
    a
  end
  def rflip(a, b)
    a
  end
  def rfresh(a)
    a
  end
  protected
  def secq(a, b, c, d)
    a
  end
  def rfresh_hidden(a)
    a
  end
  public
  def reop(a, b, c, d)
    a
  end
end
class _Z
end
def toprb(a, b, c, d)
  a
end
private def toppriv(a, b, c, d)
  a
end
EOF
# toppriv: a top-level `private def` has no class to hold a section line, so only the word on its own line keeps it out
check ruby "$( delta rb )" "pubm rflip reop toprb" "inl secq toppriv" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero
# CRLF line endings: a blank line reaches the section trim as "\r" (CR #995 round 3: the trim wrapped npos + 1, an abort under the G1
# integer sanitizer); the section after it still reads private, the widened public method still owns its row
repo rbcrlf; BC="$WORK/rbcrlf"; mkdir -p "$BC/lib"
printf 'class Widget\r\n\r\n  def run(a, b)\r\n    a\r\n  end\r\n\r\n  private\r\n\r\n  def helper(a, b)\r\n    a\r\n  end\r\nend\r\n' > "$BC/lib/widget.rb"
base rbcrlf
printf 'class Widget\r\n\r\n  def run(a, b, c, d)\r\n    a\r\n  end\r\n\r\n  private\r\n\r\n  def helper(a, b, c, d)\r\n    a\r\n  end\r\nend\r\n' > "$BC/lib/widget.rb"
check ruby-crlf "$( delta rbcrlf )" "run" "helper" 0 0   # status: 0 or 2; a crash (the G1 abort) prints no row, and check()'s premise arm FAILs on zero

# ── PHP: public by default; private is not (protected is, as in Java and C#) ──
repo php; H="$WORK/php"; mkdir -p "$H/src"
printf '<?php\nfunction pf($a, $b) { return $a; }\nclass P {\n  public function pm($a, $b) { return $a; }\n  private function pp($a, $b) { return $a; }\n  protected function pq($a, $b) { return $a; }\n  private function pflip($a, $b) { return $a; }\n  function pd($a, $b) { return $a; }\n}\n' > "$H/src/p.php"
base php
printf '<?php\nfunction pf($a, $b, $c, $d) { return $a; }\nfunction pfresh($a) { return $a; }\nclass P {\n  public function pm($a, $b, $c, $d) { return $a; }\n  private function pp($a, $b, $c, $d) { return $a; }\n  protected function pq($a, $b, $c, $d) { return $a; }\n  public function pflip($a, $b) { return $a; }\n  function pd($a, $b, $c, $d) { return $a; }\n  private function pfreshPrivate($a) { return $a; }\n}\n' > "$H/src/p.php"
check php "$( delta php )" "pf pm pq pflip pd" "pp" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Lua: a module or global function is public; `local function` is not ──
repo lua; L="$WORK/lua"; mkdir -p "$L/lib"
printf 'local M = {}\nfunction M.lpub(a, b) return a end\nlocal function lpriv(a, b) return a end\nlocal function lflip(a, b) return a end\nfunction gpub(a, b) return a end\nreturn M\n' > "$L/lib/m.lua"
base lua
printf 'local M = {}\nfunction M.lpub(a, b, c, d) return a end\nlocal function lpriv(a, b, c, d) return a end\nfunction lflip(a, b) return a end\nfunction gpub(a, b, c, d) return a end\nfunction M.lfresh(a) return a end\nlocal function lfreshPrivate(a) return a end\nreturn M\n' > "$L/lib/m.lua"
check lua "$( delta lua )" "lpub lflip gpub" "lpriv" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Elixir: def and defmacro are public; defp, defmacrop and defguardp are not (a name carries its arity) ──
repo ex; E="$WORK/ex"; mkdir -p "$E/lib"
printf 'defmodule E do\n  def epub(a, b), do: a\n  defp epriv(a, b), do: a\n  defmacrop emp(a, b), do: a\n  defp eflip(a, b), do: a\n  defmacro emac(a, b), do: a\nend\n' > "$E/lib/e.ex"
base ex
printf 'defmodule E do\n  def epub(a, b, c, d), do: a\n  defp epriv(a, b, c, d), do: a\n  defmacrop emp(a, b, c, d), do: a\n  def eflip(a, b), do: a\n  defmacro emac(a, b, c, d), do: a\n  def efresh(a), do: a\n  defp efresh_private(a), do: a\nend\n' > "$E/lib/e.ex"
check elixir "$( delta ex )" "epub/4 eflip/2 emac/4" "epriv/4 emp/4" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Dart: a leading _ is library-private, for a name and for its class ──
repo dart; DA="$WORK/dart"; mkdir -p "$DA/lib"
printf 'int dpub(int a, int b) => a;\nint _dpriv(int a, int b) => a;\nclass D {\n  int dm(int a) => a;\n  int _dp(int a) => a;\n}\nclass _H {\n  int hm(int a) => a;\n}\n' > "$DA/lib/d.dart"
base dart
printf 'int dpub(int a, int b, int c, int d) => a;\nint _dpriv(int a, int b, int c, int d) => a;\nint dfresh(int a) => a;\nint _dfresh(int a) => a;\nclass D {\n  int dm(int a, int b, int c) => a;\n  int _dp(int a, int b, int c) => a;\n}\nclass _H {\n  int hm(int a, int b, int c) => a;\n}\n' > "$DA/lib/d.dart"
check dart "$( delta dart )" "dpub dm" "_dpriv _dp hm" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── GDScript: a leading _ is private by convention (and the engine's virtual callbacks) ──
repo gd; GD="$WORK/gd"; mkdir -p "$GD/scripts"
printf 'extends Node\nfunc gpub(a, b):\n\treturn a\nfunc _gpriv(a, b):\n\treturn a\n' > "$GD/scripts/g.gd"
base gd
printf 'extends Node\nfunc gpub(a, b, c, d):\n\treturn a\nfunc _gpriv(a, b, c, d):\n\treturn a\nfunc gfresh(a):\n\treturn a\nfunc _gfresh(a):\n\treturn a\n' > "$GD/scripts/g.gd"
check gdscript "$( delta gd )" "gpub" "_gpriv" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# ── Clojure: defn is public; defn- is not ──
repo clj; CJ="$WORK/clj"; mkdir -p "$CJ/src/c"
printf '(ns c.core)\n(defn cpub [a b] a)\n(defn- cpriv [a b] a)\n(defn- cflip [a b] a)\n' > "$CJ/src/c/core.clj"
base clj
printf '(ns c.core)\n(defn cpub [a b c d] a)\n(defn- cpriv [a b c d] a)\n(defn cflip [a b] a)\n(defn cfresh [a] a)\n(defn- cfresh-private [a] a)\n' > "$CJ/src/c/core.clj"
check clojure "$( delta clj )" "cpub cflip" "cpriv" 1 0   # status: 0 or 2 (a row gates); a crash prints no row, and check()'s premise arm FAILs on zero

# its twin: a tree whose api-surface rows all gate carries no report-only clause (premise: it has rows)
LG="$( cd "$U" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"   # status: a crash prints no row, and the premise arm FAILs
if [ -z "$( apirows "$LG" )" ]; then no "legend twin: premise — the CUDA/Metal tree printed no api-surface row"
elif printf '%s' "$LG" | grep -q 'is sev="minor" whatever its size'; then no "legend twin: the report-only clause rides on a tree whose rows gate"
else ok "legend twin: no report-only clause on a tree whose rows gate"; fi

# ── API-ARITY-PUBLIC-SET: the arity compare reads the PUBLIC definitions of a key on both sides. A TS or C# method key carries
#    no class, so a non-public same-key method growing (or a private overload of a public method) is no contract change of the
#    untouched exported one. Red before: a gating row (exit 2) on Alpha.run / Gamma.Go / Alpha.Run. Premise: in the same repo a
#    PUBLIC method that grew has its gating row; zero FAILS. ──
repo tsovl; T2="$WORK/tsovl"
cat > "$T2/w.ts" <<'EOF'
export class Alpha {
  run(a: number, b: number): number { return a + b; }
}
class Beta {
  run(a: number): number { return a; }
}
export class Grow {
  grows(a: number): number { return a; }
}
export function use(): number { return new Beta().run(1); }
EOF
base tsovl
cat > "$T2/w.ts" <<'EOF'
export class Alpha {
  run(a: number, b: number): number { return a + b; }
}
class Beta {
  run(a: number, b: number, c: number): number { return a; }
}
export class Grow {
  grows(a: number, b: number, c: number): number { return a; }
}
export function use(): number { return new Beta().run(1, 2, 3); }
EOF
OT2="$( delta tsovl )"   # status 2 from the premise row; the arms below judge the rows
if apirows "$OT2" | grep -E 'sym="([^"]*[:.])?grows"' | grep -q 'gating="1"'; then
    ok "arity-public (ts) premise: the exported Grow.grows that grew has its gating row"
    if apirows "$OT2" | grep -qE 'sym="([^"]*[:.])?run"'; then no "arity-public (ts): non-exported Beta.run growing made a row on Alpha.run: $( apirows "$OT2" | grep run )"
    else ok "arity-public (ts): non-exported Beta.run growing makes no row on the untouched exported Alpha.run"; fi
else no "arity-public (ts) premise: no gating row for grows — the absence arm is not judged: $( apirows "$OT2" )"; fi

repo csovl; C2="$WORK/csovl"
cat > "$C2/W.cs" <<'EOF'
public class Alpha
{
    public int Run(int a, int b) { return a + b; }
    private int Run(int a) { return a; }
}
public class Beta
{
    private int Go(int a) { return a; }
}
public class Gamma
{
    public int Go(int a, int b) { return a; }
}
public class Delta
{
    public int Grows(int a) { return a; }
}
EOF
base csovl
cat > "$C2/W.cs" <<'EOF'
public class Alpha
{
    public int Run(int a, int b) { return a + b; }
    private int Run(int a, int b, string c) { return a; }
}
public class Beta
{
    private int Go(int a, int b, int c) { return a; }
}
public class Gamma
{
    public int Go(int a, int b) { return a; }
}
public class Delta
{
    public int Grows(int a, int b, int c) { return a; }
}
EOF
OC2="$( delta csovl )"   # status 2 from the premise row
if apirows "$OC2" | grep -E 'sym="([^"]*[:.])?Grows"' | grep -q 'gating="1"'; then
    ok "arity-public (cs) premise: the public Delta.Grows that grew has its gating row"
    for n in Run Go; do
        if apirows "$OC2" | grep -qE "sym=\"([^\"]*[:.])?$n\""; then no "arity-public (cs): a private $n growing made a row: $( apirows "$OC2" | grep "$n" )"
        else ok "arity-public (cs): a private $n growing makes no row on the untouched public $n"; fi
    done
else no "arity-public (cs) premise: no gating row for Grows — the absence arms are not judged: $( apirows "$OC2" )"; fi

# ── API-ROOT-SLASH: root `.` normalizes to "/cwd/"; the Cargo.toml walk must still read the ROOT manifest, so a root-level BIN
#    crate (no [lib], no src/lib.rs) has no API and an unrelated dirty edit flips no visibility. Red before: every pub fn of the
#    root crate was a contract-change row. Premise: a member LIBRARY crate under lib/ in the same tree still reports its grown
#    pub fn; zero FAILS. ──
repo rsroot; RR="$WORK/rsroot"; mkdir -p "$RR/src" "$RR/lib/src"
printf '[package]\nname = "app"\nversion = "0.1.0"\n' > "$RR/Cargo.toml"
printf 'mod util;\nfn main() { util::helper(1); }\n' > "$RR/src/main.rs"
printf 'pub fn helper(a: i32) -> i32 { a }\n' > "$RR/src/util.rs"
printf '[package]\nname = "lib"\nversion = "0.1.0"\n[lib]\npath = "src/lib.rs"\n' > "$RR/lib/Cargo.toml"
printf 'pub fn grown(a: i32) -> i32 { a }\n' > "$RR/lib/src/lib.rs"
base rsroot
printf 'mod util;\nfn main() { let _ = util::helper(2); }\n' > "$RR/src/main.rs"
printf 'pub fn grown(a: i32, b: i32, c: i32) -> i32 { a + b + c }\n' > "$RR/lib/src/lib.rs"
ORR="$( delta rsroot )"   # root `.`: delta() runs from inside the repo
if apirows "$ORR" | grep -qE 'sym="([^"]*[:.])?grown"'; then
    ok "root-slash (rust) premise: the member library's grown pub fn has its row"
    if apirows "$ORR" | grep -qE 'sym="([^"]*[:.])?helper"'; then no "root-slash (rust): the root bin crate's helper flipped visibility under root '.': $( apirows "$ORR" | grep helper )"
    else ok "root-slash (rust): root '.' reads the root Cargo.toml — the bin crate's pub fn helper is no API, no row"; fi
else no "root-slash (rust) premise: no row for the library's grown — the absence arm is not judged: $( apirows "$ORR" )"; fi

# ── disclosure: a tree holding a language whose surface the kind does not read names it on the root ──
# Protobuf stays unread: its wire contract is field numbers and types, not a definition's visibility or parameter count.
repo pb; PB="$WORK/pb"; mkdir -p "$PB/proto"
printf 'syntax = "proto3";\nmessage Req { int32 a = 1; }\nservice Svc { rpc Call(Req) returns (Req); }\n' > "$PB/proto/s.proto"
printf 'def py_fn(a): return a\n' > "$PB/m.py"
base pb
printf 'syntax = "proto3";\nmessage Req { int32 a = 1; int32 b = 2; }\nmessage Fresh { int32 a = 1; }\nservice Svc { rpc Call(Req) returns (Req); }\n' > "$PB/proto/s.proto"
OPB="$( delta pb )"   # status: 0 or 2; the api-unread check below FAILs when the root lacks the attribute or nothing printed
if printf '%s' "$OPB" | grep -q 'api-unread="proto"'; then ok "disclosure: a Protobuf file is named on the root (api-unread=\"proto\")"
else no "disclosure: api-unread=\"proto\" missing: $( printf '%s' "$OPB" | grep -oE '<quality-delta[^>]*>' )"; fi

# ── determinism: the same tree twice, byte for byte ──
D1="$( delta ts )"; D2="$( delta ts )"   # status: 0 or 2; the next line FAILs on an empty or differing answer
if [ -n "$D1" ] && [ "$D1" = "$D2" ]; then ok "determinism: two runs byte-identical ($( printf '%s' "$D1" | wc -c | tr -d ' ' ) B)"
else no "determinism: two runs differ, or printed nothing"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
