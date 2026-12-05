#!/usr/bin/env bash
# backendsiblingcheck.sh — the gate for the BACKEND-SIBLING hint (GPU first class, audit MEDIUM-7, lane G4).
#
#   test/backendsiblingcheck.sh [BIN]
#   RIPWIRE_BIN=asan/ripwire test/backendsiblingcheck.sh
#
# THE FAILURE THIS PINS: ML repos implement one op in several backends (mlx: 39 of 103 CUDA kernel names equal a
# Metal kernel name; llama.cpp: ggml-cuda/softmax.cu beside ggml-metal/kernels/softmax.metal). An agent that edits
# the CUDA softmax kernel was told nothing about the Metal and CPU softmax that play the same role: --clones finds
# shared helpers, not kernels, and --edit-check/--situ said nothing. src/backendsibling.h now names them as a HINT
# (never a proven relation) on --edit-check (<sibling> rows + siblings= on the root) and --situ (a text block),
# each with via= saying how it was matched: name (the normalized op name) or stem (the file stem across backend
# directories).
#
# The fixture test/gpusibfix/ carries:
#   backend/cuda/softmax.cu           __global__ softmax_f32 + its host launcher softmax_cuda (not a kernel)
#   backend/metal/kernels/softmax.metal  kernel void kernel_softmax_f16       -> same op key "softmax"
#   backend/cpu/softmax.cpp           softmax_cpu (a CPU-backend implementation) -> same op key
#   backend/cuda/rope.cu + backend/metal/kernels/rope.metal   names differ (neox/norm), stems agree -> via=stem
#   backend/cuda/gelu.cu              a kernel with no sibling anywhere -> no row, no attribute
#   DECOYS: tools/softmax_tool.cpp `softmax` (same key, outside every backend, not a kernel) and
#           backend/cuda/launch.cu `softmax` (same key, IN the CUDA backend, but a host function) — neither may appear.
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/gpusibfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "backendsiblingcheck: BIN=$BIN  FIX=$FIX"

ec(){ "$BIN" "$FIX" --no-cache --edit-check="$1" ${2:+"$2"} 2>/dev/null; }

# ── 1) a CUDA kernel names its Metal and CPU siblings by op name; the decoys never appear ─────────────────
ec softmax_f32 >"$TMP/cuda"
grep -q '<sibling backend="metal" sym="kernel_softmax_f16" p="backend/metal/kernels/softmax.metal:[0-9]*" via="name"/>' "$TMP/cuda" \
    && ok "cuda softmax_f32 -> metal kernel_softmax_f16 via=name" \
    || { no "cuda softmax_f32 lacks the metal sibling row"; head -c 600 "$TMP/cuda" | tail -c 400; echo; }
grep -q '<sibling backend="cpu" sym="softmax_cpu" p="backend/cpu/softmax.cpp:[0-9]*" via="name"/>' "$TMP/cuda" \
    && ok "cuda softmax_f32 -> cpu softmax_cpu via=name" \
    || no "cuda softmax_f32 lacks the cpu sibling row"
grep -q '<edit-check [^>]* siblings="2"' "$TMP/cuda" \
    && ok "root counts siblings=\"2\"" \
    || no "root does not carry siblings=\"2\": $( grep -o 'siblings="[0-9]*"' "$TMP/cuda" | head -1 )"
grep -q 'softmax_tool\|launch\.cu' "$TMP/cuda" \
    && no "a DECOY (tools/softmax_tool.cpp or the host fn in backend/cuda/launch.cu) was named a sibling" \
    || ok "neither decoy is named"
grep -q '<sibling [^>]*sym="softmax_cuda"' "$TMP/cuda" \
    && no "the host launcher softmax_cuda (not a kernel) was named a sibling" \
    || ok "the same-file host launcher is not a sibling"

# ── 2) the relation is symmetric: the Metal kernel names the CUDA kernel and the CPU function ─────────────
ec kernel_softmax_f16 >"$TMP/metal"
grep -q '<sibling backend="cuda" sym="softmax_f32" p="backend/cuda/softmax.cu:[0-9]*" via="name"/>' "$TMP/metal" \
    && ok "metal kernel_softmax_f16 -> cuda softmax_f32 via=name" \
    || no "metal kernel_softmax_f16 lacks the cuda sibling row"
grep -q '<sibling backend="cpu" sym="softmax_cpu"' "$TMP/metal" \
    && ok "metal kernel_softmax_f16 -> cpu softmax_cpu" \
    || no "metal kernel_softmax_f16 lacks the cpu sibling row"

# ── 3) the CPU implementation names the GPU kernels (a CPU fn is a sibling only of a GPU KERNEL) ──────────
ec softmax_cpu >"$TMP/cpu"
grep -q '<sibling backend="cuda" sym="softmax_f32"' "$TMP/cpu" && grep -q '<sibling backend="metal" sym="kernel_softmax_f16"' "$TMP/cpu" \
    && ok "cpu softmax_cpu -> both GPU kernels" \
    || no "cpu softmax_cpu does not name both GPU kernels"

# ── 4) via=stem: names differ, file stems agree across backends -> a FILE-level row (no sym=) ────────────
ec rope_neox_f32 >"$TMP/rope"
grep -q '<sibling backend="metal" p="backend/metal/kernels/rope.metal" via="stem"/>' "$TMP/rope" \
    && ok "cuda rope_neox_f32 -> metal rope.metal via=stem" \
    || { no "cuda rope_neox_f32 lacks the stem row"; grep -o '<sibling[^>]*>' "$TMP/rope"; }

# ── 5) no sibling -> no row and no attribute; the decoys themselves get nothing ─────────────────────────
for spec in gelu_f32 tools/softmax_tool.cpp:softmax backend/cuda/launch.cu:softmax softmax_cuda; do
    ec "$spec" >"$TMP/none"
    if grep -q '<sibling\|siblings=' "$TMP/none"; then
        no "--edit-check=$spec carries a sibling row/attribute it has no evidence for"
    elif grep -q '<edit-check ' "$TMP/none"; then
        ok "--edit-check=$spec: no sibling row, no siblings= attribute"
    else
        no "--edit-check=$spec produced no edit-check document: $( head -c 200 "$TMP/none" )"
    fi
done

# ── 6) honesty: every new attribute is defined in the legend that ships beside it (full and compact) ──────
for a in siblings via backend; do
    awk 'BEGIN{RS="-->"} NR==1' "$TMP/cuda" | grep -q "$a=" \
        && ok "full legend defines $a=" \
        || no "full legend does not define $a="
done
ec softmax_f32 --legend=compact >"$TMP/compact"
grep -q '<sibling backend="metal"' "$TMP/compact" \
    && ok "compact answer keeps the rows" || no "compact answer lost the sibling rows"
for a in siblings via backend; do
    awk 'BEGIN{RS="-->"} NR==1' "$TMP/compact" | grep -q "$a=" \
        && ok "compact legend defines $a=" \
        || no "compact legend does not define $a="
done
if xmllint --noout - <"$TMP/cuda" 2>/dev/null; then ok "edit-check with sibling rows is well-formed XML"; else no "edit-check with sibling rows is NOT well-formed"; fi

# ── 7) --situ names the siblings of the changed kernel (text report) ──────────────────────────────────────
"$BIN" "$FIX" --no-cache --situ=backend/cuda/softmax.cu >"$TMP/situ" 2>/dev/null
grep -q 'backend siblings' "$TMP/situ" && grep -q 'metal  kernel_softmax_f16  backend/metal/kernels/softmax.metal:[0-9]*  via=name' "$TMP/situ" \
    && ok "--situ lists the metal sibling of the changed cuda kernel" \
    || { no "--situ lacks the backend-sibling block"; grep -n 'sibling' "$TMP/situ" | head -5; }
"$BIN" "$FIX" --no-cache --situ=tools/softmax_tool.cpp >"$TMP/situ2" 2>/dev/null; rcs2=$?
if [ "$rcs2" -ne 0 ] || [ ! -s "$TMP/situ2" ]; then
    no "--situ on the decoy file gave no report (rc=$rcs2), so the absence check cannot run"
elif grep -q 'backend siblings' "$TMP/situ2"; then
    no "--situ on the decoy file prints a backend-sibling block"
else
    ok "--situ on the decoy file prints no backend-sibling block"
fi

# ── 8) determinism ────────────────────────────────────────────────────────────────────────────────────────
ec softmax_f32 >"$TMP/cuda2"
sed 's/ at="[^"]*"//' "$TMP/cuda" >"$TMP/a"; sed 's/ at="[^"]*"//' "$TMP/cuda2" >"$TMP/b"
if cmp -s "$TMP/a" "$TMP/b"; then ok "two runs byte-identical"; else no "two runs differ"; fi

[ "$fail" -eq 0 ] && echo "backendsiblingcheck: ALL PASS" || echo "backendsiblingcheck: SOME FAILED"
exit "$fail"
