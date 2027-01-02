#!/usr/bin/env bash
# rustmacropathcheck.sh — RUST-MACRO-PATH and RUST-REEXPORT-DUP (#610): Rust edges a written path or a `use` proves.
#   M arms  a macro invocation binds by its path's last segment and through a `use … as` alias (fixture test/rustmacropathfix/macro, a
#           two-crate workspace): `define_thing!(Alpha)` through `use crate::__define_thing as define_thing;`, `crate::__define_thing!(Beta)`,
#           `$crate::other_thing!` inside a `macro_rules!` transcriber, a file-scope `define_thing! { Epsilon }` (a use site, no caller
#           node), and the same three shapes from a second workspace crate (`thing_core::__define_thing!`, axum's
#           `use axum_core::__define_rejection as define_rejection;`). M0 is the bare twin that bound before.
#   N arms  negatives: an outside crate's macro path (`serde_json::json!`, `use serde_json::json as sj; sj!`, `other_crate::__define_thing!`)
#           never binds the in-tree namesake. Each counts its premise (the site is read, under the target's name) and FAILs on zero.
#   L arms  the transcriber scan skips raw strings (`r#"…"#`), nested block comments and a `'"'` char literal (CodeRabbit #627): a
#           `$crate::ghost!` inside one is no call, and the real call after it is still read (premise, FAILs on zero). L4: a string
#           continuation (`"a \<newline> b"`) counts its newline, so the call after it reports its own line (CodeRabbit #633).
#   S arms  a renamed FUNCTION import (`use crate::things::helper_fn as local_mac;`) beside a macro of the alias's name, a same-file
#           `macro_rules! local_mac` or a #[macro_export] one (CodeRabbit #633): Rust keeps the namespaces apart, so the site binds the
#           macro, never the function the `use` renames.
#   X arms  #610 (fixture by @soarkit, test/rustmacropathfix/rx-*): a `pub use` that resolves outside the tree carries no class, and two
#           re-exports of the SAME class agree, so `make()`'s `crate::facade::Config` types `c.get()` (proven); two re-exports of DIFFERENT
#           in-tree classes stay ambiguous (both rows by name, none proven; premise: two Config::get rows).
#   A arms  RUST-MACRO-ARGS (fixture test/rustmacropathfix/args): a call written inside a macro invocation's arguments is a call of the
#           enclosing function: `assert_eq!(probe(), 1)`, `format!("{}", render())`, `vec![probe(), 2]`, a `self.` call, a call on a
#           later line than the macro's name (its own line), the block arm of a user macro (`tap!(self, mut this => { … })`, with the
#           macro nested in it, and the method call on the macro-bound `this` hedged via=name), a struct-expression arm body
#           (`remap!(self, this => Engine { … })`) and the first argument of a `matches!` nested in an `assert!`.
#   B arms  negatives, each beside a premise that counts what the same answer DID read (FAILs on zero): a `quote!` body, a DSL body
#           in braces, in parentheses and with a call-shaped word between commas, `stringify!`, a `macro_rules!` definition's transcriber, `cfg!(any(…))` and the pattern
#           argument of `matches!` emit no call.
#   C arms  the re-read's nesting bound (kMacroArgNestingDepth 16): a call under 3 nested macros is read; under 20 it is not, and the
#           file is disclosed in --skipped as why="extract-partial". The file is generated here, never committed.
# usage: bash test/rustmacropathcheck.sh [BIN]   (BIN falls back to RIPWIRE_BIN, then build/ripwire)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
BIN=${1:-${RIPWIRE_BIN:-$HERE/../build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
if [ -n "$BIN" ] && [ -x "$BIN" ]; then . "$HERE/lib/binlive.sh"; binlive_or_exit "$BIN" rustmacropathcheck; fi   # a binary that cannot run fails every arm: stop before them
echo "rustmacropathcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "rustmacropathcheck: no binary at $BIN"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "rustmacropathcheck: python3 required"; exit 2; }
FX=$HERE/rustmacropathfix
T=$(mktemp -d "${TMPDIR:-/tmp}/rustmacropathcheck.XXXXXX")
trap 'rm -rf "$T"' EXIT
fail=0
# the fixtures are copied out, so a run never writes beside the committed files
cp -R "$FX/." "$T/"
M=$T/macro
# ask ROOT VERB SYM: the answer, or FAILED-RUN when the run exits nonzero or prints no schema
ask() {
    local root=$1 verb=$2 sym=$3 out rc
    out=$( cd "$root" && "$BIN" "$root" "--$verb=$sym" --no-cache --legend=compact </dev/null 2>/dev/null )
    rc=$?
    if [ "$rc" != 0 ] || ! printf '%s' "$out" | grep -q 'schema='; then printf 'FAILED-RUN'; return; fi
    printf '%s' "$out"
}
# classify PATH NAME: the <s> row at PATH named NAME is proven (no via), name (via="name") or none
classify() {
    python3 -I -c '
import re,sys
path,name=sys.argv[1],sys.argv[2]
doc=sys.stdin.read()
if doc=="FAILED-RUN" or "schema=" not in doc: print("failed-run"); sys.exit()
d=re.search(r" defs=\"([0-9]+)\"",doc)
if not d or d.group(1)=="0": print("no-caller"); sys.exit()
got="none"
for m in re.finditer(r"<s [^>]*>",doc):
    t=m.group(0)
    n=re.search(r" n=\"([^\"]*)\"",t); p=re.search(r" p=\"([^\":]*)",t)
    if n and p and p.group(1)==path and (n.group(1)==name or n.group(1).endswith("::"+name)):
        got="name" if " via=\"name\"" in t else "proven"
print(got)' "$1" "$2"
}
# row ID ROOT VERB SYM PATH NAME WANT   WANT: proven | name | none | present (proven or name)
row() {
    local id=$1 root=$2 verb=$3 sym=$4 path=$5 name=$6 want=$7 got good=no
    got=$( ask "$root" "$verb" "$sym" | classify "$path" "$name" )
    case "$want:$got" in
        present:proven|present:name) good=yes ;;
        *) [ "$got" = "$want" ] && good=yes ;;
    esac
    if [ "$good" = yes ]; then echo "PASS $id ($got)"; else echo "FAIL $id --$verb=$sym -> $path:$name want $want got $got"; fail=1; fi
}
# site ROOT SYM P: how many --uses=SYM rows sit at P (file:line); FAILED-RUN prints -1
site() {
    local out
    out=$( ask "$1" uses "$2" )
    if [ "$out" = "FAILED-RUN" ]; then printf -- '-1'; return; fi
    printf '%s' "$out" | grep -oE "<u [^>]* p=\"$3\"" | grep -c .
}
# usesite ID ROOT SYM P: --uses=SYM lists the site P
usesite() {
    local n
    n=$( site "$2" "$3" "$4" )
    if [ "$n" -ge 1 ]; then echo "PASS $1 (--uses=$3 lists $4)"; else echo "FAIL $1 --uses=$3 does not list $4 (n=$n)"; fail=1; fi
}
# premise ID ROOT SYM P: a negative arm's premise — the outside-path site is read, under the in-tree macro's name; FAIL on zero
premise() {
    local n
    n=$( site "$2" "$3" "$4" )
    if [ "$n" -ge 1 ]; then echo "PASS $1.premise (sites=$n)"; else echo "FAIL $1.premise --uses=$3 lists no site at $4: the negative arm saw nothing"; fail=1; fi
}

MD=thing_core/src/macros.rs
# ---- M: in-crate paths and aliases (thing_core/src/user.rs)
row     M0.bare        "$M" callees gamma        $MD __define_thing present
row     M1.alias       "$M" callees alpha        $MD __define_thing present
row     M2.cratepath   "$M" callees beta         $MD __define_thing present
row     M3.dollarcrate "$M" callers other_thing  $MD wrap_thing     present
usesite M4.filescope   "$M" __define_thing thing_core/src/user.rs:19
# ---- M: another workspace crate's path and alias (app/src/lib.rs)
row     M5.crossalias  "$M" callees app_alias    $MD __define_thing present
row     M6.crosspath   "$M" callees app_path     $MD __define_thing present
usesite M7.crossfile   "$M" __define_thing app/src/lib.rs:16
# ---- N: outside-crate macro paths (thing_core/src/ext.rs, app/src/lib.rs) never bind the in-tree namesake
premise N1 "$M" json thing_core/src/ext.rs:5
row     N1.extpath     "$M" callees ext_path     $MD json           none
premise N2 "$M" json thing_core/src/ext.rs:10
row     N2.extalias    "$M" callees ext_alias    $MD json           none
premise N3 "$M" __define_thing thing_core/src/ext.rs:15
row     N3.extcrate    "$M" callees ext_other    $MD __define_thing none
premise N4 "$M" json app/src/lib.rs:12
row     N4.crossext    "$M" callees app_ext      $MD json           none
# ---- L: the transcriber scan's literals and comments (CodeRabbit #627). L1-L3 first check the scan reached past the literal (the real
#      `$crate::other_thing!` after it is a caller row), then that nothing inside it is a call: `ghost` has no caller at all.
row     L1.premise     "$M" callers other_thing  $MD raw_quiet      present
row     L2.premise     "$M" callers other_thing  $MD nest_quiet     present
row     L3.charquote   "$M" callers other_thing  $MD char_quiet     present
ghost=$( ask "$M" callers ghost )
ghostrows=$( printf '%s' "$ghost" | grep -oE '<s [^>]*p="thing_core/src/macros.rs[^>]*>' | grep -c . )
if printf '%s' "$ghost" | grep -q 'schema=' && [ "$ghostrows" = 0 ]; then echo "PASS L1L2.ghost (no caller reads a call inside a raw string or nested comment)"
else echo "FAIL L1L2.ghost --callers=ghost lists $ghostrows macros.rs row(s): a call inside a literal or comment was read"; fail=1; fi

usesite L4.contline    "$M" other_thing thing_core/src/macros.rs:78

# ---- S: a renamed function import beside a macro of the alias's name (CodeRabbit #633; thing_core/src/shadow.rs)
row     S1.localmac    "$M" callees calls_local    thing_core/src/shadow.rs local_mac    present
row     S1.nofn        "$M" callees calls_local    thing_core/src/things.rs helper_fn    none
row     S2.exportmac   "$M" callees calls_exported $MD                      exported_mac present
row     S2.nofn        "$M" callees calls_exported thing_core/src/things.rs shared_fn    none

# ---- X: #610 re-export bindings (fixture by @soarkit)
row X1.extplusintree "$T/rx-ext"  callees src/app.rs:use_it src/model.rs Config::get proven
row X2.sameclass     "$T/rx-same" callees src/app.rs:use_it src/model.rs Config::get proven
# X3: two re-exports of DIFFERENT in-tree classes stay ambiguous: premise two Config::get rows, then none proven
x3=$( ask "$T/rx-diff" callees src/app.rs:use_it )
x3rows=$( printf '%s' "$x3" | grep -oE '<s [^>]*n="Config::get"[^>]*>' | grep -c . )
x3proven=$( printf '%s' "$x3" | grep -oE '<s [^>]*n="Config::get"[^>]*>' | grep -vc 'via="name"' )
if [ "$x3rows" -lt 2 ]; then echo "FAIL X3.premise want two Config::get rows (two in-tree classes), got $x3rows"; fail=1; else echo "PASS X3.premise (rows=$x3rows)"; fi
if [ "$x3rows" -ge 2 ] && [ "$x3proven" = 0 ]; then echo "PASS X3.diffclass (ambiguous: $x3rows rows by name)"; else echo "FAIL X3.diffclass want every Config::get row via=\"name\", got $x3proven proven of $x3rows"; fail=1; fi

# ---- A: RUST-MACRO-ARGS, calls written inside macro arguments (args/src/pos.rs)
A=$T/args
row     A1.assert      "$A" callees in_assert     src/lib.rs probe          proven
row     A2.format      "$A" callees in_format     src/lib.rs render         proven
row     A3.vec         "$A" callees in_vec        src/lib.rs probe          proven
usesite A4.ownline     "$A" late_line src/pos.rs:15
row     A5.selfcall    "$A" callees in_self_call  src/pos.rs Engine::own_len proven
row     A6.blockarm    "$A" callees Engine::route src/lib.rs block_helper   proven
row     A7.armmacro    "$A" callees Engine::route src/macros.rs checked     present
usesite A8.armmethod   "$A" route_inner src/pos.rs:23
row     A8.armhedge    "$A" callees Engine::route src/lib.rs Inner::route_inner name
row     A9.nested      "$A" callees in_nested     src/lib.rs nested_helper  proven
row     A10.matchfirst "$A" callees in_nested     src/lib.rs wrap           proven
row     A11.armexpr    "$A" callees Engine::rebuilt src/lib.rs arm_helper   proven
# ---- B: tokens that are not an expression of the enclosing function emit nothing (args/src/neg.rs, args/src/macros.rs)
row     B0.premise     "$A" callers ghost_call    src/pos.rs live_control   proven
row     B1.quote       "$A" callers ghost_call    src/neg.rs dsl_quote      none
row     B2.dslbrace    "$A" callers ghost_call    src/neg.rs dsl_sql_block  none
row     B3.dslparen    "$A" callers ghost_call    src/neg.rs dsl_sql_paren  none
row     B4.stringify   "$A" callers ghost_call    src/neg.rs dsl_stringify  none
row     B4.dsllist     "$A" callers ghost_call    src/neg.rs dsl_sql_list   none
b5=$( ask "$A" callers ghost_call )
# A row whose caller IS the macro_rules! (t="macro" role="macro") is BX2 FIX 5's transcriber call, the macro's own (ingest_names.h
# scanTranscriberCalls: `ghost_call($value)` in def_site's transcriber is a call of def_site). This arm guards the RUST-MACRO-ARGS
# re-read, which must never credit a transcriber's tokens to an enclosing FUNCTION, so it counts every other row. Until
# RUST-PATH-KEYWORD the macro row was absent only because `crate::ghost_call($value)` was declined as qualified-external — the
# bare `ghost_call($value)` spelling drew it on the same base binary (measured 2026-11-26 at f7cfcec7a, again 2026-12-28 at 7483d2d26).
b5rows=$( printf '%s' "$b5" | grep -oE '<(s|dc) [^>]*p="src/(neg|macros)\.rs[^>]*>' | grep -vE '^<s t="macro" [^>]*role="macro"' | grep -c . )
b5all=$( printf '%s' "$b5" | grep -oE '<s [^>]*>' | grep -c . )
if [ "$b5all" -ge 1 ] && [ "$b5rows" = 0 ]; then echo "PASS B5.defsite (callers=$b5all, none from neg.rs or the macro_rules! definitions)"
else echo "FAIL B5.defsite --callers=ghost_call: $b5rows row(s) from neg.rs/macros.rs of $b5all (want 0 of >=1)"; fail=1; fi
row     B6.premise     "$A" callers any           src/pos.rs any_control    proven
row     B6.cfg         "$A" callers any           src/neg.rs in_cfg         none
row     B7.premise     "$A" callees in_pattern    src/lib.rs wrap           proven
row     B7.pattern     "$A" callees in_pattern    src/lib.rs Shape          none

# ---- C: the nesting bound is disclosed (a generated file: 3 and 20 nested `dbg!`)
D=$T/deep
mkdir -p "$D/src"
python3 -I -c '
print("pub fn deep_leaf() -> u32 { 1 }")
for name, depth in (("shallow", 3), ("deep", 20)):
    print("pub fn " + name + "() -> u32 { " + "dbg!(" * depth + "deep_leaf()" + ")" * depth + " }")' >"$D/src/lib.rs"
row     C1.shallow     "$D" callers deep_leaf     src/lib.rs shallow        proven
row     C2.pastbound   "$D" callers deep_leaf     src/lib.rs deep           none
c3=$( cd "$D" && "$BIN" "$D" --skipped --no-cache --legend=compact </dev/null 2>/dev/null )
c3rc=$?
if [ "$c3rc" = 0 ] && printf '%s' "$c3" | grep -q '<f p="src/lib.rs" why="extract-partial"'; then echo "PASS C3.disclosed (--skipped lists src/lib.rs why=extract-partial)"
else echo "FAIL C3.disclosed --skipped (rc=$c3rc) does not list src/lib.rs as extract-partial: the bound cut calls unsaid"; fail=1; fi

if [ "$fail" = 0 ]; then echo "rustmacropathcheck: PASS"; else echo "rustmacropathcheck: FAIL"; fi
exit "$fail"
