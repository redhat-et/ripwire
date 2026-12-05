#!/usr/bin/env bash
# gpustringbindcheck.sh — GPU-STRING-BIND (lane gpu-string-bind, audit r1204 HIGH-1; src/kernelnames.h, src/valuerefindex.h
# PatternIndex, src/backhops.h NameKeyHops): a GPU kernel that the host binds by its STRING name gets a hedged name-key row.
#
# THE DEFECT. Metal (and every string-dispatched shader API) has no call from host to kernel: the host builds the kernel's
# name as a string (`snprintf( base, 256, "kernel_norm_%s", t )`, a literal passed to newFunctionWithName: / get_kernel) and
# the shader file exports the name with `[[host_name("kernel_norm_f32")]]` on a template instantiation, or with the kernel
# function's own name. --callers / --impact / --path of a kernel answered zero with no row (llama.cpp: 146 of 146 Metal kernels).
#
# THE CONTRACT. In C, C++ and Objective-C files:
#   kernel side — `[[host_name("X")]] … impl<…>;` exports X for impl; `kernel void K(` / `[[kernel]] void K(` exports K for K;
#     a macro whose body holds `host_name( <its first parameter> )` exports, at each invocation `M( "lit" #x, fn, … )`, the
#     template lit* for fn.
#   host side — a string literal that is WHOLLY an identifier template: identifier characters and printf conversions, starting
#     with a literal identifier prefix of >= 6 characters (`"kernel_norm_%s"`), or a whole identifier of >= 6 characters with
#     an underscore in a value position (`"kernel_add"`).
#   A host site names kernel K when an exported name of K fits the literal (prefix, the literal segments in order, suffix; a
#   printf hole may be empty) AND the site's directory is the kernel file's directory or one of its ancestors.
#   Every such row is HEDGED: `<pd in= p= pattern=>` under pattern_dispatch=N on --callers, via="name-key" cands=K on --path
#   and --impact. count= / reaches= / the map's ranking never move.
#
# ARMS
#   (A1) llama shape: --callers=kernel_norm_impl lists <pd in="pipeline_norm" … pattern="kernel_norm_%s"/>; count="0" stays.
#   (A2) exact literal: --callers=kernel_add lists pipeline_add (get_pipeline( "kernel_add" )).
#   (A3) Objective-C: [lib newFunctionWithName:@"kernel_scale_f32"] names kernel_scale_f32.
#   (A4) --impact=kernel_norm_impl: reaches_hedged_via="name-key"; reaches="0".
#   (A5) --path=pipeline_norm,kernel_norm_impl crosses via="name-key" cands="1".
#   (B1) mlx shape: instantiate_kernel( "looped_softmax_" #name, softmax_looped, T ) + get_kernel( "looped_softmax_float32" )
#        and the exact get_template_definition( …, "softmax_looped", … ): --callers=softmax_looped lists eval_softmax.
#   (B2) the sibling template: "block_softmax_float32" names softmax_single_row, never softmax_looped's row set.
#   (W1) the longest-literal rule: "kernel_%s" fits every kernel_ name, so it is a row of kernel_abs (nothing longer fits) and
#        of no kernel a longer template or a whole-name literal also fits.
#   (W2) the hole-fill rule: a template whose hole a string literal of its own function fills (op = "add_id" + "kernel_%s") is
#        listed, and hides a template that only fits (the longer "kernel_%s_%s" for kernel_add_id).
#   (D1) decoy: a log message that mentions a kernel ("kernel_add failed", "%s: kernel_add not found") binds nothing.
#   (D2) decoy: "%s" alone binds nothing.   (D3) a prefix under the floor ("ker%s") binds nothing.
#   (D4) decoy: a template with no kernel family ("widget_%s") binds nothing and adds no row anywhere.
#   (D5) decoy: the same literal in a directory that does not hold the kernel file (app/other.cpp) binds nothing.
#   (D7) decoy: an integer hole takes digits only: "kernel_norm_%d" names neither kernel_norm_f32 nor kernel_norm_impl.
#   (D6) decoy: a macro of the same shape whose body has no host_name exports nothing.
#   (R1) rank/map: the flagless map is byte-identical when the host template is changed to one that fits no kernel
#        (the hedged site feeds neither the graph nor PageRank).
#   (L1) the answer that carries a kernel <pd> row defines pattern_dispatch= with the kernel form; every answer parses as XML.
#
# Usage: test/gpustringbindcheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "gpustringbindcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FAILS=0
ok()  { printf '  ok    %s\n' "$1" || { FAILS=$(( FAILS + 1 )); printf '  FAIL  could not write the PASS line for: %s\n' "$1"; }; return 0; }
bad() { echo "  FAIL  $1"; FAILS=$(( FAILS + 1 )); }
# a failed run prints a RUNFAIL marker after its output, so an absence arm (a decoy) can tell "no row" from "no answer"
run() { "$BIN" "$@" --no-cache --legend=compact 2>/dev/null; local rc=$?; [ "$rc" -eq 0 ] || printf '\nRUNFAIL rc=%s\n' "$rc"; }
# answered OUT VERB: the run exited 0 and printed that verb's root element (an absence arm needs an answer to be about)
answered() { ! printf '%s' "$1" | grep -q 'RUNFAIL' && printf '%s' "$1" | grep -q -- "<$2 schema="; }
has() { printf '%s' "$1" | grep -q -- "$2"; }

LL="$TMP/ll"; MX="$TMP/mx"
mkdir -p "$LL/metal/kernels" "$LL/app" "$MX/metal/kernels"

cat > "$LL/metal/kernels/norm.metal" <<'EOF'
#include <metal_stdlib>
using namespace metal;

template<typename T>
kernel void kernel_norm_impl(
        device const char * src,
        device       char * dst,
        uint tpig[[thread_position_in_grid]]) {
    dst[tpig] = (char) ((T) src[tpig]);
}

typedef decltype(kernel_norm_impl<float>) kernel_norm_t;

template [[host_name("kernel_norm_f32")]] kernel kernel_norm_t kernel_norm_impl<float>;
template [[host_name("kernel_norm_f16")]] kernel kernel_norm_t kernel_norm_impl<half>;

kernel void kernel_add(
        device const float * a,
        device       float * b,
        uint tpig[[thread_position_in_grid]]) {
    b[tpig] = a[tpig] + b[tpig];
}

kernel void kernel_add_id(
        device const float * a,
        device       float * b,
        uint tpig[[thread_position_in_grid]]) {
    b[tpig] = a[tpig];
}

kernel void kernel_geglu_f32(
        device const float * a,
        device       float * b,
        uint tpig[[thread_position_in_grid]]) {
    b[tpig] = a[tpig];
}

kernel void kernel_abs(
        device const float * a,
        device       float * b,
        uint tpig[[thread_position_in_grid]]) {
    b[tpig] = a[tpig] < 0 ? -a[tpig] : a[tpig];
}

kernel void kernel_scale_f32(
        device const float * a,
        device       float * b,
        uint tpig[[thread_position_in_grid]]) {
    b[tpig] = a[tpig] * 2.0f;
}
EOF
cat > "$LL/metal/device.cpp" <<'EOF'
#include <cstdio> // the Metal device: pipelines by kernel name

void log_msg(const char * fmt, ...);
int  get_pipeline(const char * name);

int pipeline_norm(const char * tname) {
    char base[256];
    snprintf(base, 256, "kernel_norm_%s", tname);
    return get_pipeline(base);
}

int pipeline_add() {
    return get_pipeline("kernel_add");
}

int pipeline_unary(int k) {
    const char * op = k ? "add_id" : "abs";
    char base[256];
    snprintf(base, 256, "kernel_%s", op);
    return get_pipeline(base);
}

int pipeline_glu(const char * t) {
    const char * op_str = "geglu";
    char base[256];
    snprintf(base, 256, "kernel_%s_%s", op_str, t);
    return get_pipeline(base);
}

int decoy_log() {
    log_msg("kernel_add failed");
    log_msg("%s: kernel_add not found\n", "x");
    return 0;
}

int decoy_bare(const char * s) {
    char b[64];
    snprintf(b, 64, "%s", s);
    return get_pipeline(b);
}

int decoy_short(const char * s) {
    char b[64];
    snprintf(b, 64, "ker%s", s);
    return get_pipeline(b);
}

int decoy_digits(int k) {
    char b[64];
    snprintf(b, 64, "kernel_norm_%d", k);
    return get_pipeline(b);
}

int decoy_family(const char * s) {
    char b[64];
    snprintf(b, 64, "widget_%s", s);
    return get_pipeline(b);
}
EOF
cat > "$LL/metal/device.m" <<'EOF'
#import <Metal/Metal.h>

id objc_pipeline_scale(id<MTLLibrary> lib) {
    return [lib newFunctionWithName:@"kernel_scale_f32"];
}
EOF
cat > "$LL/app/other.cpp" <<'EOF'
int get_pipeline(const char * name); // metal

int decoy_far() {
    return get_pipeline("kernel_add");
}
EOF

cat > "$MX/metal/kernels/defines.h" <<'EOF'
#pragma once
#define instantiate_kernel(name, func, ...) \
  template [[host_name(                     \
      name)]] [[kernel]] decltype(func<__VA_ARGS__>) func<__VA_ARGS__>;
#define instantiate_other(name, func, ...) \
  template decltype(func<__VA_ARGS__>) func<__VA_ARGS__>;
EOF
cat > "$MX/metal/kernels/softmax.h" <<'EOF'
template <typename T>
[[kernel]] void softmax_single_row(
    const device T* in [[buffer(0)]],
    device T* out [[buffer(1)]],
    uint gid [[thread_position_in_grid]]) {
  out[gid] = in[gid];
}

template <typename T>
[[kernel]] void softmax_looped(
    const device T* in [[buffer(0)]],
    device T* out [[buffer(1)]],
    uint gid [[thread_position_in_grid]]) {
  out[gid] = in[gid] + in[gid];
}

template <typename T>
void softmax_decoy_fn(const device T* in, device T* out, uint gid) {
  out[gid] = in[gid];
}
EOF
cat > "$MX/metal/kernels/softmax.metal" <<'EOF'
#include <metal_stdlib>
using namespace metal;

#include "defines.h"
#include "softmax.h"

#define instantiate_softmax(name, itype)                                \
  instantiate_kernel("block_softmax_" #name, softmax_single_row, itype) \
  instantiate_kernel("looped_softmax_" #name, softmax_looped, itype)    \
  instantiate_other("decoy_softmax_" #name, softmax_decoy_fn, itype)

instantiate_softmax(float32, float)
instantiate_softmax(float16, half)
EOF
cat > "$MX/metal/softmax.cpp" <<'EOF'
#include <string> // metal backend

std::string get_template_definition(std::string name, std::string func, std::string t);
int         get_kernel(const std::string& name);

int eval_softmax(bool big) {
  auto src = get_template_definition("x", "softmax_looped", "float");
  return get_kernel(big ? "looped_softmax_float32" : "block_softmax_float32") + int(src.size());
}

int eval_decoy() {
  return get_kernel("decoy_softmax_float32");
}
EOF

# ── llama shape ──────────────────────────────────────────────────────────────────────────────────────────────
C1="$( run "$LL" --callers=kernel_norm_impl )"
if has "$C1" '<pd in="pipeline_norm" p="metal/device.cpp:8" pattern="kernel_norm_%s"/>' && has "$C1" 'pattern_dispatch="1"'; then
    ok "(A1) --callers=kernel_norm_impl: <pd in=pipeline_norm pattern=kernel_norm_%s>, pattern_dispatch=1"
else
    bad "(A1) --callers=kernel_norm_impl has no hedged row for the snprintf template: $( printf '%s' "$C1" | head -c 400 )"
fi
if has "$C1" ' count="0"'; then ok "(A1) the proven count= stays 0"; else bad "(A1) count= moved: $( printf '%s' "$C1" | head -c 300 )"; fi

C2="$( run "$LL" --callers=kernel_add )"
if has "$C2" '<pd in="pipeline_add" p="metal/device.cpp:13" pattern="kernel_add"/>' && has "$C2" 'pattern_dispatch="1"'; then
    ok "(A2) --callers=kernel_add: the exact literal names it, once"
else
    bad "(A2) --callers=kernel_add: $( printf '%s' "$C2" | head -c 400 )"
fi
C3="$( run "$LL" --callers=kernel_scale_f32 )"
if has "$C3" '<pd in="objc_pipeline_scale" p="metal/device.m:4" pattern="kernel_scale_f32"/>'; then
    ok "(A3) Objective-C newFunctionWithName:@\"kernel_scale_f32\" names the kernel"
else
    bad "(A3) --callers=kernel_scale_f32: $( printf '%s' "$C3" | head -c 400 )"
fi
I1="$( run "$LL" --impact=kernel_norm_impl )"
if has "$I1" 'reaches_hedged_via="name-key"' && has "$I1" ' reaches="0"'; then
    ok "(A4) --impact=kernel_norm_impl: reaches_hedged_via=name-key, reaches=0"
else
    bad "(A4) --impact=kernel_norm_impl: $( printf '%s' "$I1" | head -c 500 )"
fi
P1="$( run "$LL" --path=pipeline_norm,kernel_norm_impl )"
if has "$P1" 'via="name-key" cands="1"'; then ok "(A5) --path crosses via=name-key cands=1"; else bad "(A5) --path=pipeline_norm,kernel_norm_impl: $( printf '%s' "$P1" | head -c 500 )"; fi

# (W1) the longest-literal rule: "kernel_%s" fits every kernel_ name; it is a row only where no longer string fits.
W1="$( run "$LL" --callers=kernel_abs )"
if has "$W1" '<pd in="pipeline_unary" p="metal/device.cpp:[0-9]*" pattern="kernel_%s"/>' && has "$W1" 'pattern_dispatch="1"'; then
    ok "(W1) --callers=kernel_abs: the wide template kernel_%s names it (nothing longer fits)"
else
    bad "(W1) --callers=kernel_abs: $( printf '%s' "$W1" | head -c 400 )"
fi
# (W2) the hole-fill rule: a template is listed where a literal of its own function fills a hole; that hides a longer one that only fits.
W2="$( run "$LL" --callers=kernel_add_id )"
if has "$W2" '<pd in="pipeline_unary" [^>]*pattern="kernel_%s"/>' && ! has "$W2" 'in="pipeline_glu"'; then
    ok "(W2) --callers=kernel_add_id: kernel_%s with op = \"add_id\" names it; the longer kernel_%s_%s (no literal fills it) does not"
else
    bad "(W2) --callers=kernel_add_id: $( printf '%s' "$W2" | head -c 500 )"
fi
W3="$( run "$LL" --callers=kernel_geglu_f32 )"
if has "$W3" '<pd in="pipeline_glu" [^>]*pattern="kernel_%s_%s"/>' && has "$W3" 'pattern_dispatch="1"'; then
    ok "(W2) --callers=kernel_geglu_f32: kernel_%s_%s with op_str = \"geglu\" names it, alone"
else
    bad "(W2) --callers=kernel_geglu_f32: $( printf '%s' "$W3" | head -c 500 )"
fi
if has "$C1$C2$C3" 'in="pipeline_unary"'; then
    bad "(W1) the wide template kernel_%s is a row of a kernel a longer string names: $( printf '%s' "$C1$C2$C3" | grep -o '<pd in="pipeline_unary"[^>]*>' | head -3 )"
else
    ok "(W1) kernel_%s is no row of kernel_norm_impl / kernel_add / kernel_scale_f32 (a longer string names each)"
fi

# ── decoys ───────────────────────────────────────────────────────────────────────────────────────────────────
if ! answered "$C1" callers || ! answered "$C2" callers || ! answered "$C3" callers; then bad "(D1/D5) a --callers run gave no answer, so the decoy check cannot run"
elif has "$C1$C2$C3" 'decoy_'; then bad "(D1/D5) a decoy function is a row: $( printf '%s' "$C1$C2$C3" | grep -o '<pd in="decoy_[^>]*>' | head -3 )"; else ok "(D1) log strings and (D5) the far directory bind nothing"; fi
for f in decoy_log decoy_bare decoy_short decoy_family decoy_far decoy_digits; do
    E="$( run "$LL" --callees="$f" )"
    if ! answered "$E" callees; then bad "(D1-D5) --callees=$f gave no answer: $( printf '%s' "$E" | head -c 200 )"
    elif has "$E" 'pattern_dispatch=\|<pd '; then bad "(D1-D5) --callees=$f carries a dispatch row: $( printf '%s' "$E" | head -c 300 )"; else ok "(D1-D5) --callees=$f: no dispatch row"; fi
done
E1="$( run "$LL" --callees=pipeline_norm )"
if has "$E1" '<pd l="8" pattern="kernel_norm_%s" cands="1" shown="1"><t n="kernel_norm_impl"'; then
    ok "(A1) --callees=pipeline_norm lists the kernel the template can name (cands=1)"
else
    bad "(A1) --callees=pipeline_norm: $( printf '%s' "$E1" | head -c 500 )"
fi

# ── mlx shape ────────────────────────────────────────────────────────────────────────────────────────────────
M1="$( run "$MX" --callers=softmax_looped )"
if has "$M1" '<pd in="eval_softmax" p="metal/softmax.cpp:7" pattern="softmax_looped"/>' && has "$M1" '<pd in="eval_softmax" p="metal/softmax.cpp:8" pattern="looped_softmax_float32"/>'; then
    ok "(B1) --callers=softmax_looped: the exact name and the instantiate_kernel template both name it"
else
    bad "(B1) --callers=softmax_looped: $( printf '%s' "$M1" | head -c 500 )"
fi
if has "$M1" 'pattern="block_softmax_float32"'; then bad "(B2) the sibling's literal is a row of softmax_looped"; else ok "(B2) block_softmax_float32 is no row of softmax_looped"; fi
M2="$( run "$MX" --callers=softmax_single_row )"
if has "$M2" '<pd in="eval_softmax" p="metal/softmax.cpp:8" pattern="block_softmax_float32"/>' && has "$M2" 'pattern_dispatch="1"'; then
    ok "(B2) --callers=softmax_single_row: block_softmax_float32 names it, once"
else
    bad "(B2) --callers=softmax_single_row: $( printf '%s' "$M2" | head -c 500 )"
fi
M3="$( run "$MX" --callers=softmax_decoy_fn )"
if ! answered "$M3" callers; then bad "(D6) --callers=softmax_decoy_fn gave no answer: $( printf '%s' "$M3" | head -c 200 )"
elif has "$M3" 'pattern_dispatch=\|<pd '; then bad "(D6) a macro with no host_name exported a name: $( printf '%s' "$M3" | head -c 300 )"; else ok "(D6) a same-shaped macro with no host_name exports nothing"; fi

# ── rank / map ───────────────────────────────────────────────────────────────────────────────────────────────
cp -R "$LL" "$TMP/ll2"
sed -i.bak 's/"kernel_norm_%s"/"kernal_norm_%s"/; s/"kernel_add")/"kernal_add")/' "$TMP/ll2/metal/device.cpp" && rm -f "$TMP/ll2/metal/device.cpp.bak"
( cd "$LL" && "$BIN" . --no-cache 2>/dev/null ) > "$TMP/map1"
( cd "$TMP/ll2" && "$BIN" . --no-cache 2>/dev/null ) > "$TMP/map2"
if [ -s "$TMP/map1" ] && cmp -s "$TMP/map1" "$TMP/map2"; then
    ok "(R1) the flagless map is byte-identical with and without a fitting host template"
else
    bad "(R1) the flagless map moved with the host template (a hedged site fed the graph or the rank)"
fi
N2="$( run "$TMP/ll2" --callers=kernel_norm_impl )"
if ! answered "$N2" callers; then bad "(R1) --callers=kernel_norm_impl on the edited tree gave no answer: $( printf '%s' "$N2" | head -c 200 )"
elif has "$N2" 'kernal_'; then bad "(R1) a template that fits no exported name still binds"; else ok "(R1) a template that fits no exported name binds nothing"; fi

# ── legend + well-formedness ─────────────────────────────────────────────────────────────────────────────────
L1="$( "$BIN" "$LL" --callers=kernel_norm_impl --no-cache --legend=full 2>/dev/null )"   # the full legend: the kernel clause rides behind pattern_dispatch
if has "$L1" 'host_name'; then ok "(L1) the answer with a kernel <pd> row defines the kernel form in its legend"; else bad "(L1) the --callers legend does not define the kernel-name form"; fi
if command -v xmllint >/dev/null 2>&1; then
    for doc in "$C1" "$C2" "$C3" "$I1" "$P1" "$E1" "$M1" "$M2"; do
        if ! printf '%s' "$doc" | xmllint --noout - 2>/dev/null; then bad "(L1) an answer is not well-formed XML: $( printf '%s' "$doc" | head -c 200 )"; fi
    done
    ok "(L1) xmllint ran over every answer"
else
    echo "  skip  xmllint not installed"
fi

if [ "$FAILS" -ne 0 ]; then
    echo "gpustringbindcheck: FAILED ($FAILS)"
    exit 1
fi
echo "gpustringbindcheck: PASS"
