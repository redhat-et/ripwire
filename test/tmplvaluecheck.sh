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
#           Every N arm first counts the refused site in the fixture's text and fails when it is gone.
#   C arm   control: a plain function name as an argument was a value use before this change and stays one.
#   T arms  (fix round 1) a TYPE-form template argument records no value row when the name can be a type: a class of the tree
#           beside a same-named free function (T1), a template parameter of the enclosing template (T2), a type named like a
#           function of another namespace (T3), the argument of `std::make_unique<…>` with no type of that name indexed (T4).
#   Q arms  (fix round 1) a qualified value binds only the function whose whole namespace path the written qualifier names:
#           a foreign outer segment over an in-tree inner one (Q1), the same stored in a called table, no slot caller (Q2), a
#           namespace variable never binds a same-tail function of another namespace (Q3), a std chain through a namespace alias
#           (Q4), a block-local namespace alias ends with its block (Q5: one row each for alpha::tick and Pn::tick). Positive:
#           a qualifier relative to the enclosing namespace (P14) and through a using-directive (P15). A namespace-body alias is in
#           force where a using-directive names its namespace (P16: vLLM's `namespace ar = vllm::mnnvl;` in vllm::beam, used
#           after `using namespace vllm::beam;`), and not at a global site that no directive reaches (Q6: the real namespace Pq).
#   S arm   a std-rooted value without `&` records no row even when the tree defines that name in namespace std (S1).
#   R arms  (CR-1224, the CodeRabbit round on #1224) lookup order: the nearest enclosing namespace's alias wins over a later
#           file-scope one (R1), a static member named without `&` is that class's function only, never a derived class's
#           same-named static (R2), an alias of `::g` names the global g even inside a namespace with its own g (R3), a block
#           alias wrapped in `#if` ends with its block (R4), a class of another namespace sharing the qualifier's name does not
#           hide the namespace function (R5), and a qualifier binds at the nearest enclosing scope that has that name, never
#           an outer namespace's function behind it (R6: the nearer member a variable; R7: both functions).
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
namespace deep::nest { template <int W> __global__ void nestKern(float* p) { p[0] = W; } }
namespace outer { namespace inner { void relKern(float* p) { p[0] = 9; } void dirKern(float* p) { p[0] = 10; } } }'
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
mk rel.cpp '#include "k.cuh"
namespace outer { void relReg() { registerFn(inner::relKern); } }'
mk dir.cpp '#include "k.cuh"
using namespace outer;
void dirReg() { registerFn(inner::dirKern); }'
mk w.h 'struct Widget { int x; };
template <class T> T* makeW() { return new T(); }
template <class T> void invokeH() {}
template <class Handler> void dispatchH() { invokeH<Handler>(); }
struct Meters { double v; };
template <class T> T sumM(T a) { return a; }'
mk wfn.cpp '#include <memory>
#include "w.h"
void Widget(int n) { (void)n; }
void Handler() {}
namespace units { double Meters(double d) { return d; } }
int ExtSess(int fd) { return fd; }
void buildW() { auto* w = makeW<Widget>(); (void)w; auto a = sumM<Meters>(Meters{1.0}); (void)a; auto s = std::make_unique<ExtSess>(); (void)s; }'
mk ns.h 'namespace mine { namespace detail { void onEvent(int) {} int onSignal(int s) { return s; } } }
namespace config { inline bool verbose = false; }
namespace logx { namespace config { void verbose() {} } }
namespace util { namespace chrono { long now() { return 0; } } }
namespace alpha { void tick() {} }
namespace Pn { void tick() {} }
namespace std { inline int clampv(int x) { return x; } }'
mk q.cpp '#include "ns.h"
void regI(void (*)(int));
void regL(long (*)());
void regV(void (*)());
void regC(int (*)(int));
void takeB(bool);
struct CbS { int (*f)(int); };
static CbS kCbS = { extlib::detail::onSignal };
int fireS(int v) { return kCbS.f(v); }
namespace chq = std::chrono;
void wireQ() { regI(extlib::detail::onEvent); takeB(config::verbose); regL(chq::now); regC(std::clampv); }
void f1() { namespace Pn = alpha; regV(Pn::tick); }
void f2() { regV(Pn::tick); }'
mk nsb.cpp 'namespace nb { namespace impl { void nbKern(float* p) { p[0] = 1; } } }
namespace nb { namespace front { namespace ar = nb::impl; } }
namespace alpha2 { void tock() {} }
namespace Pq { void tock() {} }
namespace nc { namespace Pq = alpha2; }
void regF(void (*)(float*));
void regT(void (*)());
void nbUse() { using namespace nb::front; regF(ar::nbKern); }
void pqUse() { regT(Pq::tock); }'
mk r1.cpp 'namespace ka7 { void f7() {} }
namespace kb7 { void f7() {} }
namespace o7 { namespace k7 = ka7; }
namespace k7 = kb7;
void reg7(void (*)());
namespace o7 { void use7() { reg7(k7::f7); } }'
mk r2.cpp 'struct SB8 { static void scb8() {} };
struct SD8 : SB8 { static void scb8() {} };
void reg8(void (*)());
void use8() { reg8(SB8::scb8); }'
mk r3g.cpp 'namespace ga9 { void gf9() {} }'
mk r3.cpp 'namespace o9 { namespace ga9 { void gf9() {} } }
namespace al9 = ::ga9;
void reg9(void (*)());
namespace o9 { void use9() { reg9(al9::gf9); } }'
mk r4.cpp 'namespace al4 { void tk4() {} }
namespace P4 { void tk4() {} }
void reg4(void (*)());
void g1() {
#if 1
    namespace P4 = al4;
#endif
    reg4(P4::tk4);
}
void g2() { reg4(P4::tk4); }'
mk r5.cpp 'namespace api17 { void run17() {} }
namespace oth17 { struct api17 { int x; }; }
void reg17(void (*)());
void use17() { reg17(::api17::run17); reg17(api17::run17); }'
mk r6g.cpp 'namespace g10 { void f10() {} }
namespace h10 { void f10b() {} }'
mk r6.cpp 'namespace o10 { namespace g10 { int f10 = 0; } namespace h10 { void f10b() {} } }
void sink10(int);
void reg10(void (*)());
namespace o10 { void use10() { sink10(g10::f10); reg10(h10::f10b); } }'
mk t2.cpp 'struct Cfg2 { int g; };
template <int W> void cppTmplA(float* p) { p[0] = W; }
void launchAllCpp(Cfg2* c, float* p)
{
    registerFn(c, &cppTmplA<4>, p);
}'

# risk= and uses= of --safe-delete, and the role="value" / role="call" row counts of --uses, for one symbol
# (qrc: "" when both queries exit 0, else which one failed and its status — an arm reads no count from a failed query)
probe(){
    local rs ru
    "$BIN" "$FIX" --no-cache --legend=compact --safe-delete="$1" >"$TMP/sd" 2>/dev/null; rs=$?
    "$BIN" "$FIX" --no-cache --legend=compact --uses="$1" >"$TMP/u" 2>/dev/null; ru=$?
    qrc=""; [ "$rs" -eq 0 ] || qrc="--safe-delete exit $rs"; [ "$ru" -eq 0 ] || qrc="$qrc --uses exit $ru"
    defs="$( grep -o '<safe-delete [^>]*' "$TMP/sd" | grep -o ' defs="[0-9]*"' | grep -o '[0-9]*' )"
    risk="$( grep -o '<safe-delete [^>]*' "$TMP/sd" | grep -o ' risk="[a-z-]*"' | sed 's/.*="//; s/"//' )"
    vals="$( grep -o 'role="value"' "$TMP/u" | wc -l | tr -d ' ' )"
    calls="$( grep -o 'role="call"' "$TMP/u" | wc -l | tr -d ' ' )"
}
positive(){   # ARM SYM WHAT
    probe "$2"
    if [ -n "$qrc" ]; then no "$1 query failed for $2: $qrc"; return; fi
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none}) — the fixture did not index"; return; fi
    if [ "$risk" != "none-found" ] && [ "$vals" -ge 1 ]; then ok "$1 $3: $2 risk=$risk value_rows=$vals"
    else no "$1 $3: $2 risk=${risk:-none} value_rows=$vals (want a value row and no none-found)"; fi
}
# how many times the fixture's text spells the site an N/T/Q/S arm refuses (0: the arm has nothing to judge, a FAIL)
sites(){ grep -rhoF -- "$1" "$FIX" | wc -l | tr -d ' '; }
negative(){   # ARM SYM WHAT SITE [CALLS_WANTED] [RISK_WANTED]   RISK_WANTED: the site is a TYPE-role use that --safe-delete counts
               # as --uses does (uses-exist), so the arm asks for that risk and still for no VALUE row
    local n; n="$( sites "$4" )"
    if [ "$n" -eq 0 ]; then no "$1 premise: the fixture spells \`$4\` 0 times — the arm has no site to refuse"; return; fi
    probe "$2"
    if [ -n "$qrc" ]; then no "$1 query failed for $2: $qrc"; return; fi
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none}) — the fixture did not index"; return; fi
    if [ -n "${5:-}" ] && [ "$calls" -lt "$5" ]; then no "$1 premise: $2 call_rows=$calls < $5 — the arm saw nothing to refuse"; return; fi
    if [ "$vals" -eq 0 ] && { [ -n "${5:-}" ] || [ "$risk" = "${6:-none-found}" ]; }; then ok "$1 $3: $2 sites=$n risk=$risk value_rows=0 call_rows=$calls"
    else no "$1 $3: $2 sites=$n risk=${risk:-none} value_rows=$vals call_rows=$calls (want no value row, and risk ${6:-none-found} unless the arm counts calls)"; fi
}
# --safe-delete=SEL's value_refs= (the <vr> rows) against the count the arm wants, after counting the site in the fixture
vrcount(){   # ARM SEL WHAT SITE WANT_ROWS
    local n out defs vr risk rc; n="$( sites "$4" )"
    if [ "$n" -eq 0 ]; then no "$1 premise: the fixture spells \`$4\` 0 times — the arm has no site to judge"; return; fi
    "$BIN" "$FIX" --no-cache --legend=compact --safe-delete="$2" >"$TMP/vr" 2>/dev/null; rc=$?
    if [ "$rc" -ne 0 ]; then no "$1 query failed for $2: --safe-delete exit $rc"; return; fi
    out="$( grep -o '<safe-delete [^>]*' "$TMP/vr" | head -1 )"
    defs="$( printf '%s' "$out" | grep -o ' defs="[0-9]*"' | grep -o '[0-9]*' )"
    vr="$( printf '%s' "$out" | grep -o ' value_refs="[0-9]*"' | grep -o '[0-9]*' )"; vr="${vr:-0}"
    risk="$( printf '%s' "$out" | grep -o ' risk="[a-z-]*"' | sed 's/.*="//; s/"//' )"
    if [ "${defs:-0}" -eq 0 ]; then no "$1 premise: $2 not found (defs=${defs:-none}) — the fixture did not index"; return; fi
    if [ "$vr" -eq "$5" ]; then ok "$1 $3: $2 sites=$n value_refs=$vr risk=$risk"
    else no "$1 $3: $2 sites=$n value_refs=$vr risk=${risk:-none} (want value_refs=$5)"; fi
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
positive P14 relKern       "inner::kern written inside namespace outer (relative qualifier)"
positive P15 dirKern       "inner::kern after using namespace outer;"
positive P16 nbKern        "ar::kern, ar a namespace-body alias reached by using namespace nb::front;"
echo "-- N: no value use"
negative N1  nsKernX       "zz:: names no namespace of the tree"           'zz::nsKernX<4>'
negative N2  nsKernY       "wrong:: is not the function's namespace"      'wrong::nsKernY<1>'
negative N3  callOnlyKern  "a launched template-id is a call, not a value" 'callOnlyKern<4><<<' 1
negative N4  jobs::stepTo  "&Runner::stepTo never names jobs::stepTo"     '&Runner::stepTo'
negative N5  typeKern      "Holder<kern> is a type's argument"            'Holder<typeKern>' '' uses-exist
negative N6  castKern      "static_cast<kern> takes a type"               'static_cast<castKern>' '' uses-exist
echo "-- T: a type-form template argument that can be a type records nothing"
vrcount  T1  wfn.cpp:Widget   "makeW<Widget>() beside struct Widget"             'makeW<Widget>' 0
vrcount  T2  wfn.cpp:Handler  "invokeH<Handler>() with Handler a template parameter" 'invokeH<Handler>' 0
vrcount  T3  units::Meters    "sumM<Meters>() beside struct Meters"              'sumM<Meters>' 0
vrcount  T4  ExtSess          "std::make_unique<ExtSess>() takes a type"         'std::make_unique<ExtSess>' 0
echo "-- Q: the written qualifier names the function's whole namespace path"
vrcount  Q1  onEvent          "extlib::detail::onEvent is not mine::detail's"    'extlib::detail::onEvent' 0
vrcount  Q2  onSignal         "extlib::detail::onSignal stored in a called table" 'extlib::detail::onSignal' 0
n="$( sites 'extlib::detail::onSignal' )"
"$BIN" "$FIX" --no-cache --legend=compact --callers=onSignal >"$TMP/cq" 2>/dev/null; rc=$?
if [ "$n" -eq 0 ]; then no "Q2b premise: the fixture spells extlib::detail::onSignal 0 times"
elif [ "$rc" -ne 0 ]; then no "Q2b query failed: --callers=onSignal exit $rc"
elif ! grep -q '<callers ' "$TMP/cq"; then no "Q2b premise: --callers=onSignal printed no <callers> answer"
elif grep -q 'called_by=' "$TMP/cq"; then no "Q2b --callers=onSignal claims a slot caller for the foreign extlib::detail::onSignal"
else ok "Q2b --callers=onSignal: sites=$n, no slot caller (called_by=) for the foreign extlib::detail::onSignal"; fi
vrcount  Q3  verbose          "config::verbose (a variable) is not logx::config::verbose()" 'takeB(config::verbose)' 0
vrcount  Q4  now              "chq::now through namespace chq = std::chrono"     'regL(chq::now)' 0
vrcount  Q5a alpha::tick      "f1's block-local Pn = alpha names alpha::tick once" 'regV(Pn::tick)' 1
vrcount  Q5b Pn::tick         "f2's Pn::tick is namespace Pn's, the alias ended with f1" 'regV(Pn::tick)' 1
vrcount  Q6a alpha2::tock    "nc's alias Pq = alpha2 is not in force at a global site" 'regT(Pq::tock)' 0
vrcount  Q6b Pq::tock        "the global site's Pq::tock is namespace Pq's"     'regT(Pq::tock)' 1
echo "-- R: C++ lookup order (CR-1224)"
vrcount  R1a ka7::f7          "o7's alias k7 = ka7 is nearer than the later global k7 = kb7" 'reg7(k7::f7)' 1
vrcount  R1b kb7::f7          "the global k7 = kb7 is hidden inside o7"          'reg7(k7::f7)' 0
vrcount  R2a SB8::scb8        "SB8::scb8 without & names SB8's static"           'reg8(SB8::scb8)' 1
vrcount  R2b SD8::scb8        "SB8::scb8 never names the derived SD8::scb8"      'reg8(SB8::scb8)' 0
vrcount  R3a r3g.cpp:gf9      "al9 = ::ga9 names the global ga9 inside o9"       'reg9(al9::gf9)' 1
vrcount  R3b o9::ga9::gf9     "al9 = ::ga9 never names o9::ga9"                 'reg9(al9::gf9)' 0
vrcount  R4a al4::tk4         "g1's #if-wrapped block alias P4 = al4 names al4::tk4 once" 'reg4(P4::tk4)' 1
vrcount  R4b P4::tk4          "g2's P4::tk4 is namespace P4's, the alias ended with g1" 'reg4(P4::tk4)' 1
vrcount  R5  api17::run17     "oth17::api17 (a class) hides neither ::api17::run17 nor api17::run17" 'reg17(api17::run17)' 2
vrcount  R6  r6g.cpp:f10      "o10::g10::f10 (a variable) is nearer than the global g10::f10()" 'sink10(g10::f10)' 0
vrcount  R7a o10::h10::f10b   "h10::f10b inside o10 names o10::h10::f10b"        'reg10(h10::f10b)' 1
vrcount  R7b r6g.cpp:f10b     "the global h10::f10b is hidden inside o10"        'reg10(h10::f10b)' 0
echo "-- S: a std-rooted value without &"
vrcount  S1  clampv           "std::clampv without & records nothing"            'regC(std::clampv)' 0

[ "$fail" -eq 0 ] && { echo "tmplvaluecheck: ALL PASS"; exit 0; }
echo "tmplvaluecheck: SOME FAILED"; exit 1
