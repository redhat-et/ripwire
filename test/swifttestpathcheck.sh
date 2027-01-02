#!/usr/bin/env bash
# swifttestpathcheck.sh — filter.h::isTestPath reads the SwiftPM and Xcode test layouts as tests (S3, audit lang-apple).
#
# THE CONTRACT THIS PINS. SwiftPM puts tests under `Tests/<Target>Tests/`, Xcode under `<App>Tests/` and `<App>UITests/`, and XCTest
# files are named `<Subject>Tests.swift`. Before this rule only the lowercase `test/`/`tests/`/`__tests__/` segments and the
# `_test.`/`.test.`/`_spec.` names read as tests, so `--test-gate` listed XCTest methods as untested SOURCE and exited 4, and
# `--affected` answered tests="0". The rule as implemented:
#   - a directory component named exactly `Tests` is a test directory in every language (the same defect as `tests/`, capitalised);
#   - for .swift / .m / .mm only: a directory component ending in `Tests` (`CoreTests/`, `ShopUITests/`, `JSONTests/`) or a file stem
#     ending in `Tests` after at least one character, when no `Sources/` or `Source/` component (SwiftPM's production roots) comes
#     first; `AppTests/Sources/LoginFlow.swift` is still a test.
#   Near misses stay source: `LatestStories/`, `Contests/`, `TestsSupportKit/`, `Latest.swift`, `ABTest.swift`; a Java file under a
#   `ShopTests/` folder stays source (the target-folder rule is Swift/ObjC only).
#   PRECISION FIRST (review REV-3FIX defect 1.1): the singular `*Test` stem is NOT a test name. Production types are called BloodTest,
#   SpeedTest, NetworkTest, and MATLAB functions share .m (grubbsTest.m); a `*Tests/` folder or `*Tests` file under Sources/ is a
#   shipped module (an A/B-test enum, a HealthKit probe).
#
#   A0 [G] presence: without --ignore-tests every probe file answers; with it the answer still carries rows
#   A1 [P] RED on the pre-change binary: the Swift/ObjC test files and the Python file under `Tests/` are hidden under --ignore-tests
#   A2 [G] the near-miss names stay visible under --ignore-tests (each counted; zero seen fails)
#   A3 [P] RED on the first cut of this rule (1b185cedc): one arm per production file the review found hidden; each must answer
#          in the bare map without --ignore-tests (seen, else the arm FAILS as inert) and still answer with it: Sources/Lab/BloodTest.swift,
#          Sources/App/SpeedTest.swift, ObjC/Feature/NetworkTest.m, stats/grubbsTest.m (MATLAB), Shop/Model/BasketTest.swift,
#          Sources/HealthKitTests/Probe.swift, Sources/ABTests/Experiment.swift, Sources/App/ABTests.swift
#   B1 [P] SwiftPM --test-gate=Sources/Core/Cart.swift names Tests/CoreTests/CartTests.swift as a test to run, untested="0", and
#          exits 4 for the test to run (before: the two XCTest methods were the untested blast radius, untested="2", tests="0")
#   B2 [P] SwiftPM --affected=Sources/Core/Cart.swift counts the test (tests >= 1, the test path listed)
#   B3 [P] Xcode layout --test-gate=Shop/Model/Basket.swift names ShopTests/BasketTests.swift, untested="0", exit 4
#   B4 [P] --seams on the SwiftPM root seeds its reach from the test file (test_files >= 1) and offers no seam out of Tests/
#   B5 [P] RED on 1b185cedc: --test-gate=Sources/Lab/BloodTest.swift on a SwiftPM app does not name the production file as a test
#          to run (no <t> row for it), and its caller in Sources/App/Main.swift is counted (impacted >= 1)
#   B6 [P] RED on 1b185cedc: --affected=Sources/ABTests/Experiment.swift seeds the caller walk from it (seed_test_files=0, reached >= 1)
#
# Usage:  bash test/swifttestpathcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/swifttestpathcheck.sh
# BIN is $1, else RIPWIRE_BIN, else build/ripwire; the first output line names the binary used. Exits non-zero on any failure.

set -u
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "swifttestpathcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" swifttestpathcheck   # a binary that cannot run fails every arm: stop before them

T="$( mktemp -d "${TMPDIR:-/tmp}/swifttestpath.XXXXXX" )" || exit 2
trap '[ -n "${SWIFTTESTPATH_KEEP:-}" ] || rm -rf "$T"' EXIT
H="$T/home"; mkdir -p "$H"

# ── fixture 1: the probe tree (one function per file, the word pair `widget probe`) ─────────────
P="$T/probe"
swiftProbe(){ mkdir -p "$( dirname "$P/$1" )"; printf 'func widgetProbe%s() -> Int { return 1 }\n' "$2" > "$P/$1"; }
objcProbe(){ mkdir -p "$( dirname "$P/$1" )"; printf 'int widgetProbe%s(void) { return 1; }\n' "$2" > "$P/$1"; }
swiftProbe Tests/CoreTests/CartTests.swift      A
swiftProbe Tests/CoreTests/Fixtures.swift       B
swiftProbe ShopTests/ShopTests.swift            C
swiftProbe ShopUITests/LaunchFlow.swift         D
swiftProbe JSONTests/Decode.swift               E
swiftProbe AppTests/Sources/LoginFlow.swift     F
objcProbe  LegacyTests/LegacyBasketTests.m      G
objcProbe  Shop/Legacy/BridgeTests.mm           H
mkdir -p "$P/pkg/Tests"; printf 'def widget_probe_i():\n    return 1\n' > "$P/pkg/Tests/TreeChecks.py"
HIDDEN="Tests/CoreTests/CartTests.swift Tests/CoreTests/Fixtures.swift ShopTests/ShopTests.swift ShopUITests/LaunchFlow.swift JSONTests/Decode.swift AppTests/Sources/LoginFlow.swift LegacyTests/LegacyBasketTests.m Shop/Legacy/BridgeTests.mm pkg/Tests/TreeChecks.py"
swiftProbe Shop/LatestStories/Feed.swift        J
swiftProbe Shop/Contests/Contest.swift          K
swiftProbe TestsSupportKit/Helper.swift         L
swiftProbe Shop/Model/Latest.swift              M
swiftProbe Shop/Model/ABTest.swift              N
swiftProbe Shop/Model/XCTest.swift              O
mkdir -p "$P/jv/ShopTests"; printf 'class Widget { int widgetProbeP() { return 1; } }\n' > "$P/jv/ShopTests/Widget.java"
SHOWN="Shop/LatestStories/Feed.swift Shop/Contests/Contest.swift TestsSupportKit/Helper.swift Shop/Model/Latest.swift Shop/Model/ABTest.swift Shop/Model/XCTest.swift jv/ShopTests/Widget.java"
# the review's production files (REV-3FIX fx1): singular *Test stems, a MATLAB function, *Tests folders / files under Sources/
swiftProbe Sources/Lab/BloodTest.swift          Q
swiftProbe Sources/App/SpeedTest.swift          R
objcProbe  ObjC/Feature/NetworkTest.m           S
mkdir -p "$P/stats"; printf 'function h = widgetProbeT(x)\n  h = max(abs(x - mean(x))) > 3;\nend\n' > "$P/stats/grubbsTest.m"
swiftProbe Shop/Model/BasketTest.swift          U
swiftProbe Sources/HealthKitTests/Probe.swift   V
swiftProbe Sources/ABTests/Experiment.swift     W
swiftProbe Sources/App/ABTests.swift            X
PROD="Sources/Lab/BloodTest.swift Sources/App/SpeedTest.swift ObjC/Feature/NetworkTest.m stats/grubbsTest.m Shop/Model/BasketTest.swift Sources/HealthKitTests/Probe.swift Sources/ABTests/Experiment.swift Sources/App/ABTests.swift"

# ── fixture 2: a SwiftPM package ─────────────
S="$T/spm"; mkdir -p "$S/Sources/Core" "$S/Tests/CoreTests"
cat > "$S/Package.swift" <<'EOF'
// swift-tools-version:5.9
import PackageDescription
let package = Package(name: "Shop", targets: [.target(name: "Core"), .testTarget(name: "CoreTests", dependencies: ["Core"])])
EOF
cat > "$S/Sources/Core/Cart.swift" <<'EOF'
public final class Cart {
    public var items: [Int] = []
    public init() {}
    public func add(_ x: Int) { items.append(x) }
    public func clear() { items.removeAll() }
}
EOF
cat > "$S/Tests/CoreTests/CartTests.swift" <<'EOF'
import XCTest
@testable import Core

final class CartTests: XCTestCase {
    func testAddAppends() {
        let cart = Cart()
        cart.add(1)
        XCTAssertEqual(cart.items.count, 1)
    }

    func testClearEmpties() {
        let cart = Cart()
        cart.add(2)
        cart.clear()
        XCTAssertTrue(cart.items.isEmpty)
    }
}
EOF

# ── fixture 3: an Xcode app layout (no Tests/ directory: the target folders carry the convention) ─────────────
X="$T/xc"; mkdir -p "$X/Shop/Model" "$X/ShopTests" "$X/ShopUITests"
cat > "$X/Shop/Model/Basket.swift" <<'EOF'
final class Basket {
    var lines: [String] = []
    func put(_ s: String) { lines.append(s) }
}
EOF
cat > "$X/ShopTests/BasketTests.swift" <<'EOF'
import XCTest
@testable import Shop

final class BasketTests: XCTestCase {
    func testPutAddsLine() {
        let b = Basket()
        b.put("x")
        XCTAssertEqual(b.lines.count, 1)
    }
}
EOF

# ── fixture 4: a SwiftPM app whose production types carry test-ish names (REV-3FIX fx1, Swift part) ─────────────
L="$T/lab"; mkdir -p "$L/Sources/App" "$L/Sources/Lab" "$L/Sources/ABTests" "$L/Tests/AppTests"
cat > "$L/Sources/App/Main.swift" <<'EOF'
func appMain() { let b = BloodTest(glucose: 5); _ = b.isHigh(); _ = Experiment.assign(user: 3) }
EOF
cat > "$L/Sources/Lab/BloodTest.swift" <<'EOF'
public struct BloodTest { public let glucose: Double
  public func isHigh() -> Bool { return glucose > threshold() }
  func threshold() -> Double { return 7.0 } }
EOF
cat > "$L/Sources/ABTests/Experiment.swift" <<'EOF'
public enum Experiment { case control, variant
  public static func assign(user: Int) -> Experiment { return bucket(user) == 0 ? .control : .variant }
  static func bucket(_ u: Int) -> Int { return u % 2 } }
EOF
cat > "$L/Tests/AppTests/MainTests.swift" <<'EOF'
import XCTest
final class MainTests: XCTestCase { func testMain() { appMain() } }
EOF

# run FAILS the gate when the binary crashes (rc >= 128); --test-gate exits 4 while a test to run exists, so rc is recorded
RC=0
run(){ local r="$1"; shift; ( cd "$r" || exit 1; HOME="$H" TMPDIR="$T/" "$BIN" "$r" --no-cache "$@" < /dev/null 2>/dev/null ); RC=$?; [ "$RC" -lt 128 ] || no "ripwire crashed (rc=$RC): $*"; }
has(){ grep -qF -- "p=\"$2\"" "$1"; }

# ── A: classification through --ignore-tests ─────────────
run "$P" --for='widget probe' > "$T/all.xml"
run "$P" --ignore-tests --for='widget probe' > "$T/ign.xml"
miss=""; n=0
for f in $HIDDEN $SHOWN; do if has "$T/all.xml" "$f"; then n=$((n+1)); else miss="$miss $f"; fi; done
if [ -z "$miss" ] && [ "$n" -gt 0 ]; then ok "A0 presence: all $n probe files answer without --ignore-tests"
else no "A0 presence: $n answered, no row for:$miss (the arms below would be inert)"; fi
if [ -s "$T/ign.xml" ] && grep -q 'p="' "$T/ign.xml"; then ok "A0 --ignore-tests answers (non-empty, carries rows)"
else no "A0 --ignore-tests answered nothing — the absence arms would pass for free"; fi

left=""; h=0
for f in $HIDDEN; do h=$((h+1)); has "$T/ign.xml" "$f" && left="$left $f"; done
if [ -z "$left" ] && [ "$h" -gt 0 ]; then ok "A1 $h test files hidden under --ignore-tests"
else no "A1 still visible under --ignore-tests (read as source):$left"; fi

gone=""; s=0
for f in $SHOWN; do if has "$T/ign.xml" "$f"; then s=$((s+1)); else gone="$gone $f"; fi; done
if [ -z "$gone" ] && [ "$s" -gt 0 ]; then ok "A2 $s near-miss source files stay visible under --ignore-tests"
else no "A2 hidden under --ignore-tests (false test match on shipped source):$gone (seen $s)"; fi

# A3 reads the bare map (every indexed file with a symbol, the MATLAB file's only one is its <file-scope>), not --for
run "$P" > "$T/allmap.xml"
run "$P" --ignore-tests > "$T/ignmap.xml"
for f in $PROD; do
    if ! has "$T/allmap.xml" "$f"; then no "A3 $f: no row without --ignore-tests (seen 0; the arm would be inert)"
    elif has "$T/ignmap.xml" "$f"; then ok "A3 $f: production file still answers under --ignore-tests (seen 1)"
    else no "A3 $f: hidden under --ignore-tests (production file read as a test)"; fi
done

# ── B: the file-keyed verbs on a SwiftPM package and an Xcode layout ─────────────
run "$S" --test-gate=Sources/Core/Cart.swift > "$T/tg.xml"; tgrc=$RC
nt=$( grep -oE '<t [^>]*p="Tests/CoreTests/CartTests.swift"' "$T/tg.xml" | wc -l | tr -d ' ' )
nu=$( grep -oE '<u [^>]*p="Tests/' "$T/tg.xml" | wc -l | tr -d ' ' )
nsrc=$( grep -c '<test-gate ' "$T/tg.xml" ); tgun=$( grep -oE '<test-gate [^>]*' "$T/tg.xml" | grep -oE ' untested="[0-9]+"' | grep -oE '[0-9]+' )
if [ "$nsrc" -gt 0 ] && [ "$nt" -gt 0 ] && [ "$nu" -eq 0 ] && [ "${tgun:-x}" = 0 ] && [ "$tgrc" -eq 4 ]; then
    ok "B1 SwiftPM --test-gate: CartTests.swift named ($nt t rows), untested=0, rc=4 (a test to run)"
else no "B1 SwiftPM --test-gate: t rows=$nt, test-path u rows=$nu, untested=${tgun:-none}, rc=$tgrc (want >0, 0, 0, 4; test-gate elements=$nsrc)"; fi

run "$S" --affected=Sources/Core/Cart.swift > "$T/af.xml"
tests=$( grep -oE 'tests="[0-9]+"' "$T/af.xml" | head -1 | grep -oE '[0-9]+' )
na=$( grep -o 'p="Tests/CoreTests/CartTests.swift"' "$T/af.xml" | wc -l | tr -d ' ' )
if [ "${tests:-0}" -ge 1 ] && [ "$na" -gt 0 ]; then ok "B2 SwiftPM --affected: tests=$tests, CartTests.swift listed"
else no "B2 SwiftPM --affected: tests=${tests:-none}, CartTests.swift rows=$na (want >=1, >0)"; fi

run "$X" --test-gate=Shop/Model/Basket.swift > "$T/xg.xml"; xgrc=$RC
xt=$( grep -oE '<t [^>]*p="ShopTests/BasketTests.swift"' "$T/xg.xml" | wc -l | tr -d ' ' )
xu=$( grep -oE '<u [^>]*p="ShopTests/' "$T/xg.xml" | wc -l | tr -d ' ' )
xs=$( grep -c '<test-gate ' "$T/xg.xml" ); xgun=$( grep -oE '<test-gate [^>]*' "$T/xg.xml" | grep -oE ' untested="[0-9]+"' | grep -oE '[0-9]+' )
if [ "$xs" -gt 0 ] && [ "$xt" -gt 0 ] && [ "$xu" -eq 0 ] && [ "${xgun:-x}" = 0 ] && [ "$xgrc" -eq 4 ]; then
    ok "B3 Xcode --test-gate: ShopTests/BasketTests.swift named ($xt t rows), untested=0, rc=4 (a test to run)"
else no "B3 Xcode --test-gate: t rows=$xt, test-path u rows=$xu, untested=${xgun:-none}, rc=$xgrc (want >0, 0, 0, 4; test-gate elements=$xs)"; fi

run "$S" --seams > "$T/seams.xml"
tf=$( grep -oE 'test_files="[0-9]+"' "$T/seams.xml" | head -1 | grep -oE '[0-9]+' )
sf=$( grep -c 'from="Tests/' "$T/seams.xml" )
if [ "${tf:-0}" -ge 1 ] && [ "$sf" -eq 0 ]; then ok "B4 SwiftPM --seams: test_files=$tf seed the reach, no seam starts in Tests/"
else no "B4 SwiftPM --seams: test_files=${tf:-none}, seams from Tests/=$sf (want >=1, 0)"; fi

run "$L" --test-gate=Sources/Lab/BloodTest.swift > "$T/lg.xml"
lt=$( grep -oE '<t [^>]*p="Sources/Lab/BloodTest.swift"' "$T/lg.xml" | wc -l | tr -d ' ' )
lsn=$( grep -c '<test-gate ' "$T/lg.xml" ); lim=$( grep -oE '<test-gate [^>]*' "$T/lg.xml" | grep -oE ' impacted="[0-9]+"' | grep -oE '[0-9]+' )
if [ "$lsn" -gt 0 ] && [ "$lt" -eq 0 ] && [ "${lim:-0}" -ge 1 ]; then ok "B5 --test-gate=Sources/Lab/BloodTest.swift: no t row names it, impacted=$lim"
else no "B5 --test-gate=Sources/Lab/BloodTest.swift: t rows naming the production file=$lt, impacted=${lim:-none} (want 0, >=1; test-gate elements=$lsn)"; fi

run "$L" --affected=Sources/ABTests/Experiment.swift > "$T/la.xml"
lst=$( grep -oE 'seed_test_files="[0-9]+"' "$T/la.xml" | head -1 | grep -oE '[0-9]+' )
lre=$( grep -oE ' reached="[0-9]+"' "$T/la.xml" | head -1 | grep -oE '[0-9]+' )
if [ "${lst:-x}" = 0 ] && [ "${lre:-0}" -ge 1 ]; then ok "B6 --affected=Sources/ABTests/Experiment.swift: seed_test_files=0, reached=$lre"
else no "B6 --affected=Sources/ABTests/Experiment.swift: seed_test_files=${lst:-none}, reached=${lre:-none} (want 0, >=1)"; fi

[ "$fail" -eq 0 ] && echo "swifttestpathcheck: PASS" || echo "swifttestpathcheck: FAIL"
exit "$fail"
