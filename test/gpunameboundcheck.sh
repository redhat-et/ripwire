#!/usr/bin/env bash
# gpunameboundcheck.sh — METAL-NAMEBOUND (AUDIT-1227 finding M1, work-list row 3; CUDA driver-API twin).
#
#   test/gpunameboundcheck.sh [BIN]
#   RIPWIRE_BIN=asan/ripwire test/gpunameboundcheck.sh
#
# THE FAILURE THIS PINS (measured 2026-12-29 on 0.7.3-dev.20+g9732d8ddd): a GPU entry point a host loads BY NAME STRING
# (Swift `library.makeFunction(name: "blurKernel")`, ObjC `[library newFunctionWithName:@"sceneFragment"]`, CUDA driver API
# `cuModuleGetFunction(&fn, mod, "addKernel")`) has no call edge, so `--safe-delete=blurKernel` answered `uses="0"
# risk="none-found"`, byte for byte the answer of `unusedKernel`, which nothing names. Now --callers, --uses and --safe-delete
# carry name_bound="1" for an entry point (the test --affected's name_bound= uses), and --uses / --safe-delete count as a use
# (role="string" rows) each string literal whose WHOLE text is the name that is plausibly a by-name load: one whole argument of a
# call (not a keyword's, a declaration's or an ALL-CAPS macro's), in a non-test C/C++/ObjC/Swift/Python/Rust file, outside the
# entry point's own body (gpunamebound.h WHAT). --callers' count does not move. Arm G pins what must NOT count (rev-3fix 3.1).
#
# Fixture test/gpunameboundfix/ (written for this gate): Shaders/*.metal (kernel, vertex, fragment entry points; helperTone, a
# plain function), App/Renderer.swift (the Swift host, plus a literal that only CONTAINS a name, a sentence that holds one, a
# name in a comment, and the non-entry helper's name as a string), App/ObjCRenderer.m (the ObjC host), cuda/kernels.cu (three
# kernels: one loaded by the driver API only, one named nowhere indexed, one launched by <<<>>> AND named), host/driver.cpp
# (cuModuleGetFunction), py/load.py (a single-quoted literal), tools/launch.hip (unindexed: .hip is unsupported-ext; it names
# orphanKernel, which therefore stays none-found, as its own body's literal naming itself does not count); arm G's non-loads
# (py/config.py, App/Settings.swift, host/dispatch.cpp, tests/test_names.py naming kernels in cuda/unused.cu and Shaders/Extra.metal)
# and arm H's further loader shapes (App/Pipelines.swift, App/ObjCShade.m, py/load.py:9, host/wrap.cpp).
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/gpunameboundfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" gpunameboundcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "gpunameboundcheck: BIN=$BIN  FIX=$FIX"

rw(){ "$BIN" "$FIX" --no-cache "$@" 2>/dev/null; }
check(){ local y=$1 n=$2; shift 2; if "$@"; then ok "$y"; else no "$n"; fi; }
has(){ grep -q -- "$1" "$2"; }
lacks(){ [ -s "$2" ] && ! grep -q -- "$1" "$2"; }   # a negative verdict needs a document to read: an empty one proves nothing
attr(){ sed -n "s/.*<$1 [^>]*$2=\"\([^\"]*\)\".*/\1/p" | head -1; }   # attr ROOTTAG NAME < doc
# sites DOC: one "ROLE FILE:LINE" line per use site, from either row form (<u role= p=FILE:LINE> or <f p=FILE><u role= l=L1,L2>)
sites(){ python3 -c '
import re, sys
doc = open(sys.argv[1]).read()
doc = re.sub(r"<!--.*?-->", "", doc, flags=re.S)
for m in re.finditer(r"<f p=\"([^\"]*)\">(.*?)</f>|<u ([^>]*)/>", doc, re.S):
    if m.group(1) is not None:
        for u in re.finditer(r"<u ([^>]*)/>", m.group(2)):
            a = dict(re.findall(r"(\w+)=\"([^\"]*)\"", u.group(1)))
            for l in a.get("l", "").split(","):
                print(a.get("role"), m.group(1) + ":" + l)
    else:
        a = dict(re.findall(r"(\w+)=\"([^\"]*)\"", m.group(3)))
        if "p" in a:
            print(a.get("role"), a["p"])
' "$1"; }
# srow FILE LINE DOC: a role="string" use row at FILE:LINE
srow(){ sites "$3" | grep -qx "string $1:$2"; }
# nstring DOC: how many role="string" sites the document lists
nstring(){ sites "$1" | grep -c '^string '; }
mcp_text(){
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$1" \
        | "$BIN" --mcp 2>/dev/null | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin)
print("__ERROR__:" + r["error"].get("message","") if "error" in r else r["result"]["content"][0]["text"])
'
}

# ── A) a string-loaded entry point: name_bound=1, a role="string" use at the host line, risk not none-found ─────────────────
# spec: SYMBOL|FILE:LINE[ FILE:LINE…]  (every by-name load literal of SYMBOL in the fixture)
for spec in "blurKernel|App/Renderer.swift:14" "sceneVertex|App/Renderer.swift:13" "sceneFragment|App/ObjCRenderer.m:9" \
            "addKernel|host/driver.cpp:7 py/load.py:5"; do
    s="${spec%%|*}"; sites="${spec#*|}"; want=0
    for site in $sites; do   # premise: the fixture line really holds the quoted name
        f="${site%%:*}"; l="${site##*:}"; want=$(( want + 1 ))
        if sed -n "${l}p" "$FIX/$f" | grep -qE "[\"']$s[\"']"; then ok "A: premise $f:$l holds the literal \"$s\""
        else no "A: premise $f:$l does not hold \"$s\" (fixture moved?)"; fi
    done
    rw --uses="$s" --legend=full >"$TMP/u"
    nb="$( attr uses name_bound <"$TMP/u" )"
    check "A: --uses=$s name_bound=1" "A: --uses=$s name_bound=${nb:-absent}, want 1" [ "$nb" = "1" ]
    for site in $sites; do
        f="${site%%:*}"; l="${site##*:}"
        check "A: --uses=$s lists role=\"string\" at $f:$l" "A: --uses=$s has no role=\"string\" row at $f:$l" srow "$f" "$l" "$TMP/u"
    done
    n="$( nstring "$TMP/u" )"
    check "A: --uses=$s string rows=$n (every literal, nothing else)" "A: --uses=$s string rows=$n, want $want" [ "$n" = "$want" ]
    c="$( attr uses count <"$TMP/u" )"
    check "A: --uses=$s count=$c counts them" "A: --uses=$s count=${c:-?}, want >= $want" [ "${c:-0}" -ge "$want" ]
    check "A: --uses=$s legend defines name_bound= and role=\"string\"" "A: --uses=$s full legend lacks a clause" \
          eval 'has "name_bound=1:" "$TMP/u" && has "role=\\\"string\\\": a string literal" "$TMP/u"'
    rw --uses="$s" --legend=compact >"$TMP/uc"
    check "A: --uses=$s compact legend defines name_bound= and role=string" "A: --uses=$s compact legend lacks a reading" \
          eval 'has "name_bound=1:" "$TMP/uc" && has "<u role=string>" "$TMP/uc"'
    rw --safe-delete="$s" --legend=full >"$TMP/sd"
    risk="$( attr safe-delete risk <"$TMP/sd" )"; nb="$( attr safe-delete name_bound <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
    check "A: --safe-delete=$s risk=$risk (not none-found)" "A: --safe-delete=$s risk=${risk:-?}, want uses-exist" [ "$risk" = "uses-exist" ]
    check "A: --safe-delete=$s name_bound=1 uses=$u" "A: --safe-delete=$s name_bound=${nb:-absent} uses=${u:-?}, want 1 and >= $want" \
          eval '[ "$nb" = "1" ] && [ "${u:-0}" -ge "$want" ]'
    check "A: --safe-delete=$s legend defines name_bound= and the uses= clause" "A: --safe-delete=$s legend lacks a clause" \
          eval 'has "name_bound=1:" "$TMP/sd" && has "uses= also counts each string literal" "$TMP/sd"'
    rw --safe-delete="$s" --legend=compact >"$TMP/sdc"
    check "A: --safe-delete=$s compact legend defines name_bound=" "A: --safe-delete=$s compact legend lacks name_bound=" has "name_bound=1:" "$TMP/sdc"
    rw --callers="$s" --legend=full >"$TMP/c"
    nb="$( attr callers name_bound <"$TMP/c" )"; c="$( attr callers count <"$TMP/c" )"
    check "A: --callers=$s name_bound=1 count=$c (no edge added)" "A: --callers=$s name_bound=${nb:-absent} count=${c:-?}, want 1 and 0" \
          eval '[ "$nb" = "1" ] && [ "$c" = "0" ]'
    check "A: --callers=$s legend defines name_bound=" "A: --callers=$s legend lacks name_bound=" has "name_bound=1:" "$TMP/c"
    rw --callers="$s" --legend=compact >"$TMP/cc"
    check "A: --callers=$s compact legend defines name_bound=" "A: --callers=$s compact legend lacks name_bound=" has "name_bound=1:" "$TMP/cc"
done

# ── B) an entry point launched by <<<>>> AND named by a string: --callers keeps its proven count, --uses adds the literal ──────
rw --callers=launchedKernel >"$TMP/lc"
c="$( attr callers count <"$TMP/lc" )"; nb="$( attr callers name_bound <"$TMP/lc" )"
check "B: --callers=launchedKernel count=$c name_bound=$nb (the <<<>>> edge, nothing more)" \
      "B: --callers=launchedKernel count=${c:-?} name_bound=${nb:-absent}, want 1 and 1" eval '[ "$c" = "1" ] && [ "$nb" = "1" ]'
rw --uses=launchedKernel >"$TMP/lu"
check "B: --uses=launchedKernel role=\"string\" at host/driver.cpp:8" "B: --uses=launchedKernel lacks the driver literal" srow host/driver.cpp 8 "$TMP/lu"
check "B: --uses=launchedKernel keeps its call row" "B: --uses=launchedKernel lost its call row" has 'role="call"' "$TMP/lu"

# ── C) an entry point nobody names in an indexed file: verdict unchanged, plus name_bound=1 ──────────────────────────────────
# unusedKernel: named only inside a comment (App/Renderer.swift:17); orphanKernel: named only in tools/launch.hip (unindexed) and
# inside its own body (a function naming itself binds nothing)
check "C: premise — a comment holds \"unusedKernel\"" "C: premise — no comment names unusedKernel (fixture moved?)" \
      eval 'sed -n 17p "$FIX/App/Renderer.swift" | grep -q "// .*\"unusedKernel\""'
check "C: premise — tools/launch.hip holds \"orphanKernel\"" "C: premise — launch.hip lost the literal" grep -q '"orphanKernel"' "$FIX/tools/launch.hip"
check "C: premise — orphanKernel's own body names itself (cuda/kernels.cu:8)" "C: premise — the self-naming literal moved" \
      eval 'sed -n 8p "$FIX/cuda/kernels.cu" | grep -q "report_arch(\"orphanKernel\")"'
rw --skipped >"$TMP/sk"
check "C: premise — tools/launch.hip is not indexed (unsupported-ext)" "C: premise — launch.hip is indexed now; arm C2 tests nothing" \
      grep -q 'p="tools/launch.hip" why="unsupported-ext"' "$TMP/sk"
for s in unusedKernel orphanKernel; do
    rw --safe-delete="$s" >"$TMP/sd"
    risk="$( attr safe-delete risk <"$TMP/sd" )"; nb="$( attr safe-delete name_bound <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
    check "C: --safe-delete=$s risk=$risk uses=$u name_bound=$nb (no literal counted; a host outside the tree may load it)" \
          "C: --safe-delete=$s risk=${risk:-?} uses=${u:-?} name_bound=${nb:-absent}, want none-found 0 1" \
          eval '[ "$risk" = "none-found" ] && [ "$u" = "0" ] && [ "$nb" = "1" ]'
    rw --uses="$s" >"$TMP/u"
    check "C: --uses=$s lists no role=\"string\" row" "C: --uses=$s counted a comment or an unindexed literal" lacks 'role="string"' "$TMP/u"
done

# ── D) a NON-entry function whose name is a string: unchanged, no name_bound, no string row ─────────────────────────────────
check "D: premise — App/Renderer.swift holds \"helperTone\"" "D: premise lost" grep -q '"helperTone"' "$FIX/App/Renderer.swift"
for v in uses safe-delete callers; do
    rw --"$v"=helperTone >"$TMP/d"
    check "D: --$v=helperTone carries no name_bound" "D: --$v=helperTone carries name_bound or answered nothing" lacks 'name_bound' "$TMP/d"
    check "D: --$v=helperTone lists no role=\"string\" row" "D: --$v=helperTone counted a non-entry string" lacks 'role="string"' "$TMP/d"
done

# the counts too: helperTone's one use is Compute.metal's call (its declaration and definition are defs=2); a string named it
rw --safe-delete=helperTone >"$TMP/d"
u="$( attr safe-delete uses <"$TMP/d" )"; risk="$( attr safe-delete risk <"$TMP/d" )"
check "D: --safe-delete=helperTone uses=$u risk=$risk (the string is not counted)" "D: --safe-delete=helperTone uses=${u:-?} risk=${risk:-?}, want 1 untested-radius" \
      eval '[ "$u" = "1" ] && [ "$risk" = "untested-radius" ]'
rw --uses=helperTone >"$TMP/d"
c="$( attr uses count <"$TMP/d" )"
check "D: --uses=helperTone count=$c" "D: --uses=helperTone count=${c:-?}, want 1" [ "$c" = "1" ]

# ── E) a literal that only CONTAINS the name is not counted ───────────────────────────────────────────────────────────────
check "E: premise — Renderer.swift:15 holds \"blurKernelV2\", :16 a sentence naming blurKernel" "E: premise lost" \
      eval 'sed -n 15p "$FIX/App/Renderer.swift" | grep -q "\"blurKernelV2\"" && sed -n 16p "$FIX/App/Renderer.swift" | grep -q "\"use blurKernel here\""'
rw --uses=blurKernel >"$TMP/u"
for l in 15 16; do
    check "E: --uses=blurKernel has no row at App/Renderer.swift:$l" "E: --uses=blurKernel counted the line-$l literal (substring match)" \
          eval '[ -s "$TMP/u" ] && ! srow App/Renderer.swift '"$l"' "$TMP/u"'
done

# ── G) a whole-name literal that is NOT a by-name load changes nothing (review rev-3fix defect 3.1) ────────────────────────
# Measured on 9732d8ddd..bac66cdaa: ANY whole-name literal counted, so a never-launched kernel read uses-exist through a Python
# dict key, a default argument, a comparison, a test assert, a dispatch-macro label (vLLM's 8 of 14 string rows). Each kernel
# below is named ONLY by the one literal of its spec (cuda/unused.cu, Shaders/Extra.metal): its verdict must stay none-found
# uses=0, with name_bound=1 still on, and --uses must list no role="string" row.
# spec: SYMBOL|FILE:LINE|SHAPE
gseen=0
for spec in "reluKernel|py/config.py:1|dict key" "geluKernel|py/config.py:4|default argument" "cmpKernel|py/config.py:9|== comparison" \
            "matchKernel|py/config.py:13|in membership" "anyKernel|py/config.py:17|membership inside a call's generator" \
            "deadKernel|tests/test_names.py:2|test assert" "testLoadKernel|tests/test_names.py:6|loader call in a test file" \
            "labelKernel|host/dispatch.cpp:5|ALL-CAPS dispatch-macro label" "swiftDictKernel|App/Settings.swift:1|Swift dictionary key" \
            "swiftDefaultKernel|App/Settings.swift:3|Swift default parameter"; do
    s="${spec%%|*}"; rest="${spec#*|}"; site="${rest%%|*}"; shape="${rest#*|}"; f="${site%%:*}"; l="${site##*:}"
    seen="$( sed -n "${l}p" "$FIX/$f" | grep -cE "[\"']$s[\"']" )"   # premise: the arm reads a literal that is really there
    if [ "${seen:-0}" -ge 1 ]; then ok "G: premise $f:$l holds the literal \"$s\" ($shape)"; gseen=$(( gseen + 1 ))
    else no "G: premise $f:$l does not hold \"$s\" (fixture moved?) — the arm saw nothing"; fi
    rw --safe-delete="$s" >"$TMP/sd"
    risk="$( attr safe-delete risk <"$TMP/sd" )"; nb="$( attr safe-delete name_bound <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
    check "G: --safe-delete=$s risk=$risk uses=$u name_bound=$nb ($shape is no load)" \
          "G: --safe-delete=$s risk=${risk:-?} uses=${u:-?} name_bound=${nb:-absent}, want none-found 0 1 ($shape counted)" \
          eval '[ "$risk" = "none-found" ] && [ "$u" = "0" ] && [ "$nb" = "1" ]'
    rw --uses="$s" >"$TMP/u"
    ns="$( nstring "$TMP/u" )"; nbu="$( attr uses name_bound <"$TMP/u" )"
    check "G: --uses=$s string rows=$ns name_bound=$nbu" "G: --uses=$s string rows=${ns:-?} name_bound=${nbu:-absent}, want 0 and 1 ($shape listed)" \
          eval '[ "$ns" = "0" ] && [ "$nbu" = "1" ]'
done
check "G: read $gseen non-load literals" "G: read no non-load literal at all — the arm proves nothing" [ "$gseen" -ge 1 ]

# ── H) more real loader shapes still count: a second labelled argument (Swift), a multi-keyword message (ObjC), a keyword
#       argument (CuPy), a call through the project's own wrapper (C++) ─────────────────────────────────────────────────────
hseen=0
for spec in "tintKernel|App/Pipelines.swift:4" "shadeKernel|App/ObjCShade.m:9" "pyKwKernel|py/load.py:9" "wrapKernel|host/wrap.cpp:12"; do
    s="${spec%%|*}"; site="${spec#*|}"; f="${site%%:*}"; l="${site##*:}"
    if sed -n "${l}p" "$FIX/$f" | grep -qE "[\"']$s[\"']"; then ok "H: premise $f:$l holds the literal \"$s\""
    else no "H: premise $f:$l does not hold \"$s\" (fixture moved?)"; fi
    rw --uses="$s" >"$TMP/u"
    ns="$( nstring "$TMP/u" )"; hseen=$(( hseen + ${ns:-0} ))
    check "H: --uses=$s role=\"string\" at $f:$l, the only string row" "H: --uses=$s string rows=${ns:-?}, want exactly the $f:$l load" \
          eval '[ "$ns" = "1" ] && srow "$f" "$l" "$TMP/u"'
    rw --safe-delete="$s" >"$TMP/sd"
    risk="$( attr safe-delete risk <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
    check "H: --safe-delete=$s risk=$risk uses=$u" "H: --safe-delete=$s risk=${risk:-?} uses=${u:-?}, want uses-exist 1" \
          eval '[ "$risk" = "uses-exist" ] && [ "$u" = "1" ]'
done
check "H: counted $hseen loader literals" "H: counted no loader literal — the arm proves nothing" [ "$hseen" -ge 1 ]

# ── I) the counted string rows sit ahead of the alias rows hedged by name, which stay last and out of count= (rev-3fix 3.2) ──
# hedge/: HedgeBlob is a struct AND a kernel; `using HedgeRef = HedgeBlob` beside a namesake HedgeRef makes far.cpp's use hedged.
rw --uses=HedgeBlob >"$TMP/h"
python3 -c '
import re, sys
doc = re.sub(r"<!--.*?-->", "", open(sys.argv[1]).read(), flags=re.S)
for u in re.finditer(r"<u ([^>]*)/>", doc):
    a = dict(re.findall(r"(\w+)=\"([^\"]*)\"", u.group(1)))
    print("hedged" if "hedge" in a else a.get("role"))
' "$TMP/h" >"$TMP/hr"
nh="$( grep -c '^hedged$' "$TMP/hr" )"; nsr="$( grep -c '^string$' "$TMP/hr" )"; nall="$( grep -c . "$TMP/hr" )"
check "I: premise — --uses=HedgeBlob lists $nh hedged row(s) and $nsr string row(s)" "I: premise — hedged=$nh string=$nsr, want >= 1 each (fixture moved?)" \
      eval '[ "$nh" -ge 1 ] && [ "$nsr" -ge 1 ]'
lastString="$( grep -n '^string$' "$TMP/hr" | tail -1 | cut -d: -f1 )"; firstHedged="$( grep -n '^hedged$' "$TMP/hr" | head -1 | cut -d: -f1 )"
check "I: --uses=HedgeBlob string rows (last at $lastString) precede the hedged tail (first at $firstHedged)" \
      "I: --uses=HedgeBlob a string row (at ${lastString:-?}) follows a hedged row (at ${firstHedged:-?})" eval '[ "${lastString:-99}" -lt "${firstHedged:-0}" ]'
c="$( attr uses count <"$TMP/h" )"
check "I: --uses=HedgeBlob count=$c = rows $nall minus hedged $nh" "I: --uses=HedgeBlob count=${c:-?}, want $(( nall - nh ))" [ "${c:-x}" = "$(( nall - nh ))" ]

# ── J) a character literal is no string (PR #1193 review): C++ `log('k')`, Rust `log('k')`, ObjC `report('k')` name nothing ──
# cr/k.cu's kernel `k` is named only by those three character literals, each a whole call argument: none counts, none is listed.
# Python's single-quoted string still counts (arm A: py/load.py:5 'addKernel').
jseen=0
for site in cr/log.cpp:5 cr/note.rs:2 cr/note.m:3; do
    f="${site%%:*}"; l="${site##*:}"
    if sed -n "${l}p" "$FIX/$f" | grep -q "('k')"; then ok "J: premise $f:$l holds the character literal 'k'"; jseen=$(( jseen + 1 ))
    else no "J: premise $f:$l does not hold 'k' (fixture moved?)"; fi
done
check "J: read $jseen character literals" "J: read no character literal — the arm proves nothing" [ "$jseen" -ge 1 ]
rw --safe-delete=k >"$TMP/sd"
risk="$( attr safe-delete risk <"$TMP/sd" )"; nb="$( attr safe-delete name_bound <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
check "J: --safe-delete=k risk=$risk uses=$u name_bound=$nb (no character literal counted)" \
      "J: --safe-delete=k risk=${risk:-?} uses=${u:-?} name_bound=${nb:-absent}, want none-found 0 1" \
      eval '[ "$risk" = "none-found" ] && [ "$u" = "0" ] && [ "$nb" = "1" ]'
rw --uses=k >"$TMP/u"
ns="$( nstring "$TMP/u" )"
check "J: --uses=k string rows=$ns" "J: --uses=k string rows=${ns:-?}, want 0 (a character literal listed)" eval '[ -s "$TMP/u" ] && [ "$ns" = "0" ]'
rw --uses=addKernel >"$TMP/u"
check "J: --uses=addKernel keeps Python's single-quoted py/load.py:5" "J: --uses=addKernel lost the Python single-quoted string" srow py/load.py 5 "$TMP/u"

# ── K) a callee with explicit type arguments is still a callee (PR #1193 review): C++ `get_function<void(float *)>("k")`, a nested
#       `load<std::vector<int>>("k")`, Rust's turbofish `load_function::<KernelFn>("k")`; an ALL-CAPS macro stays a label, and
#       Python's `a < b > ("k")` is a comparison chain, never a call ───────────────────────────────────────────────────────────
kseen=0
for spec in "tmplKernel|cr/tmpl.cpp:5|1" "nestKernel|cr/tmpl.cpp:6|1" "turboKernel|cr/load.rs:2|1" \
            "macroTmplKernel|cr/tmpl.cpp:7|0" "pyCmpKernel|cr/cmp.py:2|0"; do
    s="${spec%%|*}"; rest="${spec#*|}"; site="${rest%%|*}"; want="${rest#*|}"; f="${site%%:*}"; l="${site##*:}"
    if sed -n "${l}p" "$FIX/$f" | grep -qE ">[ ]*\(\"$s\"\)"; then ok "K: premise $f:$l holds \"$s\" right after a closing >"; kseen=$(( kseen + 1 ))
    else no "K: premise $f:$l does not hold >(\"$s\") (fixture moved?)"; fi
    rw --uses="$s" >"$TMP/u"
    ns="$( nstring "$TMP/u" )"
    if [ "$want" = 1 ]; then
        check "K: --uses=$s role=\"string\" at $f:$l, the only string row" "K: --uses=$s string rows=${ns:-?}, want exactly the $f:$l load" \
              eval '[ "$ns" = "1" ] && srow "$f" "$l" "$TMP/u"'
    else
        check "K: --uses=$s string rows=$ns (not a load)" "K: --uses=$s string rows=${ns:-?}, want 0" eval '[ -s "$TMP/u" ] && [ "$ns" = "0" ]'
    fi
    rw --safe-delete="$s" >"$TMP/sd"
    risk="$( attr safe-delete risk <"$TMP/sd" )"; u="$( attr safe-delete uses <"$TMP/sd" )"
    wr=none-found; [ "$want" = 1 ] && wr=uses-exist
    check "K: --safe-delete=$s risk=$risk uses=$u" "K: --safe-delete=$s risk=${risk:-?} uses=${u:-?}, want $wr $want" \
          eval '[ "$risk" = "$wr" ] && [ "$u" = "$want" ]'
done
check "K: read $kseen literals after a type-argument list" "K: read none — the arm proves nothing" [ "$kseen" -ge 1 ]

# ── L) a candidate definition whose file cannot be read back (PR #1193 review): whether it is an entry point is unknown, so the
#       answer says name_bound_unread="1", the string scan still runs, and the host's load still counts ──────────────────────
# unread/gone.cu holds unreadKernel; unread/load_unread.cpp:6 loads it by name. A COPY of unread/ is indexed while readable (the warm
# index keeps its symbols), then gone.cu is made unreadable: the entry test can no longer read its head.
# rwc CACHE ROOT ARGS…: a cached run (the warm index is what keeps an unreadable file's symbols)
rwc(){ local c=$1 r=$2; shift 2; RIPWIRE_CACHE_DIR="$c" "$BIN" "$r" "$@" 2>/dev/null; }
if [ "$( id -u )" = 0 ]; then
    ok "L: SKIP — running as root, which reads a mode-000 file, so nothing can be made unreadable here"
else
    U="$TMP/unread-l"; mkdir -p "$TMP/cache-l"; cp -R "$FIX/unread" "$U"
    rwc "$TMP/cache-l" "$U" --safe-delete=unreadKernel >"$TMP/l0"
    u="$( attr safe-delete uses <"$TMP/l0" )"; nb="$( attr safe-delete name_bound <"$TMP/l0" )"
    check "L: control (readable) --safe-delete=unreadKernel uses=$u name_bound=$nb, no name_bound_unread" \
          "L: control (readable) --safe-delete=unreadKernel uses=${u:-?} name_bound=${nb:-absent} or name_bound_unread rode" \
          eval '[ "$u" = "1" ] && [ "$nb" = "1" ] && lacks name_bound_unread "$TMP/l0"'
    chmod 000 "$U/gone.cu"
    lseen=0; [ -r "$U/gone.cu" ] || lseen=1
    rwc "$TMP/cache-l" "$U" --safe-delete=unreadKernel --legend=full >"$TMP/l1"
    d="$( attr safe-delete defs <"$TMP/l1" )"
    check "L: premise — gone.cu unreadable ($lseen) and unreadKernel still indexed (defs=$d)" "L: premise — gone.cu readable or unreadKernel not indexed (defs=${d:-?}): the arm saw nothing" \
          eval '[ "$lseen" = 1 ] && [ "${d:-0}" -ge 1 ]'
    u="$( attr safe-delete uses <"$TMP/l1" )"; risk="$( attr safe-delete risk <"$TMP/l1" )"; nbu="$( attr safe-delete name_bound_unread <"$TMP/l1" )"
    check "L: --safe-delete=unreadKernel name_bound_unread=$nbu uses=$u risk=$risk (the host load still counts)" \
          "L: --safe-delete=unreadKernel name_bound_unread=${nbu:-absent} uses=${u:-?} risk=${risk:-?}, want 1 1 uses-exist" \
          eval '[ "$nbu" = "1" ] && [ "$u" = "1" ] && [ "$risk" = "uses-exist" ]'
    check "L: --safe-delete=unreadKernel legend defines name_bound_unread=" "L: --safe-delete=unreadKernel legend lacks name_bound_unread=" has "name_bound_unread=1:" "$TMP/l1"
    rwc "$TMP/cache-l" "$U" --safe-delete=unreadKernel --legend=compact >"$TMP/l1c"
    check "L: --safe-delete=unreadKernel compact legend defines name_bound_unread=" "L: compact legend lacks name_bound_unread=" has "name_bound_unread=1:" "$TMP/l1c"
    rwc "$TMP/cache-l" "$U" --uses=unreadKernel --legend=full >"$TMP/l2"
    nbu="$( attr uses name_bound_unread <"$TMP/l2" )"
    check "L: --uses=unreadKernel name_bound_unread=$nbu, role=\"string\" at load_unread.cpp:6" "L: --uses=unreadKernel name_bound_unread=${nbu:-absent} or no string row" \
          eval '[ "$nbu" = "1" ] && srow load_unread.cpp 6 "$TMP/l2" && has "name_bound_unread=1:" "$TMP/l2"'
    # the callers verb already says so through its own grade (set="floor" why= holds unread), and gets nothing more
    rwc "$TMP/cache-l" "$U" --callers=unreadKernel >"$TMP/l3"
    why="$( attr callers why <"$TMP/l3" )"
    check "L: --callers=unreadKernel why=$why, no name_bound_unread" "L: --callers=unreadKernel why=${why:-absent} (want unread in it) or name_bound_unread rode" \
          eval 'case ",$why," in *,unread,*) lacks name_bound_unread "$TMP/l3" ;; *) false ;; esac'
    chmod 644 "$U/gone.cu"
fi

# ── M) the string scan could not read a host file (PR #1193 review): the count it gives is a floor, so --uses and --safe-delete
#       say name_bound_unread="1" and --safe-delete reads unmodelled (next= the literal grep), never none-found ───────────────
# unread/kernels.cu holds scanKernel; unread/load_scan.cpp:6, its only load, is made unreadable after a COPY was indexed.
if [ "$( id -u )" = 0 ]; then
    ok "M: SKIP — running as root, which reads a mode-000 file, so nothing can be made unreadable here"
else
    U="$TMP/unread-m"; mkdir -p "$TMP/cache-m"; cp -R "$FIX/unread" "$U"
    rwc "$TMP/cache-m" "$U" --safe-delete=scanKernel >"$TMP/m0"
    u="$( attr safe-delete uses <"$TMP/m0" )"; risk="$( attr safe-delete risk <"$TMP/m0" )"
    check "M: control (readable) --safe-delete=scanKernel uses=$u risk=$risk, no name_bound_unread" \
          "M: control (readable) --safe-delete=scanKernel uses=${u:-?} risk=${risk:-?} or name_bound_unread rode" \
          eval '[ "$u" = "1" ] && [ "$risk" = "uses-exist" ] && lacks name_bound_unread "$TMP/m0"'
    chmod 000 "$U/load_scan.cpp"
    mseen=0; [ -r "$U/load_scan.cpp" ] || mseen=1
    check "M: premise — load_scan.cpp is unreadable ($mseen)" "M: premise — load_scan.cpp still reads: the arm saw nothing" [ "$mseen" = 1 ]
    rwc "$TMP/cache-m" "$U" --safe-delete=scanKernel --legend=full >"$TMP/m1"
    u="$( attr safe-delete uses <"$TMP/m1" )"; risk="$( attr safe-delete risk <"$TMP/m1" )"; nb="$( attr safe-delete name_bound <"$TMP/m1" )"
    nbu="$( attr safe-delete name_bound_unread <"$TMP/m1" )"; nx="$( attr safe-delete next <"$TMP/m1" )"
    check "M: --safe-delete=scanKernel uses=$u risk=$risk name_bound=$nb name_bound_unread=$nbu next=$nx" \
          "M: --safe-delete=scanKernel uses=${u:-?} risk=${risk:-?} name_bound=${nb:-absent} name_bound_unread=${nbu:-absent} next=${nx:-absent}, want 0 unmodelled 1 1 --grep=scanKernel" \
          eval '[ "$u" = "0" ] && [ "$risk" = "unmodelled" ] && [ "$nb" = "1" ] && [ "$nbu" = "1" ] && [ "$nx" = "--grep=scanKernel" ]'
    check "M: --safe-delete=scanKernel legend defines name_bound_unread= and its risk reading" "M: --safe-delete=scanKernel legend lacks a clause" \
          eval 'has "name_bound_unread=1:" "$TMP/m1" && has "risk= then reads unmodelled" "$TMP/m1"'
    rwc "$TMP/cache-m" "$U" --uses=scanKernel >"$TMP/m2"
    nbu="$( attr uses name_bound_unread <"$TMP/m2" )"
    check "M: --uses=scanKernel name_bound_unread=$nbu" "M: --uses=scanKernel name_bound_unread=${nbu:-absent}, want 1" [ "$nbu" = "1" ]
    rwc "$TMP/cache-m" "$U" --callers=scanKernel >"$TMP/m3"
    nb="$( attr callers name_bound <"$TMP/m3" )"
    check "M: --callers=scanKernel name_bound=$nb, no name_bound_unread (it scans no string)" "M: --callers=scanKernel name_bound=${nb:-absent} or name_bound_unread rode" \
          eval '[ "$nb" = "1" ] && lacks name_bound_unread "$TMP/m3"'
    chmod 644 "$U/load_scan.cpp"
fi
# M2) a host file the scan finds the name in but cannot classify: a NUL byte makes it binary to the string tier, so its load is
#     neither counted nor ruled out. Written here, in $TMP (no file with a NUL byte in the tree); a cold run, so root sees it too.
N="$TMP/nul-m2"; mkdir -p "$N"
printf '__global__ void nulKernel(float *out)\n{\n    out[0] = 1.0f;\n}\n' >"$N/kernels.cu"
printf '#include <cuda.h>\n\nvoid loadNul(CUmodule mod)\n{\n    CUfunction fn;\n    cuModuleGetFunction(&fn, mod, "nulKernel");\n}\n\0\n' >"$N/host.cpp"
"$BIN" "$N" --no-cache --grep=nulKernel 2>/dev/null >"$TMP/m4"
m2seen="$( grep -c 'host.cpp' "$TMP/m4" )"
check "M2: premise — the literal grep finds the quoted name in host.cpp ($m2seen)" "M2: premise — host.cpp not indexed or no hit: the arm saw nothing" [ "${m2seen:-0}" -ge 1 ]
"$BIN" "$N" --no-cache --safe-delete=nulKernel 2>/dev/null >"$TMP/m5"
risk="$( attr safe-delete risk <"$TMP/m5" )"; nbu="$( attr safe-delete name_bound_unread <"$TMP/m5" )"
check "M2: --safe-delete=nulKernel risk=$risk name_bound_unread=$nbu (an unclassified host is no none-found)" \
      "M2: --safe-delete=nulKernel risk=${risk:-?} name_bound_unread=${nbu:-absent}, want unmodelled 1" eval '[ "$risk" = "unmodelled" ] && [ "$nbu" = "1" ]'

# ── F) MCP `uses` parity: the same root attribute and the same string rows ────────────────────────────────────────────────
for s in blurKernel addKernel; do
    mcp_text '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"uses","arguments":{"path":"'"$FIX"'","symbol":"'"$s"'","legend":"full"}}}' >"$TMP/m"
    rw --uses="$s" --legend=full >"$TMP/u"
    nb="$( attr uses name_bound <"$TMP/m" )"
    check "F: MCP uses $s name_bound=1" "F: MCP uses $s name_bound=${nb:-absent}" [ "$nb" = "1" ]
    sites "$TMP/m" | grep '^string ' | sort >"$TMP/ms"
    sites "$TMP/u" | grep '^string ' | sort >"$TMP/cs"
    ncli="$( grep -c . "$TMP/cs" )"   # not `n`: check() binds its own local n
    check "F: MCP uses $s string rows == CLI's ($ncli)" "F: MCP uses $s string rows differ from the CLI's (or none)" \
          eval '[ "$ncli" -ge 1 ] && cmp -s "$TMP/ms" "$TMP/cs"'
    check "F: MCP uses $s legend defines name_bound=" "F: MCP uses $s legend lacks name_bound=" has "name_bound=1:" "$TMP/m"
done

[ "$fail" -eq 0 ] && echo "gpunameboundcheck: ALL PASS" || echo "gpunameboundcheck: SOME FAILED"
exit "$fail"
