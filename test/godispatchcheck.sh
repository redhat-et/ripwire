#!/usr/bin/env bash
# godispatchcheck.sh — Go interface dispatch by method set (GO-DISPATCH, BRIEF-5 PR2).
#
# THE DEFECT (resolve-gaps study, BRIEF-5 D1, llm-d-inference-scheduler). Go writes no implements clause, so the dispatch tier
# (ifacedispatch.h) found no implementor of a Go interface, and a call on an interface-typed receiver fell to the name tiers:
# 761 such sites declined and 507 split by NAME across every in-tree method of the callee's name, ~952 of those edges to
# types that implement no interface declaring it. `Run2( s iface.Scorer ) { s.Score() }` declined (cands=2), and the one
# implementor b.Plugin had no caller.
#
# THE CONTRACT (gomethodset.h GoMethodSets, langfacts.h methodSetDispatch). A call on a receiver typed as an in-tree Go
# interface I — or on a type that promotes the callee from exactly one embedded interface I — is an edge to I's own method
# (bodiless: the static target) and to the method of that name of every in-tree type whose method set holds I's method set
# by NAME and identical SIGNATURE — parameter and result types, an in-tree type by identity, an outside one by import path,
# names and import aliases dropped (a generic interface's type parameter matches any one entry: arity there). I's set must be CLOSED: its method specs, embedded in-tree
# interfaces (flattened), `error`, `any`. A type's set is its own methods plus what its embedded fields promote. Every edge
# is proven (no via=, no prov=split); a non-implementing namesake is never a target; an open set changes nothing.
# The fan-out is the graph's: a long list is paged by the callees answer's own row cap, not cut from the graph.
#
# ARMS (fixture test/godispatchfix; --no-cache runs). Each arm counts the rows it judged and FAILs on zero.
#   (A) GO1b: --callers=pkg/b/b.go:Plugin.Score lists Run2 as a proven edge                                 [FAILs on b7c7debad]
#   (B) --callees=Run2 is exactly {iface Scorer.Score, b Plugin.Score, d Good.Score, rc Labeled.Score}, all proven
#       (d.Good implements through Base's promoted Name)                                                       [FAILs on b7c7debad]
#   (C) GO1a/GO1g guard: a.Scorer.Score (no Name), d.Wrong.Score (Score takes an argument) and d.Half.Score (Name takes one)
#       are never callees of Run or Run2 — non-implementing namesakes and arity mismatches
#   (D) promotion: --callees=Run (ws *WeightedScorer, embedding iface.Scorer) is the same four targets          [FAILs on b7c7debad]
#   (E) flattening: --callees=UseClose (ReadCloser embeds Reader) is {ReadCloser.Close, File.Close}; Pipe (no Read) is not
#       a callee; --callees=UseTag (Named embeds iface.Scorer) is {Named.Tag, Labeled.Tag}                    [FAILs on b7c7debad]
#   (F) generic: --callees=UseGet (Getter[int]) is {Getter.Get, IntBox.Get}; Keyed.Get (one argument) is not  [FAILs on b7c7debad]
#       StringBox.Get() string is not either (CR #1023: the type parameter was taken as proof)       [FAILs on 1a12b711e]
#   (F2) --callees=UsePair (Pair[int], two members) is {Pair.First, Full.First}; Half (Put(string)) is not  [FAILs on 1a12b711e]
#   (F3) a generic caller (UseGetT, Getter[T]) writes no type argument: every callee row is via="name"      [FAILs on 1a12b711e]
#   (F4) a generic implementor's own type parameter is never proof (CR #1030): --callees=UseValue (Valuer[int]) is
#        {Valuer.Value, IntBox.Value}; SliceBox[T].Value() []T is not (no T makes []T an int)            [FAILs on 8d478dc8b]
#   (F5) UseShadow calls Value on an inner `var g Valuer[string]` that shadows the parameter `g Valuer[int]`: the
#        parameter's int is not that binding's, so no row is proven (every one via="name")             [FAILs on 8d478dc8b]
#   (F6) UseFetch (Fetcher[int]): GenBox[T].Fetch() T fits only for T = int, and T's constraint and its other methods'
#        bindings are not read, so no row is proven                                                    [FAILs on 8d478dc8b]
#   (S1) a package declaring its own `any` (Name() string): --callees=Drive (Runner embeds it) is {Runner.Run, Both.Run};
#        OnlyRun (no Name) is not                                                                       [FAILs on 1a12b711e]
#   (S2) control: the predeclared `any` adds nothing: --callees=Start is {Goer.Go, JustGo.Go}
#   (U1) sealapi.I holds the unexported seal(): --callees=Seal is {I.Run, Real.Run}; sealimpl.T (its own seal) is not
#                                                                                                       [FAILs on 1a12b711e]
#   (U2) control, the gRPC shape: srv.server embeds pb.UnimplementedGreeterServer, which provides pb's unexported
#        mustEmbedUnimplementedGreeterServer: --callees=Serve keeps server.Greet (and the Unimplemented struct's own)
#   (U3) flatc.I embeds flata.J and flatb.K, each with its own unexported seal(): two methods, both in the set, so
#        --callees=UseFlat is {I.Run, FlatBoth.Run}; flata.FlatX (Run and flata's seal only) is not                  [FAILs on 520fc499a]
#   (U4) --callees=Reseal (sealcall.I's seal) is {I.seal, Real.seal}: sealwrap.Wrapper is a sealcall.I through the promoted
#        Real, and its own seal() is sealwrap's, another method the call never reaches                        [FAILs on 520fc499a]
#   (U5) sealembed.I declares seal(), sealembed.J (same package) declares seal() too, and W embeds J and defines Run():
#        one method name, so --callees=UseSealed is {I.Run, W.Run}                                       [FAILs on 8d478dc8b]
#   (P) --callees=Advance is {Namer.Step, Promoted.Step, Settled.Step}: Shadowed (its own Label() int hides Base.s
#       Label() string) and Ambiguous (Label() from two embeds at depth 1) are not; Promoted (one promotion) and Settled
#       (a direct Label() settles the pair) are the controls                                           [FAILs on 1a12b711e]
#   (G) open set: UsePrint (Printer embeds fmt.Stringer) keeps the name tiers: every callee row is via="name" (none proven)
#   (H) fan-out: --callees=UseFan counts 61 (Fanner.Fan + 60 implementors) and shows the callees cap (40 rows, capped);
#       --callers of the 60th implementor (T60.Fan), past the shown page, still lists UseFan, proven: the graph keeps it [FAILs on b7c7debad]
#   (J) locality: --callees=Plugin.Rescore (a method of an implementor, calling through iface.Scorer) is the same four
#       targets — the caller's own type's Score does not win a locality tie-break over the other implementors
#   (K) signatures: --callees=UseAdd and --callees=UseUpsert (sig.Queue) are exactly {Queue.M, sig2.Safe.M} — Safe matches
#       through import aliases (mm, ctxpkg), []uint8 for []byte, named results and sig.Pred for the interface's bare Pred (a
#       named func type: no class); ErrQ (Add returns error), IntQ (Add takes int), SliceQ (Log takes []string, not
#       ...string), OtherQ (Upsert takes *meta.Other), LocalQ (Upsert takes its own package's namesake Meta) and FuncQ
#       (Filter takes an unnamed func type, not sig.Pred) have every name and every arity and implement nothing (checked
#       with go: none is a sig.Queue)                                                                           [FAILs on b7c7debad]
#   (I) determinism: two --callees=Run2 runs are byte-identical
#
# Usage: test/godispatchcheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
FIX="$ROOT/test/godispatchfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

echo "godispatchcheck: BIN=$BIN  FIX=$FIX"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" godispatchcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

# verb VERB SYM → the answer (legend comments dropped) in $TMP/o; rc in $rc
verb(){ ( cd "$FIX" && "$BIN" . --no-cache "--$1=$2" ) 2>"$TMP/err" | perl -pe 's/<!--.*?-->//g' >"$TMP/o"; rc=${PIPESTATUS[0]}; }
head_of(){ grep -o "<$1 [^>]*>" "$TMP/o" | head -1; }
attr(){ printf '%s' "$1" | grep -o " $2=\"[^\"]*\"" | head -1 | sed 's/.*="\(.*\)"/\1/'; }
# the <s> rows as "file:Type.name" (sorted), one per line
rows(){ grep -o '<s [^>]*>' "$TMP/o" | while IFS= read -r s; do
            p="$( attr "$s" p )"; printf '%s:%s\n' "${p%%:*}" "$( attr "$s" n )"; done | sort; }
# rows carrying a via= or prov= mark (a proven dispatch edge carries none)
marked(){ grep -o '<s [^>]*>' "$TMP/o" | grep -E ' (via|prov)=' ; }

# callees_is ARM SYM EXPECTED... — --callees=SYM lists exactly EXPECTED, every row proven
callees_is(){
    local arm="$1" sym="$2"; shift 2
    verb callees "$sym"
    local got want h; got="$( rows )"; want="$( printf '%s\n' "$@" | sort )"; h="$( head_of callees )"
    if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "$arm premise: --callees=$sym rc=$rc $( head -c 300 "$TMP/err" )"; return; fi
    local n; n="$( printf '%s' "$got" | grep -c . )"
    if [ "$n" -eq 0 ]; then no "$arm --callees=$sym judged 0 rows  [head: $h]"; return; fi
    if [ "$got" = "$want" ] && [ -z "$( marked )" ]; then
        ok "$arm --callees=$sym = $( printf '%s' "$got" | tr '\n' ' ')($n rows, none marked)"
    else
        no "$arm --callees=$sym got [$( printf '%s' "$got" | tr '\n' ' ')] want [$( printf '%s' "$want" | tr '\n' ' ')] marked=[$( marked | tr '\n' ' ' )]"
    fi
}

echo "=== (A) GO1b: the one-package implementor has its caller ==="
verb callers pkg/b/b.go:Plugin.Score
h="$( head_of callers )"; r="$( grep -o '<s [^>]* n="Run2"[^>]*>' "$TMP/o" | head -1 )"
if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "(A) premise: rc=$rc $( head -c 300 "$TMP/err" )"
elif [ -n "$r" ] && ! printf '%s' "$r" | grep -qE ' (via|prov)='; then ok "(A) Run2 calls b.Plugin.Score, proven: $r"
else no "(A) Run2 is no proven caller of b.Plugin.Score: [${r}]  [head: $h]"; fi

SCORE_SET=( "pkg/iface/iface.go:Scorer.Score" "pkg/b/b.go:Plugin.Score" "pkg/d/d.go:Good.Score" "pkg/rc/rc.go:Labeled.Score" )
echo "=== (B) Run2: the interface's method and every implementor's ==="
callees_is "(B)" Run2 "${SCORE_SET[@]}"

echo "=== (C) non-implementing namesakes and signature mismatches are never targets ==="
judged=0; bad=""
for caller in Run Run2; do
    verb callees "$caller"
    [ "$rc" -eq 0 ] && [ -n "$( head_of callees )" ] || { bad="$bad premise:$caller(rc=$rc)"; continue; }
    for ns in "pkg/a/a.go:Scorer.Score" "pkg/d/d.go:Wrong.Score" "pkg/d/d.go:Half.Score"; do
        judged=$(( judged + 1 ))
        rows | grep -qx "$ns" && bad="$bad $caller->$ns"
    done
done
verb callers pkg/a/a.go:Scorer.Score
judged=$(( judged + 1 )); grep -qE '<s [^>]* n="Run2?"' "$TMP/o" && bad="$bad a.Scorer.Score<-Run/Run2"
if [ "$judged" -eq 0 ]; then no "(C) judged 0 pairs"
elif [ -z "$bad" ]; then ok "(C) $judged (caller, namesake) pairs judged: no edge to a.Scorer, d.Wrong or d.Half"
else no "(C) namesake edges:$bad"; fi

echo "=== (D) a struct embedding the interface dispatches through it ==="
callees_is "(D)" Run "${SCORE_SET[@]}"

echo "=== (E) embedded interfaces flatten into the set ==="
callees_is "(E1)" UseClose "pkg/rc/rc.go:ReadCloser.Close" "pkg/rc/rc.go:File.Close"
callees_is "(E2)" UseTag "pkg/rc/rc.go:Named.Tag" "pkg/rc/rc.go:Labeled.Tag"

echo "=== (F) a generic interface compares arity ==="
callees_is "(F)" UseGet "pkg/gen/gen.go:Getter.Get" "pkg/gen/gen.go:IntBox.Get"
callees_is "(F2)" UsePair "pkg/gen/gen.go:Pair.First" "pkg/gen/gen.go:Full.First"
verb callees UseGetT
h="$( head_of callees )"; n="$( rows | grep -c . )"
proven="$( grep -o '<s [^>]*>' "$TMP/o" | grep ' n=' | grep -vc ' via="name"' )"
if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "(F3) premise: rc=$rc $( head -c 300 "$TMP/err" )"
elif [ "$n" -eq 0 ]; then no "(F3) UseGetT judged 0 rows  [head: $h]"
elif [ "$proven" -eq 0 ]; then ok "(F3) UseGetT (Getter[T] in a generic caller, nothing to substitute): $n rows, all via=\"name\""
else no "(F3) UseGetT: $proven proven row(s) through an unsubstituted type parameter  [$( grep -o '<s [^>]*>' "$TMP/o" | tr '\n' ' ' )]"; fi

echo "=== (F4-F6) a candidate's own type parameter, and a shadowed receiver, prove nothing (CR #1030) ==="
callees_is "(F4)" UseValue "pkg/gen2/gen2.go:Valuer.Value" "pkg/gen2/gen2.go:IntBox.Value"
noproof(){   # noproof ARM SYM WHY — --callees=SYM has rows and none is proven
    verb callees "$2"
    local h n proven; h="$( head_of callees )"; n="$( rows | grep -c . )"
    proven="$( grep -o '<s [^>]*>' "$TMP/o" | grep ' n=' | grep -vc ' via="name"' )"
    if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "$1 premise: rc=$rc $( head -c 300 "$TMP/err" )"
    elif [ "$n" -eq 0 ]; then no "$1 $2 judged 0 rows  [head: $h]"
    elif [ "$proven" -eq 0 ]; then ok "$1 $2 ($3): $n rows, all via=\"name\""
    else no "$1 $2: $proven proven row(s) ($3)  [$( grep -o '<s [^>]*>' "$TMP/o" | tr '\n' ' ' )]"; fi
}
noproof "(F5)" UseShadow "the receiver is the inner Valuer[string], not the parameter"
noproof "(F6)" UseFetch "GenBox[T] fits Fetcher[int] only through its own T"

echo "=== (S) an in-tree \`any\` shadows the predeclared one ==="
callees_is "(S1)" Drive "pkg/shadow/shadow.go:Runner.Run" "pkg/shadow/shadow.go:Both.Run"
callees_is "(S2)" Start "pkg/preany/preany.go:Goer.Go" "pkg/preany/preany.go:JustGo.Go"

echo "=== (U) an unexported method name is qualified by its package ==="
callees_is "(U1)" Seal "pkg/sealapi/sealapi.go:I.Run" "pkg/sealapi/sealapi.go:Real.Run"
callees_is "(U2)" Serve "pkg/pb/pb.go:GreeterServer.Greet" "pkg/pb/pb.go:UnimplementedGreeterServer.Greet" "pkg/srv/srv.go:server.Greet"
callees_is "(U3)" UseFlat "pkg/flatc/flatc.go:I.Run" "pkg/flatc/flatc.go:FlatBoth.Run"
callees_is "(U5)" UseSealed "pkg/sealembed/sealembed.go:I.Run" "pkg/sealembed/sealembed.go:W.Run"
callees_is "(U4)" Reseal "pkg/sealcall/sealcall.go:I.seal" "pkg/sealcall/sealcall.go:Real.seal"

echo "=== (P) promotion by depth: a direct method shadows, a same-depth pair is ambiguous ==="
callees_is "(P)" Advance "pkg/promo/promo.go:Namer.Step" "pkg/promo/promo.go:Promoted.Step" "pkg/promo/promo.go:Settled.Step"

echo "=== (G) an open method set keeps the name tiers ==="
verb callees UsePrint
h="$( head_of callees )"; n="$( rows | grep -c . )"
proven="$( grep -o '<s [^>]*>' "$TMP/o" | grep -vc ' via="name"' )"
if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "(G) premise: rc=$rc $( head -c 300 "$TMP/err" )"
elif [ "$n" -eq 0 ]; then no "(G) UsePrint judged 0 rows  [head: $h]"
elif [ "$proven" -eq 0 ]; then ok "(G) UsePrint (Printer embeds fmt.Stringer): $n rows, all via=\"name\""
else no "(G) UsePrint: $proven proven row(s) through an open method set  [$( grep -o '<s [^>]*>' "$TMP/o" | tr '\n' ' ' )]"; fi

echo "=== (H) fan-out: the answer pages, the graph keeps every edge ==="
verb callees UseFan
h="$( head_of callees )"; n="$( rows | grep -c . )"
if [ "$rc" -ne 0 ] || [ -z "$h" ]; then no "(H) premise: rc=$rc $( head -c 300 "$TMP/err" )"
elif [ "$( attr "$h" count )" = 61 ] && [ "$n" -eq 40 ] && [ "$( attr "$h" capped )" = 1 ]; then ok "(H1) --callees=UseFan count=61, 40 rows shown, capped=1"
else no "(H1) --callees=UseFan: count=$( attr "$h" count ) rows=$n capped=$( attr "$h" capped )  [head: $h]"; fi
verb callers pkg/fan/fan.go:T60.Fan
r="$( grep -o '<s [^>]* n="UseFan"[^>]*>' "$TMP/o" | head -1 )"
if [ "$rc" -eq 0 ] && [ -n "$r" ] && ! printf '%s' "$r" | grep -qE ' (via|prov)='; then ok "(H2) T60.Fan (past the shown page) keeps its proven caller UseFan: $r"
else no "(H2) T60.Fan has no proven caller UseFan: rc=$rc row=[${r}] $( head_of callers )"; fi

echo "=== (J) no locality tie-break on a dispatch ==="
callees_is "(J)" pkg/b/b.go:Plugin.Rescore "${SCORE_SET[@]}"

echo "=== (K) signatures compare types, not just counts ==="
callees_is "(K1)" UseAdd "pkg/sig/sig.go:Queue.Add" "pkg/sig2/sig2.go:Safe.Add"
callees_is "(K2)" UseUpsert "pkg/sig/sig.go:Queue.Upsert" "pkg/sig2/sig2.go:Safe.Upsert"

echo "=== (I) determinism ==="
( cd "$FIX" && "$BIN" . --no-cache --callees=Run2 ) >"$TMP/d1" 2>/dev/null
( cd "$FIX" && "$BIN" . --no-cache --callees=Run2 ) >"$TMP/d2" 2>/dev/null
if [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/d2"; then ok "(I) two --callees=Run2 runs are byte-identical ($( wc -c <"$TMP/d1" | tr -d ' ' ) B)"
else no "(I) --callees=Run2 differs between runs (or is empty)"; fi

if [ "$fail" -ne 0 ]; then echo "godispatchcheck: FAIL"; exit 1; fi
echo "godispatchcheck: PASS"
