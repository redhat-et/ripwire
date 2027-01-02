#!/usr/bin/env bash
# forbindhopcheck.sh — BIND-HOP (src/forbindhop.h): a compact-route --for answer whose question names a function joined by a
# cross-language binding (prov="binding": torch.ops, pybind11, ctypes) carries the other side of that binding as <bind> rows.
#
#   RIPWIRE_BIN=./build/ripwire bash test/forbindhopcheck.sh
#
# Fixture test/forbindhopfix/:
#   csrc/torch_bindings.cpp        TORCH_LIBRARY_EXPAND: fused_rms_norm -> &fused_rms_norm, rotary_apply -> &launch_rope_kernel
#                                  (an op whose C++ name differs), paged_gather -> &paged_gather (CUDA)
#   csrc/cpu/torch_bindings_cpu.cpp the CPU build registers paged_gather too (csrc/cpu/gather.cpp): a binding with TWO targets
#   csrc/*.cu                      the host launchers and their __global__ kernels
#   pkg/custom_ops.py              the Python wrappers: torch.ops._C.<op>( … ) (gather_blocks wraps paged_gather: a renamed wrapper)
#   pkg/layers.py                  their Python callers
#   tests/test_norm.py             a TEST caller of torch.ops._C.fused_rms_norm (never listed)
#
# ARMS
#   F   forward: a question naming the Python wrapper's op ("fused rms norm") carries
#       <bind n="fused_rms_norm" p="pkg/custom_ops.py:4-5" to="csrc/layernorm_kernels.cu:12-15"/> — the kernel's file:line on page 1
#   R   reverse: a question naming only the C++ side ("launch rope kernel") carries the Python wrapper rotary_apply with
#       to= csrc/pos_kernels.cu and to_n="launch_rope_kernel"
#   A   an ambiguous binding (paged_gather: CPU and CUDA both register it) lists BOTH targets (the question names the C++ side,
#       so the renamed wrapper gather_blocks is the row, to_n= written once), and no ranked row moves: the <sigs>
#       rows of every question above are byte-identical with RIPWIRE_NO_BIND_HOP set (the rows are only appended)
#   T   the test caller tests/test_norm.py is never listed
#   C   contiguity: a question holding the name's words but not in sequence ("rms … fused … norm") carries no <bind>
#   N   a tree with no binding edge (the fixture's Python alone) answers the forward question byte-identically with the hop
#       on and off, and carries no <bind> (premise: the Python wrapper IS a ranked row there)
#   L   the legend clause rides beside the rows (present-only, compact and full dialects): defined when a <bind> rides, absent
#       when none does
#   W   cold (--no-cache) == warm (snapshot served: graph=loaded) for the forward question
#   P   premise: every arm's answer is on the compact route (route="subtoken+body"), the only route the splice runs on
#   Z   every arm counts what it saw and FAILS on zero
#
# Exits non-zero on any failure. Prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
if [ -n "$BIN" ] && [ -x "$BIN" ]; then . "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forbindhopcheck; fi   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; fi
export XDG_CACHE_HOME="$TMP/xdg" TMPDIR="$TMP/tmpdir"; mkdir -p "$XDG_CACHE_HOME" "$TMPDIR"
CORPUS="$TMP/forbindhopfix"; cp -R "$ROOT/test/forbindhopfix" "$CORPUS"
PYONLY="$TMP/pyonly"; mkdir -p "$PYONLY"; cp -R "$ROOT/test/forbindhopfix/pkg" "$PYONLY/pkg"
echo "forbindhopcheck: BIN=$BIN  CORPUS=$CORPUS"

QF="where is the fused rms norm CUDA kernel and who calls it from Python"
QR="who calls launch rope kernel from the Python side"
QA="where is the paged gather implemented for each device"
QC="where does the rms value get fused into the norm"

forq(){ "$BIN" "$1" --no-cache --for="$2" 2>/dev/null; }
sigsrows(){ printf '%s' "$1" | grep -o '<sigs.*' | sed 's/\]\]>.*//'; }   # the <sigs> head and its CDATA rows, up to the first ]]>
binds(){ printf '%s' "$1" | grep -o '<bind [^>]*/>'; }

F="$( forq "$CORPUS" "$QF" )"; R="$( forq "$CORPUS" "$QR" )"; A="$( forq "$CORPUS" "$QA" )"; C="$( forq "$CORPUS" "$QC" )"

# ── P the compact route ──────────────────────────────────────────────────────────────────────────────────────────────
routed=0
for v in F R A C; do
    if printf '%s' "${!v}" | grep -q 'route="subtoken+body"'; then routed=$(( routed + 1 )); else no "P [$v] not on the compact route: $( printf '%s' "${!v}" | grep -o 'route="[^"]*"' )"; fi
done
if [ "$routed" = "4" ]; then ok "P the four questions route subtoken+body (4/4)"; else no "P saw $routed of 4 on the compact route"; fi

# ── F forward ───────────────────────────────────────────────────────────────────────────────────────────────────────
nf="$( binds "$F" | grep -c 'n="fused_rms_norm" p="pkg/custom_ops.py:4-5" to="csrc/layernorm_kernels.cu:12-15"/>' )"
if [ "$nf" = "1" ]; then ok "F the Python wrapper's row names the kernel launcher csrc/layernorm_kernels.cu:12-15 (1 row)"
else no "F want one <bind> fused_rms_norm -> csrc/layernorm_kernels.cu:12-15, saw $nf"; binds "$F" | sed 's/^/    /'; fi

# ── R reverse ───────────────────────────────────────────────────────────────────────────────────────────────────────
nr="$( binds "$R" | grep -c 'n="rotary_apply" p="pkg/custom_ops.py:8-9" to="csrc/pos_kernels.cu:13-16" to_n="launch_rope_kernel"/>' )"
if [ "$nr" = "1" ]; then ok "R the C++ name launch_rope_kernel brings its Python wrapper rotary_apply (to_n=, 1 row)"
else no "R want one <bind> rotary_apply -> csrc/pos_kernels.cu:13-16 to_n=launch_rope_kernel, saw $nr"; binds "$R" | sed 's/^/    /'; fi

# ── A an ambiguous binding lists both targets, and no ranked row moves ──────────────────────────────────────────────
na="$( binds "$A" | grep -c 'n="gather_blocks" p="pkg/custom_ops.py:12-13" to="csrc/cpu/gather.cpp:4-9,csrc/gather_kernels.cu:8-11" to_n="paged_gather"/>' )"
if [ "$na" = "1" ]; then ok "A paged_gather (CPU + CUDA registrations) lists both targets, none picked, to_n= written once (1 row)"
else no "A want one <bind> gather_blocks -> csrc/cpu/gather.cpp:4-9,csrc/gather_kernels.cu:8-11 to_n=paged_gather, saw $na"; binds "$A" | sed 's/^/    /'; fi
same=0
for v in QF QR QA QC; do
    on="$( sigsrows "$( forq "$CORPUS" "${!v}" )" )"
    off="$( sigsrows "$( RIPWIRE_NO_BIND_HOP=1 forq "$CORPUS" "${!v}" )" )"
    if [ -n "$on" ] && [ "$on" = "$off" ]; then same=$(( same + 1 )); else no "A [$v] the ranked <sigs> rows differ with the hop on and off"; fi
done
if [ "$same" = "4" ]; then ok "A the ranked <sigs> rows are byte-identical with RIPWIRE_NO_BIND_HOP (4/4 questions): rows are only appended"; fi
off="$( RIPWIRE_NO_BIND_HOP=1 forq "$CORPUS" "$QF" )"
if [ -n "$off" ] && ! printf '%s' "$off" | grep -q '<bind '; then ok "A RIPWIRE_NO_BIND_HOP turns the rows off"; else no "A RIPWIRE_NO_BIND_HOP left a <bind> row (or no answer)"; fi

# ── T the test caller is never listed ───────────────────────────────────────────────────────────────────────────────
seenT=0; badT=0
for v in F R A C; do
    seenT=$(( seenT + $( binds "${!v}" | wc -l | tr -d ' ' ) ))
    if binds "${!v}" | grep -q 'tests/'; then badT=1; no "T [$v] a test caller is listed"; binds "${!v}" | grep 'tests/' | sed 's/^/    /'; fi
done
if [ "$badT" = "1" ]; then :
elif [ "$seenT" -ge 3 ]; then ok "T no test caller in the $seenT <bind> rows seen (tests/test_norm.py calls torch.ops._C.fused_rms_norm)"
else no "T saw $seenT <bind> rows, want >= 3 (the arm read nothing)"; fi

# ── C contiguity ────────────────────────────────────────────────────────────────────────────────────────────────────
if [ -n "$C" ] && ! printf '%s' "$C" | grep -q '<bind '; then ok "C the name's words out of sequence carry no <bind>"
else no "C a <bind> rode a question that does not spell the name (or no answer)"; binds "$C" | sed 's/^/    /'; fi

# ── N a tree with no binding edge ───────────────────────────────────────────────────────────────────────────────────
non="$( forq "$PYONLY" "$QF" )"; noff="$( RIPWIRE_NO_BIND_HOP=1 forq "$PYONLY" "$QF" )"
if printf '%s' "$non" | grep -q 'pkg/custom_ops.py:4-5 fused_rms_norm\|p="pkg/custom_ops.py" n="fused_rms_norm"\|pkg/custom_ops.py:4 fused_rms_norm'; then
    ok "N premise: the Python wrapper is a ranked row of the binding-free tree"
else no "N premise: the binding-free tree's answer has no fused_rms_norm row"; fi
if [ -n "$non" ] && [ "$non" = "$noff" ] && ! printf '%s' "$non" | grep -q '<bind '; then ok "N no binding edge: byte-identical with the hop on and off ($( printf '%s' "$non" | wc -c | tr -d ' ' ) B), no <bind>"
else no "N the binding-free tree's answer changed with the hop (or carries a <bind>)"; fi

# ── L the legend clause is present-only, in both dialects (page 1's core legend points at it: --legend=last / =full) ───
clauses=0
for lg in "last:; bind n= p= " "full:; bind rows: "; do
    mode="${lg%%:*}"; clause="${lg#*:}"
    withRows="$( "$BIN" "$CORPUS" --no-cache --legend="$mode" --for="$QF" 2>/dev/null )"
    without="$( "$BIN" "$CORPUS" --no-cache --legend="$mode" --for="$QC" 2>/dev/null )"
    if printf '%s' "$withRows" | grep -q '<bind ' && printf '%s' "$withRows" | grep -qF "$clause" && [ -n "$without" ] && ! printf '%s' "$without" | grep -qF "$clause"; then
        clauses=$(( clauses + 1 ))
    else no "L --legend=$mode: the bind clause is missing beside a <bind> or present without one"; fi
done
if [ "$clauses" = "2" ]; then ok "L the bind clause rides beside the rows and only there (--legend=last and =full, 2/2)"; fi

# ── W cold == warm ──────────────────────────────────────────────────────────────────────────────────────────────────
CACHE="$TMP/cache"; mkdir -p "$CACHE"
warm(){ RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$CORPUS" --cache="$CACHE/ripwire.bin" --for="$QF" 2>"$TMP/w.err"; }
warm >/dev/null; sleep 2; warm >/dev/null; W="$( warm )"
if ! grep -q 'graph=loaded' "$TMP/w.err"; then no "W the warm run was not served from the snapshot: $( grep snapshot-stats "$TMP/w.err" )"
elif [ -n "$W" ] && [ "$W" = "$F" ]; then ok "W cold == warm (graph=loaded), $( printf '%s' "$F" | wc -c | tr -d ' ' ) B"
else no "W cold and warm differ"; fi

echo
if [ "$fail" = "0" ]; then echo "forbindhopcheck: ALL PASS"; else echo "forbindhopcheck: FAILURES"; fi
exit "$fail"
