#!/usr/bin/env bash
# rustmacroitemscheck.sh — RS-MACRO-ITEMS: Rust items written inside a brace-delimited macro invocation are indexed.
#   tokio wraps whole modules in pass-through macros (`cfg_coop! { fn poll_proceed … }`); tree-sitter reads the body as one opaque
#   token tree, so before this lane `--defs=poll_proceed` found nothing and its calls had no caller node.
#   D arms  definitions inside an item-position `name! { … }` (fixture test/rustmacroitemsfix): a fn, a struct, an impl's method
#           (scoped to its impl type), a fn inside a nested macro, a const, a fn in a macro inside an `impl` body (a method of that
#           impl) and inside a `mod` body (scoped to the module).
#   E arms  edges: the calls inside those items belong to them (--callees), and calls to them have callers (--callers).
#   N arms  negatives, each with a premise that FAILs on zero: a `macro_rules!` transcriber's items are not definitions and make no
#           edge; a DSL body that is not Rust items defines nothing.
# usage: bash test/rustmacroitemscheck.sh [BIN]   (BIN falls back to RIPWIRE_BIN, then build/ripwire)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
BIN=${1:-${RIPWIRE_BIN:-$HERE/../build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
echo "rustmacroitemscheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "rustmacroitemscheck: no binary at $BIN"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "rustmacroitemscheck: python3 required"; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/rustmacroitemscheck.XXXXXX")
trap 'rm -rf "$T"' EXIT
cp -R "$HERE/rustmacroitemsfix/." "$T/"
fail=0
ask() {
    local verb=$1 sym=$2 out rc
    out=$( cd "$T" && "$BIN" "$T" "--$verb=$sym" --no-cache --legend=compact </dev/null 2>/dev/null )
    rc=$?
    # --defs exits 1 on found="0" and still prints its schema: only a crash or a schema-less answer is a failed run
    if [ "$rc" -gt 1 ] || ! printf '%s' "$out" | grep -q 'schema='; then printf 'FAILED-RUN'; return; fi
    printf '%s' "$out"
}
# rows NAME PATH: how many <s>/<d> rows name NAME (exactly, or as Scope::NAME) at PATH; -1 on a failed run
rows() {
    python3 -I -c '
import re,sys
name,path=sys.argv[1],sys.argv[2]
doc=sys.stdin.read()
if doc=="FAILED-RUN": print(-1); sys.exit()
n=0
for m in re.finditer(r"<[a-z]+ [^>]*>",doc):
    t=m.group(0)
    nm=re.search(r" n=\"([^\"]*)\"",t); p=re.search(r" p=\"([^\":]*)",t)
    if nm and p and p.group(1)==path and nm.group(1)==name: n+=1
print(n)' "$1" "$2"
}
# want ID VERB SYM NAME PATH OP: the answer to --VERB=SYM holds a row NAME at PATH (OP=ge1) or none (OP=eq0)
want() {
    local id=$1 verb=$2 sym=$3 name=$4 path=$5 op=$6 n good=no
    n=$( ask "$verb" "$sym" | rows "$name" "$path" )
    case "$op:$n" in
        ge1:-1|eq0:-1) ;;
        ge1:0) ;;
        ge1:*) good=yes ;;
        eq0:0) good=yes ;;
    esac
    if [ "$good" = yes ]; then echo "PASS $id (--$verb=$sym: $n row(s) $name at $path)"
    else echo "FAIL $id --$verb=$sym: $n row(s) $name at $path, want $op"; fail=1; fi
}
L=src/lib.rs
G=src/neg.rs
# ---- D: definitions
want D1.fn        defs poll_proceed        poll_proceed            $L ge1
want D2.struct    defs Budget              Budget                  $L ge1
want D3.method    defs decrement           Budget::decrement       $L ge1
want D4.nested    defs register_waker      register_waker          $L ge1
want D5.const     defs BUDGET_LIMIT        BUDGET_LIMIT            $L ge1
want D6.implbody  defs spin                Engine::spin            $L ge1
want D7.modbody   defs deep_item           inner::deep_item        $L ge1
# ---- E: edges
want E1.callees   callees poll_proceed     register_waker          $L ge1
want E2.callees   callees poll_proceed     budget_helper           $L ge1
want E3.method    callees Budget::decrement check_left             $L ge1
want E4.nested    callees register_waker   wake_inner              $L ge1
want E5.callers   callers register_waker   poll_proceed            $L ge1
want E6.implbody  callers poll_proceed     Engine::spin            $L ge1
want E7.caller    callers Engine::spin     driver                  $L ge1
want E8.modbody   callees inner::deep_item budget_helper           $L ge1
# ---- N: a macro_rules! transcriber and a DSL body define nothing (premise: the same file is indexed and its callee is found)
want N0.premise   callers template_callee  neg_driver              $G ge1
want N1.template  defs template_fn         template_fn             $G eq0
want N2.template  callers template_callee  template_fn             $G eq0
want N3.dsl       defs ghost_dsl           ghost_dsl               $G eq0
if [ "$fail" = 0 ]; then echo "rustmacroitemscheck: PASS"; else echo "rustmacroitemscheck: FAIL"; fi
exit "$fail"
