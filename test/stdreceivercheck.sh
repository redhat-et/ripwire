#!/usr/bin/env bash
# stdreceivercheck.sh — lane ATOMIC-EDGE (issue #1117, where the symptom surfaced): a C++ member call whose receiver is WRITTEN as a
# standard type binds no in-tree namesake, for the receiver shapes graph.h StdWrittenReceiverRule did not read before.
#
# The symptom: src/infra/profileScope.h's `calls.store( … )` on a `std::atomic<uint64_t> calls;` field, `events[ i ].store( … )` on a
# field array of them, `d->retired.store( … )` and `rec->parent.store( … )` bound by NAME to the unrelated NotedModel::store
# (src/verbfs_slotreg.h), so `--seams` reported reverse calls src/infra -> src for a dependency that does not exist.
# The cause: ingest recorded no field fact for a member written `std::NAME< … >` other than a smart pointer or an element
# container (ingest_relations.h captureFields), so the rule had nothing to prove `calls` std with; and an ELEMENT receiver
# (`events[ i ].store()`) was never read by the rule at all.
#
# Fixture test/stdreceiverfix/ (tree/, mixed/), its names Fx-prefixed: the field tables key a member by the BARE class name, so a
# fixture `Record` with a NotedModel field typed profileScope.h's own Record::calls in ripwire's self-index. FxNotedModel defines
# store / load / exchange / lock / value, each a std::atomic, std::mutex or std::optional member too, and none of them a row of the std-member NAME table (externalnames.h kCppStdMemberNames).
#   (P) the standard library's own member, no in-tree row and no decline (red on main f59375a57, which bound every one by name):
#       P1 a field of the caller's class by bare name and through `this->`; P2 an element of a field array of std::atomic, bare and
#       through `this->`; P3 std::atomic of a pointer, std::optional<int>, std::mutex; P4 one hop off a typed root (`d->retired`,
#       `r->parent`, `t.retired`, `r->events[ 1 ]`); P5 a local std::atomic<int> (already proven on main: a control); P6 an
#       array member declared inside `#if … #endif`
#   (K) NEGATIVES, unchanged from main: K1 the in-tree type keeps its PROVEN edge (field, `->`, local, parameter); K2 an untyped
#       receiver (a template parameter) keeps the hedged name tier (P3 RECEIVER-FANOUT's case, which this lane does not touch);
#       K3 an element of an in-tree array keeps what the name tier answered
#   (M) two classes named FxRecord, one field std::atomic and one FxNotedModel: the bare-name field table cannot tell them apart, so
#       neither call is proven std, and both keep main's answer: the in-tree one its proven edge, and the std one the SAME proven
#       FxNotedModel::store row (a pre-existing mis-narrow: Rule 2b keys "FxRecord#calls" by the bare class name, so other::FxRecord's
#       FxNotedModel field types it; unchanged by this lane, stated here so a fix to the key flips this arm on purpose)
#   (R) a COMPETING declaration the field tables never read (CodeRabbit, PR #1145): R1 two classes named FxArr, one with an array
#       of std::atomic and one with an array of FxNotedModel (an array member records no compose record); R2 one member declared
#       std::atomic under `#if` and FxNotedModel under `#else`. No proof either way: every call keeps main's FxNotedModel::store
#       by name. R3 a member std::atomic in BOTH branches is still proven std (no row)
#   (F) STATED FLOOR: two hops off a root (`h.rec.calls.store()`) records no receiver shape: the hedged name row stands
#   (C) the callers side: FxNotedModel::store's callers are exactly K1 + K2 + K3 + M + F, P none
#   (Z) premise: every arm's selector matched one definition, the fixture holds the call sites the arms name, and the arm count
#       is the one written here — a zero count FAILs
#   (D) determinism x2 on the callers answer
#
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/stdreceiverfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" stdreceivercheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX/tree" ] && [ -d "$FIX/mixed" ] && [ -d "$FIX/rival" ] || { echo "fixture missing: $FIX"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "stdreceivercheck: BIN=$BIN  FIX=$FIX"

root_tag(){ grep -oE "<$2( [^>]*)?>" "$1" | head -1; }
attr(){ printf '%s' "$1" | grep -oE " $2=\"[^\"]*\"" | head -1 | sed -E 's/^[^"]*"([^"]*)"$/\1/'; }
# the <s> rows of a callers/callees document as sorted "p=:n=" items, "~" appended to a via="name" row
rows(){ grep -oE '<s [^>]*/>' "$1" | python3 -c '
import re, sys
out = set()
for line in sys.stdin:
    n = re.search( r" n=\"([^\"]*)\"", line ); p = re.search( r" p=\"([^\"]*)\"", line )
    if n and p:
        out.add( p.group( 1 ) + ":" + n.group( 1 ) + ( "~" if " via=\"name\"" in line else "" ) )
print( " ".join( sorted( out ) ) )'; }

arms=0
check(){   # label | tree | selector | want rows
    ( cd "$FIX/$2" && "$BIN" . --no-cache --callees="$3" 2>/dev/null ) >"$TMP/c.xml"   # status: the root tag is the verdict
    local R; R="$( root_tag "$TMP/c.xml" callees )"
    local defs; defs="$( attr "$R" defs )"; local dec; dec="$( attr "$R" declined_calls )"; local got; got="$( rows "$TMP/c.xml" )"
    arms=$(( arms + 1 ))
    if [ "$defs" != "1" ]; then no "$1 $3 — premise: the selector matched defs=\"$defs\", not one definition"
    elif [ "$got" = "$4" ] && [ -z "$dec" ]; then ok "$1 $3"
    else no "$1 $3 — got rows [$got] declined_calls=\"$dec\", want [$4] and no declined_calls"; fi
}

ST='model.h:7:FxNotedModel::store'
# ── (Z) premise: the fixture holds the call sites the arms read ─────────────────────────────────────────────────────────────────
n_std="$( grep -cE '(calls|events\[ i \]|events\[ 1 \]|counters\[ 1 \]|retired|parent|cached|mtx|x)\.(store|load|exchange|lock|value)\(' "$FIX/tree/record.h" )"
n_keep="$( grep -cE '(model|modelPtr|m|t|models\[ 0 \])(\.|->)store\(' "$FIX/tree/keep.h" )"
if [ "$n_std" -ge 14 ]; then ok "(Z) record.h holds $n_std std-receiver call lines"; else no "(Z) record.h holds $n_std std-receiver call lines, want >= 14"; fi
if [ "$n_keep" -ge 6 ]; then ok "(Z) keep.h holds $n_keep in-tree-receiver call lines"; else no "(Z) keep.h holds $n_keep in-tree-receiver call lines, want >= 6"; fi

# ── (P) the standard library's own member ─────────────────────────────────────────────────────────────────────────────────────
echo "=== (P) a receiver written as a standard type binds no in-tree namesake ==="
for sel in FxRecord::fieldBare FxRecord::fieldThis FxRecord::fieldElement FxRecord::fieldElementThis FxRecord::fieldPointerAtomic \
           FxRecord::fieldOptional FxRecord::fieldMutex FxRecord::fieldUnderIf viaPointer viaPointerField viaReference viaElementOfRoot localAtomic; do
    check "(P)" tree "$sel" ""
done
# ── (K) negatives ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
echo "=== (K) an in-tree or unproven receiver is unchanged ==="
for sel in FxOwner::keepField FxOwner::keepArrow keepLocal keepParam; do check "(K1)" tree "$sel" "$ST"; done
check "(K2)" tree untyped "$ST~"
check "(K3)" tree FxOwner::keepElement "$ST~"
# ── (M) a field the bare-name table cannot tell apart ─────────────────────────────────────────────────────────────────────────
echo "=== (M) two classes named FxRecord: no proof either way ==="
check "(M)" mixed FxRecord::stdSide "$ST"
check "(M)" mixed other::FxRecord::inTreeSide "$ST"
# ── (R) a competing declaration the field tables never read ───────────────────────────────────────────────────────────────────
echo "=== (R) an array of an in-tree type, a member under #if/#else: no proof either way ==="
check "(R1)" rival FxArr::stdSide "$ST~"
check "(R1)" rival other::FxArr::inTreeSide "$ST~"
check "(R2)" rival FxBranch::eitherBranch "$ST~"
check "(R3)" rival FxBranch::bothStd ""
# ── (F) the stated floor ──────────────────────────────────────────────────────────────────────────────────────────────────────
echo "=== (F) two hops off a root: no receiver shape, the name tier stands ==="
check "(F)" tree twoHops "$ST~"

# ── (C) the callers side ──────────────────────────────────────────────────────────────────────────────────────────────────────
echo "=== (C) FxNotedModel::store's callers ==="
( cd "$FIX/tree" && "$BIN" . --no-cache --callers=FxNotedModel::store 2>/dev/null ) >"$TMP/k1.xml"
WANTC='keep.h:12:FxOwner::keepField keep.h:13:FxOwner::keepArrow keep.h:15:FxOwner::keepElement~ keep.h:17:keepLocal keep.h:22:keepParam keep.h:24:untyped~ nested.h:5:twoHops~'
GOTC="$( rows "$TMP/k1.xml" )"
NC="$( grep -oE '<s [^>]*/>' "$TMP/k1.xml" | wc -l | tr -d ' ' )"   # premise: the answer has rows at all, so the record.h check below looked at something
if [ -n "$( root_tag "$TMP/k1.xml" callers )" ] && [ "$NC" -ge 7 ]; then ok "(Z) the callers answer has $NC rows"; else no "(Z) the callers answer has $NC rows and root [$( root_tag "$TMP/k1.xml" callers )], want >= 7"; fi
if [ "$GOTC" = "$WANTC" ]; then ok "(C) callers are the in-tree, untyped and floor rows only"; else no "(C) callers — got [$GOTC], want [$WANTC]"; fi
if grep -q 'p="record.h' "$TMP/k1.xml"; then no "(C) a record.h caller is still listed"; else ok "(C) no record.h caller among $NC rows"; fi

# ── (D) determinism ───────────────────────────────────────────────────────────────────────────────────────────────────────────
( cd "$FIX/tree" && "$BIN" . --no-cache --callers=FxNotedModel::store 2>/dev/null ) >"$TMP/k2.xml"
if [ -s "$TMP/k1.xml" ] && cmp -s "$TMP/k1.xml" "$TMP/k2.xml"; then ok "(D) callers answer byte-identical x2"; else no "(D) callers answer empty or differs between two runs"; fi

# ── (Z) the arm count ─────────────────────────────────────────────────────────────────────────────────────────────────────────
if [ "$arms" -eq 26 ]; then ok "(Z) $arms callees arms ran"; else no "(Z) $arms callees arms ran, want 26"; fi

if [ "$fail" -ne 0 ]; then echo "SOME FAILED"; exit 1; fi
echo "ALL PASS"
