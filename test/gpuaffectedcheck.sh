#!/usr/bin/env bash
# gpuaffectedcheck.sh — lane G6 (r1204 GPU first-class audit, HIGH-4 and HIGH-3's macro leg).
#
#   test/gpuaffectedcheck.sh [BIN]
#   RIPWIRE_BIN=asan/ripwire test/gpuaffectedcheck.sh
#
# THE FAILURES THIS PINS (measured 2026-12-04 on 0.7.0-dev.103+g9407cf4fc):
#  1. `--affected=mlx/backend/metal/kernels/softmax.h` answered tests="0" reached="0" and NOTHING beside the zero, while
#     the host twin softmax.cpp answered tests="6". Every symbol of a kernel file is a GPU entry point the host binds by
#     NAME (a string, a function pointer, a macro-built launch): no call edge reaches it, so the caller walk had nothing to
#     walk and the zero read as "nothing tests this". --test-gate on the same file exited 0 with tests="0" untested="0";
#     --situ said "(none transitively reach these files)". The answers now carry name_bound=K (--situ a name_bound= line).
#  2. A CUDA launch inside a `\`-continued macro body (llama.cpp ggml-cuda allreduce.cu LAUNCH_AR_KERNEL:
#     `ggml_cuda_ar_kernel<T_dst, T_wire><<<…>>>( … )`) produced no call: the macro-body lexer wanted `(` right after the
#     name or its template argument list and met `<<<`. The kernel now has the macro as its (hedged, macro see-through) caller.
#
# Fixture test/gpuaffectedfix/ (written for this gate): kernels/blur.metal (`kernel void`, bound by a host string),
# kernels/softk.h (mlx-style `[[kernel]]` template in a header), host/dispatch.cpp (the host, plus a DECOY caller-less
# `kernel_unused()` that is no entry point), tests/test_dispatch.cpp (reaches the host), cuda/launch.cu (two kernels
# launched only inside macro bodies, one never launched).
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/gpuaffectedfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "gpuaffectedcheck: BIN=$BIN  FIX=$FIX"

rw(){ "$BIN" "$FIX" --no-cache "$@" 2>/dev/null; }
# check OKMSG NOMSG CMD...: the verdict is CMD's own exit status, never a short-circuit chain's
check(){ local y=$1 n=$2; shift 2; if "$@"; then ok "$y"; else no "$n"; fi; }
has(){ grep -q -- "$1" "$2"; }
lacks(){ [ -s "$2" ] && ! grep -q -- "$1" "$2"; }   # a decoy verdict needs a document to read: an empty one proves nothing
attr(){ sed -n "s/.*<$1 [^>]*$2=\"\([^\"]*\)\".*/\1/p" | head -1; }   # attr ROOTTAG NAME < doc

# ── A) a launch inside a `\`-continued macro body is a call (HIGH-3 macro leg) ───────────────────────────────────────
for k in scale_kernel tscale_kernel brace_kernel lit_kernel lambda_kernel; do   # brace_kernel: review e1 G3, a `dim3{…}` configuration;
    # lit_kernel / lambda_kernel: review 1080, a `(` in a string literal and a `;` in a lambda body inside the configuration
    n="$( rw --callers="$k" --legend=compact | attr callers count )"
    if [ "${n:-0}" -ge 1 ] 2>/dev/null; then ok "A: --callers=$k count=$n (macro-body <<<>>> launch read)"
    else no "A: --callers=$k count=${n:-?} — a launch inside a macro body produced no caller"; fi
done
n="$( rw --callers=orphan_kernel --legend=compact | attr callers count )"
check "A: --callers=orphan_kernel count=0 (decoy: launched nowhere)" "A: orphan_kernel count=${n:-?}, want 0" [ "${n:-x}" = "0" ]

# ── B) --affected on a kernel file discloses the caller-less entry points (HIGH-4) ───────────────────────────────────
for spec in kernels/blur.metal:1 kernels/softk.h:1 cuda/launch.cu:1 cuda/multiline.cu:1; do   # multiline.cu: review 1080, `__global__` on the line above the name
    f="${spec%%:*}"; want="${spec##*:}"
    rw --affected="$f" >"$TMP/af"
    nb="$( attr affected name_bound <"$TMP/af" )"
    check "B: --affected=$f name_bound=$nb" "B: --affected=$f name_bound=${nb:-absent}, want $want" [ "$nb" = "$want" ]
    check "B: --affected=$f legend defines name_bound=" "B: --affected=$f legend lacks name_bound=" has 'name_bound=K' "$TMP/af"
    rw --affected="$f" --legend=compact >"$TMP/afc"
    check "B: --affected=$f --legend=compact defines name_bound=" "B: compact legend lacks name_bound= ($f)" has 'name_bound=K' "$TMP/afc"
done
# decoy: a caller-less ordinary function named kernel_* in a .cpp is no entry point; the host file's answer is unchanged
rw --affected=host/dispatch.cpp >"$TMP/host"
check "B: --affected=host/dispatch.cpp carries no name_bound (decoy not counted)" \
      "B: --affected=host/dispatch.cpp carries name_bound or answered nothing (decoy kernel_unused counted?)" lacks 'name_bound' "$TMP/host"
# decoy (review 1080): `__global__` only inside a comment in a caller-less host helper's head is no qualifier
rw --affected=cuda/commentword.cu >"$TMP/cw"
check "B: --affected=cuda/commentword.cu carries no name_bound (a commented-out qualifier)" \
      "B: --affected=cuda/commentword.cu carries name_bound or answered nothing (comment text read as a qualifier?)" lacks 'name_bound' "$TMP/cw"
t="$( attr affected tests <"$TMP/host" )"
check "B: host twin tests=$t (the walk the kernel cannot have)" "B: host twin tests=${t:-?}, want >= 1" [ "${t:-0}" -ge 1 ]

# ── C) --test-gate and --situ carry the same disclosure ─────────────────────────────────────────────────────────────
rw --test-gate=kernels/blur.metal >"$TMP/tg"
nb="$( attr test-gate name_bound <"$TMP/tg" )"
check "C: --test-gate=kernels/blur.metal name_bound=1" "C: --test-gate name_bound=${nb:-absent}, want 1" [ "$nb" = "1" ]
check "C: --test-gate legend defines name_bound=" "C: --test-gate legend lacks name_bound=" has 'name_bound=K' "$TMP/tg"
rw --test-gate=host/dispatch.cpp >"$TMP/tghost"
check "C: --test-gate=host/dispatch.cpp carries no name_bound" "C: --test-gate=host/dispatch.cpp carries name_bound or answered nothing" lacks 'name_bound' "$TMP/tghost"
rw --situ=kernels/blur.metal >"$TMP/situ"
check "C: --situ=kernels/blur.metal says name_bound=1" "C: --situ=kernels/blur.metal has no name_bound= line" has 'name_bound=1 ' "$TMP/situ"

echo
[ "$fail" -eq 0 ] && echo "gpuaffectedcheck: ALL PASS" || echo "gpuaffectedcheck: SOME FAILED"
exit "$fail"
