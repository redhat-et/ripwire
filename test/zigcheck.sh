#!/usr/bin/env bash
# zigcheck.sh — Zig STEP 1 gate: definition spans, scopes, pub visibility, tests, and conservative calls.
#
# Disclosed STEP 1 limits (deferred to later rounds / stated floors):
#   - @import is not resolved to a file (fileEdges=Unmeasured -> no_file_edges="zig", graph_partial="1").
#     Neither @import("FS.zig") nor case-collision @import("Parser.zig") produces a file edge or call edge.
#   - Qualified calls (fs.openFile(), Type.f(), value.method()) are not captured until slice 6a lands;
#     all three are pinned at zero here so they never fall through to unrelated bare names.
#   - Comptime-generated names (@Type, inline for), calls through anytype / function pointers,
#     usingnamespace re-exports (a pre-0.15 file using it reads as if it had none: a bare call that only its re-export reaches
#     is unresolved=), type-constructor call-vs-type-use distinction, empty containers
#     (struct {}), inline assembly (0.15 clobber syntax), .zon files, and Zig-to-C FFI edges are deferred.
#
# Usage:
#   bash test/zigcheck.sh [BIN]
#   RIPWIRE_BIN=asan/ripwire bash test/zigcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX_SRC="$ROOT/test/zigfix"
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "zigcheck: missing ripwire binary: $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" zigcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "zigcheck: python3 required"; exit 2; }
[ -d "$FIX_SRC" ] || { echo "zigcheck: missing fixture directory: $FIX_SRC"; exit 2; }

TMP="$( mktemp -d )"
trap 'rm -rf "$TMP"' EXIT
FIX="$TMP/fix"
cp -R "$FIX_SRC" "$FIX"

echo "zigcheck: BIN=$BIN  FIX=$FIX_SRC"

"$BIN" "$FIX" --no-cache >"$TMP/map.xml" 2>"$TMP/map.err"
map_rc=$?
if [ "$map_rc" -eq 0 ]; then
    ok "default map: exits 0"
else
    no "default map: exited $map_rc: $( cat "$TMP/map.err" )"
fi
if [ -s "$TMP/map.err" ]; then
    no "default map: unexpected stderr: $( cat "$TMP/map.err" )"
else
    ok "default map: clean stderr"
fi

if "$BIN" "$FIX" --no-cache --defs=Point,Status,Reply,Handle,FileError,readFile,exported,inlined,Box,distance,afterEmpty,afterMissing >"$TMP/defs.xml" 2>"$TMP/defs.err"; then
    ok "--defs query exits 0"
else
    no "--defs query failed: $( cat "$TMP/defs.err" )"
fi

for pair in \
    "main_core:core.zig:main" \
    "main_other:other/main.zig:main" \
    "control:bareCallControl" \
    "import:importProbe" \
    "case_import:caseImportProbe" \
    "type_call:typeCallProbe" \
    "method_call:methodCallProbe" \
    "builtin:builtinProbe" \
    "try_call:tryProbe" \
    "catch_call:catchProbe" \
    "escaped_call:escapedCaller"; do
    out="${pair%%:*}"
    sym="${pair#*:}"
    if "$BIN" "$FIX" --no-cache "--callees=$sym" >"$TMP/$out.xml" 2>"$TMP/$out.err"; then
        :
    else
        no "--callees=$sym failed: $( cat "$TMP/$out.err" )"
    fi
done

"$BIN" "$FIX" --no-cache --metrics >"$TMP/metrics.xml" 2>"$TMP/metrics.err" || no "--metrics failed"
"$BIN" "$FIX" --no-cache --ignore-tests >"$TMP/no-tests.xml" 2>"$TMP/no-tests.err" || no "--ignore-tests failed"
"$BIN" "$FIX" --no-cache --skipped >"$TMP/skipped.xml" 2>"$TMP/skipped.err" || no "--skipped failed"
"$BIN" "$FIX" --no-cache --deps >"$TMP/deps.xml" 2>"$TMP/deps.err" || no "--deps failed"

if python3 - "$TMP" "$FIX" <<'PY'
import sys
from pathlib import Path
from xml.etree import ElementTree as ET

tmp, fix = map(Path, sys.argv[1:])

def xml(name):
    return ET.parse(tmp / (name + ".xml")).getroot()

def only(rows, label):
    assert len(rows) == 1, (label, [row.attrib for row in rows])
    return rows[0]

def location(path, text):
    lines = (fix / path).read_text().splitlines()
    return next(i for i, line in enumerate(lines, 1) if line.strip() == text)

map_xml = xml("map")
symbols = {(f.get("p"), s.get("n"), s.get("sc", ""), s.get("t"))
           for f in map_xml.iter("f") for s in f.iter("s")}
assert ("core.zig", "main", "", "fn") in symbols, f"core.zig main absent: {symbols}"
assert ("other/main.zig", "main", "", "fn") in symbols, f"other/main.zig main absent: {symbols}"
assert ("core.zig", "distance", "Point", "method") in symbols, "Point must own its distance"
assert ("core.zig", "dispose", "Handle", "method") in symbols, "Handle must own its dispose"
assert ("other/main.zig", "distance", "Other", "method") in symbols, "Other must own its distance"
assert ("core.zig", "Box", "", "fn") in symbols, "type constructor Box must stay t=fn"
assert ("core.zig", "unwrap", "", "method") in symbols, "anonymous returned struct method must not steal outer scope"
assert ("fs.zig", "openFile", "", "fn") in symbols, "the import decoy must be indexed"
assert ("parser.zig", "parseToken", "", "fn") in symbols, "the case-collision import decoy must be indexed"
assert ("refs.zig", "intCast", "", "fn") in symbols, "the builtin decoy must be indexed"
assert ("core.zig", "test reads a point", "", "fn") in symbols, "string-titled test must drop quotes and carry test prefix"
assert ("core.zig", "test identifierSubject", "", "fn") in symbols, "identifier-bound test must not collide with tested declaration"
assert ("core.zig", "test", "", "fn") in symbols, "anonymous test must keep display name 'test'"
assert ("degraded.zig", "Empty", "", "struct") in symbols, "empty struct binding must still extract"
assert ("degraded_missing.zig", "BadStruct", "", "struct") in symbols, "struct containing error{foo} must still extract"
assert ("edges.zig", "Commented", "", "struct") in symbols, "comment between const/name/=/struct must not drop container"
assert ("edges.zig", "commentedMethod", "Commented", "method") in symbols, "Commented must own commentedMethod"
assert ("edges.zig", "test", "", "fn") in symbols, "comment between test and block must not drop anonymous test"
assert not any(n == "annotationOnly" for _, n, _, _ in symbols), "annotation-side struct must not mint a container def"
assert ("edges.zig", '@"a.b"', "", "fn") in symbols, 'escaped @"a.b" must stay verbatim'
assert ("edges.zig", '@"c.b"', "", "fn") in symbols, 'escaped @"c.b" must stay verbatim without colliding with @"a.b"'
assert ("edges.zig", '@"x<y"', "", "fn") in symbols, 'escaped @"x<y" must not truncate at <'
assert not any(n == 'b"' for _, n, _, _ in symbols), "finalSegment must not mangle escaped Zig identifiers"
print("  PASS  Zig registration, independent mains, scoped methods, test names, comment boundaries, escaped idents, and decoys")

definitions = list(xml("defs").iter("d"))
for name, path, start, end, kinds, decl_only in (
    ("Point", "core.zig", "pub const Point = struct {", ("};", 7), {"struct"}, False),
    ("Status", "core.zig", "const Status = enum { ready, waiting };", None, {"struct", "type"}, False),
    ("Reply", "core.zig", "const Reply = union(enum) { data: u32, failed: bool };", None, {"struct", "type"}, False),
    ("Handle", "core.zig", "const Handle = opaque {", ("};", 13), {"struct", "type"}, False),
    ("FileError", "core.zig", "const FileError = error{ Missing, PermissionDenied };", None, {"type", "struct"}, False),
    ("readFile", "core.zig", 'extern "c" fn readFile() c_int;', None, {"fn"}, True),
    ("exported", "core.zig", "export fn exported() c_int { return 1; }", None, {"fn"}, False),
    ("inlined", "core.zig", "inline fn inlined() i32 { return 2; }", None, {"fn"}, False),
    ("Box", "core.zig", "pub fn Box(comptime T: type) type {", ("}", 28), {"fn"}, False),
    ("afterEmpty", "degraded.zig", "pub fn afterEmpty() i32 {", ("}", 5), {"fn"}, False),
    ("afterMissing", "degraded_missing.zig", "pub fn afterMissing() i32 {", ("}", 5), {"fn"}, False),
):
    row = only([d for d in definitions if d.get("n") == name], name)
    line = location(path, start)
    assert row.get("t") in kinds and row.get("lang") == "zig", row.attrib
    assert row.get("p") == f"{path}:{line}", row.attrib
    if decl_only:
        assert row.get("decl_only") == "1", (name, row.attrib)
    else:
        assert row.get("decl_only") != "1", (name, row.attrib)
    if end:
        last, last_line = end
        assert (fix / path).read_text().splitlines()[last_line - 1].strip() == last
        assert row.get("e") == str(last_line), row.attrib
print("  PASS  named Zig containers, error sets, qualified fn forms, and type constructors have exact spans")

def callees(name):
    answer = xml(name)
    assert answer.tag == "callees" and answer.get("defs") == "1", (name, answer.attrib)
    return {row.get("n") for row in answer.iter("s")}, answer.attrib

assert callees("main_core")[0] == {"inlined"}, callees("main_core")
assert callees("main_other")[0] == {"otherOnly"}, callees("main_other")
assert callees("control")[0] == {"openFile"}, "bare openFile control lost its real edge"
assert callees("try_call")[0] == {"fallible"}, "try probe lost inner bare call or minted try call"
assert callees("catch_call")[0] == {"fallible"}, "catch probe lost inner bare call or minted catch call"
for zero_probe in ("import", "case_import", "type_call", "method_call"):
    targets, verdict = callees(zero_probe)
    assert not targets and verdict.get("count") == "0", (zero_probe, targets, verdict)
assert callees("builtin")[0] == {"builtinInput"}, "@intCast bound a user symbol or lost its argument call"
assert callees("escaped_call")[0] == {'@"a.b"'}, f'escaped call did not bind verbatim @"a.b": {callees("escaped_call")}'
print("  PASS  independent mains, bare/try/catch/escaped calls resolve; qualified/import/case-collision calls pinned at zero; @intCast ignored")

def test_callers(document, target):
    return [row for row in document.iter("s") if any(call.get("n") == target for call in row.iter("c"))]

metrics = xml("metrics")
without = xml("no-tests")
for target in ("stringSubject", "identifierSubject", "anonymousSubject", "commentedTestTarget"):
    only(test_callers(map_xml, target), target)
    assert not test_callers(without, target), (target, "--ignore-tests kept the test caller")
    subject = only([s for s in metrics.iter("s") if s.get("n") == target and not list(s.iter("c"))], target)
    assert subject.get("tested") == "1", subject.attrib
untouched = only([s for s in metrics.iter("s") if s.get("n") == "untouched"], "untouched")
assert untouched.get("tested") != "1", untouched.attrib
print("  PASS  string-named, declaration-bound and anonymous tests set testScope and mark subjects tested")

# Zig spells its short-circuit joins as words: `a and b or a` is two decisions, exactly as `a && b || a` is in C.
joins = {s.get("n"): s.get("cx") for s in metrics.iter("s") if s.get("n") in ("wordJoins", "noJoins")}
assert joins == {"wordJoins": "4", "noJoins": "2"}, f"Zig and/or must count in cx like &&/||: {joins}"
print("  PASS  Zig `and`/`or` joins count in cyclomatic complexity (wordJoins cx=4 beside the join-free control's 2)")

# Live-parse health assertions:
# - degraded.zig (`const Empty = struct {}`) is recorded by tree-sitter-zig as a zero-width cost identifier
#   (neither ERROR nor MISSING), so measureFileHealth reports errNodes=0 while afterEmpty still extracts.
# - degraded_missing.zig (`const BadStruct = struct { error{foo} }`, STEP 0's lib/std/zon/parse.zig:1219 shape)
#   produces a real MISSING node, so --skipped discloses why="degraded-parse", err="1", err_ratio="0.000".
skipped_rows = {h.get("p"): h.attrib for h in xml("skipped").iter("h")}
assert "degraded.zig" not in skipped_rows, f"empty struct unexpectedly flagged degraded: {skipped_rows}"
assert "degraded_missing.zig" in skipped_rows, skipped_rows
assert skipped_rows["degraded_missing.zig"].get("why") == "degraded-parse", skipped_rows["degraded_missing.zig"]
assert skipped_rows["degraded_missing.zig"].get("err") == "1", skipped_rows["degraded_missing.zig"]
assert skipped_rows["degraded_missing.zig"].get("err_ratio") == "0.000", skipped_rows["degraded_missing.zig"]

deps = xml("deps")
assert "zig" in deps.get("no_file_edges", "").split(",") and deps.get("graph_partial") == "1", deps.attrib
assert not list(deps.iter("e")), f"deferred @import emitted a file edge: {[e.attrib for e in deps.iter('e')]}"
print("  PASS  degraded parse is disclosed and Zig @import produces zero file edges (no_file_edges=zig)")
PY
then
    ok "XML extraction, spans, calls, tests, and disclosure assertions passed"
else
    no "XML extraction, spans, calls, tests, or disclosure assertion failed"
fi

"$BIN" "$FIX" --no-cache >"$TMP/again.xml" 2>/dev/null
"$BIN" "$FIX" --cache="$TMP/cache" >"$TMP/cold.xml" 2>/dev/null
"$BIN" "$FIX" --cache="$TMP/cache" >"$TMP/warm.xml" 2>/dev/null
if [ -s "$TMP/map.xml" ] && cmp -s "$TMP/map.xml" "$TMP/again.xml" && cmp -s "$TMP/map.xml" "$TMP/cold.xml" && cmp -s "$TMP/cold.xml" "$TMP/warm.xml"; then
    ok "determinism and warm == cold cache agreement"
else
    no "determinism or cold/warm cache mismatch"
fi

if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/map.xml" "$TMP/defs.xml" "$TMP/warm.xml" "$TMP/deps.xml" "$TMP/skipped.xml"; then
        ok "xmllint --noout clean on map, defs, warm, deps, skipped"
    else
        no "xmllint --noout failed"
    fi
else
    no "xmllint not found"
fi

( cd "$TMP" && "$BIN" ./fix --no-cache >"$TMP/relative.xml" 2>/dev/null )
if python3 - "$TMP/map.xml" "$TMP/relative.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

def rows(path):
    result = []
    for f in ET.parse(path).iter("f"):
        name = f.get("p").removeprefix("./").removeprefix("fix/")
        for s in f.iter("s"):
            result.append((name, s.get("n"), s.get("t"), s.get("sc", "")))
    return sorted(result)

a, b = rows(sys.argv[1]), rows(sys.argv[2])
assert a and a == b, f"relative root changed Zig symbol identity: len {len(a)} vs {len(b)}"
PY
then
    ok "relative and absolute roots agree on Zig symbols"
else
    no "relative vs absolute root mismatch"
fi

git -C "$FIX" init -q
git -C "$FIX" add -A
git -C "$FIX" -c user.name=zigcheck -c user.email=zigcheck@example.invalid -c commit.gpgsign=false commit -qm baseline
sed 's/^pub fn builtinProbe()/fn builtinProbe()/' "$FIX/refs.zig" >"$TMP/private.zig"
mv "$TMP/private.zig" "$FIX/refs.zig"
sed 's/^pub const Point = struct {/const Point = struct {/' "$FIX/core.zig" >"$TMP/private_core.zig"
mv "$TMP/private_core.zig" "$FIX/core.zig"
"$BIN" "$FIX" --no-cache --edit-check=refs.zig:builtinProbe >"$TMP/public_fn.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache --edit-check=core.zig:Point >"$TMP/public_type.xml" 2>/dev/null
if python3 - "$TMP/public_fn.xml" "$TMP/public_type.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

for path in sys.argv[1:]:
    verdict = ET.parse(path).getroot()
    assert verdict.tag == "edit-check", (path, verdict.tag)
    assert verdict.get("status") == "contract-change", (path, verdict.attrib)
    assert verdict.get("public_was") == "1" and verdict.get("public_now") == "0", (path, verdict.attrib)
PY
then
    ok "removing pub changes public contract for both fn and container definitions"
else
    no "removing pub did not report contract-change"
fi

# quality-delta dead-code exemption: Zig test declarations are runner-invoked, while unused production fns stay dead.
QDR="$TMP/qd_repo"
mkdir -p "$QDR"
cat >"$QDR/lib.zig" <<'ZIG'
pub fn qdSubject() i32 {
    return 1;
}
ZIG
git -C "$QDR" init -q
git -C "$QDR" add -A
git -C "$QDR" -c user.name=zigcheck -c user.email=zigcheck@example.invalid -c commit.gpgsign=false commit -qm base
cat >>"$QDR/lib.zig" <<'ZIG'

fn qdUnusedProd() i32 {
    return qdSubject() + 1;
}

test "qd smoke" {
    _ = qdSubject();
}

test qdSubject {
    _ = qdSubject();
}

test {
    _ = qdSubject();
}
ZIG
"$BIN" "$QDR" --no-cache --quality-delta --legend=compact >"$TMP/qd.xml" 2>/dev/null
if python3 - "$TMP/qd.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

root = ET.parse(sys.argv[1]).getroot()
dead = [r.get("sym", "") for r in root.iter("r") if r.get("kind") == "dead-code"]
assert any(s.endswith("qdUnusedProd") for s in dead), f"unused Zig fn must report dead-code: {dead}"
assert not any("test" in s for s in dead), f"Zig test declarations must be exempt from quality-delta dead-code: {dead}"
PY
then
    ok "quality-delta exempts Zig test declarations from dead-code while still catching unused production fns"
else
    no "quality-delta Zig dead-code exemption check failed: $( cat "$TMP/qd.xml" )"
fi

# --lint honesty: naming-predicate / naming-setter stay inert (not measured zero) until Zig return-type parsing exists.
"$BIN" "$FIX" --no-cache --lint >"$TMP/lint.xml" 2>/dev/null
if python3 - "$TMP/lint.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

zr = ET.parse(sys.argv[1]).getroot().find("zero_rules")
assert zr is not None, "missing <zero_rules> row in --lint output"
ran = set(filter(None, (zr.get("ran") or "").split(",")))
inert = set(filter(None, (zr.get("inert") or "").split(",")))
for rule in ("naming-predicate", "naming-setter"):
    assert rule in inert and rule not in ran, (rule, ran, inert)
PY
then
    ok "--lint marks naming-predicate and naming-setter inert (not measured zero) on Zig"
else
    no "--lint reported naming-predicate or naming-setter as measured zero on Zig"
fi

# Sibling-container bare call (#1070 review): `helper()` inside A.run binds to A.helper only, never to B.helper, with B's
# namesake in the same file (nearer the call) and in another file.
SIB="$TMP/sib"
mkdir -p "$SIB" || exit 2
printf 'const A = struct {\n    fn helper() i32 {\n        return 1;\n    }\n    fn run() i32 {\n        return helper();\n    }\n};\nconst B = struct {\n    fn helper() i32 {\n        return 2;\n    }\n};\n' >"$SIB/s.zig"
printf 'pub const C = struct {\n    fn helper() i32 {\n        return 3;\n    }\n};\n' >"$SIB/t.zig"
"$BIN" "$SIB" --no-cache --callees=run >"$TMP/sib_callees.xml" 2>/dev/null
"$BIN" "$SIB" --no-cache --callers=helper >"$TMP/sib_callers.xml" 2>/dev/null
if python3 - "$TMP/sib_callees.xml" "$TMP/sib_callers.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

ce = ET.parse(sys.argv[1]).getroot()
assert [(s.get("n"), s.get("p")) for s in ce.iter("s")] == [("A.helper", "s.zig:2")], ce.attrib
cr = ET.parse(sys.argv[2]).getroot()
defs = {d.get("ix"): d.get("sc") for d in cr.iter("def")}
rows = [(s.get("n"), s.get("of_def")) for s in cr.iter("s")]
assert len(rows) == 1 and rows[0][0] == "A.run" and defs[rows[0][1]] == "A", (rows, defs)
PY
then
    ok "bare helper() in A.run binds A.helper only; B.helper and C.helper have no caller A.run"
else
    no "sibling-container bare call: $( grep -o '<callees.*' "$TMP/sib_callees.xml" )"
fi

# Mixed corpus (#1070 review): Python makes naming-predicate / naming-setter applicable, so their zero sits under ran=; Zig
# was still never read, and <zero_rules> must say so per rule (ran_unread_for_lang=rule:zig). Control: the Python-only twin
# carries no such attribute, and a rule that reads Zig (naming-short) is never named there.
MIXLINT="$TMP/mixlint"
mkdir -p "$MIXLINT/py" || exit 2
printf 'def is_ready():\n    return True\n' >"$MIXLINT/a.py"
printf 'fn isReady() u32 {\n    return 1;\n}\n' >"$MIXLINT/b.zig"
printf 'def is_ready():\n    return True\n' >"$MIXLINT/py/a.py"
"$BIN" "$MIXLINT" --no-cache --lint >"$TMP/mixlint.xml" 2>/dev/null
"$BIN" "$MIXLINT/py" --no-cache --lint >"$TMP/pylint.xml" 2>/dev/null
if python3 - "$TMP/mixlint.xml" "$TMP/pylint.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

zr = ET.parse(sys.argv[1]).getroot().find("zero_rules")
assert zr is not None, "missing <zero_rules> row in mixed --lint output"
ran = set(filter(None, (zr.get("ran") or "").split(",")))
unread = (zr.get("ran_unread_for_lang") or "").split(",")
for rule in ("naming-predicate", "naming-setter"):
    assert rule in ran, (rule, ran)
assert unread == ["naming-predicate:zig", "naming-setter:zig"], f"mixed Python+Zig zero must name Zig unread: {zr.attrib}"
py = ET.parse(sys.argv[2]).getroot().find("zero_rules")
assert py is not None and py.get("ran_unread_for_lang") is None, f"Python-only control grew the attribute: {py.attrib}"
PY
then
    ok "--lint on Python+Zig names naming-predicate:zig and naming-setter:zig as unread beside their ran= zero; Python-only stays bare"
else
    no "--lint mixed Python+Zig zero hid unread Zig: $( grep -o '<zero_rules[^>]*>' "$TMP/mixlint.xml" )"
fi

# --help-task at-line routing: Zig FILE:LINE routes to --at (supported) instead of --slice (unsupported).
"$BIN" "$FIX" --no-cache --help-task="inspect core.zig:2" >"$TMP/route.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache --at=core.zig:2 >"$TMP/at.xml" 2>/dev/null
if python3 - "$TMP/route.xml" "$TMP/at.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

route = ET.parse(sys.argv[1]).getroot()
run_text = "".join(route.find(".//run").itertext())
assert "--at=" in run_text and "core.zig:2" in run_text and "--slice=" not in run_text, run_text
at_root = ET.parse(sys.argv[2]).getroot()
assert at_root.tag == "at" and at_root.get("sym") == "Point", at_root.attrib
PY
then
    ok "--help-task routes Zig file:line to working --at instead of unsupported --slice"
else
    no "--help-task Zig file:line routing failed"
fi

# Multi-definition floor (#1058 review): twins.zig defines twinPut in two containers and calls it only as l.twinPut() /
# r.twinPut(), which STEP 1 does not capture. The zero is a language floor, so the answer must say so exactly as a
# one-definition zero does (set="floor" with why= naming zero and lang). Control: a Python twin pair, whose language the
# caller grade has a gap-table row for, still carries no set= (ungraded under C1), byte-for-byte as before.
"$BIN" "$FIX" --no-cache --callers=twinPut >"$TMP/twins.xml" 2>"$TMP/twins.err"
PYTWIN="$TMP/pytwin"
mkdir -p "$PYTWIN" || exit 2
printf 'class Left:\n    def twin_put(self):\n        return 1\n\n\nclass Right:\n    def twin_put(self):\n        return 2\n' >"$PYTWIN/twins.py"
"$BIN" "$PYTWIN" --no-cache --callers=twin_put >"$TMP/pytwins.xml" 2>"$TMP/pytwins.err"
if python3 - "$TMP/twins.xml" "$TMP/pytwins.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET

zig = ET.parse(sys.argv[1]).getroot()
assert zig.tag == "callers" and zig.get("defs") == "2" and zig.get("count") == "0", zig.attrib
why = set((zig.get("why") or "").split(","))
assert zig.get("set") == "floor" and {"zero", "lang"} <= why, f"multi-definition Zig zero must disclose its floor: {zig.attrib}"
py = ET.parse(sys.argv[2]).getroot()
assert py.tag == "callers" and py.get("defs") == "2" and py.get("count") == "0", py.attrib
assert py.get("set") is None and py.get("why") is None, f"a gap-table language's multi-definition answer stays ungraded: {py.attrib}"
PY
then
    ok "a two-definition Zig zero says set=floor why=zero,lang; the Python twin control stays ungraded"
else
    no "multi-definition floor disclosure: $( head -c 400 "$TMP/twins.xml" ) / $( head -c 300 "$TMP/pytwins.xml" )"
fi

# ZIG-LEXICAL-BIND (#1070 review, CR 4970999375): Zig names bind lexically. A bare call names the nearest enclosing scope's
# definition (the container, an outer one, then the file's top level) and never another file's (only @import + a qualified
# name reaches one, or an alias the file writes: then the ladder decides as before). (L1) CR's own layout: A.run's helper() is A.helper; a container that defines no helper reaches the
# file's top level, never a sibling container's B.helper (no top-level helper: no edge). (L2) a top-level helper beside
# B.helper: a top-level caller binds the top-level one alone, never split. (L3) another file's B.helper is out of reach.
LEX="$TMP/lex"
mkdir -p "$LEX/one" "$LEX/two" "$LEX/three" || exit 2
printf 'const A = struct {\n    fn helper() void {}\n    fn run() void {\n        helper();\n    }\n};\nconst B = struct {\n    fn helper() void {}\n};\nconst D = struct {\n    fn lone() void {\n        helper();\n    }\n};\n' >"$LEX/one/m.zig"
printf 'fn helper() void {}\nconst B = struct {\n    fn helper() void {}\n    fn inner() void {\n        helper();\n    }\n};\nfn caller() void {\n    helper();\n}\n' >"$LEX/two/m.zig"
printf 'fn crossCaller() void {\n    helper();\n}\n' >"$LEX/three/a.zig"
printf 'pub const B = struct {\n    pub fn helper() void {}\n    pub fn aliased() void {}\n};\n' >"$LEX/three/b.zig"
printf 'const aliased = @import("b.zig").B.aliased;\nfn aliasCaller() void {\n    aliased();\n}\n' >"$LEX/three/c.zig"
# (L6) CR 4990550545: the declaration scan reads `@"name"` whole. `@"helper"()` is a call, not a declaration of `helper` that
# would hand D.lone back to the ladder (A.helper + B.helper); `const @"type" = @import("b.zig").B.@"type";` declares `@"type"`,
# so the call through it keeps the ladder's edge instead of reading unresolved=.
mkdir -p "$LEX/six" "$LEX/seven" || exit 2
printf 'const A = struct {\n    fn helper() void {}\n};\nconst B = struct {\n    fn helper() void {}\n};\nconst D = struct {\n    fn lone() void {\n        @"helper"();\n    }\n};\n' >"$LEX/six/m.zig"
printf 'const @"type" = @import("b.zig").B.@"type";\nfn typeCaller() void {\n    @"type"();\n}\n' >"$LEX/seven/a.zig"
printf 'pub const B = struct {\n    pub fn @"type"() void {}\n};\n' >"$LEX/seven/b.zig"
# Each query keeps its exit status: a caller that is not indexed answers found=0 and exits 1, and that must never pass as an
# empty callee list (CR 4990550548). Every arm needs exit 0 and a matched definition; the arm count must reach 8.
lexq() {
    "$BIN" "$1" --no-cache --callees="$2" >"$TMP/$3.xml" 2>/dev/null
    local rc=$?
    if [ "$rc" -ne 0 ]; then
        echo "exit $rc" >"$TMP/$3.xml"   # not XML: the arm reads UNPARSED and fails
    fi
}
lexq "$LEX/one" run lex_run
lexq "$LEX/one" lone lex_lone
lexq "$LEX/two" caller lex_caller
lexq "$LEX/two" inner lex_inner
lexq "$LEX/three" crossCaller lex_cross
lexq "$LEX/three" aliasCaller lex_alias
lexq "$LEX/six" lone lex_qcall
lexq "$LEX/seven" typeCaller lex_qalias
lexarms=0
for arm in \
    "L1 CR layout: A.run -> A.helper only|lex_run|A.helper m.zig:2" \
    "L1 a container without helper reaches no sibling's B.helper|lex_lone|" \
    "L2 a top-level caller binds the top-level helper, never split with B.helper|lex_caller|helper m.zig:1" \
    "L2 B.inner binds its own container's B.helper over the top-level one|lex_inner|B.helper m.zig:3" \
    "L3 a bare call never binds another file's B.helper|lex_cross|" \
    "L3 control: a file-level alias (const aliased = ...B.aliased) keeps its edge|lex_alias|B.aliased b.zig:3" \
    "L6 a quoted call @\"helper\"() declares nothing: D.lone reaches no sibling's helper|lex_qcall|" \
    "L6 const @\"type\" = ...B.@\"type\" declares @\"type\": the call through it keeps its edge|lex_qalias|B.@\"type\" b.zig:2"; do
    label="${arm%%|*}"; rest="${arm#*|}"; file="${rest%%|*}"; want="${rest#*|}"
    got="$( python3 - "$TMP/$file.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET
try:
    root = ET.parse(sys.argv[1]).getroot()
except (ET.ParseError, OSError) as e:
    print(f"UNPARSED({e})")
    sys.exit()
if root.get("found") == "0" or root.get("defs", "0") == "0":
    print(f"QUERY-FAILED(found={root.get('found')} defs={root.get('defs')})")
    sys.exit()
print(",".join(f'{s.get("n")} {s.get("p")}' for s in root.iter("s")))
PY
)"
    lexarms=$(( lexarms + 1 ))
    if [ "$got" = "$want" ]; then
        ok "$label"
    else
        no "$label: want [$want] got [$got]"
    fi
done
if [ "$lexarms" -eq 8 ]; then
    ok "lexical arms: all 8 ran"
else
    no "lexical arms: $lexarms of 8 ran"
fi

# (L4) CR 4970999385: `@"name"` is `name` when its quotes are needless, at the definition and the call; a name the quotes
# carry (a keyword, a primitive, an integer type, a dot) stays verbatim and meets only its own quoted spelling.
QID="$TMP/qid"
mkdir -p "$QID" || exit 2
printf 'fn @"foo"() void {}\nfn bar() void {}\npub fn @"type"() void {}\nfn @"u8"() void {}\nfn qidCaller() void {\n    foo();\n    @"bar"();\n    @"type"();\n    @"u8"();\n}\n' >"$QID/q.zig"
"$BIN" "$QID" --no-cache --callees=qidCaller >"$TMP/qid.xml" 2>/dev/null
"$BIN" "$QID" --no-cache --defs=foo,bar >"$TMP/qid_defs.xml" 2>/dev/null
if python3 - "$TMP/qid.xml" "$TMP/qid_defs.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET
got = sorted(f'{s.get("n")} {s.get("p")}' for s in ET.parse(sys.argv[1]).getroot().iter("s"))
assert got == ['@"type" q.zig:3', '@"u8" q.zig:4', 'bar q.zig:2', 'foo q.zig:1'], got
defs = sorted(d.get("n") for d in ET.parse(sys.argv[2]).getroot().iter("d"))
assert defs == ["bar", "foo"], defs
PY
then
    ok 'L4 @"foo" / foo and bar / @"bar" meet on one key; @"type" and @"u8" stay quoted'
else
    no "L4 quoted identifiers: $( grep -o '<s [^>]*>' "$TMP/qid.xml" | tr '\n' ' ' )"
fi

# (L5) CR 4970999392: `export fn` is public API (the C ABI), as `pub fn` is: removing `export` is a contract change.
EXP="$TMP/exp"
mkdir -p "$EXP" || exit 2
printf 'export fn api() void {}\npub fn pubApi() void {}\n' >"$EXP/m.zig"
git -C "$EXP" init -q
git -C "$EXP" add -A
git -C "$EXP" -c user.name=zigcheck -c user.email=zigcheck@example.invalid -c commit.gpgsign=false commit -qm base
printf 'fn api() void {}\npub fn pubApi() void {}\n' >"$EXP/m.zig"
"$BIN" "$EXP" --no-cache --edit-check=m.zig:api >"$TMP/exp.xml" 2>/dev/null
if python3 - "$TMP/exp.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET
v = ET.parse(sys.argv[1]).getroot()
assert v.tag == "edit-check" and v.get("status") == "contract-change", v.attrib
assert v.get("public_was") == "1" and v.get("public_now") == "0", v.attrib
PY
then
    ok "L5 removing export from export fn is a contract change (public_was=1 public_now=0)"
else
    no "L5 export fn not read as public API: $( grep -o '<edit-check[^>]*>' "$TMP/exp.xml" )"
fi

# .zon is not a source language: an isolated fixture indexes the same number of files with and without a .zon beside its
# one .zig (the map's files= count), so a .zon read as anything, symbols or not, fails here.
ZON="$TMP/zon"
mkdir -p "$ZON/without" "$ZON/with" || exit 2
printf 'pub fn zonPeer() void {}\n' >"$ZON/without/x.zig"
cp "$ZON/without/x.zig" "$ZON/with/x.zig"
cp "$FIX_SRC/data.zon" "$ZON/with/data.zon"
zon_without="$( "$BIN" "$ZON/without" --no-cache 2>/dev/null | grep -o 'files=[0-9][0-9]*' | head -1 )"
zon_with="$( "$BIN" "$ZON/with" --no-cache 2>/dev/null | grep -o 'files=[0-9][0-9]*' | head -1 )"
if [ "$zon_without" = "files=1" ] && [ "$zon_with" = "$zon_without" ]; then
    ok ".zon is not indexed: files= is 1 with and without data.zon beside x.zig"
else
    no ".zon changed the indexed file count: without [$zon_without] with [$zon_with]"
fi

PATH="$( cd "$( dirname "$BIN" )" && pwd ):$PATH" "$BIN" "$FIX" --doctor >"$TMP/doctor.xml" 2>/dev/null
if python3 - "$TMP/doctor.xml" <<'PY'
import sys
from xml.etree import ElementTree as ET
rows = [c for c in ET.parse(sys.argv[1]).iter("c") if c.get("n") == "grammars"]
assert len(rows) == 1 and rows[0].get("ok") == "1" and rows[0].get("loaded") == rows[0].get("expected") == "29", [r.attrib for r in rows]
PY
then
    ok "doctor loads all 29 grammars and queries"
else
    no "doctor did not load 29 grammars"
fi

echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
