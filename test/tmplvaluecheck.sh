#!/usr/bin/env bash
# tmplvaluecheck.sh — CU-1: a C++/CUDA function named as a template-id, a qualified name or a template argument in a value
# position is a value use of that function, so --uses lists it and --safe-delete never reads risk="none-found" for it.
#
# THE FAILURE THIS PINS (lang-hw audit CU-1, 2026-12-28): ingest_valuerefs.h read only a bare `identifier` in a value position.
# `cudaLaunchKernelEx( &cfg, &kern<T>, … )`, `auto k = vllm::moe::kern<T>;`, `return gemm_kernel<true, M>;` and a function passed
# as a template argument left no row at all: 46 of vLLM's 214 kernels read `uses="0" risk="none-found"` although the tree names
# each of them. The fixture is written at runtime; every answer is read from --safe-delete=SYM and --uses=SYM.
#   P arms  a value use: risk is not none-found and --uses lists >= 1 role="value" row — address-of template-id argument (P1),
#           template-id argument (P2), initializer (P3), return (P4), ternary branch (P5), namespace-qualified template-id (P6),
#           through a function-local namespace alias (P7) or a file-scope one of a C++17 `namespace a::b` (P13), `&ns::f` (P8), a lone type-form template argument of a template-id
#           call (P9), `&f` as a non-type template argument (P10), a static member without `&` (P11), the .cpp twin (P12).
#   N arms  no value use, risk stays none-found and no role="value" row: a qualifier the tree does not define (N1), a namespace
#           that is not the function's (N2), a template-id that is CALLED (N3: a call row, no value row), `&Cls::m` never names the
#           free function m of a namespace (N4), a function name inside a TYPE's template arguments (N5), a cast's type argument (N6).
#   C arm   control: a plain function name as an argument was a value use before this change and stays one.
#
# Usage:  test/tmplvaluecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/tmplvaluecheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "tmplvaluecheck: BIN=$BIN TMP=$TMP"

FIX="$TMP/fix"
mk(){ mkdir -p "$( dirname "$FIX/$1" )"; printf '%s\n' "$2" > "$FIX/$1"; }
mk k.cuh '#pragma once
namespace outer { namespace inner {
template <int W> __global__ void nsKernF(float* p) { p[0] = W; }
template <int W> __global__ void aliasKern(float* p) { p[0] = W; }
__global__ void nsKernH(float* p) { p[0] = 1; }
template <int W> __global__ void nsKernY(float* p) { p[0] = W; }
} }
namespace other { template <int W> __global__ void nsKernX(float* p) { p[0] = W; } }
namespace jobs { void stepTo(float* p) { p[0] = 5; } }
namespace deep::nest { template <int W> __global__ void nestKern(float* p) { p[0] = W; } }'
mk t.cu '#include "k.cuh"
struct Cfg { int g; };
template <int W> __global__ void tidKernelA(float* p) { p[0] = W; }
template <int W> __global__ void tidKernelB(float* p) { p[0] = W; }
template <int W> __global__ void declKern(float* p) { p[0] = W; }
template <bool B, int M> __global__ void retKern(float* p) { p[0] = M; }
template <int W> __global__ void ternKern(float* p) { p[0] = W; }
__global__ void targKern(float* p) { p[0] = 2; }
__global__ void nttpKern(float* p) { p[0] = 3; }
template <int W> __global__ void callOnlyKern(float* p) { p[0] = W; }
__global__ void typeKern(float* p) { p[0] = 4; }
__global__ void castKern(float* p) { p[0] = 6; }
__global__ void plainKernelC(float* p) { p[0] = 3; }
using KernPtr = void (*)(float*);
template <KernPtr K> void launchN(float* p) { K<<<1, 1>>>(p); }
template <KernPtr K> struct Dispatch { static void go(float* p) { K<<<1, 1>>>(p); } };
template <class T> struct Holder { T* t; };
struct Runner { static void sRun(float* p) { p[0] = 7; } void stepTo(float* p) { p[0] = 8; } };
KernPtr pickTern(bool b) { return b ? ternKern<1> : ternKern<2>; }
KernPtr pickRet() { return retKern<true, 4>; }
namespace dn = deep::nest;
KernPtr pickNest() { return dn::nestKern<1>; }
void launchAll(Cfg* c, float* p)
{
    cudaLaunchKernelEx(c, &tidKernelA<4>, p);
    cudaLaunchKernelEx(c, tidKernelB<8>, p);
    auto k = declKern<16>;
    k<<<1, 1>>>(p);
    auto q = outer::inner::nsKernF<2>;
    q<<<1, 1>>>(p);
    namespace kk = outer::inner;
    registerFn(kk::aliasKern<3>);
    registerFn(&outer::inner::nsKernH);
    launchN<targKern>(p);
    Dispatch<&nttpKern>::go(p);
    registerFn(Runner::sRun);
    cudaLaunchKernelEx(c, plainKernelC, p);
    callOnlyKern<4><<<1, 1>>>(p);
    registerFn(zz::nsKernX<4>);
    registerFn(wrong::nsKernY<1>);
    registerFn(&Runner::stepTo);
    Holder<typeKern> h;
    registerFn(static_cast<castKern>(p));
}'
mk t2.cpp 'struct Cfg2 { int g; };
template <int W> void cppTmplA(float* p) { p[0] = W; }
void launchAllCpp(Cfg2* c, float* p)
{
    registerFn(c, &cppTmplA<4>, p);
}'

# risk= and uses= of --safe-delete, and the role="value" / role="call" row counts of --uses, for one symbol
probe(){
    "$BIN" "$FIX" --no-cache --legend=compact --safe-delete="$1" >"$TMP/sd" 2>/dev/null
    "$BIN" "$FIX" --no-cache --legend=compact --uses="$1" >"$TMP/u" 2>/dev/null
    defs="$( grep -o '<safe-delete [^>]*' "$TMP/sd" | grep -o ' defs="[0-9]*"' | grep -o '[0-9]*' )"
    risk="$( grep -o '<safe-delete [^>]*' "$TMP/sd" | grep -o ' risk="[a-z-]*"' | sed 's/.*="//; s/"//' )"
    vals="$( grep -o 'role="value"' "$TMP/u" | wc -l | tr -d ' ' )"
    calls="$( grep -o 'role="call"' "$TMP/u" | wc -l | tr -d ' ' )"
}
positive(){   # ARM SYM WHAT
    probe "$2"
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none}) — the fixture did not index"; return; fi
    if [ "$risk" != "none-found" ] && [ "$vals" -ge 1 ]; then ok "$1 $3: $2 risk=$risk value_rows=$vals"
    else no "$1 $3: $2 risk=${risk:-none} value_rows=$vals (want a value row and no none-found)"; fi
}
negative(){   # ARM SYM WHAT [CALLS_WANTED]
    probe "$2"
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none}) — the fixture did not index"; return; fi
    if [ -n "${4:-}" ] && [ "$calls" -lt "$4" ]; then no "$1 premise: $2 call_rows=$calls < $4 — the arm saw nothing to refuse"; return; fi
    if [ "$vals" -eq 0 ] && { [ -n "${4:-}" ] || [ "$risk" = "none-found" ]; }; then ok "$1 $3: $2 risk=$risk value_rows=0 call_rows=$calls"
    else no "$1 $3: $2 risk=${risk:-none} value_rows=$vals call_rows=$calls (want no value row, and risk none-found unless the arm counts calls)"; fi
}

echo "-- C: control"
positive C   plainKernelC  "plain name as an argument"
echo "-- P: template-id / qualified / template-argument values"
positive P1  tidKernelA    "&kern<4> argument"
positive P2  tidKernelB    "kern<8> argument"
positive P3  declKern      "auto k = kern<16>"
positive P4  retKern       "return kern<true, 4>"
positive P5  ternKern      "ternary branches"
positive P6  nsKernF       "outer::inner::kern<2> initializer"
positive P7  aliasKern     "namespace alias kk::kern<3>"
positive P8  nsKernH       "&outer::inner::kern"
positive P9  targKern      "launchN<kern>( p ) type-form template argument"
positive P10 nttpKern      "Dispatch<&kern> non-type template argument"
positive P11 Runner::sRun  "static member Runner::sRun without &"
positive P12 cppTmplA      ".cpp &tmpl<4> argument"
positive P13 nestKern      "file-scope alias of a C++17 nested namespace, dn::kern<1>"
echo "-- N: no value use"
negative N1  nsKernX       "zz:: names no namespace of the tree"
negative N2  nsKernY       "wrong:: is not the function's namespace"
negative N3  callOnlyKern  "a launched template-id is a call, not a value" 1
negative N4  jobs::stepTo  "&Runner::stepTo never names jobs::stepTo"
negative N5  typeKern      "Holder<kern> is a type's argument"
negative N6  castKern      "static_cast<kern> takes a type"

[ "$fail" -eq 0 ] && { echo "tmplvaluecheck: ALL PASS"; exit 0; }
echo "tmplvaluecheck: SOME FAILED"; exit 1
