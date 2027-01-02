#!/usr/bin/env bash
# singledefcheck.sh — H6 (capture-audit 2026-09-04, lens 6 F2/F3): a verb that reads exactly ONE definition
# must never answer a bare FIRST PICK for a name that has several.
#
# THE DEFECT. `--lego=size` — 6 definitions across 4 files — resolved through resolveFocus's lowest-id pick
# and printed `<iface n="size" p="src/infra/dynamic_map.hpp" implementors="0">`, with nothing on the row to
# say a pick had happened. A genuine "this interface has no implementors" and a "you got the wrong `size`"
# zero rendered identically, and the reader had no way to tell which they were holding. Its siblings over
# the SAME resolver had already decided the question two different but honest ways:
#
#   REFUSE  — --slice ("a slice reads exactly ONE body, so an ambiguous selector is refused, never silently
#             narrowed"), --edit-check, and the three edit verbs: list every definition, name the
#             `file:name` / `@FILE:LINE` disambiguator, exit non-zero.
#   DISCLOSE— --owners (`defs="6"`), --layout (`defs="4"`), --field-affinity (`structs="2" shown="2"` — it
#             models every match rather than picking one): answer, but carry the count so the reader can see
#             a pick was made.
#
# Either is honest. A bare first-pick is not. THE PROPERTY THIS GATE ASSERTS is therefore the disjunction:
# for a name with N>1 definitions, every single-definition verb either exits non-zero naming N (and the
# disambiguator), or emits a count attribute equal to N. `--lego` satisfied neither before this gate.
#
# The fixture is built here (two headers defining the SAME struct name and the SAME function name), so N is
# a property of the fixture and not of whatever the repo happens to contain today. It is git-init'ed because
# --owners is a history verb, and it lives in a temp dir because the edit-verb arms are refusals that must
# be shown NOT to write.
#
# RED-FIRST: arm (lego) fails on the pre-fix binary — exit 0, no defs= and no refusal. Every other arm
# passes before and after; they are here because the property is the family's, not --lego's.
#
# Usage:  bash test/singledefcheck.sh [BIN]   |   RIPWIRE_BIN=build_base/ripwire bash test/…
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "singledefcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
R="$TMP/repo"; mkdir -p "$R"

cat > "$R/one.h" <<'EOF'
#pragma once
struct Box
{
    int  wide;
    int  tall;
    virtual double area() const = 0;
    virtual ~Box() = default;
};
struct WideBox : Box { double area() const { return 1.0; } };
inline int size( int q ) { return q + 1; }
EOF

cat > "$R/two.h" <<'EOF'
#pragma once
struct Box
{
    double deep;
    double high;
    virtual double area() const = 0;
    virtual ~Box() = default;
};
struct DeepBox : Box { double area() const { return 2.0; } };
inline int size( double q ) { return int( q ) + 2; }
EOF

# Two translation units, one per header: the same struct name and the same function name are defined twice
# WITHOUT a redefinition, and each Box gets two field-touching functions so --field-affinity models both
# (its own min_fns floor is 2 — a struct one function touches is not an affinity question).
cat > "$R/use_one.cpp" <<'EOF'
#include "one.h"
int spanOne( const Box& b ) { return b.wide + b.tall; }
int areaOne( const Box& b ) { return b.tall * b.wide; }
int useOne() { return size( 1 ) + spanOne( *(Box*)0 ) + areaOne( *(Box*)0 ); }
EOF

cat > "$R/use_two.cpp" <<'EOF'
#include "two.h"
double spanTwo( const Box& b ) { return b.deep + b.high; }
double areaTwo( const Box& b ) { return b.high * b.deep; }
double useTwo() { return size( 2.0 ) + spanTwo( *(Box*)0 ) + areaTwo( *(Box*)0 ); }
EOF

printf 'payload\n' > "$TMP/payload.txt"

( cd "$R" && git init -q . && git add -A && git -c user.email=t@t -c user.name=t commit -qm init ) >/dev/null 2>&1

N=2   # both `Box` and `size` are defined exactly twice, by construction above

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== the DISCLOSE branch: a count attribute equal to N on the answer ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
discloses(){ # $1 = label, $2 = attribute name, $3.. = args
    local label="$1" attr="$2"; shift 2
    local out; out="$( "$BIN" "$R" "$@" --no-cache 2>/dev/null )"
    if printf '%s' "$out" | grep -qF "$attr=\"$N\""; then
        ok "$label: carries $attr=\"$N\""
    else
        no "$label: no $attr=\"$N\" — a first pick with no count reads as a complete answer: $( printf '%s' "$out" | head -c 300 )"
    fi
}
discloses "--lego=Box"            defs    --lego=Box
discloses "--layout=Box"          defs    --layout=Box
discloses "--owners=Box"          defs    --owners=Box
discloses "--field-affinity=Box"  structs --field-affinity=Box

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== the REFUSE branch: exit non-zero, name N, name the file:name disambiguator ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
refuses(){ # $1 = label, $2.. = args
    local label="$1"; shift
    local out; out="$( "$BIN" "$R" "$@" --no-cache 2>&1 1>/dev/null )"; local rc=$?
    if [ "$rc" -eq 0 ]; then
        no "$label: exit 0 on an ambiguous selector (expected a refusal)"
        return
    fi
    if printf '%s' "$out" | grep -qE "(^|[^0-9])$N( |-)" && printf '%s' "$out" | grep -qF "one.h"; then
        ok "$label: refuses naming $N definitions and a file-qualified retry"
    else
        no "$label: refusal names neither the count nor a qualified retry: $out"
    fi
}
refuses "--slice=size"                  --slice=size
refuses "--edit-check=size"             --edit-check=size
refuses "--replace-symbol-body=size"    --replace-symbol-body=size --edit-payload="$TMP/payload.txt"
refuses "--insert-before-symbol=size"   --insert-before-symbol=size --edit-payload="$TMP/payload.txt"
refuses "--insert-after-symbol=size"    --insert-after-symbol=size  --edit-payload="$TMP/payload.txt"

# the refusals must not have written anything
if [ -z "$( cd "$R" && git status --porcelain )" ]; then
    ok "the edit-verb refusals wrote nothing (git status clean)"
else
    no "an edit-verb refusal modified the tree: $( cd "$R" && git status --porcelain )"
fi

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== the negative: an UNAMBIGUOUS name is not reported as ambiguous ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
OUT="$( "$BIN" "$R" --lego=WideBox --no-cache 2>/dev/null )"
if printf '%s' "$OUT" | grep -qF 'defs="1"'; then
    ok "--lego=WideBox (one definition): defs=\"1\""
else
    no "--lego=WideBox: expected defs=\"1\": $( printf '%s' "$OUT" | head -c 300 )"
fi
"$BIN" "$R" --slice=useOne --no-cache >/dev/null 2>&1 \
  && ok "--slice=useOne (one definition): still answers" \
  || no "--slice=use: an unambiguous selector must not be refused"

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== a prototype is not a second definition: one bodied definition + its bodyless declaration slices the body ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
# A C prototype in a header and the body in the .c are ONE function: the slice reads the body (p= names core.c), on the CLI
# and over MCP, instead of refusing "matches 2 definitions". Its negative is the REFUSE arm above: two BODIED `size`s still
# refuse on both surfaces (the MCP arm below checks that too), so the fold cannot have widened into a first pick.
P="$TMP/proto"; mkdir -p "$P" || exit 2
printf 'int target( int x );\n' > "$P/core.h"
printf '#include "core.h"\nint target( int x )\n{\n    int y = x * 2;\n    return y + 1;\n}\n' > "$P/core.c"
printf '#include "core.h"\nint use_it( void ) { return target( 3 ); }\n' > "$P/use.c"
proto_ok=0
OUT="$( "$BIN" "$P" --slice=target --no-cache 2>"$TMP/proto.err" )"; rc=$?
if [ "$rc" = 0 ] && printf '%s' "$OUT" | grep -qE '<slice sym="target" p="core.c:2"' && [ ! -s "$TMP/proto.err" ]; then
    proto_ok=$(( proto_ok + 1 )); ok "--slice=target (core.h prototype + core.c body): slices the body at core.c:2"
else
    no "--slice=target with a prototype beside its body (rc=$rc): $( head -c 300 "$TMP/proto.err" ) $( printf '%s' "$OUT" | head -c 200 )"
fi
mcpslice(){ # $1 = root, $2 = symbol: the text of one MCP tools/call of `slice`
    python3 - "$BIN" "$1" "$2" <<'PY'
import json, subprocess, sys
binp, path, sym = sys.argv[1:4]
req = [{"jsonrpc": "2.0", "id": 1, "method": "initialize"},
       {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "slice", "arguments": {"path": path, "symbol": sym}}}]
p = subprocess.run([binp, "--mcp", "--no-cache"], input="".join(json.dumps(r) + "\n" for r in req), capture_output=True, text=True)
for line in p.stdout.splitlines():
    try:
        r = json.loads(line)
    except ValueError:
        continue
    if r.get("id") == 2:   # a refusal is a JSON-RPC error (its message), an answer the result's text
        res = r.get("result", {})
        sys.stdout.write("ERROR " + r["error"].get("message", "") if "error" in r else "".join(c.get("text", "") for c in res.get("content", [])))
PY
}
M="$( mcpslice "$P" target )"
if printf '%s' "$M" | grep -qE '<slice sym="target" p="core.c:2"' && ! printf '%s' "$M" | grep -q 'matches 2 definitions'; then
    proto_ok=$(( proto_ok + 1 )); ok "MCP slice symbol=target: slices the body at core.c:2"
else
    no "MCP slice symbol=target with a prototype beside its body: $( printf '%s' "$M" | head -c 300 )"
fi
M="$( mcpslice "$R" size )"
if printf '%s' "$M" | grep -q "matches $N definitions"; then
    proto_ok=$(( proto_ok + 1 )); ok "MCP slice symbol=size (two bodied definitions): still refused, naming $N"
else
    no "MCP slice symbol=size: two bodied definitions must still refuse: $( printf '%s' "$M" | head -c 300 )"
fi
[ "$proto_ok" -ge 3 ] || no "prototype fold: only $proto_ok of 3 arms held"

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== the fold is for ONE symbol: a declaration of the same function folds, a contract and its implementation do not ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
# The fold reads defattrib.h's definition-group rule (the one --defs / --callers / --path read). FOLD: an in-class declaration
# and its out-of-class body, TS overload signatures and their implementation, an extern "C" declaration and its definition, a
# qualified selector on a method with its own declaration. REFUSE, exactly as before the fold: a pure virtual beside one
# override, a Go interface method beside its implementation, a Java interface method beside its implementation, and an
# abstract method beside a different overload of the same name. Each on the CLI and over MCP.
F="$TMP/foldfx"; mkdir -p "$F/cpp" "$F/go" "$F/java" "$F/ts" || exit 2
cat > "$F/cpp/w.h" <<'EOF'
class Widget {
public:
    int method(int a);
    virtual int vf() = 0;
};
class Impl : public Widget {
public:
    int vf() override;
};
EOF
cat > "$F/cpp/w.cpp" <<'EOF'
#include "w.h"
int Widget::method(int a) { return a; }
int Impl::vf() { return 7; }
extern "C" int cfun(int x);
extern "C" int cfun(int x) { return x; }
EOF
printf 'package g\ntype Shaper interface { Perim() int }\ntype Sq struct{ s int }\nfunc (q Sq) Perim() int { return 4 * q.s }\n' > "$F/go/g.go"
cat > "$F/java/J.java" <<'EOF'
interface JShape { int jarea(); }
class JSq implements JShape { public int jarea() { return 4; } }
abstract class Base { abstract int tmpl(); int tmpl(int a) { return a; } }
EOF
cat > "$F/ts/o.ts" <<'EOF'
export function tsover(a: string): string;
export function tsover(a: number): number;
export function tsover(a: any): any { return a; }
EOF
fold_ok=0; refuse_ok=0
check_fold(){ # $1 = tree, $2 = selector, $3 = the p= the slice must read
    local out m rc
    out="$( "$BIN" "$F/$1" --slice="$2" --no-cache 2>"$TMP/fold.err" )"; rc=$?
    m="$( mcpslice "$F/$1" "$2" )"
    if [ "$rc" = 0 ] && printf '%s' "$out" | grep -qF "p=\"$3\"" && [ ! -s "$TMP/fold.err" ] && printf '%s' "$m" | grep -qF "p=\"$3\"" \
       && ! printf '%s' "$m" | grep -q '^ERROR'; then
        fold_ok=$(( fold_ok + 1 )); ok "fold: $1 --slice=$2 reads the one body at $3 (CLI and MCP)"
    else
        no "fold: $1 --slice=$2 (rc=$rc): $( head -c 200 "$TMP/fold.err" ) $( printf '%s' "$out" | head -c 160 ) / MCP: $( printf '%s' "$m" | head -c 200 )"
    fi
}
check_refuse(){ # $1 = tree, $2 = selector, $3 = how many definitions the refusal names
    local m rc
    "$BIN" "$F/$1" --slice="$2" --no-cache >"$TMP/ref.out" 2>"$TMP/ref.err"; rc=$?
    m="$( mcpslice "$F/$1" "$2" )"
    if [ "$rc" != 0 ] && [ ! -s "$TMP/ref.out" ] && grep -qF "'$2' matches $3 definitions" "$TMP/ref.err" \
       && printf '%s' "$m" | grep -q "^ERROR.*matches $3 definitions"; then
        refuse_ok=$(( refuse_ok + 1 )); ok "refuse: $1 --slice=$2 names $3 definitions, never folded into one (CLI and MCP)"
    else
        no "refuse: $1 --slice=$2 (rc=$rc) folded across symbols: $( head -c 200 "$TMP/ref.err" ) $( head -c 160 "$TMP/ref.out" ) / MCP: $( printf '%s' "$m" | head -c 200 )"
    fi
}
check_fold   cpp  method   w.cpp:2
check_fold   cpp  cfun     w.cpp:5
check_fold   ts   tsover   o.ts:3
check_fold   cpp  Impl::vf w.cpp:3
check_refuse cpp  vf       3
check_refuse go   Perim    2
check_refuse java jarea    2
check_refuse java tmpl     2
[ "$fold_ok" = 4 ] && [ "$refuse_ok" = 4 ] && ok "fold scope: 4 of 4 same-symbol folds, 4 of 4 cross-symbol refusals" \
    || no "fold scope: $fold_ok of 4 folds, $refuse_ok of 4 refusals held"

# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== an unparsed parameter list folds only when it is the body's own: a function-pointer overload still refuses ==="
# ══════════════════════════════════════════════════════════════════════════════════════════════════════════
# CodeRabbit #1238: the identity rule leaves a function-pointer parameter list Unproven WITHOUT comparing it, and an untied
# declaration is set aside — so `int target(int (*cb)(int));` beside `int target(int x) { … }` (two overloads) sliced the int
# body. RED on b2c329caf: fpover sliced a.cpp:2. The negative controls are the same function's own prototype, once spelled
# as the body spells it and once with the declarator name dropped: both still fold into the body.
mkdir -p "$F/fpover" "$F/fpsame" "$F/fpanon" || exit 2
printf 'int target(int (*cb)(int));\nint target(int x) { return x; }\nint use() { return target(1); }\n' > "$F/fpover/a.cpp"
printf 'int target(int (*cb)(int));\nint target(int (*cb)(int)) { return cb(1); }\nint use() { return target(nullptr); }\n' > "$F/fpsame/a.cpp"
printf 'int target(int (*)(int));\nint target(int (*fn)(int)) { return fn(1); }\nint use() { return target(nullptr); }\n' > "$F/fpanon/a.cpp"
fold_ok=0; refuse_ok=0
check_refuse fpover target 2
check_fold   fpsame target a.cpp:2
check_fold   fpanon target a.cpp:2
[ "$refuse_ok" = 1 ] && [ "$fold_ok" = 2 ] && ok "function-pointer lists: 1 of 1 overload refusals, 2 of 2 own-prototype folds" \
    || no "function-pointer lists: $refuse_ok of 1 overload refusals, $fold_ok of 2 own-prototype folds held"

echo
[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
