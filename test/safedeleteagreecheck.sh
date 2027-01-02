#!/usr/bin/env bash
# safedeleteagreecheck.sh — CU-2: --safe-delete's uses= is --uses' own count= less the definition's own rows (its initialising
# write; a class's read of its own name on its `class` line), so it never reads risk="none-found" while --uses lists a use of the
# same selector, and never risk="uses-exist" off the definition's own rows alone. (An interface or abstract method's answer also
# reads its implementors' bodies, impls=, so its uses= may exceed --uses' count=; no arm here has one.)
#
# THE FAILURE THIS PINS (lang-hw audit CU-2, 2026-12-28): --safe-delete ran on the LEAN ingest (cli.h needsValueUses), which
# records no role="read" site, while --uses runs rich. `reg( (void*)handlerA, 1 )` and a CUDA `cudaLaunchKernel( (void*)k, … )`
# were a read on --uses and `uses="0" risk="none-found"` on --safe-delete — "safe to delete" for a function the tree names.
# The fixture is written at runtime.
#   R arms  a read --uses lists: --safe-delete counts it (uses= equals --uses' count= and is >= 1) and risk is not none-found —
#           a C-style cast argument (R1), the CUDA launch-API cast (R2), a discarded `(void)f;` read (R3).
#   A arm   agreement over every function of the fixture: --safe-delete uses= equals --uses count=, and risk reads
#           none-found exactly when callers= and uses= are both 0. The arm counts the selectors it compared and fails on zero.
#   D arms  (fix round 1) uses= is --uses' count= less the definition's own rows (its initialising write; a class's read of its
#           own name on its `class` line), and risk= never reads uses-exist off those rows alone. Each arm counts the own-line rows
#           --uses lists at the definition's p= and fails on zero: a variable read once (V1) and read nowhere (V2), a class
#           instantiated (K1) and never named (K2).
#   S arms  (fix round 1) uses= counts what --uses' count= counts beyond the direct scan: the sites through a function-like macro
#           that calls the function (M1, ninja's METRIC_RECORD shape) and a read through a type alias (L1, `sizeof( gemm_t )`).
#   N arms  a definition nothing names stays none-found on both verbs (N1), the --doctor roster names safe-delete among the
#           rich verbs, so the disclosure says which ingest it reads (N2), and a class named only in a type alias
#           (`using GemmF = mg::Gemm<float>;`, which the read scan does not see) keeps its floor, never none-found (N3: vLLM's
#           cpu_micro_gemm::MicroGemm read none-found on the first cut of this change).
#   X arms  (CU2-CX6) a C-family `static` function of a translation-unit source, read only in another language (Python):
#           no row on --uses, the MCP uses verb or --safe-delete's uses= (X1, X9). Controls keep rows: an extern function
#           (X2), the static's own-file rows (X3), a header static (X4), a source another file #includes (X5), a row in a
#           file naming the def's source (X6, cffi set_source), Swift/cgo/cffi calls of a header static inline (X7), a
#           pybind11 registration with the Python call and read of the bound name (X8), a C-family file's import row
#           (X10, transmission's `#include <set>` beside a static `set`). The premise arm counts the Python names and
#           fails unless the ingest records the extern twin's read. X11 (PR #1223 review): a .c static whose file a
#           header includes only through a macro (`#define LKM_IMPL "lkm.c"` / `#include LKM_IMPL`) keeps its Python read —
#           an unexpanded include may name the def's file, so it disarms the filter as a literal `#include "lkm.c"` does.
#
# Every binary call is logged with its exit status; the E arm fails when any exited nonzero (an answer printed before a
# crash or a sanitizer exit is no PASS) and fails on zero logged calls.
#
# Usage:  test/safedeleteagreecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/safedeleteagreecheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" safedeleteagreecheck   # a binary that cannot run fails every arm: stop before them
echo "safedeleteagreecheck: BIN=$BIN TMP=$TMP"

FIX="$TMP/fix"
mk(){ mkdir -p "$( dirname "$FIX/$1" )"; printf '%s\n' "$2" > "$FIX/$1"; }
mk a.cpp 'void reg(void* p, int n);
void handlerA(int x) { (void)x; }
void handlerB(int x) { (void)x; }
void handlerC(int x) { (void)x; }
void handlerD(int x) { (void)x; }
void neverNamed(int x) { (void)x; }
int readLimit() { return 5; }
void setup()
{
    reg((void*)handlerA, 1);
    reg(reinterpret_cast<void*>(&handlerB), 2);
    auto f = handlerC;
    reg((void*)f, 3);
    handlerB(readLimit());
    (void)handlerD;
}'
mk t.cpp 'namespace mg { template <class T> struct Gemm { T v; }; }
using GemmF = mg::Gemm<float>;'
mk k.cu '__global__ void apiLaunched(float* p) { p[0] = 1; }
__global__ void chevronLaunched(float* p) { p[0] = 2; }
void hostLaunchAll(float* p)
{
    void* args[] = { &p };
    cudaLaunchKernel((void*)apiLaunched, dim3(1), dim3(1), args, 0, 0);
    chevronLaunched<<<1, 1>>>(p);
}'

mk v.py 'LIMIT = 3
UNUSED = 4


class Used:
    pass


class Lonely:
    pass


def reader():
    return LIMIT + len([Used()])'
mk m.cpp 'int noteMetric(const char* n) { return n[0]; }
#define NOTE(n) noteMetric(n)
void mA() { NOTE("x"); }
void mB() { NOTE("y"); }'
mk al.cpp 'namespace gk { template <class T> struct MicroK { T v; }; }
using gemm_t = gk::MicroK<int>;
int gsize() { return sizeof(gemm_t); }'

RCLOG="$TMP/rc.log"; : > "$RCLOG"
rb(){   # ARGS... -> the binary's stdout; its exit status is logged to RCLOG (read by the E arm), since a pipeline reports head's
    local out rc; out="$( "$BIN" "$@" 2>/dev/null )"; rc=$?
    [ "$rc" -eq 0 ] || printf 'rb: exit %s: %s\n' "$rc" "$*" >&2
    printf '%s %s\n' "$rc" "$*" >> "$RCLOG"; printf '%s\n' "$out"
}
sd(){ rb "$FIX" --no-cache --legend=compact --safe-delete="$1" | grep -o '<safe-delete [^>]*' | head -1; }
uses(){ rb "$FIX" --no-cache --legend=compact --uses="$1" | grep -o '<uses [^>]*' | head -1; }
at(){ printf '%s' "$1" | grep -o " $2=\"[^\"]*\"" | head -1 | sed 's/.*="//; s/"$//'; }

read_arm(){   # ARM SYM WHAT
    local s u; s="$( sd "$2" )"; u="$( uses "$2" )"
    local defs risk sdu cnt; defs="$( at "$s" defs )"; risk="$( at "$s" risk )"; sdu="$( at "$s" uses )"; cnt="$( at "$u" count )"
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none})"; return; fi
    if [ "${cnt:-0}" -lt 1 ]; then no "$1 premise: --uses=$2 lists nothing (count=${cnt:-none}) — the arm saw no read to agree on"; return; fi
    if [ "$sdu" = "$cnt" ] && [ "$risk" != "none-found" ]; then ok "$1 $3: --uses count=$cnt, --safe-delete uses=$sdu risk=$risk"
    else no "$1 $3: --uses count=$cnt but --safe-delete uses=${sdu:-none} risk=${risk:-none}"; fi
}

echo "-- R: a read --uses lists is a use --safe-delete counts"
read_arm R1 handlerA    "(void*)handlerA argument"
read_arm R2 apiLaunched "cudaLaunchKernel( (void*)k, … )"
read_arm R3 handlerD    "(void)handlerD; a discarded read"

echo "-- A: the two verbs agree on every definition of the fixture"
seen=0; bad=""
for s in handlerA handlerB handlerC handlerD neverNamed readLimit setup apiLaunched chevronLaunched hostLaunchAll; do
    d="$( sd "$s" )"; u="$( uses "$s" )"
    [ -n "$( at "$d" defs )" ] || { bad="$bad $s(unresolved)"; continue; }
    seen=$(( seen + 1 ))
    sdu="$( at "$d" uses )"; cnt="$( at "$u" count )"; risk="$( at "$d" risk )"; cl="$( at "$d" callers )"
    [ "$sdu" = "$cnt" ] || bad="$bad $s(sd.uses=$sdu,uses.count=$cnt)"
    if [ "$risk" = "none-found" ] && { [ "${cl:-0}" -ne 0 ] || [ "${sdu:-0}" -ne 0 ]; }; then bad="$bad $s(none-found,callers=$cl,uses=$sdu)"; fi
    if [ "$risk" != "none-found" ] && [ "${cl:-0}" -eq 0 ] && [ "${sdu:-0}" -eq 0 ] && [ "$risk" != "unmodelled" ]; then bad="$bad $s(risk=$risk with nothing found)"; fi
done
if [ "$seen" -eq 0 ]; then no "A premise: no selector resolved — the fixture did not index"
elif [ -z "$bad" ]; then ok "A $seen selectors: --safe-delete uses= equals --uses count=, none-found exactly when nothing is found"
else no "A disagreement on:$bad"; fi

echo "-- D: a definition's own rows are no use"
own_arm(){   # ARM SYM OWN_P WANT(used|unused) WHAT
    local s u ur defs sdu cnt own risk cl
    s="$( sd "$2" )"; ur="$( rb "$FIX" --no-cache --legend=compact --uses="$2" )"; u="$( printf '%s' "$ur" | grep -o '<uses [^>]*' | head -1 )"
    defs="$( at "$s" defs )"; sdu="$( at "$s" uses )"; cnt="$( at "$u" count )"; risk="$( at "$s" risk )"; cl="$( at "$s" callers )"
    own="$( printf '%s' "$ur" | grep -oE '<u role="(write|read)" p="'"$3"'"' | wc -l | tr -d ' ' )"
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found"; return; fi
    if [ "$own" -eq 0 ]; then no "$1 premise: --uses=$2 lists no own-line row at $3 — the arm has no site to judge"; return; fi
    if [ "${sdu:-x}" != "$(( cnt - own ))" ]; then no "$1 $5: --uses count=$cnt own=$own but --safe-delete uses=${sdu:-none} (want $(( cnt - own )))"; return; fi
    case "$4:$risk" in
        used:none-found|used:unmodelled|used:) no "$1 $5: used, yet risk=${risk:-none}" ;;
        unused:uses-exist|unused:untested-radius|unused:tests-only|unused:) no "$1 $5: only its own rows, yet risk=${risk:-none} (callers=$cl uses=$sdu)" ;;
        *) ok "$1 $5: --uses count=$cnt own=$own, --safe-delete uses=$sdu risk=$risk" ;;
    esac
}
own_arm V1 LIMIT   v.py:1 used   "a variable read once"
own_arm V2 UNUSED  v.py:2 unused "a variable read nowhere"
own_arm K1 Used    v.py:5 used   "a class instantiated"
own_arm K2 Lonely  v.py:9 unused "a class never named"

echo "-- S: the sites --uses counts beyond the direct scan"
read_arm M1 noteMetric "called only through the function-like macro NOTE"
read_arm L1 MicroK     "read only through the alias gemm_t (sizeof)"
# S2 (PR #1223 review): the per-macro ceiling (one row per file per macro) withholds NOTE's second site in m.cpp from --uses'
# count= and from uses= alike; --uses says so (via_macro_capped= via_macro_next=), and --safe-delete must say the same.
uS2="$( uses noteMetric )"; sS2="$( sd noteMetric )"; capU="$( at "$uS2" via_macro_capped )"
if [ "${capU:-0}" -lt 1 ]; then no "S2 premise: --uses=noteMetric carries no via_macro_capped= (${capU:-none}) — the ceiling withheld nothing to disclose"
elif [ "$( at "$sS2" via_macro_capped )" = "$capU" ] && [ "$( at "$sS2" via_macro_next )" = "$( at "$uS2" via_macro_next )" ]; then
    ok "S2 the macro ceiling's cut: --uses and --safe-delete both carry via_macro_capped=$capU via_macro_next=$( at "$sS2" via_macro_next )"
else no "S2 --uses carries via_macro_capped=$capU via_macro_next=$( at "$uS2" via_macro_next ) but --safe-delete carries via_macro_capped=$( at "$sS2" via_macro_capped ) via_macro_next=$( at "$sS2" via_macro_next ) — an undisclosed cut of uses="; fi

echo "-- N: no use, and the disclosure"
d="$( sd neverNamed )"; u="$( uses neverNamed )"
if [ -z "$( at "$d" defs )" ]; then no "N1 premise: neverNamed not found"
elif [ "$( at "$d" risk )" = "none-found" ] && [ "$( at "$u" count )" = "0" ]; then ok "N1 neverNamed: --uses count=0 and --safe-delete risk=none-found"
else no "N1 neverNamed: --uses count=$( at "$u" count ) --safe-delete risk=$( at "$d" risk ) (want 0 / none-found)"; fi
d="$( sd Gemm )"
if [ -z "$( at "$d" defs )" ]; then no "N3 premise: Gemm not found"
elif [ "$( at "$d" risk )" != "none-found" ]; then ok "N3 a class named only in a type alias: risk=$( at "$d" risk ) uses=$( at "$d" uses ) (the read scan sees no type mention; the floor stays)"
else no "N3 a class named only in \`using GemmF = mg::Gemm<float>;\` reads none-found: the read scan does not see type mentions, so its floor must stay"; fi
# --doctor exits 1 when a setup check fails (its legend says so; binary-path reads the host), so 0 and 1 are both an answer
droster="$( "$BIN" "$FIX" --doctor 2>/dev/null )"; drc=$?
printf '%s %s\n' "$( [ "$drc" -le 1 ] && echo 0 || echo "$drc" )" "--doctor (exit $drc)" >> "$RCLOG"
roster="$( printf '%s' "$droster" | grep -oE 'rich_verbs="[^"]*"' | head -1 )"
case "$roster" in
    *safe-delete*) ok "N2 --doctor $roster names safe-delete" ;;
    "")            no "N2 premise: --doctor printed no rich_verbs= roster" ;;
    *)             no "N2 --doctor $roster omits safe-delete: the roster no longer says which ingest --safe-delete reads" ;;
esac

echo "-- X: a C-family function with internal linkage, named in another language (recallshapecheck CX6)"
# Its own fixture, so the arms above keep theirs. A `static` function of a translation-unit source (.c) has no exported
# symbol: a Python read of its name is no use of it, on --uses, on the MCP uses verb and in --safe-delete's uses=. The rule
# KEEPS the row whenever another language can reach the function: a header's `static inline` (Swift's Clang importer, cgo,
# cffi API mode compile it into their own unit), a source another file #includes (a unity build, a cgo preamble), a
# row in a file that names the def's file (cffi set_source `#include "s_ffi.c"`), a call, and a value the resolver bound.
LK="$TMP/lk"
mkl(){ mkdir -p "$( dirname "$LK/$1" )"; printf '%s\n' "$2" > "$LK/$1"; }
mkl st.c 'static int lk_static(int x) { return x; }
int lk_extern(int x) { return x; }
static int lk_own(int x) { return x; }
static int (*own_tbl[])(int) = { lk_own };
int own_call(int v) { return lk_own(v) + own_tbl[0](v); }
static int lk_imp(int x) { return x; }'
mkl imp.c '#include <lk_imp>
int imp(int v) { return v; }'
mkl x.py 'XS = [lk_static, lk_extern, lk_own, lk_hdr, lk_incd]'
mkl hs.h 'static inline int lk_hdr(int x) { return x; }'
mkl u1.c '#include "hs.h"
int u1(int v) { return lk_hdr(v); }'
mkl u2.c '#include "hs.h"
int u2(int v) { return lk_hdr(v + 1); }'
mkl inc/incd.c 'static int lk_incd(int x) { return x; }'
mkl unity.c '#include "inc/incd.c"
int unity(int v) { return v; }'
mkl csrc/s_ffi.c 'static int s_fn2(int x) { return x + 2; }'
mkl build_ffi.py 'from cffi import FFI
ffi = FFI()
ffi.cdef("int s_fn2(int x);")
ffi.set_source("_s", "#include \"csrc/s_ffi.c\"")
from _s import lib
cb = lib.s_fn2'
mkl clamp.h 'static inline int clampi(int x) { return x < 0 ? 0 : x; }'
mkl main.swift 'func useIt() -> Int32 { return clampi(3) }'
mkl cgo/w.go 'package w

// #include "../clamp.h"
import "C"

func Use() int { return int(C.clampi(3)) }'
mkl clamp_ffi.py 'from _c import lib
def go():
    return lib.clampi(3)'
mkl bind.cpp '#include <pybind11/pybind11.h>
static int twice(int x) { return 2 * x; }
PYBIND11_MODULE(m, mod) { mod.def("twice", &twice); }'
mkl usebind.py 'import m
print(m.twice(3))
cb = m.twice'

lraw(){ rb "$LK" --no-cache --legend=compact "$@"; }
lsd(){ lraw --safe-delete="$1" | grep -o '<safe-delete [^>]*' | head -1; }
lmcp(){   # SYM -> the MCP uses payload (the verb's own scan, mcpverbs.h usesText)
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"uses","arguments":{"path":"'"$LK"'","symbol":"'"$1"'"}}}' \
        | rb --mcp | tail -1 | python3 -c 'import sys, json; r = json.load(sys.stdin); print(r["result"]["content"][0]["text"] if "result" in r else "__ERROR__")'
}
rows(){ printf '%s' "$1" | grep -oE '<u role="[a-z]+" p="'"$2"'[^"]*"' | wc -l | tr -d ' '; }   # OUT FILE-PREFIX -> rows at that file

# premise for every X arm: the fixture's Python file names each function (fixed-string count), and the ingest records
# the Python read at all (the extern twin lists it) — else a dropped row is indistinguishable from an unindexed one
xnamed=$( grep -oF -e lk_static -e lk_extern -e lk_own -e lk_hdr -e lk_incd "$LK/x.py" | wc -l | tr -d ' ' )
xext=$( rows "$( lraw --uses=lk_extern )" x.py )
if [ "$xnamed" -ne 5 ] || [ "$xext" -lt 1 ]; then no "X premise: x.py names $xnamed of 5 functions, --uses=lk_extern lists $xext x.py row(s) — the ingest records no Python read to judge"
else ok "X premise: x.py names all 5 functions; --uses=lk_extern lists its x.py read ($xext)"; fi

drop_arm(){   # ARM SELECTOR WHAT: the x.py read is no row, the verbs agree, nothing else names it -> none-found
    local u s cnt py sdu risk
    u="$( lraw --uses="$2" )"; s="$( lsd "$2" )"
    cnt="$( at "$( printf '%s' "$u" | grep -o '<uses [^>]*' | head -1 )" count )"; py="$( rows "$u" x.py )"
    sdu="$( at "$s" uses )"; risk="$( at "$s" risk )"
    if [ -z "$( at "$s" defs )" ]; then no "$1 premise: $2 not found"; return; fi
    if [ "$py" -eq 0 ] && [ "$cnt" = "0" ] && [ "$sdu" = "0" ] && [ "$risk" = "none-found" ]; then ok "$1 $3: no x.py row, --uses count=0, --safe-delete uses=0 risk=none-found"
    else no "$1 $3: x.py rows=$py --uses count=${cnt:-none} --safe-delete uses=${sdu:-none} risk=${risk:-none} (want 0/0/0/none-found)"; fi
}
keep_arm(){   # ARM SELECTOR FILE-PREFIX WANT-ROWS WHAT: the rows at FILE stay, and --safe-delete uses= equals --uses count=
    local u s cnt got sdu risk
    u="$( lraw --uses="$2" )"; s="$( lsd "$2" )"
    cnt="$( at "$( printf '%s' "$u" | grep -o '<uses [^>]*' | head -1 )" count )"; got="$( rows "$u" "$3" )"
    sdu="$( at "$s" uses )"; risk="$( at "$s" risk )"
    if [ -z "$( at "$s" defs )" ]; then no "$1 premise: $2 not found"; return; fi
    if [ "$got" -eq "$4" ] && [ "$sdu" = "$cnt" ] && [ "$risk" != "none-found" ]; then ok "$1 $5: $got row(s) at $3 kept, --uses count=$cnt = --safe-delete uses=$sdu, risk=$risk"
    else no "$1 $5: $got row(s) at $3 (want $4), --uses count=${cnt:-none} --safe-delete uses=${sdu:-none} risk=${risk:-none}"; fi
}
drop_arm X1a lk_static      "a .c static read only by Python (bare name)"
drop_arm X1b st.c:lk_static "a .c static read only by Python (file-qualified, the CX6 spelling)"
keep_arm X2  lk_extern      x.py 1 "control: an EXTERN function's Python read is kept"
keep_arm X3a st.c:lk_own    st.c 2 "control: a static's own-file table value and call are kept"
u3="$( lraw --uses=st.c:lk_own )"
if [ "$( rows "$u3" x.py )" -eq 0 ] && [ "$( rows "$u3" st.c )" -eq 2 ]; then ok "X3b st.c:lk_own: its own-file rows stay (2) and only the Python read goes"
else no "X3b st.c:lk_own: st.c rows=$( rows "$u3" st.c ) x.py rows=$( rows "$u3" x.py ) (want 2 / 0)"; fi
keep_arm X4  lk_hdr         x.py 1 "a header's static inline (included by u1.c and u2.c): the Python read is kept"
keep_arm X5  lk_incd        x.py 1 "a .c static in a file another file #includes (unity build): the Python read is kept"
keep_arm X6  s_fn2          build_ffi.py 1 "a .c static named by a file that names its source (cffi set_source \"csrc/s_ffi.c\"): kept"
keep_arm X7a clampi         main.swift 1 "a header static inline called from Swift (Clang importer)"
keep_arm X7b clampi         cgo/w.go 1 "… from Go (cgo preamble #include)"
keep_arm X7c clampi         clamp_ffi.py 1 "… from Python (cffi API mode)"
keep_arm X8a twice          usebind.py 2 "a pybind11-registered static (a binding declaration names it): the Python call and read are kept"
s8="$( lsd twice )"; u8="$( lraw --uses=twice )"
if [ "$( at "$s8" callers )" -ge 1 ] && [ "$( rows "$u8" bind.cpp )" -eq 1 ]; then ok "X8b twice: --safe-delete callers=$( at "$s8" callers ) and --uses keeps the registration value at bind.cpp (--callers and --uses consistent)"
else no "X8b twice: callers=$( at "$s8" callers ) bind.cpp rows=$( rows "$u8" bind.cpp ) (want >=1 / 1)"; fi
keep_arm X10 lk_imp         imp.c 1 "a C-family file's own row (\`#include <lk_imp>\`, an import with no language) is untouched"
m1="$( lmcp lk_static )"; m2="$( lmcp lk_extern )"
if [ "$( rows "$m2" x.py )" -lt 1 ]; then no "X9 premise: the MCP uses verb lists no x.py row for lk_extern — it reads no Python read to judge"
elif [ "$( rows "$m1" x.py )" -eq 0 ] && [ "$( at "$( printf '%s' "$m1" | grep -o '<uses [^>]*' | head -1 )" count )" = "0" ]; then ok "X9 MCP uses: lk_static has no x.py row (count=0), lk_extern keeps its own — the CLI's rule, one filter"
else no "X9 MCP uses: lk_static lists $( rows "$m1" x.py ) x.py row(s), count=$( at "$( printf '%s' "$m1" | grep -o '<uses [^>]*' | head -1 )" count ) (want 0/0)"; fi

# X11: its own tree, since an unexpanded include disarms the filter for every static of the tree (X1/X9 keep theirs armed).
# The stored include target is the macro's name, never the file it expands to, so no basename test can clear it.
LM="$TMP/lm"
mkdir -p "$LM/csrc" "$LM/inc"
printf '%s\n' 'static int lkm_worker(int x) { return x + 1; }' 'int lkm_entry(int x) { return lkm_worker(x); }' > "$LM/csrc/lkm.c"
printf '%s\n' '#define LKM_IMPL "lkm.c"' '#include LKM_IMPL' > "$LM/inc/pick.h"
printf '%s\n' 'def run(w):' '    return lkm_worker + w' > "$LM/x.py"
named=$( grep -cF lkm_worker "$LM/x.py" ); spelled=$( grep -cF lkm.c "$LM/x.py" )
u11="$( rb "$LM" --no-cache --legend=compact --uses=lkm_worker )"; s11="$( rb "$LM" --no-cache --legend=compact --safe-delete=lkm_worker | grep -o '<safe-delete [^>]*' | head -1 )"
c11="$( at "$( printf '%s' "$u11" | grep -o '<uses [^>]*' | head -1 )" count )"
if [ "$named" -ne 1 ] || [ "$spelled" -ne 0 ] || [ -z "$( at "$s11" defs )" ]; then no "X11 premise: x.py names lkm_worker $named time(s) (want 1), spells lkm.c $spelled (want 0), defs=$( at "$s11" defs )"
elif [ "$( rows "$u11" x.py )" -eq 1 ] && [ "$( at "$s11" uses )" = "$c11" ]; then ok "X11 a .c static included only through a macro (#include LKM_IMPL): the x.py read is kept, --uses count=$c11 = --safe-delete uses=$( at "$s11" uses )"
else no "X11 #include LKM_IMPL: x.py rows=$( rows "$u11" x.py ) (want 1), --uses count=${c11:-none} --safe-delete uses=$( at "$s11" uses )"; fi

echo "-- E: every binary call exited 0"
calls=$( wc -l < "$RCLOG" | tr -d ' ' ); nz=$( grep -cv '^0 ' "$RCLOG" )
if [ "$calls" -eq 0 ]; then no "E premise: no binary call was logged"
elif [ "$nz" -eq 0 ]; then ok "E all $calls binary calls exited 0"
else no "E $nz of $calls binary calls exited nonzero, e.g. $( grep -v '^0 ' "$RCLOG" | head -1 )"; fi

[ "$fail" -eq 0 ] && { echo "safedeleteagreecheck: ALL PASS"; exit 0; }
echo "safedeleteagreecheck: SOME FAILED"; exit 1
