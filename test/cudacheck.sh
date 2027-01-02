#!/usr/bin/env bash
# cudacheck.sh — the gate for CUDA (.cu/.cuh) coverage on the tree-sitter-cuda grammar.
#
#   test/cudacheck.sh
#   RIPWIRE_BIN=asan/ripwire test/cudacheck.sh
#
# THE FAILURE THIS PINS: measured before the grammar was added (2026-08-04, the probe that decided the
# design): under the plain C++ grammar a `.cu` file's DEFINITIONS all survived error recovery, but every
# `kernel<<<grid, block>>>( args )` launch site produced NO call reference — `--callers=rk_reduceSum`
# returned count=0, so the host→kernel half of the call graph was invisible (the exact failure mode
# metalcheck.sh pins for MSL, where error recovery happened to be enough; for CUDA it measurably is not).
# `.cu`/`.cuh` are therefore indexed with the VENDORED tree-sitter-cuda grammar (a generated superset of
# tree-sitter-cpp: `kernel_call_expression` is ALIASED to `call_expression` with a `function:` field, so
# the C++ tags.scm needs no CUDA patterns) under Lang::Cpp — same deliberate choice as Metal: host and
# device share ONE call namespace through dual-compile headers, and a separate Lang would drop out of
# every C-family behaviour for no benefit. See kLangTable's comment in src/ingest.cpp.
#
# The fixture test/cudafix/ is the smallest thing that carries every construct that decision rests on:
#   reduceKernels.cu  — `__global__`/`__device__`/`__forceinline__` qualifiers, an UNINITIALIZED
#                       `__constant__` module table plus `__device__`/`__managed__` module globals (the
#                       memory-space extraction policy §7b pins), `__shared__` tile memory,
#                       `__launch_bounds__`, a templated kernel, and host-side wrappers with `<<<>>>`
#                       launches (2-arg, 3-arg, and template-kernel).
#   reduceShared.cuh  — the DUAL-COMPILE header: `#ifdef __CUDACC__` guard, a `__host__ __device__`
#                       helper (rk_normalize), and the wrapper declarations both halves share.
#   hostMain.cpp      — the pure-host half, calling the wrappers and the dual-compile helper.
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/cudafix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" cudacheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

echo "cudacheck: BIN=$BIN  FIX=$FIX"

"$BIN" "$FIX" --no-cache >"$TMP/map" 2>/dev/null
MAP="$( cat "$TMP/map" )"

# ── 1) both CUDA extensions are crawled at all (the whole premise) ────────────────────────────────────
printf '%s' "$MAP" | grep -q 'f p="[^"]*reduceKernels\.cu"' \
    && ok ".cu is crawled and indexed" \
    || { no ".cu file absent from the map — the extension is not registered"; printf '%s\n' "$MAP" | head -c 800; }
printf '%s' "$MAP" | grep -q 'f p="[^"]*reduceShared\.cuh"' \
    && ok ".cuh is crawled and indexed" \
    || no ".cuh file absent from the map — the extension is not registered"

# ── 2) each CUDA qualifier flavour yields a real definition (no error-recovery roulette) ──────────────
for sym in rk_warpReduce rk_clampScale rk_reduceSum rk_reduceMax rk_fill rk_normalize host_runPipeline; do
    printf '%s' "$MAP" | grep -q "n=\"$sym\"" \
        && ok "definition extracted: $sym" \
        || no "definition MISSING: $sym"
done

# ── 3) NO garbage symbols: a CUDA keyword must never become a symbol name ─────────────────────────────
junk=0
for kw in __global__ __device__ __host__ __constant__ __managed__ __shared__ __forceinline__ __launch_bounds__ dim3; do
    printf '%s' "$MAP" | grep -q "n=\"$kw\"" && { no "keyword leaked in as a symbol name: $kw"; junk=1; }
done
[ $junk -eq 0 ] && ok "no CUDA keyword leaked in as a symbol name (__global__/__device__/__constant__/…)"

# ── 4) THE ACCEPTANCE CASE: `<<<>>>` launch sites are call edges (count=0 under the C++ grammar) ──────
"$BIN" "$FIX" --no-cache --callers=rk_reduceSum >"$TMP/c1" 2>/dev/null
grep -q 'reduceKernels\.cu' "$TMP/c1" \
    && ok "--callers=rk_reduceSum names the launching wrapper (was count=0 before the CUDA grammar)" \
    || { no "--callers=rk_reduceSum has no caller — the <<<>>> launch edge is lost"; head -c 600 "$TMP/c1"; }
"$BIN" "$FIX" --no-cache --callers=rk_reduceMax >"$TMP/c2" 2>/dev/null
grep -q 'rk_launchReduce' "$TMP/c2" \
    && ok "--callers=rk_reduceMax sees the 3-argument launch (<<<grid, block, 0>>>)" \
    || no "--callers=rk_reduceMax lost the 3-argument launch form"
"$BIN" "$FIX" --no-cache --callers=rk_fill >"$TMP/c3" 2>/dev/null
grep -q 'rk_launchFill' "$TMP/c3" \
    && ok "--callers=rk_fill sees the template-kernel launch (rk_fill<float><<<…>>>)" \
    || no "--callers=rk_fill lost the template-kernel launch form"

# ── 5) device-internal call edges still resolve (the part the C++ grammar already got right) ──────────
"$BIN" "$FIX" --no-cache --callers=rk_warpReduce >"$TMP/c4" 2>/dev/null
grep -q 'rk_reduceSum' "$TMP/c4" \
    && ok "device-internal call edge resolves (rk_warpReduce <- rk_reduceSum)" \
    || no "device-internal call edge missing"

# ── 6) dual-compile: the .cuh helper is reachable from the pure-host half ─────────────────────────────
"$BIN" "$FIX" --no-cache --callers=rk_normalize >"$TMP/c5" 2>/dev/null
grep -q 'hostMain\.cpp' "$TMP/c5" \
    && ok "--callers=rk_normalize names the pure-host caller (both halves reach the shared .cuh)" \
    || { no "--callers=rk_normalize has no host caller"; head -c 600 "$TMP/c5"; }
"$BIN" "$FIX" --no-cache --uses=rk_reduceSum >"$TMP/u1" 2>/dev/null
grep -q 'role="call" p="[^"]*reduceKernels\.cu:[0-9]' "$TMP/u1" \
    && ok "--uses=rk_reduceSum reports the launch use-site (role=call, file:line)" \
    || { no "--uses=rk_reduceSum missing the launch use-site"; head -c 600 "$TMP/u1"; }

# ── 7) the .cu -> .cuh include edge exists (what physically links the halves) ─────────────────────────
"$BIN" "$FIX" --no-cache --deps >"$TMP/deps" 2>/dev/null
tr '<' '\n' < "$TMP/deps" | grep -A3 'reduceKernels\.cu"' | grep -q 'inc t="reduceShared\.cuh"' \
    && ok '#include "reduceShared.cuh" became an include edge from the .cu' \
    || { no "the .cu -> .cuh include edge is missing"; head -c 600 "$TMP/deps"; }

# ── 7b) the C-family behaviours .cu/.cuh inherit through Lang::Cpp actually engage ────────────────────
#     constexpr SCREAMING_SNAKE module constants extract (the constcheck convention, in a .cuh), and a
#     .cuh struct is layout-modelled (isCFamilyPath gained .cu/.cuh — a TypeScript class has no byte
#     layout, a CUDA parameter block does). The 2026-08-04 KNOWN LIMIT is now CLOSED and pinned positive:
#     an UNINITIALIZED `__constant__ float T[64];` module table (the cudaMemcpyToSymbol idiom — the old
#     pattern required an init_declarator, so it could never match) extracts REGARDLESS of case — the
#     memory-space qualifier, not the name, is the evidence (the Rust const_item rationale). Mutable
#     device globals (`__device__`/`__managed__`) stay behind the SCREAMING_SNAKE convention gate:
#     a SCREAMING table indexes, a lower-case accumulator does not.
#     BY-DESIGN NON-GOALS, pinned in the other direction so the close-out is not a silent widening: the
#     lower-case mutable `__device__` global below must stay OUT (asserted); function-local `__shared__`
#     tiles are unreachable by construction (their scope is a compound_statement, not translation_unit/
#     declaration_list/preproc_*); kernel prototypes never match (function_declarator); and an
#     uninitialized declaration carrying NO memory-space qualifier — the plain-C++ extern/static/alignas
#     shapes the new structural patterns raw-match by the hundred — is dropped in ingest by
#     cudaMemorySpaceQualifierOf, so non-CUDA C++ maps are byte-identical to the pre-port binary's.
printf '%s' "$MAP" | grep -q 'n="RK_TILE_WIDTH"' \
    && ok "constexpr module constant extracts from the .cuh (RK_TILE_WIDTH)" \
    || no "constexpr module constant missing from the .cuh"
printf '%s' "$MAP" | grep -q 'n="rk_scaleTable"' \
    && ok "__constant__ module table extracts, case-blind (rk_scaleTable — the closed 2026-08-04 limit)" \
    || no "__constant__ module table missing (rk_scaleTable) — the 7b limit has regressed to open"
printf '%s' "$MAP" | grep -q 'n="rk_tileWeights"' \
    && ok "2-D __constant__ table extracts (rk_tileWeights — the cuda-samples c_Table shape)" \
    || no "2-D __constant__ table missing (rk_tileWeights)"
printf '%s' "$MAP" | grep -q 'n="rk_biasTable"' \
    && ok "INITIALIZED __constant__ extracts case-blind (rk_biasTable — the dxtc kColorMetric shape)" \
    || no "initialized lower-case __constant__ missing (rk_biasTable) — init path still convention-gated"
printf '%s' "$MAP" | grep -q 'n="rk_guardTable"' \
    && ok "__constant__ inside a preprocessor conditional extracts (rk_guardTable — the header-guard idiom)" \
    || no "preproc-wrapped __constant__ missing (rk_guardTable) — preproc wrappers absent"
printf '%s' "$MAP" | grep -q 'n="RK_DEV_LUT"' \
    && ok "SCREAMING __device__ module table extracts (RK_DEV_LUT)" \
    || no "SCREAMING __device__ module table missing (RK_DEV_LUT)"
printf '%s' "$MAP" | grep -q 'n="RK_MANAGED_SEED"' \
    && ok "SCREAMING __managed__ module binding extracts (RK_MANAGED_SEED)" \
    || no "SCREAMING __managed__ module binding missing (RK_MANAGED_SEED)"
printf '%s' "$MAP" | grep -q 'n="rk_devAccum"' \
    && no "lower-case mutable __device__ global leaked past the convention gate (rk_devAccum)" \
    || ok "lower-case mutable __device__ global stays unindexed (rk_devAccum)"
#     The --uses arm asserts defs>=1 AND external="0" on purpose: --uses is reference-name-based and
#     already named this read site BEFORE the close-out, as an EXTERNAL name (`defs="0" external="1"` —
#     measured against the pre-port binary 2026-08-10). A read-site-only assertion would therefore have
#     passed red-first and pinned nothing; resolving to a real definition is the actual payoff of
#     indexing the table. The test reads the attributes off the <uses> element rather than grepping the
#     document for `external="1"`, because the schema LEGEND explains that attribute in prose — a naive
#     whole-output grep matches the legend and fails on a correct run.
# L1 (2026-09-19): the CLI default legend is compact, whose root also carries schema= before of=; this arm pins the full-default
# root spelling (<uses of= defs= external=), so it asks for the full legend.
"$BIN" "$FIX" --no-cache --uses=rk_scaleTable --legend=full >"$TMP/u2" 2>/dev/null
grep -q 'role="read" p="[^"]*reduceKernels\.cu:[0-9]' "$TMP/u2" \
    && grep -q 'uses of="rk_scaleTable" defs="[1-9][0-9]*" external="0"' "$TMP/u2" \
    && ok "--uses=rk_scaleTable resolves the device-side read to a real def (defs>=1, external=0)" \
    || { no "--uses=rk_scaleTable did not resolve to an indexed def (still external, or read site missing)"; head -c 400 "$TMP/u2"; }
"$BIN" "$FIX" --no-cache --layout=RkReduceParams >"$TMP/lay" 2>/dev/null
grep -q 'RkReduceParams' "$TMP/lay" && grep -q 'scale' "$TMP/lay" \
    && ok "--layout models the .cuh parameter block (isCFamilyPath covers .cu/.cuh)" \
    || { no "--layout does not model the .cuh struct"; head -c 400 "$TMP/lay"; }

# ── 7c) CUDA-CONST-DEFS: an uninitialised module-scope memory-space variable is a DEFINITION ──────────
#     `__constant__ SimParams cudaParams;` owns its storage (the cuda-samples particles shape, questions cu-09/cu-10); only
#     `extern __constant__` (-rdc) declares one defined elsewhere. Red before the fix: --defs printed decl_only="1" on it.
#     Arms: the row is not decl_only; a SCREAMING `__device__` table is not either; the extern one still is; with the
#     RIPWIRE_DEFS_DECL=typed type hop on, type= names SimParams's .cuh lines; --uses lists the two device reads as reads of
#     the indexed def. Premise: the --defs rows are counted, FAIL on zero. KNOWN GAP (pinned as it stands, card CUDA-CONST-DEFS):
#     in= counts call-graph callers, and a variable has none in any language, so the row says in="0" beside two readers.
CC="$TMP/constdefs"; mkdir -p "$CC"
printf '#pragma once\nstruct SimParams\n{\n    float gravity;\n    float radius;\n};\n' >"$CC/params.cuh"
printf '%s\n' '#include "params.cuh"' '__constant__ SimParams cudaParams;' '__device__ float CC_DEV_LUT[ 4 ];' \
    'extern __constant__ SimParams ccExtParams;' \
    '__device__ float ccFallSpeed( float t ) { return cudaParams.gravity * t + CC_DEV_LUT[ 0 ]; }' \
    '__device__ float ccHitRadius( float r ) { return cudaParams.radius + r + ccExtParams.radius; }' >"$CC/kern.cu"
"$BIN" "$CC" --no-cache --defs=cudaParams --legend=full >"$TMP/cc1" 2>/dev/null
"$BIN" "$CC" --no-cache --defs=CC_DEV_LUT --legend=full >"$TMP/cc2" 2>/dev/null
"$BIN" "$CC" --no-cache --defs=ccExtParams --legend=full >"$TMP/cc3" 2>/dev/null
RIPWIRE_DEFS_DECL=typed "$BIN" "$CC" --no-cache --defs=cudaParams --legend=full >"$TMP/cc4" 2>/dev/null
"$BIN" "$CC" --no-cache --uses=cudaParams --legend=full >"$TMP/cc5" 2>/dev/null
ccrow(){ grep -o "<d n=\"$1\"[^>]*>" "$2" | head -1; }
ccrows=0
for f in cc1 cc2 cc3; do [ -n "$( grep -o '<d n="[^"]*" t="var"' "$TMP/$f" )" ] && ccrows=$(( ccrows + 1 )); done
echo "  (7c) premise: --defs answers with a var row: $ccrows of 3"
[ "$ccrows" -eq 3 ] || { no "(7c) premise: a --defs answer carried no var row ($ccrows of 3) — the arms below would pass vacuously"; head -c 600 "$TMP/cc1"; }
r1="$( ccrow cudaParams "$TMP/cc1" )"; r2="$( ccrow CC_DEV_LUT "$TMP/cc2" )"; r3="$( ccrow ccExtParams "$TMP/cc3" )"
[ -n "$r1" ] && ! grep -q 'decl_only=' <<<"$r1" \
    && ok "(7c) __constant__ SimParams cudaParams; is a definition (no decl_only)" \
    || no "(7c) uninitialised __constant__ printed as a declaration: $r1"
[ -n "$r2" ] && ! grep -q 'decl_only=' <<<"$r2" \
    && ok "(7c) SCREAMING __device__ table is a definition (no decl_only)" \
    || no "(7c) uninitialised __device__ table printed as a declaration: $r2"
[ -n "$r3" ] && grep -q 'decl_only="1"' <<<"$r3" \
    && ok "(7c) extern __constant__ stays a declaration (decl_only=1)" \
    || no "(7c) extern __constant__ lost decl_only: $r3"
grep -q 'type="SimParams@params\.cuh:2-6"' "$TMP/cc4" \
    && ok "(7c) RIPWIRE_DEFS_DECL=typed: the row's type hop names SimParams at params.cuh:2-6" \
    || { no "(7c) no type hop to SimParams under RIPWIRE_DEFS_DECL=typed"; ccrow cudaParams "$TMP/cc4"; }
reads="$( grep -c 'role="read"' <( tr '>' '\n' <"$TMP/cc5" ) )"
[ "$reads" -ge 2 ] && grep -q 'uses of="cudaParams" defs="1" external="0"' "$TMP/cc5" \
    && ok "(7c) --uses=cudaParams lists $reads device reads of the indexed def" \
    || { no "(7c) --uses=cudaParams: $reads reads, or the def is not indexed"; head -c 400 "$TMP/cc5"; }
grep -q 'in="0"' <<<"$r1" \
    && ok "(7c) KNOWN GAP CUDA-CONST-DEFS in=: the row says in=\"0\" beside two readers (in= counts callers; pinned as it stands)" \
    || no "(7c) in= on cudaParams changed ($r1) — if it now counts readers, the gap closed: update this arm and the card"

# ── 8) bodies are the VERBATIM source (no scrub; the launch syntax survives into --expand) ────────────
"$BIN" "$FIX" --no-cache --expand=rk_launchReduce >"$TMP/exp" 2>/dev/null
grep -q 'rk_reduceSum<<<grid, block>>>' "$TMP/exp" \
    && ok "--expand returns the verbatim launch site (<<<grid, block>>> is not rewritten)" \
    || { no "--expand body text was rewritten"; head -c 600 "$TMP/exp"; }
"$BIN" "$FIX" --no-cache --expand=rk_reduceSum >"$TMP/exp2" 2>/dev/null
grep -q '__global__ void rk_reduceSum' "$TMP/exp2" \
    && ok "--expand returns the verbatim __global__ qualifier" \
    || no "--expand lost the __global__ qualifier"

# ── 9) determinism + G4 well-formedness + minification ────────────────────────────────────────────────
"$BIN" "$FIX" --no-cache >"$TMP/a" 2>/dev/null
"$BIN" "$FIX" --no-cache >"$TMP/b" 2>/dev/null
if cmp -s "$TMP/a" "$TMP/b"; then ok "determinism (two cold runs byte-identical)"; else no "non-deterministic on a .cu corpus"; fi
"$BIN" "$FIX" >"$TMP/w1" 2>/dev/null; "$BIN" "$FIX" >"$TMP/w2" 2>/dev/null
if cmp -s "$TMP/w1" "$TMP/w2"; then ok "determinism (warm/cached runs byte-identical)"; else no "warm run differs from itself"; fi
cmp -s "$TMP/a" "$TMP/w2" && ok "warm run matches the cold run (cache carries .cu/.cuh facts correctly)" \
                          || no "warm .cu run differs from cold — cache/parserVer mismatch"
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/a" 2>/dev/null; then ok "G4: .cu map XML well-formed"; else no "G4: malformed XML on a .cu corpus"; fi
else
    ok "xmllint unavailable — G4 skipped"
fi
if [ "$( grep -c '' "$TMP/a" )" -le 1 ]; then ok "output is minified (no stray newlines)"; else no "newlines outside CDATA"; fi

# ── 10) the user-visible language list names CUDA (doc/binary agreement) ──────────────────────────────
"$BIN" --help=all 2>&1 | grep -qi 'CUDA' \
    && ok "--help advertises CUDA" || no "--help does not mention CUDA"
grep -qi 'CUDA' "$ROOT/README.md" \
    && ok "README advertises CUDA" || no "README does not mention CUDA"

# ── 11) launch forms beyond test/cudafix (generated, so the committed fixture's pins stay put) ─────────
#     The 4-argument launch `k<<<grid, block, shmem, stream>>>( … )` is a call edge like the 2/3-argument forms;
#     cooperative_groups code parses clean. A kernel handed to the runtime launch API by pointer
#     (`cudaLaunchKernel( (void*)k, … )`) is a READ use in the launcher and no call edge: pinned as it stands, a
#     KNOWN-GAP that fails on the improvement (card CUDA-LAUNCH-API-EDGE), so the fix lane flips it on purpose.
LF="$TMP/launchforms"; mkdir -p "$LF"
cat >"$LF/launch.cu" <<'CU'
#include <cooperative_groups.h>
namespace cg = cooperative_groups;
__global__ void lf_streamed( float* d, int n ) { d[0] = 1.0f; }
__global__ void lf_byPointer( float* d, int n ) { d[0] = 2.0f; }
__global__ void lf_coop( float* d ) { cg::grid_group g = cg::this_grid(); d[g.thread_rank()] = 0.0f; g.sync(); }
void lf_launch( float* d, int n, cudaStream_t s )
{
    lf_streamed<<<1, 32, 0, s>>>( d, n );
    void* args[] = { &d, &n };
    cudaLaunchKernel( (void*)lf_byPointer, dim3( 1 ), dim3( 32 ), args, 0, s );
}
CU
"$BIN" "$LF" --no-cache --callers=lf_streamed >"$TMP/lf1" 2>/dev/null
grep -q 'n="lf_launch"' "$TMP/lf1" \
    && ok "--callers=lf_streamed sees the 4-argument launch (<<<grid, block, shmem, stream>>>)" \
    || { no "--callers=lf_streamed lost the 4-argument launch form"; head -c 400 "$TMP/lf1"; }
"$BIN" "$LF" --no-cache --grep=lf_coop >"$TMP/lf2" 2>/dev/null
grep -q '<f p="launch.cu"' "$TMP/lf2" && ! grep -q 'parse_degraded="1"' "$TMP/lf2" \
    && ok "cooperative_groups code (cg::this_grid, g.sync) parses clean" \
    || { no "the cooperative_groups file is missing or parse_degraded"; head -c 400 "$TMP/lf2"; }
"$BIN" "$LF" --no-cache --uses=lf_byPointer --legend=full >"$TMP/lf3" 2>/dev/null
"$BIN" "$LF" --no-cache --callers=lf_byPointer >"$TMP/lf4" 2>/dev/null; rc4=$?
# the absent-caller half needs an answer: a failed query (rc != 0, or no <callers answer) would pass the negative grep vacuously
if grep -q 'role="read" p="launch.cu:10" in_id="lf_launch"' "$TMP/lf3" && [ "$rc4" -eq 0 ] && grep -q '<callers' "$TMP/lf4" \
   && ! grep -q '<s [^>]*n="lf_launch"' "$TMP/lf4"; then
    ok "KNOWN-GAP CUDA-LAUNCH-API-EDGE: cudaLaunchKernel( (void*)k ) is a read use in the launcher, no call edge (pinned as it stands)"
else
    no "cudaLaunchKernel( (void*)lf_byPointer ) changed (callers rc=$rc4): read use / no caller no longer holds — if it is now a call edge, the gap closed: update this arm and card CUDA-LAUNCH-API-EDGE"
    head -c 400 "$TMP/lf3"; head -c 400 "$TMP/lf4"
fi

# ── 12) G2: CUDA in a C++-SPELLED header routes to the CUDA grammar by content (test/cudahdrfix) ────────
# Measured at 89c597dd4: cutlass keeps kernels AND launchers in .h/.hpp, which the extension table gave the C++
# grammar, so `--callers=dequantize_kernel` was 0 against mixed_dtype_utils.hpp:175 (72 of 139 kernels zero-caller,
# 44 of them launched in a header). ingest_crawl.h rerouteByContent now sends a header whose LIVE code carries a
# CUDA marker to tree_sitter_cuda. The decoy pins the other direction: CUDA text in comments/strings, an
# `operator<<<T>` specialization and a conflict marker leave a header on the C++ grammar — read off a probe that only
# the C++ grammar extracts (`__host__` is an identifier there and a keyword under CUDA), shown to discriminate by
# indexing the SAME bytes as a .cuh, where the probe must vanish (else the decoy arm is vacuous).
HF="$ROOT/test/cudahdrfix"
"$BIN" "$HF" --no-cache --callers=hk_dequantize >"$TMP/h1" 2>/dev/null
grep -q 'n="hk_launchDequantize"' "$TMP/h1" \
    && ok "G2: --callers=hk_dequantize names the launcher in a .hpp (<<<blocks, tpb, 0, stream>>>)" \
    || { no "G2: a launch inside a .hpp produced no edge — the header stayed on the C++ grammar"; head -c 400 "$TMP/h1"; echo; }
"$BIN" "$HF" --no-cache --callers=hk_deviceCopy >"$TMP/h2" 2>/dev/null
grep -q 'n="hk_copyAll"' "$TMP/h2" \
    && ok "G2: --callers=hk_deviceCopy names the launcher in a .h (2-argument launch)" \
    || { no "G2: a launch inside a .h produced no edge"; head -c 400 "$TMP/h2"; echo; }
"$BIN" "$HF" --no-cache >"$TMP/hmap" 2>/dev/null
grep -q 'n="__host__"' "$TMP/hmap" && grep -q 'n="hd_rawUsage"' "$TMP/hmap" \
    && ok "G2 decoy: CUDA text in comments/strings + operator<<<T> + a conflict marker keep plainDecoy.hpp on the C++ grammar" \
    || { no "G2 decoy: plainDecoy.hpp lost its C++-only probe (__host__) — the sniff rerouted a non-CUDA header"; head -c 600 "$TMP/hmap"; echo; }
mkdir -p "$TMP/hprobe"; cp "$HF/plainDecoy.hpp" "$TMP/hprobe/plainDecoy.cuh"
"$BIN" "$TMP/hprobe" --no-cache >"$TMP/hprobe.map" 2>/dev/null
grep -q 'n="hd_rawUsage"' "$TMP/hprobe.map" && ! grep -q 'n="__host__"' "$TMP/hprobe.map" \
    && ok "G2 decoy is not vacuous: the same bytes as a .cuh (CUDA grammar) lose the __host__ probe" \
    || { no "G2 decoy probe does not discriminate the grammars any more — choose another probe"; head -c 600 "$TMP/hprobe.map"; echo; }
# The disclosure: the reroute is invisible in the map (the file keeps Lang::Cpp), so RIPWIRE_STATS names it — two parsed
# headers here (copyKernel.h, launchInHeader.hpp; the decoy stays C++) — and says nothing on a tree with no CUDA header.
RIPWIRE_STATS=1 "$BIN" "$HF" --no-cache 2>"$TMP/hstats" >/dev/null
mkdir -p "$TMP/hplain"; cp "$HF/plainDecoy.hpp" "$TMP/hplain/"
RIPWIRE_STATS=1 "$BIN" "$TMP/hplain" --no-cache 2>"$TMP/hstats0" >"$TMP/hplain.map"; hplainrc=$?
# premise: the decoy-alone run answered (exit 0, a map naming its probe) — a crashed run prints no stats line either
grep -q 'stats cuda-header-reroute parsed=2 ' "$TMP/hstats" && [ "$hplainrc" -eq 0 ] && grep -q 'n="hd_rawUsage"' "$TMP/hplain.map" \
    && ! grep -q 'cuda-header-reroute' "$TMP/hstats0" \
    && ok "G2 disclosure: RIPWIRE_STATS reports cuda-header-reroute parsed=2 on the fixture and no line on the decoy alone" \
    || { no "G2 disclosure: the cuda-header-reroute stats line is missing, miscounted, or printed for a non-CUDA tree"; grep cuda "$TMP/hstats" "$TMP/hstats0"; }
# The prewarm half: on a CACHED run the query set is decided from the miss set before any worker parses. A header NEW
# to the cache, larger than the prewarm's 8 KiB sniff prefix, with its only marker past it, must still find the CUDA
# query compiled (else compiledQueryFor answers nullptr and the whole file degrades to extract-partial).
HW="$TMP/hwarm"; mkdir -p "$HW"; cp "$HF/plainDecoy.hpp" "$HW/"
"$BIN" "$HW" >/dev/null 2>&1   # writes the cache for the decoy alone
{
    for i in $( seq 1 400 ); do printf 'inline int hw_pad%03d( int v ) { return v + %d; }\n' "$i" "$i"; done
    printf '__global__ void hw_lateKernel( float* d ) { d[ 0 ] = 1.0f; }\n'
    printf 'inline void hw_lateLaunch( float* d ) { hw_lateKernel<<<1, 1>>>( d ); }\n'
} >"$HW/lateLaunch.hpp"
"$BIN" "$HW" --callers=hw_lateKernel >"$TMP/hw1" 2>/dev/null
"$BIN" "$HW" --skipped >"$TMP/hw2" 2>/dev/null
grep -q 'n="hw_lateLaunch"' "$TMP/hw1" && ! grep -q 'lateLaunch.hpp' "$TMP/hw2" \
    && ok "G2 cached run: a new >8 KiB header with its marker past the prewarm prefix parses as CUDA (edge, no skipped row)" \
    || { no "G2 cached run: the late-marker header lost its launch edge or was skipped"; head -c 400 "$TMP/hw1"; echo; grep -o '<[^>]*lateLaunch[^>]*>' "$TMP/hw2" | head -3; }

# Review 1080: a NEW header whose 8 KiB prewarm prefix ends exactly at `__global__`, while the whole file spells
# `__global__guard` (no marker): the prefix cannot bound that token, so the prewarm must not decide CUDA alone. Red before the
# fix: the worker picked C++, its query was never compiled, and the file lost every definition (extract-partial).
HB="$TMP/hbound"; mkdir -p "$HB"; cp "$HF/plainDecoy.hpp" "$HB/"
"$BIN" "$HB" >/dev/null 2>&1   # writes the cache for the decoy alone
python3 -I - "$HB/boundary.hpp" <<'PY'
import sys
head = 'inline int hb_head( int v ) { return v; }\n'
lead = 'int '
fill = 8192 - len( head ) - len( lead ) - len( '__global__' )
text = head + '// ' + 'x' * ( fill - 4 ) + '\n' + lead + '__global__' + 'guard = 0;\ninline int hb_tail( int v ) { return v + 1; }\n'
assert text[ :8192 ].endswith( '__global__' ) and len( text ) > 8192
open( sys.argv[ 1 ], 'w' ).write( text )
PY
"$BIN" "$HB" --defs=hb_tail --legend=compact >"$TMP/hb1" 2>"$TMP/hb1.err"
"$BIN" "$HB" --skipped --legend=compact >"$TMP/hb2" 2>/dev/null
nHB="$( grep -o '<d n="hb_tail"' "$TMP/hb1" | grep -c . )"
if [ "$nHB" -ge 1 ] && ! grep -q 'boundary.hpp' "$TMP/hb2" && ! grep -q 'not prewarmed' "$TMP/hb1.err"
then ok "G2 cached run: a prefix cut right after __global__ (the file spells __global__guard) keeps its C++ query (hb_tail rows=$nHB, no skipped row)"
else no "G2 cached run: the boundary-cut marker header lost its definitions (hb_tail rows=$nHB)"; head -c 300 "$TMP/hb1.err"; echo; grep -o '<[^>]*boundary.hpp[^>]*>' "$TMP/hb2" | head -3; fi

[ $fail -eq 0 ] && echo "cudacheck: ALL PASS" || echo "cudacheck: FAILURES"
exit $fail
