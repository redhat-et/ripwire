#!/usr/bin/env bash
# torchopbridgecheck.sh — TORCH-OP-BRIDGE: a Python call through a PyTorch custom op is a real call graph edge.
#
#   RIPWIRE_BIN=./build/ripwire bash test/torchopbridgecheck.sh
#
# vllm, SGLang, FlashInfer, xformers and torchao expose their CUDA kernels to Python this way:
#   C++     TORCH_LIBRARY_EXPAND( TORCH_EXTENSION_NAME, ops ) { ops.impl( "my_norm", torch::kCUDA, TORCH_BOX( &my_norm ) ); }
#   Python  def my_norm( out, x ): torch.ops._C.my_norm( out, x )
# The registration (model.h BindKind::TorchOp, alias "ns::op") and the Python chain (model.h kTorchOpPathMark) meet in
# resolveworker.h, which pins the call to the registered C++ def with the FFI provenance (prov="binding", amb=).
#
# Fixture test/torchopbridgefix/:
#   csrc/bind.cpp      the TORCH_LIBRARY_EXPAND block: a schema-only def + an impl through TORCH_BOX (my_norm), and a def
#                      with its target (my_scale)
#   csrc/k.cu          my_norm -> my_norm_kernel, my_scale -> my_scale_kernel
#   mypkg/_ops.py      my_norm  -> torch.ops._C.my_norm( … );  my_scale -> torch.ops._C.my_scale.default( … )
#   mypkg/layer.py     NormLayer.forward -> _ops.my_norm, _ops.my_scale (the Python callers the bridge must reach)
#   CONTROLS that bind nothing:
#     mypkg/controls.py   torch.ops.aten.add( … ) (no in-tree registration) and torch.ops.other_ns.my_norm( … ) (another ns)
#     other/registry.cpp  x.impl( "foo", &foo ) in a file with NO TORCH_LIBRARY signal; mypkg/foo_user.py calls torch.ops._C.foo()
#
# ARMS
#   P1  --impact=my_norm_kernel reaches mypkg/_ops.py my_norm (d=2) and NormLayer.forward (d=3)
#   P2  --callers=my_norm lists mypkg/_ops.py my_norm as a caller of the C++ def (of_def of csrc/k.cu)
#   P3  the default map's callee row from the Python my_norm to the C++ my_norm carries prov="binding"
#   P4  the overload form `torch.ops._C.my_scale.default( … )` binds too (--callers=my_scale_kernel reaches nothing new,
#       --impact=my_scale_kernel reaches mypkg/_ops.py my_scale)
#   C1  torch.ops.aten.add: add_control calls nothing in the tree
#   C2  torch.ops.other_ns.my_norm: other_ns_control is no caller of the C++ my_norm
#   C3  x.impl( "foo", &foo ) outside a TORCH_LIBRARY file: call_foo is no caller of foo
#   C4  test/torchopbridgefix_split/: an unqualified `&gather` registered inside `namespace vllm`, while csrc/third.cpp also
#       defines `cutlass::gather`; the survivors span two scopes, so the op declines: pkg/use.py run is no proven caller of
#       cutlass::gather (PRECR-B F3). Premise: run is a def in the index and calls torch.ops._C.gather.
#   C5  test/torchopbridgefix_roots/alpha + beta as TWO roots, each registering `demo::step` to its own kernel: call_alpha binds
#       only alpha's step_alpha and call_beta only beta's step_beta (one callee each; the merged alias table gave both, CR #1023)
#   P5  test/torchopbridgefix_roots/front + kern as two roots: a Python frontend root that registers nothing still binds the
#       kern root's registration (call_front -> step2_kernel)
#   SH1 test/torchopbridgefix_shadow/: `torch` bound by the caller (a parameter, a local, an enclosing def's parameter) pins
#       nothing: shadow_param / shadow_local / shadow_closure have no step_kernel callee (CR #1023)          [FAILs on 44f8a75dc]
#   SH2 the module still pins: call_module (module-scope import), local_import (`import torch` in the def) and guarded_step (a
#       module-scope `try: import torch / except: torch = None`) reach step_kernel and not the ladder's Optimizer.step
#   SH3 a shadowed call the ladder finds nothing for keeps the hedged FFI edge: shadow_kept -> scale_kernel, amb + prov="binding"
#   W   cold (--no-cache) and warm (snapshot served: graph=loaded) print the same bytes for every verb above
#   Z   the gate counts the bridged edges it saw (P1-P4) and FAILS on zero
#
# Exits non-zero on any failure. Prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
unset RIPWIRE_NO_CALLER_RANGE   # P2 pins a --callers row that carries the e= range: an exported kill switch must not drop it
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" torchopbridgecheck   # a binary that cannot run fails every arm: stop before them
export XDG_CACHE_HOME="$TMP/xdg" TMPDIR="$TMP/tmpdir"; mkdir -p "$XDG_CACHE_HOME" "$TMPDIR"
CORPUS="$TMP/torchopbridgefix"; cp -R "$ROOT/test/torchopbridgefix" "$CORPUS"
echo "torchopbridgecheck: BIN=$BIN  CORPUS=$CORPUS"

q(){ "$BIN" "$CORPUS" --no-cache "$@" 2>/dev/null; }

# ── P1 --impact crosses from the CUDA kernel into Python ─────────────────────────────────────────────────────────
IMP="$( q --impact=my_norm_kernel )"
if printf '%s' "$IMP" | grep -q 'n="my_norm" p="mypkg/_ops.py:4" d="2"'; then ok "P1 --impact=my_norm_kernel reaches mypkg/_ops.py my_norm (d=2)"; seen=$(( seen + 1 ))
else no "P1 --impact=my_norm_kernel misses mypkg/_ops.py my_norm"; printf '    %s\n' "$IMP" | tail -c 700; fi
if printf '%s' "$IMP" | grep -q 'n="NormLayer.forward" p="mypkg/layer.py:7" d="3"'; then ok "P1 --impact=my_norm_kernel reaches its Python caller NormLayer.forward (d=3)"; seen=$(( seen + 1 ))
else no "P1 --impact=my_norm_kernel misses NormLayer.forward"; fi

# ── P2 --callers on the C++ def lists the Python wrapper ─────────────────────────────────────────────────────────
CAL="$( q --callers=my_norm )"
CPPIX="$( printf '%s' "$CAL" | grep -o '<def ix="[0-9]*" t="fn" p="csrc/k.cu:12"' | grep -o 'ix="[0-9]*"' | grep -o '[0-9]*' )"
if [ -n "$CPPIX" ] && printf '%s' "$CAL" | grep -q "n=\"my_norm\" p=\"mypkg/_ops.py:4\" e=\"5\" of_def=\"$CPPIX\""; then   # CALLER-RANGE: e= its last line (_ops.py 4-5)
    ok "P2 --callers=my_norm lists mypkg/_ops.py:4 my_norm as a caller of the C++ def (of_def=$CPPIX, csrc/k.cu:12)"; seen=$(( seen + 1 ))
else no "P2 --callers=my_norm: mypkg/_ops.py my_norm is no caller of csrc/k.cu:12"; printf '    %s\n' "$CAL" | tail -c 700; fi

# ── P3 provenance: the edge is an FFI binding edge ───────────────────────────────────────────────────────────────
MAP="$( q | grep -o '<f p="mypkg/_ops.py">.*' )"
if printf '%s' "$MAP" | grep -q '<s t="fn" n="my_norm" amb="1"[^>]*><c n="my_norm" prov="binding"/>'; then
    ok "P3 the default map's callee row Python my_norm -> my_norm carries prov=\"binding\" and the caller amb=\"1\""; seen=$(( seen + 1 ))
else no "P3 no prov=\"binding\" on the Python my_norm -> C++ my_norm edge"; printf '    %s\n' "$MAP" | cut -c1-400; fi

# ── P4 the overload form `.default` ──────────────────────────────────────────────────────────────────────────────
IMP2="$( q --impact=my_scale_kernel )"
if printf '%s' "$IMP2" | grep -q 'n="my_scale" p="mypkg/_ops.py:8"'; then ok "P4 torch.ops._C.my_scale.default( … ) binds: --impact=my_scale_kernel reaches mypkg/_ops.py my_scale"; seen=$(( seen + 1 ))
else no "P4 --impact=my_scale_kernel misses mypkg/_ops.py my_scale (the .default overload form)"; printf '    %s\n' "$IMP2" | tail -c 500; fi

# ── controls: nothing binds ──────────────────────────────────────────────────────────────────────────────────────
callees_of(){ q --callees="$1" | grep -c '<s t=[^>]* p="csrc/'; }
control(){   # control LABEL CALLER WHAT
    local n; n="$( callees_of "$2" )"
    if [ "$n" = "0" ]; then ok "$1 $3: $2 has no C/C++ callee"; else no "$1 $3: $2 gained $n C/C++ callee(s)"; fi
}
control C1 add_control "torch.ops.aten.add (no in-tree registration)"
control C2 other_ns_control "torch.ops.other_ns.my_norm (another namespace)"
control C3 call_foo "x.impl(\"foo\", &foo) in a file with no TORCH_LIBRARY"
# the controls' premise: the three calls ARE in the index (an empty --callees could mean the caller is missing)
present=0
for f in add_control other_ns_control call_foo; do
    if q --callees="$f" | grep -q "of=\"$f\" defs=\"1\""; then present=$(( present + 1 )); else no "C premise: $f is not a def in the index"; fi
done
if [ "$present" = "3" ]; then ok "C premise: the three control callers are defs in the index (3/3)"; fi

# C4: a registration whose namesakes span two namespaces binds neither
SPLIT="$TMP/torchopbridgefix_split"; cp -R "$ROOT/test/torchopbridgefix_split" "$SPLIT"
SC="$( "$BIN" "$SPLIT" --no-cache --callers=csrc/third.cpp:gather 2>/dev/null | perl -pe 's/<!--.*?-->//g' )"
SROW="$( printf '%s' "$SC" | grep -o '<s [^>]*n="run"[^>]*>' | head -1 )"
if ! "$BIN" "$SPLIT" --no-cache --callees=run 2>/dev/null | grep -q 'of="run" defs="1"' || ! printf '%s' "$SC" | grep -q 'of="csrc/third.cpp:gather" defs="1"'; then
    no "C4 premise: run or csrc/third.cpp:gather is not a def in the index (callers: $( printf '%s' "$SC" | cut -c1-200 ))"
elif [ -n "$SROW" ] && ! printf '%s' "$SROW" | grep -q 'via="name"\|prov="split"\|~s\|~n'; then
    no "C4 an unqualified registration spanning vllm:: and cutlass:: pinned run as a proven caller of cutlass::gather: $SROW"
else ok "C4 an unqualified registration spanning two namespaces binds neither: run is no proven caller of cutlass::gather (row: ${SROW:-none})"; fi

# ── C5 / P5 multi-root: a caller binds its own root's registration; a root with none keeps the others' ──────────────────
ROOTS="$TMP/torchopbridgefix_roots"; cp -R "$ROOT/test/torchopbridgefix_roots" "$ROOTS"
mrcallees(){ "$BIN" "$ROOTS/$1" "$ROOTS/$2" --no-cache --callees="$3" 2>/dev/null | perl -pe 's/<!--.*?-->//g; s/<root [^>]*>//g'; }
for pair in "alpha step_alpha step_beta" "beta step_beta step_alpha"; do
    set -- $pair
    MR="$( mrcallees alpha beta "call_$1" )"
    cnt="$( printf '%s' "$MR" | grep -o ' count="[0-9]*"' | head -1 | tr -dc 0-9 )"
    if ! printf '%s' "$MR" | grep -q "of=\"call_$1\" defs=\"1\""; then no "C5 premise: call_$1 is not a def in the two-root index"
    elif [ "${cnt:-0}" = "1" ] && printf '%s' "$MR" | grep -q "<s t=\"fn\" n=\"$2\"" && ! printf '%s' "$MR" | grep -q "n=\"$3\""; then
        ok "C5 call_$1 binds only its own root's $2 (count=1)"; seen=$(( seen + 1 ))
    else no "C5 call_$1 must bind only $2 (count=${cnt:-none}): $( printf '%s' "$MR" | grep -o '<s [^>]*>' | tr '\n' ' ' )"; fi
done
FR="$( mrcallees front kern call_front )"
if ! printf '%s' "$FR" | grep -q 'of="call_front" defs="1"'; then no "P5 premise: call_front is not a def in the two-root index"
elif printf '%s' "$FR" | grep -q '<s t="fn" n="step2_kernel" p="kern/csrc/bind.cpp:3"'; then
    ok "P5 a frontend root with no registration binds the kern root's op: call_front -> step2_kernel"; seen=$(( seen + 1 ))
else no "P5 call_front lost its cross-root op: $( printf '%s' "$FR" | grep -o '<s [^>]*>' | tr '\n' ' ' )"; fi

# ── SH a `torch` the caller binds is not the module (CR #1023) ───────────────────────────────────────────────────────
# test/torchopbridgefix_shadow/: TORCH_LIBRARY( demo ) registers step -> step_kernel and scale -> scale_kernel; py/sched.py has a
# method Optimizer.step, the name ladder's candidate for a `.step()` member call. Before the fix every `torch.ops.demo.step()` was
# pinned to step_kernel by the spelling `torch` alone, a parameter or local of that name included.
SHAD="$TMP/torchopbridgefix_shadow"; cp -R "$ROOT/test/torchopbridgefix_shadow" "$SHAD"
shcallees(){ "$BIN" "$SHAD" --no-cache --callees="$1" 2>/dev/null | perl -pe 's/<!--.*?-->//g' | grep -o '<callees [^>]*>\|<s t="[a-z]*" n="[^"]*" p="[^"]*"[^>]*>'; }
for f in shadow_param shadow_local shadow_closure; do
    SH="$( shcallees "$f" )"
    if ! printf '%s' "$SH" | grep -q "of=\"$f\" defs=\"1\"" || ! printf '%s' "$SH" | grep -q '<s '; then
        no "SH1 premise: $f is not a def in the index, or its call drew no row at all: $( printf '%s' "$SH" | tr '\n' ' ' )"
    elif printf '%s' "$SH" | grep -q 'n="step_kernel"'; then no "SH1 $f's own \`torch\` still pins the op to step_kernel: $( printf '%s' "$SH" | tr '\n' ' ' )"
    else ok "SH1 $f: a parameter, local or closure named torch takes the ladder, never the pin: $( printf '%s' "$SH" | grep '<s ' | tr '\n' ' ' )"; seen=$(( seen + 1 )); fi
done
for f in call_module local_import guarded_step; do
    SH="$( shcallees "$f" )"
    if printf '%s' "$SH" | grep -q '<s t="fn" n="step_kernel" p="csrc/bind.cpp:3"' && ! printf '%s' "$SH" | grep -q 'n="Optimizer.step"'; then
        ok "SH2 $f: the module \`torch\` (module scope, a def-local import, a try/except fallback) still pins step_kernel"; seen=$(( seen + 1 ))
    else no "SH2 $f lost its pin to step_kernel: $( printf '%s' "$SH" | tr '\n' ' ' )"; fi
done
SHMAP="$( "$BIN" "$SHAD" --no-cache 2>/dev/null | grep -o '<s t="fn" n="shadow_kept"[^>]*><c [^>]*>' )"
if printf '%s' "$SHMAP" | grep -q 'amb="1".*<c n="scale_kernel" prov="binding"/>'; then
    ok "SH3 shadow_kept: with no Python def to find, a shadowed call keeps the hedged FFI edge (amb, prov=\"binding\"): $SHMAP"; seen=$(( seen + 1 ))
else no "SH3 shadow_kept lost its hedged edge to scale_kernel: [${SHMAP:-none}]"; fi

# ── W cold == warm (snapshot served) ─────────────────────────────────────────────────────────────────────────────
C="$TMP/cache"; mkdir -p "$C"
warm(){ RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$CORPUS" --cache="$C/ripwire.bin" "$@" 2>"$TMP/w.err"; }
warm >/dev/null; sleep 2; warm >/dev/null; warm >/dev/null
verbs=( "--impact=my_norm_kernel" "--callers=my_norm" "--impact=my_scale_kernel" "--callees=my_norm" "--callees=other_ns_control" "" )
for v in "${verbs[@]}"; do
    # shellcheck disable=SC2086
    q $v >"$TMP/cold" ; warm $v >"$TMP/warm"
    if ! grep -q 'graph=loaded' "$TMP/w.err"; then no "W [${v:-map}] the warm run was not served from the snapshot: $( grep snapshot-stats "$TMP/w.err" )"; continue; fi
    if [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/warm"; then ok "W [${v:-map}] cold == warm (graph=loaded), $( wc -c <"$TMP/cold" | tr -d ' ' ) B"
    else no "W [${v:-map}] cold and warm differ: $( cmp "$TMP/cold" "$TMP/warm" 2>&1 | head -1 )"; fi
done

# ── Z the gate saw what it asserts ───────────────────────────────────────────────────────────────────────────────
if [ "$seen" -ge 15 ]; then ok "Z saw $seen bridged rows (P1 x2, P2, P3, P4, C5 x2, P5, SH1 x3, SH2 x3, SH3)"; else no "Z saw $seen bridged rows, want 15"; fi

echo
[ "$fail" = "0" ] && { echo "torchopbridgecheck: ALL PASS"; exit 0; } || { echo "torchopbridgecheck: FAILURES"; exit 1; }
