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

sd(){ "$BIN" "$FIX" --no-cache --legend=compact --safe-delete="$1" 2>/dev/null | grep -o '<safe-delete [^>]*' | head -1; }
uses(){ "$BIN" "$FIX" --no-cache --legend=compact --uses="$1" 2>/dev/null | grep -o '<uses [^>]*' | head -1; }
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
    s="$( sd "$2" )"; ur="$( "$BIN" "$FIX" --no-cache --legend=compact --uses="$2" 2>/dev/null )"; u="$( printf '%s' "$ur" | grep -o '<uses [^>]*' | head -1 )"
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

echo "-- N: no use, and the disclosure"
d="$( sd neverNamed )"; u="$( uses neverNamed )"
if [ -z "$( at "$d" defs )" ]; then no "N1 premise: neverNamed not found"
elif [ "$( at "$d" risk )" = "none-found" ] && [ "$( at "$u" count )" = "0" ]; then ok "N1 neverNamed: --uses count=0 and --safe-delete risk=none-found"
else no "N1 neverNamed: --uses count=$( at "$u" count ) --safe-delete risk=$( at "$d" risk ) (want 0 / none-found)"; fi
d="$( sd Gemm )"
if [ -z "$( at "$d" defs )" ]; then no "N3 premise: Gemm not found"
elif [ "$( at "$d" risk )" != "none-found" ]; then ok "N3 a class named only in a type alias: risk=$( at "$d" risk ) uses=$( at "$d" uses ) (the read scan sees no type mention; the floor stays)"
else no "N3 a class named only in \`using GemmF = mg::Gemm<float>;\` reads none-found: the read scan does not see type mentions, so its floor must stay"; fi
roster="$( "$BIN" "$FIX" --doctor 2>/dev/null | grep -oE 'rich_verbs="[^"]*"' | head -1 )"
case "$roster" in
    *safe-delete*) ok "N2 --doctor $roster names safe-delete" ;;
    "")            no "N2 premise: --doctor printed no rich_verbs= roster" ;;
    *)             no "N2 --doctor $roster omits safe-delete: the roster no longer says which ingest --safe-delete reads" ;;
esac

[ "$fail" -eq 0 ] && { echo "safedeleteagreecheck: ALL PASS"; exit 0; }
echo "safedeleteagreecheck: SOME FAILED"; exit 1
