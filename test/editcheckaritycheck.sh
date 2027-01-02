#!/usr/bin/env bash
# editcheckaritycheck.sh — --edit-check's arity test on C, C++, Rust and Go (src/editcheckarity.h), and the bare name of a
# C/C++ declaration whose definition the edit changed (editcheckdecl.h editCheckStalePair).
#
# The field report (verb-audit2, 2026-11-27): a REQUIRED parameter added to a C (jq), Rust (zed) or Go (cockroach) function
# answered incompatible="0" beside callers still passing the old count — ingest's call-comparable arity is gated to other
# languages, so every definition there was a wildcard; TypeScript flagged 36/36. And `--edit-check=jq_start` exited 1
# "ambiguous" once the .c definition gained a parameter its header declaration did not: a declaration and its definition
# are ONE symbol, and the answer should say the header still spells the old list.
#
# Arms, per language (each counts what it saw and FAILS on zero):
#   R  a required parameter added: the caller still passing the old count is flagged, sites_l= on it; a caller the new
#      list still accepts is not. With BASE_BIN= set, the base binary flags none (the regression this lane fixes).
#   D  a compatible add — a default (C++), a variadic tail (C, Go), a type change and an unchanged receiver method (Rust,
#      which has no defaults): incompatible="0".
#   B  the bare name: C/C++ a header declaration left at the old list — exit 0, decl_pair= names the header, decl_params=
#      its old count, the stale caller flagged (BASE_BIN: exit 1 "ambiguous"); Rust/Go (no separate declaration) — the bare
#      name answers, and a name with two real definitions in two files is still refused.
#   U  a list nobody can read (C `f( ARGS )` from a macro): arity_unknown="1", nothing flagged — never a guessed count.
#   O  C++ overloads: a call is flagged only when NO overload fits; Rust/Go receivers: a method call omits `self`, a path
#      call writes it; Go `a, b int` is two parameters.
#   X  a call whose written list may expand past its count is not flagged: Go `must( pair() )` (a multi-value call spreads
#      into every parameter), C `add( PAIR )` with `#define PAIR 1, 2`. Each sits beside its positive twin, `must( 3 )` and
#      `add( 3 )`, which is flagged (TRAIN V pre-CR review).
#   K  CodeRabbit #856 round 1, each beside its twin: K1 a Rust const-expression generic argument; K2 a C macro argument that
#      expands to nothing; K3 a call that cannot be re-read (withheld, calls_unread=); K4 a Go method expression vs a method
#      call; K5 a Go call through a parenthesized function value; K6 an unmoved C++ second overload (refused, no decl_pair=);
#      K7 a C++ overload set declared in full (no decl_pair=); K8 the preview's stale pair read from the spliced bytes;
#      (#856 follow-up) K9 a C++ default spelling a template argument list; K10 a `...` that is not the list's own tail;
#      (#891 round 2) K11 a pack `...` inside its own declarator parens, beside `...` in a nested list.
#
# Operates on private temp git repos. Needs git and python3.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${BASE_BIN:-}"
[ -n "$BASE" ] && [ "${BASE#/}" = "$BASE" ] && BASE="$ROOT/$BASE"   # the arms cd into fixtures: a relative base binary must be absolute first (CodeRabbit #856)
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; seen=$(( seen + 1 )); return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; seen=$(( seen + 1 )); }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" editcheckaritycheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }

TMP="$( mktemp -d )" || { echo "mktemp failed"; exit 2; }
[ -n "$TMP" ] && [ -d "$TMP" ] || { echo "mktemp gave no directory"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
echo "editcheckaritycheck: BIN=$BIN${BASE:+ BASE_BIN=$BASE}"

commit(){ ( cd "$1" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm init ) >/dev/null 2>&1 \
              || no "could not commit $1 — every arm on it would read no-baseline"; }
# ec <bin> <corpus> <selector> → the document on stdout, stderr to $TMP/err, exit code to $TMP/rc
ec(){ ( cd "$2" && "$1" . --no-cache --edit-check="$3" --legend=full 2>"$TMP/err"; echo $? >"$TMP/rc" ); }
rc(){ cat "$TMP/rc"; }
attr(){ printf '%s' "$1" | grep -oE '<edit-check [^>]*>' | head -1 | python3 -c 'import re,sys; m=re.search(r"(?<![A-Za-z0-9_])"+re.escape(sys.argv[1])+r"=\"([^\"]*)\"",sys.stdin.read()); sys.stdout.write(m.group(1) if m else "")' "$2"; }
flagged(){ printf '%s' "$1" | python3 -c 'import re,sys; print(",".join(sorted(set(re.findall(r"<c n=\"([^\"]*)\"[^>]*incompatible=\"1\"",sys.stdin.read())))))'; }
has(){ case ",$1," in *",$2,"*) return 0;; esac; return 1; }

# R/O: expect <label> <corpus> <selector> <must-flag csv> <must-not-flag csv>
expect(){
    local label="$1" dir="$2" sel="$3" want="$4" wont="$5" out f w
    out="$( ec "$BIN" "$dir" "$sel" )"; f="$( flagged "$out" )"
    [ "$( rc )" = 0 ] || { no "$label: $sel exited $( rc ): $( head -c 300 "$TMP/err" )"; return; }
    for w in ${want//,/ }; do if has "$f" "$w"; then ok "$label: $w flagged"; else no "$label: $w NOT flagged (flagged: '$f')"; fi; done
    for w in ${wont//,/ }; do if has "$f" "$w"; then no "$label: $w flagged but the new list accepts it"; else ok "$label: $w not flagged"; fi; done
    if [ -n "$want" ]; then
        if printf '%s' "$out" | grep -qE '<c n="[^"]*"[^>]*incompatible="1"[^>]*sites_l="[0-9]'; then ok "$label: sites_l= on the flagged row"; else no "$label: no sites_l= on a flagged row"; fi
        case "$( attr "$out" incompatible )" in
            ''|0|*[!0-9]*) no "$label: root incompatible='$( attr "$out" incompatible )', want a count > 0";;
            *) ok "$label: root incompatible=$( attr "$out" incompatible )";;
        esac
    else
        if [ "$( attr "$out" incompatible )" = 0 ]; then ok "$label: root incompatible=0"; else no "$label: root incompatible=$( attr "$out" incompatible ), want 0"; fi
    fi
    if [ -n "$BASE" ] && [ -n "$want" ] && [ "${6:-}" = base-misses ]; then
        out="$( ec "$BASE" "$dir" "$sel" )"
        if [ "$( rc )" = 0 ] && [ -z "$( flagged "$out" )" ]; then ok "$label: BASE flags none (the regression)"; else no "$label: BASE rc=$( rc ) flagged '$( flagged "$out" )' — the arm does not separate base from head"; fi
    fi
}

# B (C/C++): bare <label> <corpus> <name> <header file> <old count> <must-flag>
bare(){
    local label="$1" dir="$2" name="$3" hdr="$4" old="$5" want="$6" out
    out="$( ec "$BIN" "$dir" "$name" )"
    if [ "$( rc )" = 0 ]; then ok "$label: bare --edit-check=$name answers (exit 0)"; else no "$label: bare $name exited $( rc ): $( head -c 300 "$TMP/err" )"; return; fi
    case "$( attr "$out" decl_pair )" in "$hdr":*) ok "$label: decl_pair=$( attr "$out" decl_pair ) discloses the merged declaration";;
        *) no "$label: decl_pair='$( attr "$out" decl_pair )', want $hdr:LINE";; esac
    if [ "$( attr "$out" decl_params )" = "$old" ]; then ok "$label: decl_params=$old (the header's old list)"; else no "$label: decl_params='$( attr "$out" decl_params )', want $old"; fi
    if has "$( flagged "$out" )" "$want"; then ok "$label: $want flagged on the bare answer"; else no "$label: $want not flagged on the bare answer"; fi
    if printf '%s' "$out" | python3 -c 'import re,sys; d=sys.stdin.read(); l=re.match(r"\A(?:\s*<!--.*?-->)+",d,re.S); sys.exit(0 if l and "decl_pair=" in l.group(0) else 1)'; then ok "$label: decl_pair= defined in the legend"; else no "$label: decl_pair= not defined in the legend"; fi
    if [ -n "$BASE" ]; then
        ec "$BASE" "$dir" "$name" >/dev/null
        if [ "$( rc )" = 1 ] && grep -q ambiguous "$TMP/err"; then ok "$label: BASE refused the bare name (exit 1 ambiguous)"; else no "$label: BASE rc=$( rc ) — the arm does not separate base from head"; fi
    fi
}

# ── C ─────────────────────────────────────────────────────────────────────────────────────────────────────────
C="$TMP/c"; mkdir -p "$C"
cat >"$C/lib.h" <<'EOF'
#define ARGS int a, int b
int scale( int x, int factor );
int logmsg( const char *fmt );
int viamacro( ARGS );
EOF
cat >"$C/lib.c" <<'EOF'
#include "lib.h"
int scale( int x, int factor )
{
    return x * factor;
}
int logmsg( const char *fmt )
{
    return fmt[0];
}
int viamacro( ARGS )
{
    return a + b;
}
EOF
cat >"$C/use.c" <<'EOF'
#include "lib.h"
struct ops { int ( *scale )( int ); };
int cuse_a( void ) { return scale( 1, 2 ); }
int cuse_b( void ) { return logmsg( "x" ) + logmsg( "%d", 3 ); }
int cuse_c( void ) { return viamacro( 1, 2 ); }
int cuse_d( struct ops *o ) { return o->scale( 1 ) + scale( 3, 4 ); }
EOF
commit "$C"
cp "$C/lib.c" "$TMP/c.lib.c"
python3 - "$C/lib.c" <<'EOF'
import sys; p=sys.argv[1]; s=open(p).read()
s=s.replace("int scale( int x, int factor )","int scale( int x, int factor, int bias )").replace("return x * factor;","return x * factor + bias;")
s=s.replace("int logmsg( const char *fmt )","int logmsg( const char *fmt, ... )"); open(p,"w").write(s)
EOF
sed -i.bak 's/int logmsg( const char \*fmt );/int logmsg( const char *fmt, ... );/' "$C/lib.h" && rm -f "$C/lib.h.bak"
expect "C R" "$C" "lib.c:scale" "cuse_a,cuse_d" "" base-misses
expect "C D (variadic tail)" "$C" "lib.c:logmsg" "" "cuse_b"
bare "C B" "$C" scale lib.h 2 cuse_a
out="$( ec "$BIN" "$C" "lib.c:viamacro" )"
if [ "$( rc )" != 0 ] || ! printf '%s' "$out" | grep -q '<edit-check '; then no "C U: lib.c:viamacro exited $( rc ) or printed no answer: $( head -c 300 "$TMP/err" )"
else
    if [ "$( attr "$out" arity_unknown )" = 1 ]; then ok "C U: arity_unknown=1 on the macro-built list"; else no "C U: arity_unknown='$( attr "$out" arity_unknown )', want 1"; fi
    if [ -z "$( flagged "$out" )" ]; then ok "C U: nothing flagged against an unread list"; else no "C U: flagged '$( flagged "$out" )' against an unread list"; fi
fi

# ── C++ ───────────────────────────────────────────────────────────────────────────────────────────────────────
P="$TMP/cpp"; mkdir -p "$P"
cat >"$P/lib.h" <<'EOF'
int scale( int x );
EOF
cat >"$P/lib.cpp" <<'EOF'
#include "lib.h"
int scale( int x )
{
    return x;
}
int blend( int a, int b = 1 )
{
    return a + b;
}
int grow( int a )
{
    return a;
}
int pick( int a )
{
    return a;
}
int pick( int a, int b )
{
    return a + b;
}
template <class... A> int many( int a, A... rest )
{
    return a + int( sizeof...( rest ) );
}
int puse_blend1() { return blend( 1 ); }
int puse_blend2() { return blend( 1, 2 ); }
int puse_grow() { return grow( 1 ); }
int puse_pick1() { return pick( 1 ); }
int puse_pick2() { return pick( 1, 2 ); }
int puse_many1() { return many( 1 ); }
int puse_many3() { return many( 1, 2, 3 ); }
EOF
cat >"$P/use.cpp" <<'EOF'
#include "lib.h"
int puse_scale() { return scale( 1 ); }
EOF
commit "$P"
python3 - "$P/lib.cpp" <<'EOF'
import sys; p=sys.argv[1]; s=open(p).read()
s=s.replace("int scale( int x )\n","int scale( int x, int y )\n")
s=s.replace("int blend( int a, int b = 1 )","int blend( int a, int c, int b = 1 )")
s=s.replace("int grow( int a )\n","int grow( int a, int b = 0 )\n")
s=s.replace("int pick( int a )\n","int pick( int a, int b, int c )\n")
s=s.replace("int many( int a, A... rest )","int many( int a, int b, A... rest )"); open(p,"w").write(s)
EOF
expect "C++ R (beside a default)" "$P" "lib.cpp:blend" "puse_blend1" "puse_blend2" base-misses
expect "C++ R (pack tail)" "$P" "lib.cpp:many" "puse_many1" "puse_many3" base-misses
expect "C++ D (default added)" "$P" "lib.cpp:grow" "" "puse_grow"
expect "C++ O (no overload fits)" "$P" "lib.cpp:pick" "puse_pick1" "puse_pick2"
bare "C++ B" "$P" scale lib.h 1 puse_scale

# ── Rust ──────────────────────────────────────────────────────────────────────────────────────────────────────
R="$TMP/rust"; mkdir -p "$R/src"
cat >"$R/src/lib.rs" <<'EOF'
pub struct S;
impl S {
    pub fn m(&self, a: i32) -> i32 {
        a
    }
    pub fn k(&self, a: i32) -> i32 {
        a
    }
}
pub fn add(a: i32, b: i32) -> i32 {
    a + b
}
pub fn tweak(a: i32) -> i32 {
    a
}
pub fn ruse_add() -> i32 {
    add(1, 2)
}
pub fn ruse_m(s: &S) -> i32 {
    s.m(1)
}
pub fn ruse_path(s: &S) -> i32 {
    S::m(s, 1)
}
pub fn ruse_k(s: &S) -> i32 {
    s.k(1) + S::k(s, 2)
}
pub fn ruse_tweak() -> i32 {
    tweak(1)
}
EOF
mkdir -p "$R/src/other"; printf 'pub fn dup(a: i32) -> i32 {\n    a\n}\n' >"$R/src/other/a.rs"; printf 'pub fn dup(a: i32, b: i32) -> i32 {\n    a + b\n}\n' >"$R/src/other/b.rs"
commit "$R"
python3 - "$R/src/lib.rs" <<'EOF'
import sys; p=sys.argv[1]; s=open(p).read()
s=s.replace("pub fn m(&self, a: i32)","pub fn m(&self, a: i32, b: i32)").replace("pub fn add(a: i32, b: i32)","pub fn add(a: i32, b: i32, c: i32)")
s=s.replace("pub fn tweak(a: i32)","pub fn tweak(a: i64)"); open(p,"w").write(s)
EOF
expect "Rust R (free fn)" "$R" "src/lib.rs:add" "ruse_add" "" base-misses
expect "Rust R/O (method: member call omits self, path call writes it)" "$R" "src/lib.rs:m" "ruse_m,ruse_path" "" base-misses
expect "Rust D (type change)" "$R" "src/lib.rs:tweak" "" "ruse_tweak"
expect "Rust D/O (unchanged receiver method, both call forms)" "$R" "src/lib.rs:k" "" "ruse_k"
out="$( ec "$BIN" "$R" add )"
if [ "$( rc )" = 0 ] && has "$( flagged "$out" )" ruse_add; then ok "Rust B: bare --edit-check=add answers and flags"; else no "Rust B: bare add rc=$( rc ) flagged '$( flagged "$out" )'"; fi
ec "$BIN" "$R" dup >/dev/null
if [ "$( rc )" = 1 ]; then ok "Rust B: two real definitions in two files stay refused"; else no "Rust B: dup rc=$( rc ), want 1"; fi

# ── Go ────────────────────────────────────────────────────────────────────────────────────────────────────────
G="$TMP/go"; mkdir -p "$G/a" "$G/b"
printf 'module example.com/m\n\ngo 1.21\n' >"$G/go.mod"
cat >"$G/lib.go" <<'EOF'
package main

type T struct{}

func (t *T) Get(k string) int {
	return len(k)
}

func Sum(a, b int) int {
	return a + b
}

func Join(a string) string {
	return a
}

type S struct{}

func (S) M(a, b int) int {
	return a + b
}

func Pick[T interface{ M(a, b int) int }](v T) int {
	return v.M(1, 2)
}

func (s S) Mul(a, b int) int {
	return a * b
}
EOF
cat >"$G/use.go" <<'EOF'
package main

func guseSum() int {
	return Sum(1, 2)
}

func guseJoin() string {
	return Join("x")
}

func guseGet(t *T) int {
	return t.Get("a")
}

func gusePick() int {
	return Pick(S{})
}

func guseMul(s S) int {
	return s.Mul(1, 2)
}
EOF
printf 'package a\n\nfunc Dup(x int) int {\n\treturn x\n}\n' >"$G/a/a.go"; printf 'package b\n\nfunc Dup(x, y int) int {\n\treturn x + y\n}\n' >"$G/b/b.go"
commit "$G"
python3 - "$G/lib.go" <<'EOF'
import sys; p=sys.argv[1]; s=open(p).read()
s=s.replace("func Sum(a, b int) int","func Sum(a, b, c int) int").replace("func Join(a string) string","func Join(a string, rest ...string) string")
s=s.replace("func (t *T) Get(k string) int","func (t *T) Get(k string, d int) int")
s=s.replace("func Pick[T interface{ M(a, b int) int }](v T) int","func Pick[T interface{ M(a, b int) int }](v T, x int) int")
s=s.replace("func (s S) Mul(a, b int) int","func (s S) Mul(a, b, c int) int"); open(p,"w").write(s)
EOF
expect "Go R (grouped a, b int)" "$G" "lib.go:Sum" "guseSum" "" base-misses
# #937: the indexed count counts NAMES, so Sum(a, b int) -> Sum(a, b, c int) reads params_was=2 params_now=3
# (counting declarations read 1 -> 1, and the arity cross-check had to count declarations to match it).
out="$( ec "$BIN" "$G" "lib.go:Sum" )"
if [ "$( attr "$out" params_was )" = 2 ] && [ "$( attr "$out" params_now )" = 3 ]; then ok "Go R (#937): grouped params_was=2 params_now=3"
else no "Go R (#937): params_was='$( attr "$out" params_was )' params_now='$( attr "$out" params_now )', want 2 and 3"; fi
expect "Go R (method)" "$G" "lib.go:Get" "guseGet" "" base-misses
# #937 review: Pick's constraint declares M(a, b int), and the indexed count read THAT list (params=2)
# instead of Pick's own (v T). Adding x must read params_was=1 params_now=2 and flag the stale caller.
expect "Go R (#937 generic constraint)" "$G" "lib.go:Pick" "gusePick" "" base-misses
out="$( ec "$BIN" "$G" "lib.go:Pick" )"
if [ "$( attr "$out" params_was )" = 1 ] && [ "$( attr "$out" params_now )" = 2 ]; then ok "Go R (#937 generic): params_was=1 params_now=2"
else no "Go R (#937 generic): params_was='$( attr "$out" params_was )' params_now='$( attr "$out" params_now )', want 1 and 2"; fi
# A grouped METHOD: adding `c` to Mul(a, b int) flags the stale two-argument caller, because the arity reader holds the real
# parameter list. The indexed count of a Go method is its parameter list (the receiver is no parameter, GO-RECEIVER-PARAMS), so
# the contract reads status="contract-change" with params_was=2 params_now=3: the expectation #1078 pinned as RESIDUAL
# (status="unchanged" on the receiver list's 1) and named as the one a receiver-params follow-up flips; the caller flag stays.
expect "Go R (grouped method)" "$G" "lib.go:Mul" "guseMul" ""
out="$( ec "$BIN" "$G" "lib.go:Mul" )"
if [ "$( attr "$out" status )" = contract-change ] && [ "$( attr "$out" params_was )" = 2 ] && [ "$( attr "$out" params_now )" = 3 ]; then
    ok "Go R (grouped method): status=contract-change params_was=2 params_now=3 (the receiver is no parameter)"
else no "Go R (grouped method): status='$( attr "$out" status )' params_was='$( attr "$out" params_was )' params_now='$( attr "$out" params_now )', want contract-change 2 3"; fi
expect "Go D (variadic tail)" "$G" "lib.go:Join" "" "guseJoin"
out="$( ec "$BIN" "$G" Sum )"
if [ "$( rc )" = 0 ] && has "$( flagged "$out" )" guseSum; then ok "Go B: bare --edit-check=Sum answers and flags"; else no "Go B: bare Sum rc=$( rc ) flagged '$( flagged "$out" )'"; fi
ec "$BIN" "$G" Dup >/dev/null
if [ "$( rc )" = 1 ]; then ok "Go B: two real definitions in two packages stay refused"; else no "Go B: Dup rc=$( rc ), want 1"; fi

# ── X: a written list that may expand past its count ──────────────────────────────────────────────────────────────
X="$TMP/x"; mkdir -p "$X"
printf 'module example.com/x\n\ngo 1.21\n' >"$X/go.mod"
cat >"$X/main.go" <<'EOF'
package main

func pair() (int, error) {
	return 1, nil
}

func must(v int, err error) int {
	if err != nil {
		return 0
	}
	return v
}

func xuseSpread() int {
	return must(pair())
}

func xuseShort() int {
	return must(3)
}
EOF
cat >"$X/add.c" <<'EOF'
#define PAIR 1, 2
int add( int a, int b )
{
    return a + b;
}
int xuse_macro( void ) { return add( PAIR ); }
int xuse_short( void ) { return add( 3 ); }
EOF
commit "$X"
expect "Go X (multi-value call argument)" "$X" "main.go:must" "xuseShort" "xuseSpread"
expect "C X (macro argument)" "$X" "add.c:add" "xuse_short" "xuse_macro"

# ── CR #856 round 1: the edge cases CodeRabbit found, each beside its positive twin ───────────────────────────────
# K1  Rust: a const-expression generic argument `Tr<{ 2 > 1 }>` closes no angle — the list after it is read (not arity_unknown=)
# K2  C: a macro argument that expands to NO tokens (`none( EMPTY )` against `none( void )`) is not flagged; `none( 1 )` is
# K3  C: a call whose list cannot be re-read (the name and its '(' on two lines) withholds the flag and says so (calls_unread=)
# K4  Go: a method expression `V.Put( v )` passes the receiver — [min+1, max+1]; a method call `v.Put( … )` keeps [min, max]
# K5  Go: a call through a parenthesized function value `must( (*p)() )` may spread like `must( pair() )`; `must( (3) )` may not
# K6  C++: a header `int area( int )` beside an includer's `int area( int, int )` that git did NOT move is a second overload, not a
#     stale declaration: the bare name stays refused and lib.cpp:area names no decl_pair=
# K7  C++: an overload set declared in full (`scale( int )`, `scale( int, int )`, both defined) names no decl_pair=
# K8  the pre-apply preview reads the stale pair from the spliced bytes: its decl_pair= is the post-apply answer's
K="$TMP/k"; mkdir -p "$K/rs/src" "$K/c" "$K/go" "$K/cpp1" "$K/cpp2" "$K/pv"
cat >"$K/rs/src/lib.rs" <<'EOF'
pub trait Tr<const B: bool> {}
pub fn cg<T: Tr<{ 2 > 1 }>>(t: T, a: i32) -> i32 {
    a
}
pub fn kuse_short<T: Tr<true>>(t: T) -> i32 {
    cg(t)
}
pub fn kuse_ok<T: Tr<true>>(t: T) -> i32 {
    cg(t, 1)
}
EOF
cat >"$K/c/k.c" <<'EOF'
#define EMPTY
#define PAIR 1, 2
int none( void )
{
    return 0;
}
int add( int a, int b )
{
    return a + b;
}
int kuse_empty( void ) { return none( EMPTY ); }
int kuse_one( void ) { return none( 1 ); }
int kuse_split( void ) { return add
    ( PAIR ); }
int kuse_short( void ) { return add( 3 ); }
EOF
printf 'module example.com/k\n\ngo 1.21\n' >"$K/go/go.mod"
cat >"$K/go/k.go" <<'EOF'
package main

type V struct{}

func (v V) Put(n int) int {
	return n
}

func pair() (int, error) {
	return 1, nil
}

func must(v int, err error) int {
	return v
}

func kuseExprShort(v V) int {
	return V.Put(v)
}

func kuseExprOk(v V) int {
	return V.Put(v, 1)
}

func kuseCallLong(v V) int {
	return v.Put(1, 2)
}

func kuseCallOk(v V) int {
	return v.Put(1)
}

func kusePtrFn() int {
	pp := pair
	p := &pp
	return must((*p)())
}

func kuseParen() int {
	return must((3))
}
EOF
printf 'int area( int x );\n' >"$K/cpp1/lib.h"
printf '#include "lib.h"\nint area( int x, int y )\n{\n    return x * y;\n}\nint kuse_area() { return area( 1, 2 ); }\n' >"$K/cpp1/lib.cpp"
printf 'int scale( int x );\nint scale( int x, int y );\n' >"$K/cpp2/lib.h"
printf '#include "lib.h"\nint scale( int x )\n{\n    return x;\n}\nint scale( int x, int y )\n{\n    return x * y;\n}\nint kuse_scale() { return scale( 1 ) + scale( 1, 2 ); }\n' >"$K/cpp2/lib.cpp"
printf 'struct S\n{\n    int get( int a ) const;\n};\n' >"$K/pv/lib.h"
printf '#include "lib.h"\nint S::get( int a )\n{\n    return a;\n}\nint kuse_get( const S& s ) { return s.get( 1 ); }\n' >"$K/pv/lib.cpp"
printf 'int S::get( int a, int b ) const\n{\n    return a + b;\n}\n' >"$K/pv.payload"
for d in rs c go cpp1 cpp2 pv; do commit "$K/$d"; done
expect "Rust K1 (const-expression generic argument)" "$K/rs" "src/lib.rs:cg" "kuse_short" "kuse_ok"
out="$( ec "$BIN" "$K/rs" "src/lib.rs:cg" )"
if [ -z "$( attr "$out" arity_unknown )" ]; then ok "Rust K1: the list after Tr<{ 2 > 1 }> is read (no arity_unknown=)"; else no "Rust K1: arity_unknown=$( attr "$out" arity_unknown ) — the generic list end was misread"; fi
expect "C K2 (a macro argument may expand to nothing)" "$K/c" "k.c:none" "kuse_one" "kuse_empty"
expect "C K3 (a call that cannot be re-read)" "$K/c" "k.c:add" "kuse_short" "kuse_split"
out="$( ec "$BIN" "$K/c" "k.c:add" )"
if [ "$( attr "$out" calls_unread )" = 1 ]; then ok "C K3: calls_unread=1 discloses the withheld flag"; else no "C K3: calls_unread='$( attr "$out" calls_unread )', want 1"; fi
if printf '%s' "$out" | python3 -c 'import re,sys; d=sys.stdin.read(); l=re.match(r"\A(?:\s*<!--.*?-->)+",d,re.S); sys.exit(0 if l and "calls_unread=" in l.group(0) else 1)'; then ok "C K3: calls_unread= defined in the legend"; else no "C K3: calls_unread= not defined in the legend"; fi
expect "Go K4 (method expression vs method call)" "$K/go" "k.go:Put" "kuseExprShort,kuseCallLong" "kuseExprOk,kuseCallOk"
expect "Go K5 (a parenthesized function value)" "$K/go" "k.go:must" "kuseParen" "kusePtrFn"
ec "$BIN" "$K/cpp1" area >/dev/null
if [ "$( rc )" = 1 ] && grep -q ambiguous "$TMP/err"; then ok "C++ K6: an unmoved second overload keeps the bare name refused (exit 1 ambiguous)"; else no "C++ K6: bare area rc=$( rc ) — a possible overload was folded into the definition"; fi
out="$( ec "$BIN" "$K/cpp1" "lib.cpp:area" )"
if [ "$( rc )" = 0 ] && [ -z "$( attr "$out" decl_pair )" ]; then ok "C++ K6: lib.cpp:area names no decl_pair="; else no "C++ K6: lib.cpp:area rc=$( rc ) decl_pair='$( attr "$out" decl_pair )'"; fi
out="$( ec "$BIN" "$K/cpp2" "lib.cpp:scale" )"
if [ "$( rc )" = 0 ] && [ -z "$( attr "$out" decl_pair )" ]; then ok "C++ K7: an overload set declared in full names no decl_pair="; else no "C++ K7: lib.cpp:scale rc=$( rc ) decl_pair='$( attr "$out" decl_pair )' decl_pairs='$( attr "$out" decl_pairs )'"; fi
pv="$( cd "$K/pv" && "$BIN" . --no-cache --edit-check=lib.cpp:get --edit-payload="$K/pv.payload" --dry-run 2>"$TMP/err" )"; pvrc=$?
if [ "$pvrc" = 0 ] && [ "$( attr "$pv" preview )" = 1 ] && [ "$( attr "$pv" decl_pair )" = "lib.h:3" ] && [ "$( attr "$pv" decl_params )" = 1 ]; then ok "K8: the preview's decl_pair=lib.h:3 decl_params=1 is read from the spliced bytes"
else no "K8: rc=$pvrc preview=$( attr "$pv" preview ) decl_pair='$( attr "$pv" decl_pair )' decl_params='$( attr "$pv" decl_params )', want lib.h:3 / 1: $( head -c 200 "$TMP/err" )"; fi

# ── CR #856 follow-up: the two outside-diff findings of review 6100927745 ───────────────────────────────────────
# K9  C++: a default value spelling a template argument list (`Pair<int, int> p = Pair<int, int>{}`, `Fn<void(int, int)> f =
#     Fn<void(int, int)>{}`) is ONE parameter — the list is read (no arity_unknown=) and `take()` / `cbk()` are flagged; its twins
#     still split after a comparison: one a later '=' stops (`cmp( int, bool b = 1 < 2, int y = 3 )`), one the list's ')' stops
#     (`cmp2( int, bool b = 1 < 2 )`), one a declarator name after the balanced '>' stops (`fnd( int, bool b = 3 < 4,
#     IP<( 5 > 2 ), 1> q = {} )`): `cmp()` / `cmp2()` / `fnd()` flagged, one argument not
# K10 a `...` that is not the list's own tail counts no variadic: a default `"..."` (C++ `fmt()` flagged, `fmt( 1 )` not) and an
#     ellipsis inside another parameter's type (Go `run( cb func(...int), n int )`: `run( cb )` flagged, `run( cb, 1 )` not)
K9="$TMP/k9"; mkdir -p "$K9/cpp" "$K9/go"
cat >"$K9/cpp/k.cpp" <<'EOF'
template <typename A, typename B> struct Pair { A a; B b; };
int take( int x, Pair<int, int> p = Pair<int, int>{} )
{
    return x + p.a;
}
int kuse_none() { return take(); }
int kuse_one() { return take( 1 ); }
int cmp( int x, bool b = 1 < 2, int y = 3 )
{
    return x + y + b;
}
int kuse_cmp_none() { return cmp(); }
int kuse_cmp_two() { return cmp( 1, true ); }
int fmt( int n, const char* s = "..." )
{
    return n + s[0];
}
int kuse_fmt_none() { return fmt(); }
int kuse_fmt_one() { return fmt( 1 ); }
template <typename F> struct Fn { int v; };
int cbk( int x, Fn<void(int, int)> f = Fn<void(int, int)>{} )
{
    return x + f.v;
}
int kuse_cbk_none() { return cbk(); }
int kuse_cbk_one() { return cbk( 1 ); }
int cmp2( int x, bool b = 1 < 2 )
{
    return x + b;
}
int kuse_cmp2_none() { return cmp2(); }
int kuse_cmp2_one() { return cmp2( 1 ); }
template <bool B, int N> struct IP { int v; };
int fnd( int x, bool b = 3 < 4, IP<( 5 > 2 ), 1> q = {} )
{
    return x + b + q.v;
}
int kuse_fnd_none() { return fnd(); }
int kuse_fnd_one() { return fnd( 1 ); }
EOF
printf 'module example.com/k9\n\ngo 1.21\n' >"$K9/go/go.mod"
cat >"$K9/go/k.go" <<'EOF'
package main

func run(cb func(...int), n int) int {
	return n
}

func kuseRunShort(cb func(...int)) int {
	return run(cb)
}

func kuseRunOk(cb func(...int)) int {
	return run(cb, 1)
}
EOF
for d in cpp go; do commit "$K9/$d"; done
expect "C++ K9 (a default's template argument list)" "$K9/cpp" "k.cpp:take" "kuse_none" "kuse_one" base-misses
expect "C++ K9 (a default's template argument list holding parens)" "$K9/cpp" "k.cpp:cbk" "kuse_cbk_none" "kuse_cbk_one"
for sel in take cbk; do
    out="$( ec "$BIN" "$K9/cpp" "k.cpp:$sel" )"
    if [ "$( rc )" = 0 ] && [ -n "$( attr "$out" sym )" ] && [ -z "$( attr "$out" arity_unknown )" ]; then ok "C++ K9: $sel's list is read (no arity_unknown=)"
    else no "C++ K9: $sel rc=$( rc ) sym='$( attr "$out" sym )' arity_unknown='$( attr "$out" arity_unknown )' — a template comma in a default split the list"; fi
done
expect "C++ K9 twin (a comparison a later '=' stops)" "$K9/cpp" "k.cpp:cmp" "kuse_cmp_none" "kuse_cmp_two"
expect "C++ K9 twin (a comparison the list's ')' stops)" "$K9/cpp" "k.cpp:cmp2" "kuse_cmp2_none" "kuse_cmp2_one"
expect "C++ K9 twin (a comparison a declarator name stops)" "$K9/cpp" "k.cpp:fnd" "kuse_fnd_none" "kuse_fnd_one"
expect "C++ K10 (a default \"...\" is no variadic tail)" "$K9/cpp" "k.cpp:fmt" "kuse_fmt_none" "kuse_fmt_one" base-misses
expect "Go K10 (an ellipsis in another parameter's type)" "$K9/go" "k.go:run" "kuseRunShort" "kuseRunOk" base-misses

# ── CR #891 round 2: the pack `...` inside the parameter's own declarator parentheses ─────────────────────────────
# K11 a function parameter pack whose declarator is parenthesized — `T (*...cb)( int, int )`, `int (*...cb)( T )`,
#     `T (&...rs)[2]`, `int (S::*...pm)()` — is the list's variadic tail: after `int n = 0` the range is [0, unbounded], so a zero-argument
#     and a three-argument call are both accepted (each row is SEEN, then not flagged). Its twins, each a `...` that belongs
#     to a NESTED parameter-type list and so makes no variadic: a function pointer's C varargs (`void (*cb)( int, ... )`,
#     `void (*cb)( ... )`), a pack inside a template argument's function type (`Fn<void( A... )>`), and a Go function type
#     whose list starts with a pointer (`cb func(*int, ...int)`): the short call flagged, the full one not.
K11="$TMP/k11"; mkdir -p "$K11/cpp" "$K11/go"
cat >"$K11/cpp/k.cpp" <<'EOF'
int g( int a, int b ) { return a + b; }
int g1( int a ) { return a; }
struct S { int m() { return 1; } };
template <class... T> int fp( int n = 0, T (*...cb)( int, int ) )
{
    return n + int( sizeof...( cb ) );
}
int kuse_fp_none() { return fp(); }
int kuse_fp_three() { return fp( 1, g, g ); }
template <class... T> int fq( int n = 0, int (*...cb)( T ) )
{
    return n + int( sizeof...( cb ) );
}
int kuse_fq_none() { return fq(); }
int kuse_fq_three() { return fq( 1, &g1, &g1 ); }
template <class... T> int fr( int n = 0, T (&...rs)[2] )
{
    return n + int( sizeof...( rs ) );
}
int ka[2];
int kuse_fr_none() { return fr(); }
int kuse_fr_three() { return fr( 1, ka, ka ); }
template <class... T> int fm( int n = 0, int (S::*...pm)() )
{
    return n + int( sizeof...( pm ) );
}
int kuse_fm_none() { return fm(); }
int kuse_fm_three() { return fm( 1, &S::m, &S::m ); }
int fv( int n, void (*cb)( int, ... ) = nullptr )
{
    return n + ( cb != nullptr );
}
int kuse_fv_none() { return fv(); }
int kuse_fv_one() { return fv( 1 ); }
int fw( int n, void (*cb)( ... ) = nullptr )
{
    return n + ( cb != nullptr );
}
int kuse_fw_none() { return fw(); }
int kuse_fw_one() { return fw( 1 ); }
template <typename F> struct Fn { int v; };
template <class... A> int ft( int n, Fn<void( A... )> f = {} )
{
    return n + f.v;
}
int kuse_ft_none() { return ft(); }
int kuse_ft_one() { return ft( 1 ); }
EOF
printf 'module example.com/k11\n\ngo 1.21\n' >"$K11/go/go.mod"
cat >"$K11/go/k.go" <<'EOF'
package main

func run2(cb func(*int, ...int), n int) int {
	return n
}

func kuseRun2Short(cb func(*int, ...int)) int {
	return run2(cb)
}

func kuseRun2Ok(cb func(*int, ...int)) int {
	return run2(cb, 1)
}
EOF
for d in cpp go; do commit "$K11/$d"; done
# seen <label> <corpus> <selector> <caller csv>: each caller is a row of the answer — the not-flagged arm below is not vacuous
seenrows(){
    local label="$1" dir="$2" sel="$3" want="$4" out w
    out="$( ec "$BIN" "$dir" "$sel" )"
    for w in ${want//,/ }; do
        if printf '%s' "$out" | grep -q "<c n=\"$w\""; then ok "$label: $w is a row (the call was read)"; else no "$label: $w is no row of $sel — the arm would pass blind"; fi
    done
}
# fp is CodeRabbit's own spelling; its `T (` head reads as an ALL-CAPS macro entry (isMacroEntry), so it stays arity_unknown=
# — never flagged, never a guessed count. fq/fr/fm are READ (no arity_unknown=), so their not-flagged rows test the range.
for f in fp fq fr fm; do
    seenrows "C++ K11 (pack declarator ($f))" "$K11/cpp" "k.cpp:$f" "kuse_${f}_none,kuse_${f}_three"
    expect "C++ K11 (a pack declared inside its declarator parens: $f)" "$K11/cpp" "k.cpp:$f" "" "kuse_${f}_none,kuse_${f}_three"
done
for f in fq fr fm; do
    out="$( ec "$BIN" "$K11/cpp" "k.cpp:$f" )"
    if [ "$( rc )" = 0 ] && [ -n "$( attr "$out" sym )" ] && [ -z "$( attr "$out" arity_unknown )" ]; then ok "C++ K11: $f's list is read (no arity_unknown=)"
    else no "C++ K11: $f rc=$( rc ) sym='$( attr "$out" sym )' arity_unknown='$( attr "$out" arity_unknown )' — the not-flagged arm would pass on a wildcard"; fi
done
expect "C++ K11 twin (a function pointer's C varargs)" "$K11/cpp" "k.cpp:fv" "kuse_fv_none" "kuse_fv_one"
expect "C++ K11 twin (a function pointer bare ( ... ) list)" "$K11/cpp" "k.cpp:fw" "kuse_fw_none" "kuse_fw_one"
expect "C++ K11 twin (a pack inside a template argument's function type)" "$K11/cpp" "k.cpp:ft" "kuse_ft_none" "kuse_ft_one"
expect "Go K11 twin (a function type whose list starts with a pointer)" "$K11/go" "k.go:run2" "kuseRun2Short" "kuseRun2Ok"

if [ "$seen" -eq 0 ]; then no "no check ran"; fi
echo "editcheckaritycheck: $seen checks"

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
