#!/usr/bin/env bash
# swiftextownercheck.sh — a Swift extension member belongs to the type it extends (lang-apple audit S1, S2).
#
# Before: `extension T { func m() }` minted no owner (an extension's name is a user_type, so no @definition.class row holds its
# members, and DefScopeWalker::SwiftTypes scoped TYPES only). Its members were scope-less free functions: `T.m` selected nothing,
# and LangFacts::memberNeverReachesFreeFunction erased every receiver-written call to them (`w.m()`, `T.m()`), so --callers said
# 0, --impact reached 0 and still printed stop="covered". 55 % of the Apple SDK interface funcs sit in extensions.
# After: ingest_names.h swiftExtensionMemberOwnerOf gives such a member Symbol::scope = the extended type's last written segment
# (`extension A.B` → "B"; `[T]` → "Array"), the scope every other walker's member carries. A member of a type BODY (including a
# type declared inside an extension) keeps no scope and its owner by containment, as before.
#
# Every arm counts what it saw and fails on zero. Red on the base binary (main cff13912c), green on the fix.
# Usage: test/swiftextownercheck.sh [BIN]   (honors RIPWIRE_BIN; default build/ripwire)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export RIPWIRE_CACHE_DIR="$TMP/cache"
fail=0
pass=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; pass=$(( pass + 1 )); return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" swiftextownercheck   # a binary that cannot run fails every arm: stop before them

FX="$TMP/fx"
mkdir -p "$FX" "$TMP/s2"
cat > "$FX/Widget.swift" <<'EOF'
final class Widget {
    func inBody() -> Int { 1 }
}

extension Widget {
    func inExt() -> Int { 2 }
    static func makeExt() -> Widget { Widget() }
    var doubled: Int { inExt() * 2 }
    convenience init(seed: Int) { self.init() }
    subscript(i: Int) -> Int { i }
}

func freeNextToExt() -> Int { 3 }
EOF
cat > "$FX/WidgetMore.swift" <<'EOF'
extension Widget: CustomStringConvertible {
    var description: String { "w" }
    func crossFile() -> Int { inBody() }
}
EOF
cat > "$FX/Nested.swift" <<'EOF'
struct Outer {
    struct Inner {
        func innerBody() {}
    }
}

extension Outer.Inner {
    func innerExt() -> Int { 4 }
}

extension Outer {
    struct Held {
        func heldBody() -> Int { 5 }
    }
    func outerExt() {}
}
EOF
cat > "$FX/Generic.swift" <<'EOF'
struct Box<Element> {
    var items: [Element] = []
}

extension Box where Element: Equatable {
    func hasDup() -> Bool { false }
}
EOF
cat > "$FX/Dup.swift" <<'EOF'
struct Alpha {}
struct Beta {}
extension Alpha { func dup() -> Int { 1 } }
extension Beta { func dup() -> Int { 2 } }
EOF
cat > "$FX/OutOfTree.swift" <<'EOF'
extension Array {
    func chunkPairs() -> Int { count / 2 }
}

extension String {
    func shout() -> String { uppercased() }
}

extension [Int] {
    func sumAll() -> Int { reduce(0, +) }
}
EOF
cat > "$FX/Shape.swift" <<'EOF'
protocol Shape {
    func area() -> Double
}

extension Shape {
    func describe() -> String { "area \(area())" }
}

struct Square: Shape {
    func area() -> Double { 4 }
}
EOF
cat > "$FX/Use.swift" <<'EOF'
func useTyped(w: Widget) -> Int {
    return w.inBody() + w.inExt()
}
func useStatic() -> Widget {
    return Widget.makeExt()
}
func useLocal() -> Int {
    let w = Widget()
    return w.inExt()
}
func useInner(i: Outer.Inner) -> Int {
    return i.innerExt()
}
func useHeld(h: Outer.Held) -> Int {
    return h.heldBody()
}
func useBox(b: Box<Int>) -> Bool {
    return b.hasDup()
}
func useAlpha(a: Alpha) -> Int {
    return a.dup()
}
func useBeta(b: Beta) -> Int {
    return b.dup()
}
func useArray(xs: Array<Int>) -> Int {
    return xs.chunkPairs()
}
func useSugar(xs: [Int]) -> Int {
    return xs.chunkPairs()
}
func useShout(s: String) -> String {
    return s.shout()
}
func useProto(s: any Shape) -> String {
    return s.describe()
}
func useConcrete(q: Square) -> String {
    return q.describe()
}
func useCross(w: Widget) -> Int {
    return w.crossFile()
}
func useFree() -> Int {
    return freeNextToExt()
}
EOF
# J: one member name in T's body AND in an extension of T (overloads). A P2-D answer keyed `T::m` holds the extension member alone;
# the body one must stay a target of `self.init(…)` in the extension, of a typed receiver and of a class-name receiver (SDK
# RegexBuilder: `self.init(factory.capture(…))` in `extension Capture` calls the body's `init(_ regex:)`).
mkdir -p "$TMP/ov"
cat > "$TMP/ov/Cap.swift" <<'EOF'
struct Cap {
    var raw: Int
    init(_ raw: Int) { self.raw = raw }
    func run(a: Int) -> Int { a }
    static func mk(a: Int) -> Cap { Cap(a) }
}

extension Cap {
    init(text: String) {
        self.init(text.count)
    }
    init(flag: Bool) {
        self.init(flag ? 1 : 0)
    }
    func run(b: String) -> Int { 0 }
    static func mk(b: String) -> Cap { Cap(0) }
    func selfRun() -> Int {
        return self.run(a: 3)
    }
}
EOF
mkdir -p "$TMP/ov1"
cat > "$TMP/ov1/One.swift" <<'EOF'
struct One {
    init(_ raw: Int) {}
}
extension One {
    init(x: Int, y: Int) {
        self.init(x + y)
    }
}
EOF
cat > "$TMP/ov/UseCap.swift" <<'EOF'
func typedRun(c: Cap) -> Int {
    return c.run(a: 1)
}
func staticMk() -> Cap {
    return Cap.mk(a: 2)
}
EOF
# K: a member of a type the tree does not define is reached bare from that type's extensions and a subclass, never from an
# unrelated type (it is no free function: `withUnsafeMutableBytes(of:)` in `extension Slice` bound CoreMedia's
# `extension CMBlockBuffer` member as one confident edge)
mkdir -p "$TMP/oot"
cat > "$TMP/oot/Ext.swift" <<'EOF'
extension Array {
    func pairsCount() -> Int { count / 2 }
    func usesPairs() -> Int { pairsCount() }
}

extension UIView {
    func addBadge() {}
}
EOF
cat > "$TMP/oot/Use.swift" <<'EOF'
struct Unrelated {
    func run() -> Int {
        return pairsCount()
    }
}

final class BadgeView: UIView {
    func setup() {
        addBadge()
    }
}
struct Other {
    func pairsCount() -> Int { 0 }
}
EOF
# S2: a protocol-extension default (`contains`) is the only path from a conformer's `lookup` up to probe → submit → buy
cat > "$TMP/s2/Cache.swift" <<'EOF'
protocol Cache {
    func lookup(_ key: String) -> Int?
}

extension Cache {
    func contains(_ key: String) -> Bool {
        return lookup(key) != nil
    }
}

struct MemoryCache: Cache {
    func lookup(_ key: String) -> Int? { nil }
}
EOF
cat > "$TMP/s2/Flow.swift" <<'EOF'
func probe(_ cache: any Cache, key: String) -> Bool {
    return cache.contains(key)
}

func warm(_ cache: MemoryCache) -> Bool {
    return cache.contains("seed")
}

func submit(cache: MemoryCache) -> Bool {
    return probe(cache, key: "last")
}

func buy() -> Bool {
    return submit(cache: MemoryCache())
}

struct CartView {
    var body: Bool {
        return buy()
    }
}
EOF
# L: a definition inside a property accessor (a computed getter, a setter), an init body or a closure in an extension is a local
# of that body, never a member of the extended type (rev-swift-ext W2: `func square` in `var area { }` read as `Shape.square`)
mkdir -p "$TMP/loc"
cat > "$TMP/loc/G.swift" <<'EOF'
struct Shape {}
extension Shape {
    var area: Int {
        let side = 3
        func square(_ v: Int) -> Int { v * v }
        return square(side)
    }
    var edge: Int {
        get {
            func halve() -> Int { 1 }
            return halve()
        }
        set {
            func store(_ v: Int) {}
            store(newValue)
        }
    }
    init(seed: Int) {
        func clamp(_ v: Int) -> Int { v }
        _ = clamp(seed)
        self.init()
    }
    func perimeter() -> Int {
        let work = { () -> Int in
            func inClosure() -> Int { 4 }
            return inClosure()
        }
        return work()
    }
    func corner() -> Int { 1 }
}
struct Grid {
    func square(_ v: Int) -> Int { v }
}
func useGrid(g: Grid) -> Int {
    return g.square(2)
}
EOF
# M: a bare call by a name a closure parameter, a parameter or a local declares calls that value, never a same-spelled definition
# (rev-swift-ext W1). bare16: the extension members of two types and a body member elsewhere — the competing candidates gone, the
# closure parameter's call became one confident edge to WebSocketClient.send. bare7: the single-namesake form (wrong on base too),
# beside the calls that must still bind: a bare call with no shadowing local, and `if let` / `guard let` whose value calls the
# member its bound name later hides.
mkdir -p "$TMP/bare16/Examples/App" "$TMP/bare16/Sources/Lib" "$TMP/bare7"
cat > "$TMP/bare16/Examples/App/Feature.swift" <<'EOF'
struct Feature {
    func run(_ f: ((Int) -> Void) -> Void) {}
    func body() {
        run { send in
            send(1)
        }
    }
}
EOF
cat > "$TMP/bare16/Examples/App/Client.swift" <<'EOF'
struct WebSocketClient {
    func send(id: Int, message: String) {}
}
EOF
cat > "$TMP/bare16/Sources/Lib/Store.swift" <<'EOF'
public final class Store2 {}
extension Store2 {
    public func send(_ a: Int) {}
}
public struct TestStore2 {}
extension TestStore2 {
    public func send(_ a: Int) {}
}
EOF
cat > "$TMP/bare7/C.swift" <<'EOF'
struct Store {}
extension Store {
    func send(_ a: Int) {}
    func value() -> Int? { 1 }
    func token() -> Int? { 2 }
    func usesSendOk() {
        send(4)
    }
    func reload() -> Int {
        if let value = value() {
            return value
        }
        return 0
    }
    func check() -> Int {
        guard let token = token() else {
            return 0
        }
        return token
    }
}
struct Feature {
    func run(_ f: ((Int) -> Void) -> Void) {}
    func body() {
        run { send in
            send(1)
        }
    }
    func viaParam(send: (Int) -> Void) {
        send(2)
    }
    func viaLocal() {
        let send: (Int) -> Void = { _ in }
        send(3)
    }
}
enum Event { case tick, stop }
enum Wrap { case wrap(() -> Void) }
extension Store {
    func tick() {}
    func handle(_ e: Event) {
        switch e {
        case .tick:
            tick()
        case .stop:
            break
        }
    }
    func pair(_ a: Event, _ b: Event) {
        switch (a, b) {
        case (.stop, .tick):
            tick()
        default:
            break
        }
    }
    func unwrap(_ w: Wrap) {
        switch w {
        case let .wrap(tick):
            tick()
        }
    }
}
EOF

# the answer without its legend comment (the legend spells `<d n= …>` too)
rw(){ "$BIN" "$@" 2>/dev/null | perl -pe 's/<!--.*?-->//g'; }

# def_at SEL FILE:LINE — `--defs=SEL` answers exactly one definition, at FILE:LINE
def_at(){
    local sel="$1" want="$2" out n
    out="$( rw "$FX" --defs="$sel" )"
    n="$( printf '%s' "$out" | grep -o '<d ' | wc -l | tr -d ' ' )"
    if [ "$n" = 1 ] && printf '%s' "$out" | grep -q "p=\"$want\""; then
        ok "--defs=$sel → 1 definition at $want"
    else
        no "--defs=$sel: want 1 definition at $want, saw $n: $( printf '%s' "$out" | grep -o '<defs[^>]*>\|<d [^>]*>' | head -3 | tr '\n' ' ' )"
    fi
}
# def_none SEL — `--defs=SEL` finds nothing (found="0"), after a premise that the bare leaf has a definition (def_none_in: under ROOT)
def_none(){ def_none_in "$FX" "$1"; }
def_none_in(){
    local root="$1" sel="$2" leaf="${2##*.}" out
    if [ "$( rw "$root" --defs="$leaf" | grep -o '<d ' | wc -l | tr -d ' ' )" -lt 1 ]; then
        no "premise: --defs=$leaf found no definition at all"
        return
    fi
    out="$( rw "$root" --defs="$sel" )"
    if printf '%s' "$out" | grep -q 'found="0"' && ! printf '%s' "$out" | grep -q '<d '; then
        ok "--defs=$sel → found=0 (the leaf exists, the owner does not hold it)"
    else
        no "--defs=$sel: want found=0, got: $( printf '%s' "$out" | grep -o '<d [^>]*>' | head -2 | tr '\n' ' ' )"
    fi
}
# callers_are ROOT SEL WANT... -- NOT... — `--callers=SEL` lists every WANT caller name (n="…") and none of the NOT names
callers_are(){
    local root="$1" sel="$2"; shift 2
    local out want=() not=() seen=0 missing="" extra="" c
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do want+=( "$1" ); shift; done
    [ $# -gt 0 ] && shift
    not=( "$@" )
    out="$( rw "$root" --callers="$sel" )"
    for c in "${want[@]}"; do
        if printf '%s' "$out" | grep -qE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$c\""; then seen=$(( seen + 1 )); else missing="$missing $c"; fi
    done
    for c in ${not[@]+"${not[@]}"}; do
        printf '%s' "$out" | grep -qE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$c\"" && extra="$extra $c"
    done
    if [ "$seen" -gt 0 ] && [ -z "$missing" ] && [ -z "$extra" ]; then
        ok "--callers=$sel lists ${want[*]}${not[*]:+ and not ${not[*]}} ($seen seen)"
    else
        no "--callers=$sel: saw $seen of ${#want[@]}; missing:${missing:- none}; wrongly listed:${extra:- none}; head: $( printf '%s' "$out" | grep -o '<callers [^>]*>' | head -1 )"
    fi
}

# callers_of_def ROOT NAME FILE:LINE WANT... — in `--callers=NAME`, every WANT caller's row names the definition at FILE:LINE as its
# ONE target (of_def="IX": a hedged split arm `IX~s` beside another definition does not count)
# callers_split_holds ROOT NAME FILE:LINE WANT... — every WANT caller's row is a split (`~s`) that still holds that definition: the
# known overload limit (Swift argument labels pick no overload), stated as such, red if the definition drops out of the split
# A WANT written NAME@FILE:LINE is the caller row at that location (two callers named `init` are two rows, each required)
of_def_rows(){
    local mode="$1" root="$2" name="$3" at="$4"; shift 4
    local out ix seen=0 missing="" c row want what
    out="$( rw "$root" --callers="$name" )"
    ix="$( printf '%s' "$out" | grep -oE "<def ix=\"[0-9]+\"[^>]* p=\"$at\"" | grep -oE 'ix="[0-9]+"' | grep -oE '[0-9]+' )"
    if [ -z "$ix" ]; then
        no "--callers=$name: no <def> at $at (premise)"
        return
    fi
    case "$mode" in
        one)   want="of_def=\"$ix\""; what='the one target' ;;
        split) want="of_def=\"([^\"]* )?$ix~s( [^\"]*)?\""; what='an arm of the split' ;;
        *)     want="of_def=\"([^\"]* )?$ix(~s)?( [^\"]*)?\""; what='a target (the one, or an arm of a split)' ;;
    esac
    for c in "$@"; do
        if [ "${c#*@}" != "$c" ]; then
            row="$( printf '%s' "$out" | grep -oE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*${c%@*}\" p=\"${c#*@}\"[^>]*>" )"
        else
            row="$( printf '%s' "$out" | grep -oE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$c\"[^>]*>" | head -1 )"
        fi
        if printf '%s' "$row" | grep -qE "$want"; then seen=$(( seen + 1 )); else missing="$missing $c"; fi
    done
    if [ "$seen" -gt 0 ] && [ -z "$missing" ]; then
        ok "--callers=$name: the definition at $at (ix=$ix) is $what of $* ($seen seen)"
    else
        no "--callers=$name: the definition at $at (ix=$ix) is not $what of:$missing; rows: $( printf '%s' "$out" | grep -o '<s [^>]*>' | tr '\n' ' ' )"
    fi
}
callers_of_def(){ of_def_rows one "$@"; }
callers_split_holds(){ of_def_rows split "$@"; }
callers_reach_def(){ of_def_rows any "$@"; }   # the one target or an arm of a split

# callers_none ROOT SEL — `--callers=SEL` lists no caller (count="0", no row), after a premise that SEL names one definition
callers_none(){
    local root="$1" sel="$2" out
    out="$( rw "$root" --callers="$sel" )"
    if [ "$( printf '%s' "$out" | grep -o '<def ' | wc -l | tr -d ' ' )" != 1 ]; then
        no "--callers=$sel: premise: want 1 <def>, got: $( printf '%s' "$out" | grep -o '<callers [^>]*>' | head -1 | cut -c1-200 )"
    elif printf '%s' "$out" | grep -q 'count="0"' && ! printf '%s' "$out" | grep -q '<s '; then
        ok "--callers=$sel → count=0 (its one definition found, no caller listed)"
    else
        no "--callers=$sel: want no caller, got: $( printf '%s' "$out" | grep -o '<s [^>]*>' | tr '\n' ' ' )"
    fi
}

echo "=== A. a member of \`extension T { }\` is selected as T.member (func, static func, property, init, subscript) ==="
def_at Widget.inExt     Widget.swift:6
def_at Widget.makeExt   Widget.swift:7
def_at Widget.doubled   Widget.swift:8
def_at Widget.init      Widget.swift:9
def_at Widget.subscript Widget.swift:10

echo "=== B. receiver calls bind to the extension member (typed parameter, local, static) ==="
callers_are "$FX" Widget.inExt useTyped useLocal -- useCross useFree
callers_are "$FX" Widget.makeExt useStatic -- useTyped
callers_are "$FX" inExt useTyped useLocal
# control: the body member, which already worked
callers_are "$FX" Widget.inBody useTyped crossFile -- useLocal

echo "=== C. cross-file: an extension in another file, with a conformance clause ==="
def_at Widget.description WidgetMore.swift:2
def_at Widget.crossFile   WidgetMore.swift:3
callers_are "$FX" Widget.crossFile useCross -- useTyped

echo "=== D. \`extension A.B\` owns by the nested type; a type declared inside an extension owns its own members ==="
def_at Inner.innerExt Nested.swift:8
callers_are "$FX" Inner.innerExt useInner -- useHeld
def_at Outer.outerExt Nested.swift:15
def_at Held.heldBody  Nested.swift:13
def_none Outer.heldBody
def_none Outer.innerExt

echo "=== E. \`extension T where …\` ==="
def_at Box.hasDup Generic.swift:6
callers_are "$FX" Box.hasDup useBox

echo "=== F. the same member name in extensions of two types stays two symbols ==="
def_at Alpha.dup Dup.swift:3
def_at Beta.dup  Dup.swift:4
callers_are "$FX" Alpha.dup useAlpha -- useBeta
callers_are "$FX" Beta.dup useBeta -- useAlpha

echo "=== G. an extension of a type not in the tree owns its members without inventing the type ==="
def_at Array.chunkPairs OutOfTree.swift:2
def_at String.shout     OutOfTree.swift:6
def_at Array.sumAll     OutOfTree.swift:10
# typed `Array<Int>` binds by type; `[Int]` is no written class to the receiver reader, so it binds by name — but it binds: before,
# a member of a type the tree does not define read as a free function, and a receiver call never reaches one
callers_are "$FX" Array.chunkPairs useArray useSugar -- useShout
callers_are "$FX" String.shout useShout
out="$( rw "$FX" --defs=Array )"
if printf '%s' "$out" | grep -q 'found="0"' && [ "$( rw "$FX" --defs=Array.chunkPairs | grep -o '<d ' | wc -l | tr -d ' ' )" = 1 ]; then
    ok "--defs=Array finds no definition of Array (none invented) while Array.chunkPairs has one"
else
    no "--defs=Array: want found=0 beside a selectable Array.chunkPairs, got: $( printf '%s' "$out" | grep -o '<d [^>]*>' | head -2 )"
fi

echo "=== H. a protocol-extension default is called through an existential and through a conformer ==="
def_at Shape.describe Shape.swift:6
callers_are "$FX" Shape.describe useProto useConcrete

echo "=== I. a free function beside an extension is no member ==="
def_none Widget.freeNextToExt
callers_are "$FX" freeNextToExt useFree
out="$( rw "$FX" --defs=freeNextToExt )"
if printf '%s' "$out" | grep -q '<d [^>]*n="freeNextToExt"' && ! printf '%s' "$out" | grep -q '<d [^>]*sel="Widget\.'; then
    ok "--defs=freeNextToExt prints it unqualified (sel= names no owner)"
else
    no "--defs=freeNextToExt: want an unqualified row, got: $( printf '%s' "$out" | grep -o '<d [^>]*>' | head -2 )"
fi

echo "=== J. a body member keeps its callers beside a same-named extension member ==="
# The body member is read by its <def ix=> (p="Cap.swift:LINE") and each caller row's of_def=. The shared-scope locality credit once
# ranked the extension overload above it, so `self.run(a:)` and `self.init(_:)` in the extension lost the body member (pin-census
# mech=locality, one wrong target). Where only argument labels tell the overloads apart (`run(a:)` / `run(b:)`) the answer is a
# split, which callers_split_holds states as the limit it is; where the arity does (`init(x:y:)` delegating to the one-argument
# body init beside no other one-argument init), the body member must be the one target.
callers_split_holds "$TMP/ov" init Cap.swift:3 init@Cap.swift:9 init@Cap.swift:12   # both extension inits, each by its row (CR 5111752788)
callers_split_holds "$TMP/ov" run  Cap.swift:4 typedRun selfRun
callers_split_holds "$TMP/ov" mk   Cap.swift:5 staticMk
callers_of_def "$TMP/ov1" init One.swift:2 init

echo "=== K. a bare call reaches an out-of-tree type's extension member only from that type or a subclass ==="
callers_are "$TMP/oot" Array.pairsCount usesPairs
# Unrelated.run's bare `pairsCount()` names Other's and Array's member and can reach neither: a hedged row at most, never one edge
out="$( rw "$TMP/oot" --callers=Array.pairsCount )"
row="$( printf '%s' "$out" | grep -oE '<s [^>]*n="run"[^>]*>' | head -1 )"
if printf '%s' "$out" | grep -q '<s [^>]*n="usesPairs"' && { [ -z "$row" ] || printf '%s' "$row" | grep -q 'via="name"'; }; then
    ok "--callers=Array.pairsCount: Unrelated.run is no confident caller ($( [ -n "$row" ] && echo 'a via="name" row' || echo 'no row' ))"
else
    no "--callers=Array.pairsCount: Unrelated.run is a confident caller: $row"
fi
callers_are "$TMP/oot" UIView.addBadge setup

echo "=== S2. --impact through a protocol-extension default reaches the callers, and never claims coverage while missing them ==="
out="$( rw "$TMP/s2" --impact=MemoryCache.lookup )"
seen=0; missing=""
s2want=( contains warm probe submit buy body )
for c in "${s2want[@]}"; do
    if printf '%s' "$out" | grep -qE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$c\""; then seen=$(( seen + 1 )); else missing="$missing $c"; fi
done
if [ "$seen" = "${#s2want[@]}" ]; then
    ok "--impact=MemoryCache.lookup reaches ${s2want[*]} ($seen seen)"
else
    no "--impact=MemoryCache.lookup: saw $seen of ${#s2want[@]}; missing:$missing; head: $( printf '%s' "$out" | grep -o '<impact [^>]*>' | head -1 | cut -c1-300 )"
fi
# the coverage claim, read against all six true callers (contains, warm, probe, submit, buy, CartView.body): it may be made only when
# every one is listed, and on this fixture it must be made (a claim withheld here would make the arm pass on any answer)
if [ "$seen" -eq 0 ]; then
    no "--impact=MemoryCache.lookup listed none of the six callers"
elif printf '%s' "$out" | grep -q 'stop="covered' && [ -n "$missing" ]; then
    no "--impact=MemoryCache.lookup prints stop=\"covered\" while missing:$missing"
elif printf '%s' "$out" | grep -q 'stop="covered'; then
    ok "--impact=MemoryCache.lookup claims coverage with all ${#s2want[@]} true callers listed"
else
    no "--impact=MemoryCache.lookup: all callers listed but no stop=\"covered\": $( printf '%s' "$out" | grep -o '<impact [^>]*>' | head -1 | cut -c1-300 )"
fi

echo "=== L. a definition inside an accessor, an init body or a closure of an extension is a local, never a member ==="
def_none_in "$TMP/loc" Shape.square
def_none_in "$TMP/loc" Shape.halve
def_none_in "$TMP/loc" Shape.store
def_none_in "$TMP/loc" Shape.clamp
def_none_in "$TMP/loc" Shape.inClosure
out="$( rw "$TMP/loc" --defs=Shape.corner )"
if [ "$( printf '%s' "$out" | grep -o '<d ' | wc -l | tr -d ' ' )" = 1 ] && printf '%s' "$out" | grep -q 'p="G.swift:30"'; then
    ok "--defs=Shape.corner → the extension's own member stays selected beside the accessor locals"
else
    no "--defs=Shape.corner: want 1 definition at G.swift:30, got: $( printf '%s' "$out" | grep -o '<d [^>]*>' | head -2 )"
fi
# `--callers=Shape.square` names no owner-selected getter local, so Shape.area is no caller of it (the premise: `square` is defined)
out="$( rw "$TMP/loc" --callers=Shape.square )"
if [ "$( rw "$TMP/loc" --defs=square | grep -o '<d ' | wc -l | tr -d ' ' )" -lt 2 ]; then
    no "premise: --defs=square wants the getter local and Grid.square"
elif printf '%s' "$out" | grep -qE '<s [^>]*n="(Shape\.)?area"'; then
    no "--callers=Shape.square lists Shape.area: $( printf '%s' "$out" | grep -o '<s [^>]*>' | head -2 | tr '\n' ' ' )"
else
    ok "--callers=Shape.square lists no Shape.area (the getter's local is no member)"
fi

echo "=== M. a bare call by a closure parameter, parameter or local's name binds no namesake; a plain bare call still binds ==="
callers_none "$TMP/bare16" WebSocketClient.send
out="$( rw "$TMP/bare16" --safe-delete=WebSocketClient.send )"
if printf '%s' "$out" | grep -q '<safe-delete [^>]*sym="WebSocketClient.send"[^>]* callers="0"'; then
    ok "--safe-delete=WebSocketClient.send → callers=0"
else
    no "--safe-delete=WebSocketClient.send: want callers=0, got: $( printf '%s' "$out" | grep -o '<safe-delete [^>]*>' | cut -c1-300 )"
fi
out="$( rw "$TMP/bare16" --impact=WebSocketClient.send )"
if ! printf '%s' "$out" | grep -q '<impact '; then
    no "--impact=WebSocketClient.send printed no answer"
elif printf '%s' "$out" | grep -qE '<s [^>]*n="(Feature\.)?body"'; then
    no "--impact=WebSocketClient.send lists the closure parameter's call as a caller: $( printf '%s' "$out" | grep -o 'stop="[a-z]*' | head -1 )"
else
    ok "--impact=WebSocketClient.send lists no false caller (reaches=$( printf '%s' "$out" | grep -oE 'reaches="[0-9]+"' | head -1 | tr -dc '0-9' ))"
fi
callers_are "$TMP/bare7" Store.send usesSendOk -- body viaParam viaLocal
callers_are "$TMP/bare7" Store.value reload
callers_are "$TMP/bare7" Store.token check
# an enum case in a switch arm's pattern (`case .tick:`, `case (.stop, .tick):`) binds no name; `case let .wrap(tick)` does
callers_are "$TMP/bare7" Store.tick handle pair -- unwrap

echo "=== N. a local hides a bare call only where Swift reads it (CodeRabbit round on #1197) ==="
# sites_are ROOT CALLEE CALLER LINES — the call sites of CALLEE in CALLER that bind (a --pin-census C row with a target) are exactly LINES
# (space-separated, ascending). Per site: --callers' sites_at= lists every line that spells the call once any site binds, so it cannot
# tell the else branch's call from the then branch's.
sites_are(){
    local root="$1" callee="$2" caller="$3" lines="$4" got
    rm -f "$TMP/census.tsv"
    "$BIN" "$root" --pin-census="$TMP/census.tsv" >/dev/null 2>&1
    if [ ! -s "$TMP/census.tsv" ]; then
        no "--pin-census on $root wrote nothing (premise)"
        return
    fi
    got="$( awk -F'\t' -v c="$caller" -v n="$callee" '$1 == "C" && $7 == n && $8 != "" && index( $6, "::" c "#" ) { print $9 }' "$TMP/census.tsv" | sort -nu | tr '\n' ' ' | sed 's/ $//' )"
    if [ -n "$got" ] && [ "$got" = "$lines" ]; then
        ok "$caller's call(s) of $callee bind at line(s) $lines only (pin-census)"
    else
        no "$caller's call(s) of $callee: want bound at line(s) $lines, pin-census says: ${got:-none}"
    fi
}
# N1 (5111752741): a name a pattern binds is visible after the value it is bound from
mkdir -p "$TMP/n1"
cat > "$TMP/n1/a.swift" <<'EOF'
func tick() -> [Int] { [1] }
func tupleDecl() {
    let (tick, other) = (tick(), 0)
    print(tick, other)
}
func ifCase() {
    if case let .some(tick) = tick().first {
        print(tick)
    }
}
func forIn() {
    for tick in tick() {
        print(tick)
    }
}
func afterTuple() {
    let (tick, other) = ([2], 0)
    tick()
    print(other)
}
func closing() { print(tick()); let (tick, other) = (tick(), 0) }
EOF
callers_are "$TMP/n1" tick tupleDecl ifCase forIn closing -- afterTuple
# N2 (5111752752): an if's `else` and a guard's own `else` body read the outer name; the then-branch and the code after a guard do not
mkdir -p "$TMP/n2"
cat > "$TMP/n2/a.swift" <<'EOF'
func tick() {}
func ifElse(callback: (() -> Void)?) {
    if let tick = callback {
        tick()
    } else {
        tick()
    }
}
func guardElse(cb: (() -> Void)?) {
    guard let tick = cb else {
        tick()
        return
    }
    tick()
}
func caseElse(o: (() -> Void)?) {
    if case let .some(tick) = o {
        tick()
    } else {
        tick()
    }
}
func ifThenOnly(callback: (() -> Void)?) {
    if let tick = callback {
        tick()
    }
}
EOF
sites_are "$TMP/n2" tick ifElse 6
sites_are "$TMP/n2" tick guardElse 11
sites_are "$TMP/n2" tick caseElse 20
callers_are "$TMP/n2" tick ifElse guardElse caseElse -- ifThenOnly
# N3 (5111752762): a local is visible from the end of its OWN declarator (a later declarator reads it typed), and a declaration that
# ends its block records nothing (an empty span read as the whole function)
mkdir -p "$TMP/n3"
cat > "$TMP/n3/a.swift" <<'EOF'
class Worker { func run() -> Int { 1 } }
class Other { func run() -> Int { 2 } }
func tick() -> Int { 1 }
func twoDeclarators() {
    let worker = Worker(), result = worker.run()
    print(result)
}
func caller() { print(tick()); let tick = tick() }
EOF
callers_of_def "$TMP/n3" run a.swift:1 twoDeclarators
callers_none "$TMP/n3" Other.run
sites_are "$TMP/n3" tick caller 8
# N4 (5111752770): a parameter is visible in its function's body, not in its own default value
mkdir -p "$TMP/n4"
cat > "$TMP/n4/a.swift" <<'EOF'
func value() -> Int { 1 }
func consume(value: Int = value()) { print(value) }
func hides(value: () -> Void) { value() }
EOF
callers_are "$TMP/n4" value consume -- hides
# N5 (5111752773): a function declared in a nearer scope than the parameter is the one the bare call names
mkdir -p "$TMP/n5"
cat > "$TMP/n5/a.swift" <<'EOF'
func send() {}
func outer(send: () -> Void) {
    func inner() {
        func send() {}
        send()
    }
    inner()
}
func plain(send: () -> Void) {
    func inner() {
        send()
    }
    inner()
}
EOF
callers_reach_def "$TMP/n5" send a.swift:4 inner@a.swift:3
out="$( rw "$TMP/n5" --callers=send )"
if [ "$( printf '%s' "$out" | grep -o '<def ' | wc -l | tr -d ' ' )" != 2 ]; then
    no "--callers=send on n5: premise: want 2 <def>, got: $( printf '%s' "$out" | grep -o '<def [^>]*>' | tr '\n' ' ' )"
elif printf '%s' "$out" | grep -q '<s [^>]*p="a.swift:10"'; then
    no "--callers=send lists plain's inner (its bare send() calls the parameter): $( printf '%s' "$out" | grep -o '<s [^>]*p="a.swift:10"[^>]*>' )"
else
    ok "--callers=send lists no row for plain's inner (the parameter is nearer than any send definition)"
fi
# N6 (5111752780): a multi-root run counts a hidden bare call as the solo run of its root does
mkdir -p "$TMP/n6a" "$TMP/n6b"
cat > "$TMP/n6a/a.swift" <<'EOF'
func run(send: () -> Void) { send() }
EOF
cat > "$TMP/n6b/b.swift" <<'EOF'
func send() {}
EOF
solo="$( rw "$TMP/n6a" --callees=run | grep -oE 'graph_unresolved="[0-9]+"' | head -1 )"
both="$( rw "$TMP/n6a" "$TMP/n6b" --callees=run | grep -oE 'graph_unresolved="[0-9]+"' | head -1 )"
if [ -n "$solo" ] && [ "$solo" = "$both" ]; then
    ok "multi-root: --callees=run reports $both, as the solo run of its root"
else
    no "multi-root: solo ${solo:-none} vs with the other root ${both:-none}"
fi

echo
echo "$pass passed"
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
fi
echo "SOME CHECKS FAILED"
exit 1
