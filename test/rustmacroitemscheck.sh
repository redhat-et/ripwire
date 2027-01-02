#!/usr/bin/env bash
# rustmacroitemscheck.sh — RS-MACRO-ITEMS: Rust items written inside a brace-delimited macro invocation are indexed.
#   tokio wraps whole modules in pass-through macros (`cfg_coop! { fn poll_proceed … }`); tree-sitter reads the body as one opaque
#   token tree, so before this lane `--defs=poll_proceed` found nothing and its calls had no caller node.
#   D arms  definitions inside an item-position `name! { … }` (fixture test/rustmacroitemsfix): a fn, a struct, an impl's method
#           (scoped to its impl type), a fn inside a nested macro, a const, a fn in a macro inside an `impl` body (a method of that
#           impl) and inside a `mod` body (scoped to the module).
#   E arms  edges: the calls inside those items belong to them (--callees), and calls to them have callers (--callers).
#   K arms  kinds: a fn a macro writes into an `impl` body is a method, one it writes into a `mod` body a fn.
#   T arms  cfg twins are one definition: a plain `#[cfg]` fn beside its `cfg_not_*!` twin, two macro twins, a cfg_if's two arms and a
#           labelled variant macro's two arms each keep ONE definition, and the caller's edge stays resolved (no `~s` split label).
#   W arm   --whereis over a second branch: the same unchanged line is kind="def" on HEAD and on the branch (the history-blob path
#           runs the same macro re-read as the index).
#   N arms  negatives, each with a premise that FAILs on zero: a `macro_rules!` transcriber's items are not definitions and make no
#           edge; a DSL body that reads as items up to its last line defines nothing (premise: the same macro over clean items
#           defines its fn); a `=>` arm body defines nothing (premise: its call is read); a macro inside a fn body defines nothing
#           (premise: its call belongs to the host).
# usage: bash test/rustmacroitemscheck.sh [BIN]   (BIN falls back to RIPWIRE_BIN, then build/ripwire)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/lib/clean-env.sh"   # arm T builds a throwaway git repo: no inherited GIT_DIR/agent homes
BIN=${1:-${RIPWIRE_BIN:-$HERE/../build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
if [ -n "$BIN" ] && [ -x "$BIN" ]; then . "$HERE/lib/binlive.sh"; binlive_or_exit "$BIN" rustmacroitemscheck; fi   # a binary that cannot run fails every arm: stop before them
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
# matches REGEX: how many times the answer on stdin matches REGEX; -1 on a failed run
matches() {
    python3 -I -c '
import re,sys
doc=sys.stdin.read()
print(-1 if doc=="FAILED-RUN" else len(re.findall(sys.argv[1],doc)))' "$1"
}
# verdict ID WHAT N OP: PASS when N is >= 1 (ge1) or exactly 0 (eq0); a failed run (-1) FAILs both
verdict() {
    local id=$1 what=$2 n=$3 op=$4 good=no
    case "$op:$n" in
        ge1:-1|eq0:-1|ge1:0) ;;
        ge1:*) good=yes ;;
        eq0:0) good=yes ;;
    esac
    if [ "$good" = yes ]; then echo "PASS $id ($what: $n)"
    else echo "FAIL $id $what: $n, want $op"; fail=1; fi
}
# has ID VERB SYM REGEX OP: the answer to --VERB=SYM matches REGEX (ge1) or never (eq0)
has() {
    verdict "$1" "--$2=$3 ~ /$4/" "$( ask "$2" "$3" | matches "$4" )" "$5"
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
W=src/twins.rs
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
# ---- K: the kind a macro body's fn takes is its place's (an impl body's method, a mod body's fn)
has  K1.implbody  defs spin                '<d n="Engine::spin" t="method"'        ge1
has  K2.modbody   defs deep_item           '<d n="inner::deep_item" t="fn"'        ge1
# ---- T: cfg twins are one definition and the caller's edge stays resolved
for twin in plain_twin both_twin arm_twin label_twin; do
    want "T.$twin.caller"  callers "$twin"   twin_driver             $W ge1
    has  "T.$twin.onedef"  callers "$twin"   '<callers [^>]*defs="1"'                   ge1
    has  "T.$twin.nosplit" callers "$twin"   'of_def="[^"]*~'                           eq0
done
# ---- W: --whereis labels the same unchanged macro-body def line kind="def" on HEAD and on another branch
if command -v git >/dev/null 2>&1; then
    H="$T/hist"
    mkdir -p "$H"
    cp -R "$HERE/rustmacroitemsfix/." "$H/"
    ( cd "$H" && git init -q . && git config user.email g@e && git config user.name g && git add -A && git commit -qm base \
        && git checkout -q -b other && printf '// touched on the branch\n' >> src/lib.rs && git add -A && git commit -qm other \
        && git checkout -q - ) >/dev/null 2>&1
    wh=$( cd "$H" && "$BIN" "$H" --whereis=poll_proceed --no-cache --legend=compact </dev/null 2>/dev/null )
    [ -n "$wh" ] && printf '%s' "$wh" | grep -q 'schema=' || wh=FAILED-RUN
    verdict W0.premise "--whereis=poll_proceed: hits on the branch" "$( printf '%s' "$wh" | matches '<hit ref="other"' )" ge1
    verdict W1.headdef "--whereis=poll_proceed: HEAD def at l=23" "$( printf '%s' "$wh" | matches '<hit ref="HEAD"[^>]* l="23" kind="def"' )" ge1
    verdict W2.refdef  "--whereis=poll_proceed: branch def at l=23" "$( printf '%s' "$wh" | matches '<hit ref="other"[^>]* l="23" kind="def"' )" ge1
else
    echo "FAIL W git is required for the --whereis arm"; fail=1
fi
# ---- N: a macro_rules! transcriber, a DSL body, an arm body and a fn-body macro define nothing (each premise FAILs on zero)
want N0.premise   callers template_callee  neg_driver              $G ge1
want N1.template  defs template_fn         template_fn             $G eq0
want N2.template  callers template_callee  template_fn             $G eq0
want N3.premise   defs ghost_ok            ghost_ok                $G ge1
want N3.dsl       defs ghost_dsl           ghost_dsl               $G eq0
has  N4.premise   callers load_all         'n="&lt;file-scope&gt;"'                    ge1
want N4.armbody   defs list_users          list_users              $G eq0
want N4.armtype   defs Payload             Payload                 $G eq0
want N5.premise   callers inner_call       host                    $G ge1
want N5.fnbody    defs not_item_pos        not_item_pos            $G eq0
# ---- R: review 1080 — a block statement defines nothing, a `(`-less labelled group still holds items, a test module's macro
# items are test code (each premise FAILs on zero)
R=src/review1080.rs
has  R1.premise   callers block_callee     'n="&lt;file-scope&gt;"'                    ge1
want R1.block     defs ghost_block         ghost_block             $R eq0
want R2.labelled  defs OnlyType            OnlyType                $R ge1
want R3.premise   defs macro_test_helper   tests::macro_test_helper $R ge1
mapIT=$( cd "$T" && "$BIN" "$T" --no-cache --ignore-tests --legend=compact </dev/null 2>/dev/null ) || mapIT=FAILED-RUN
verdict R3.control "--ignore-tests map: the rows of prod fn block_callee" "$( printf '%s' "$mapIT" | matches 'n="block_callee"' )" ge1
verdict R3.direct  "--ignore-tests map: rows of direct_test_helper" "$( printf '%s' "$mapIT" | matches 'n="direct_test_helper"' )" eq0
verdict R3.macro   "--ignore-tests map: rows of macro_test_helper" "$( printf '%s' "$mapIT" | matches 'n="macro_test_helper"' )" eq0
if [ "$fail" = 0 ]; then echo "rustmacroitemscheck: PASS"; else echo "rustmacroitemscheck: FAIL"; fi
exit "$fail"
