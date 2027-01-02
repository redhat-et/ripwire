#!/usr/bin/env bash
# swiftmemberscheck.sh — F2 + F5 gate: Swift init / subscript / deinit capture, and Swift
# local-binding call-edge attribution.
#
# F2 (init/subscript/deinit silently dropped): tree-sitter-swift models an initializer, a subscript,
#   and a deinitializer as *_declaration nodes whose "name" is a keyword TOKEN (there is no name
#   identifier), so before this fix the @definition patterns never captured them — even as PROTOCOL
#   REQUIREMENTS — and the map reported ambiguous=0 unresolved=0 (a silent miss). The fix adds
#   (init_declaration "init" @name) / (subscript_declaration "subscript" @name) /
#   (deinit_declaration "deinit" @name) @definition.method to queries/swift/tags.scm, mirroring the
#   C++ (operator_cast) @name pattern. This gate asserts each appears as a symbol, including the
#   protocol-requirement forms. It FAILS on HEAD (init/subscript/deinit absent).
#
# F5 (Swift call edges mis-attributed to a local binding): a Swift `let a = f()` / `var b = ...` inside
#   a function body parses to the SAME property_declaration node as a member property, so it was emitted
#   as a spurious top-level `var` symbol AND, being the nearest enclosing symbol above the body's call
#   sites, STOLE the enclosing function's call edges. The fix drops Swift function-local bindings
#   (a `statements` ancestor marks a local). This gate asserts (a) the local bindings are NOT symbols,
#   (b) the call edges attribute to the enclosing FUNCTION, not the last local binding.
#
# Fixtures are created under a self-contained mktemp dir (no shared fixture touched). Honors RIPWIRE_BIN.
#
# Usage:
#   test/swiftmemberscheck.sh
#   RIPWIRE_BIN=asan/ripwire test/swiftmemberscheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" swiftmemberscheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }

# ── F2 fixture: init / subscript / deinit as concrete members AND protocol requirements ──────────────
mkdir -p "$TMP/f2"
cat > "$TMP/f2/members.swift" <<'EOF'
struct Vec {
    var x: Int
    init(x: Int) { self.x = x }
    init() { self.x = 0 }
    subscript(i: Int) -> Int { return x + i }
    func normalMethod() -> Int { return x }
}

class Res {
    init() {}
    deinit {}
    func work() -> Int { return 1 }
}

protocol Store {
    func get(_ k: String) -> Int
    init(capacity: Int)
    subscript(k: String) -> Int { get }
}
EOF

# ── F5 fixture: local let/var bindings + a caller that calls out of its body ─────────────────────────
mkdir -p "$TMP/f5"
cat > "$TMP/f5/calls.swift" <<'EOF'
func swiftFreeFunc() -> Int { return 1 }

struct SwiftStruct {
    var storedProp: Int = 0
    var computedProp: Int { return storedProp * 2 }
    func swiftMethod() -> Int { return 2 }
}

func swiftCaller() -> Int {
    let a = swiftFreeFunc()
    let s = SwiftStruct()
    let b = s.swiftMethod()
    return a + b
}
EOF

# ════════════════════════════════════════════════════════════════════════════════════════════════════
echo "=== F2: Swift init / subscript / deinit are captured as symbols ==="
# ════════════════════════════════════════════════════════════════════════════════════════════════════
F2_XML="$TMP/f2.xml"
"$BIN" "$TMP/f2" --no-cache > "$F2_XML" 2>/dev/null

command -v xmllint >/dev/null 2>&1 && { if xmllint --noout "$F2_XML"; then ok "F2 map: passes xmllint --noout"; else no "F2 map: xmllint failed"; fi; }

# parse: name -> count of <s> symbols
# §P6.3 repin: the map now collapses identical-(kind,id) overload rows into ONE row carrying
# overloads="N" — so "how many init symbols were CAPTURED" is the sum of each row's overloads
# weight (absent = 1), not the raw row count. The extractor contract this gate guards is unchanged;
# only the serialized shape moved. Verified: 4 distinct inits emit <s n="init" overloads="4">.
python3 - "$F2_XML" <<'PYEOF' > "$TMP/f2_syms"
import sys, re
xml = open(sys.argv[1], encoding='utf-8').read()
from collections import Counter
c = Counter()
for m in re.finditer(r'<s t="(\w+)" n="([^"]*)"([^>]*)>', xml):
    ov = re.search(r'overloads="(\d+)"', m.group(3))
    c[(m.group(2), m.group(1))] += int(ov.group(1)) if ov else 1
for (n, t), k in sorted(c.items()):
    print("%s\t%s\t%d" % (n, t, k))
PYEOF

count_of(){ awk -F'\t' -v n="$1" '$1==n{s+=$3} END{print s+0}' "$TMP/f2_syms"; }

# init appears 3x: Vec.init(x:), Vec.init(), Res.init()   [protocol Store.init(capacity:) makes it 4]
N_INIT="$( count_of init )"
[ "$N_INIT" -ge 3 ] && ok "F2: 'init' captured as a symbol ($N_INIT occurrences: struct + class ctors)" \
                    || no "F2: expected >=3 'init' symbols (was silently dropped on HEAD), got $N_INIT"

# init as a PROTOCOL REQUIREMENT (Store.init(capacity:)) — parity with the func requirement Store.get
[ "$N_INIT" -ge 4 ] && ok "F2: protocol init requirement (Store.init) captured" \
                    || no "F2: protocol init requirement (Store.init) NOT captured (got $N_INIT init total, need >=4)"

# subscript appears 2x: Vec.subscript(i:) + protocol Store.subscript(k:) requirement
N_SUB="$( count_of subscript )"
[ "$N_SUB" -ge 2 ] && ok "F2: 'subscript' captured ($N_SUB: member + protocol requirement)" \
                   || no "F2: expected >=2 'subscript' symbols (dropped on HEAD), got $N_SUB"

# deinit appears 1x: Res.deinit
N_DEINIT="$( count_of deinit )"
[ "$N_DEINIT" -ge 1 ] && ok "F2: 'deinit' captured ($N_DEINIT)" \
                      || no "F2: expected >=1 'deinit' symbol (dropped on HEAD), got $N_DEINIT"

# init/subscript/deinit are tagged t="method" (mirroring C++ ctor/operator[])
awk -F'\t' '$1=="init"||$1=="subscript"||$1=="deinit"{ if($2!="method") bad=1 } END{ exit bad?1:0 }' "$TMP/f2_syms" \
    && ok "F2: init/subscript/deinit tagged t=\"method\"" \
    || no "F2: init/subscript/deinit NOT all tagged t=\"method\""

# honesty: with the fix there is nothing silently missing; header still clean.
"$BIN" "$TMP/f2" --no-cache 2>/dev/null | grep -q 'ambiguous=0 unresolved=0' \
    && ok "F2: header ambiguous=0 unresolved=0 (clean; no new mis-resolution)" \
    || no "F2: header no longer reports ambiguous=0 unresolved=0 (unexpected new edge noise)"

# ════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== F5: local let/var bindings are NOT symbols; call edges attribute to the function ==="
# ════════════════════════════════════════════════════════════════════════════════════════════════════
F5_XML="$TMP/f5.xml"
"$BIN" "$TMP/f5" --no-cache > "$F5_XML" 2>/dev/null

# the local bindings a / s / b must NOT appear as symbols
python3 - "$F5_XML" <<'PYEOF' > "$TMP/f5_check"
import sys, re
xml = open(sys.argv[1], encoding='utf-8').read()
names = re.findall(r'<s t="\w+" n="([^"]*)"', xml)
locals_present = [n for n in ("a", "s", "b") if n in names]
print("LOCALS_AS_SYMBOLS:" + ",".join(locals_present) if locals_present else "LOCALS_AS_SYMBOLS:NONE")
# which symbol owns the call edges? find the <s ...>...</s> block carrying <c n="swiftFreeFunc"/>
owner = "NONE"
for m in re.finditer(r'<s t="\w+" n="([^"]*)"[^>]*>(.*?)</s>', xml, re.S):
    if '<c n="swiftFreeFunc"' in m.group(2):
        owner = m.group(1)
print("SWIFTFREEFUNC_CALLER:" + owner)
# swiftMethod edge owner too
owner2 = "NONE"
for m in re.finditer(r'<s t="\w+" n="([^"]*)"[^>]*>(.*?)</s>', xml, re.S):
    if '<c n="swiftMethod"' in m.group(2):
        owner2 = m.group(1)
print("SWIFTMETHOD_CALLER:" + owner2)
PYEOF
cat "$TMP/f5_check"

grep -q "LOCALS_AS_SYMBOLS:NONE" "$TMP/f5_check" \
    && ok "F5: local bindings (a/s/b) are NOT emitted as symbols" \
    || no "F5: local bindings still emitted as symbols: $( grep LOCALS_AS_SYMBOLS "$TMP/f5_check" )"

grep -q "SWIFTFREEFUNC_CALLER:swiftCaller" "$TMP/f5_check" \
    && ok "F5: call edge -> swiftFreeFunc attributed to swiftCaller (not a local binding)" \
    || no "F5: swiftFreeFunc call edge mis-attributed: $( grep SWIFTFREEFUNC_CALLER "$TMP/f5_check" )"

grep -q "SWIFTMETHOD_CALLER:swiftCaller" "$TMP/f5_check" \
    && ok "F5: call edge -> swiftMethod attributed to swiftCaller (not a local binding)" \
    || no "F5: swiftMethod call edge mis-attributed: $( grep SWIFTMETHOD_CALLER "$TMP/f5_check" )"

# real member properties (stored + computed) must still survive — the fix must not over-drop
python3 - "$F5_XML" <<'PYEOF' > "$TMP/f5_members"
import sys, re
xml = open(sys.argv[1], encoding='utf-8').read()
names = re.findall(r'<s t="\w+" n="([^"]*)"', xml)
print("STORED:%s COMPUTED:%s" % ("storedProp" in names, "computedProp" in names))
PYEOF
grep -q "STORED:True COMPUTED:True" "$TMP/f5_members" \
    && ok "F5: real member properties (stored + computed) still captured (no over-drop)" \
    || no "F5: over-dropped real member properties: $( cat "$TMP/f5_members" )"

# find_referencing_symbols swiftFreeFunc must now return swiftCaller (the whole point of F5)
REFS="$( "$BIN" "$TMP/f5" --no-cache --callers=swiftFreeFunc 2>/dev/null )"
echo "$REFS" | grep -q 'n="swiftCaller"' \
    && ok "F5: --callers=swiftFreeFunc reports swiftCaller" \
    || no "F5: --callers=swiftFreeFunc did not report swiftCaller: $REFS"

# ════════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== F6: a bare use of a nested type inside its owner is not bound to a top-level namesake (#1164 review) ==="
# ════════════════════════════════════════════════════════════════════════════════════════════════════
# #1153 gives a nested Swift TYPE its owner in Symbol::scope (for `extension A.B: P`). Read as an ownerClass, that scope made the
# implicit-receiver ladder prove a nested type only for a caller in the owner's class cone, and a top-level namesake always, so a
# bare `Inner(...)` in Outer.Inner, in a sibling nested type, in a stored-property initializer and in `extension Outer` bound the
# top-level Inner as one unhedged edge and Outer.Inner lost those callers (--impact still said stop="covered"). Swift scoping is
# lexical: each of those sites means Outer.Inner. Red on 9fef7717e; green when a type's scope is no ownerClass (receiverevidence.h).
# The arms read p= lines (the fixture's own line numbers) and a hedged row (prov="split" / via="name") is not a confident edge.
mkdir -p "$TMP/f6"
cat > "$TMP/f6/Outer.swift" <<'EOF'
struct Outer {
    struct Inner {
        init(v: Int) {}
        static func make() -> Inner {
            return Inner(v: 0)
        }
    }
    struct Sibling {
        func siblingBuildsInner() {
            _ = Inner(v: 1)
        }
    }
    struct Cfg {
        let held = Inner(v: 9)
    }
    func ownerBuildsInner() {
        _ = Inner(v: 2)
    }
}
EOF
cat > "$TMP/f6/OuterExt.swift" <<'EOF'
extension Outer {
    func extBuildsInner() {
        _ = Inner(v: 3)
    }
    struct Ext {
        func extTypeBuildsInner() {
            _ = Inner(v: 4)
        }
    }
}
EOF
cat > "$TMP/f6/TopInner.swift" <<'EOF'
struct Inner {
    init(v: Int) {}
}

func freeBuildsTopInner() {
    _ = Inner(v: 6)
}
EOF
# a type declared INSIDE an extension (its scope is the extended type), used bare from that extension, from another extension of
# the same type and from the type itself, beside a top-level namesake
cat > "$TMP/f6/Host.swift" <<'EOF'
struct Host {
    func hostBuildsPart() {
        _ = Part(k: 1)
    }
}
extension Host {
    struct Part {
        init(k: Int) {}
        static func mk() -> Part {
            return Part(k: 0)
        }
    }
    func extBuildsPart() {
        _ = Part(k: 2)
    }
}
EOF
cat > "$TMP/f6/HostMore.swift" <<'EOF'
extension Host {
    func moreBuildsPart() {
        _ = Part(k: 3)
    }
}
EOF
cat > "$TMP/f6/TopPart.swift" <<'EOF'
struct Part {
    init(k: Int) {}
}

func freeBuildsTopPart() {
    _ = Part(k: 4)
}
EOF
f6(){ "$BIN" "$TMP/f6" --no-cache "$1" 2>/dev/null >"$2" || no "F6: ripwire $1 exited non-zero"; }
f6 --callers=Outer.swift:2    "$TMP/f6_inner"
f6 --callers=TopInner.swift:1 "$TMP/f6_top"
f6 --impact=Outer.swift:2     "$TMP/f6_impact"
f6 --callers=Host.swift:7     "$TMP/f6_part"
f6 --callers=TopPart.swift:1  "$TMP/f6_toppart"
# rowAt FILE NAME P: the <s> row of NAME at p=P (empty when absent)
# an extension member's row prints its owner (n="Outer.extBuildsInner", memberowner.h): the owner prefix is optional
rowAt(){ grep -oE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$2\" p=\"$3\"[^>]*>" "$1" | head -1; }
# the nested type lists every bare use inside its owner (any provenance), counted so a fixture nobody read fails
want_listed(){ local file="$1" what="$2"; shift 2; local seen=0 miss=""
    while [ $# -ge 2 ]; do if [ -n "$( rowAt "$file" "$1" "$2" )" ]; then seen=$(( seen + 1 )); else miss="$miss $1@$2"; fi; shift 2; done
    if [ -z "$miss" ] && [ "$seen" -gt 0 ]; then ok "F6: $what ($seen callers listed)"; else no "F6: $what: missing [$miss ] (listed $seen)"; fi; }
# the top-level namesake never takes one of those uses as a confident row; a hedged split arm is allowed. The control row (a free
# function's use of the top-level type) must be read, or the arm counted nothing.
want_unclaimed(){ local file="$1" what="$2" ctlN="$3" ctlP="$4"; shift 4; local checked=0 bad="" row
    [ -n "$( rowAt "$file" "$ctlN" "$ctlP" )" ] || { no "F6: $what: control $ctlN@$ctlP not listed (premise)"; return; }
    while [ $# -ge 2 ]; do checked=$(( checked + 1 )); row=$( rowAt "$file" "$1" "$2" )
        if [ -n "$row" ] && ! printf '%s' "$row" | grep -qE 'prov="split"|via="name"'; then bad="$bad $1@$2"; fi; shift 2; done
    if [ -z "$bad" ] && [ "$checked" -gt 0 ]; then ok "F6: $what (checked $checked uses; control listed)"; else no "F6: $what: confident false rows [$bad ]"; fi; }
INNER_USES="make Outer.swift:4 siblingBuildsInner Outer.swift:9 held Outer.swift:14 extBuildsInner OuterExt.swift:2 extTypeBuildsInner OuterExt.swift:6"
# shellcheck disable=SC2086
want_listed "$TMP/f6_inner" "--callers of Outer.Inner lists its uses from Outer.Inner.make, a sibling nested type, a stored-property initializer and extension Outer" $INNER_USES
want_listed "$TMP/f6_inner" "--callers of Outer.Inner keeps its use directly in Outer" ownerBuildsInner Outer.swift:16
# shellcheck disable=SC2086
want_unclaimed "$TMP/f6_top" "--callers of the top-level Inner takes none of Outer's bare uses unhedged" freeBuildsTopInner TopInner.swift:5 $INNER_USES
# --impact: stop="covered" claims every reaching file is listed; it may say so only when those callers are in it
if grep -q 'stop="covered' "$TMP/f6_impact"; then
    imiss=""; for n in make siblingBuildsInner held extBuildsInner extTypeBuildsInner; do grep -qE "<s [^>]*n=\"([A-Za-z_][A-Za-z0-9_]*\.)*$n\"" "$TMP/f6_impact" || imiss="$imiss $n"; done
    grep -q '<rf p="OuterExt.swift"' "$TMP/f6_impact" || imiss="$imiss OuterExt.swift"
    if [ -z "$imiss" ]; then ok "F6: --impact of Outer.Inner says stop=\"covered\" with every caller and OuterExt.swift listed"
    else no "F6: --impact of Outer.Inner says stop=\"covered\" but misses [$imiss ]"; fi
elif grep -q '<impact ' "$TMP/f6_impact"; then ok "F6: --impact of Outer.Inner makes no covered claim"
else no "F6: --impact of Outer.Inner printed no <impact> element"; fi
PART_USES="hostBuildsPart Host.swift:2 mk Host.swift:9 extBuildsPart Host.swift:13 moreBuildsPart HostMore.swift:2"
# shellcheck disable=SC2086
want_listed "$TMP/f6_part" "--callers of a type declared in extension Host lists its uses from Host, both extensions and its own static func" $PART_USES
# shellcheck disable=SC2086
want_unclaimed "$TMP/f6_toppart" "--callers of the top-level Part takes none of Host's bare uses unhedged" freeBuildsTopPart TopPart.swift:5 $PART_USES

# ── determinism ─────────────────────────────────────────────────────────────────────────────────────
echo
"$BIN" "$TMP/f2" --no-cache > "$TMP/det_a" 2>/dev/null
"$BIN" "$TMP/f2" --no-cache > "$TMP/det_b" 2>/dev/null
diff -q "$TMP/det_a" "$TMP/det_b" >/dev/null \
    && ok "determinism: F2 map byte-identical across two cold runs" \
    || no "determinism: F2 map differs across runs"

# warm == cold: default (cached) run must equal the --no-cache run for stable ids
"$BIN" "$TMP/f2" --no-cache > "$TMP/cold" 2>/dev/null
"$BIN" "$TMP/f2"            > /dev/null 2>&1   # warm the cache
"$BIN" "$TMP/f2"            > "$TMP/warm" 2>/dev/null
diff -q "$TMP/cold" "$TMP/warm" >/dev/null \
    && ok "determinism: warm == cold (new symbols get stable ids)" \
    || no "determinism: warm != cold"

echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
