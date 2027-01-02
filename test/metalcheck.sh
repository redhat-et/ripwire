#!/usr/bin/env bash
# metalcheck.sh — the gate for Metal Shading Language (.metal) + dual-compile-header coverage.
#
#   test/metalcheck.sh
#   RIPWIRE_BIN=asan/ripwire test/metalcheck.sh
#
# THE FAILURE THIS PINS: `--callers=ml_styleFor` returned 0 on a real Metal repo — every .metal shader
# was outside the crawl, so the GPU half of a dual-compile codebase was invisible to the call graph and
# the agent fell back to grep. `.metal` is now indexed with the C++ grammar and the C++ tags.scm (MSL is
# a C++14 dialect); no Metal grammar and no Metal tags.scm exist, deliberately (see kLangTable's comment
# in src/ingest.cpp for the measurements that decided it).
#
# The fixture test/metalfix/ is the smallest thing that carries every construct the C++ grammar has no
# keyword for, so this gate fails the day tree-sitter's error recovery stops localising them:
#   GalleryShaders.metal — `kernel`/`vertex`/`fragment` function qualifiers, `constant`/`device`/
#                          `threadgroup` address spaces, `[[buffer(0)]]`-style attribute bindings,
#                          `texture2d<float, access::write>` template types, and the `#import` spelling
#                          of `#include` (10 of the 45 real shaders in the measured reference tree do).
#   AAPLSharedTypes.h    — the DUAL-COMPILE header: `#if __METAL_VERSION__` guards, an MSL `constant`
#                          module-scope table, and ml_styleFor, the symbol both halves call.
#   galleryHost.cpp      — the CPU half, calling that same ml_styleFor.
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/metalfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" metalcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

echo "metalcheck: BIN=$BIN  FIX=$FIX"

"$BIN" "$FIX" --no-cache >"$TMP/map" 2>/dev/null
MAP="$( cat "$TMP/map" )"

# ── 1) the .metal file is crawled at all (the whole premise) ──────────────────────────────────────────
printf '%s' "$MAP" | grep -q 'f p="[^"]*GalleryShaders\.metal"' \
    && ok ".metal is crawled and indexed (it was skipped entirely before)" \
    || { no ".metal file absent from the map — the extension is not registered"; printf '%s\n' "$MAP" | head -c 800; }

# ── 2) each MSL function-qualifier flavour survives error recovery as a real definition ───────────────
#     `kernel void f()` / `vertex Out f()` / `fragment float4 f()` put the return type inside an ERROR
#     node under the C++ grammar; the enclosing function_definition must still yield the def.
for sym in gallery_prefilter gallery_vertexSphere gallery_fragmentSphere gallery_falloff; do
    printf '%s' "$MAP" | grep -q "n=\"$sym\"" \
        && ok "MSL definition extracted: $sym" \
        || no "MSL definition MISSING: $sym (qualifier recovery regressed)"
done

# ── 3) NO garbage symbols: an MSL-only keyword must never become a symbol name ─────────────────────────
junk=0
for kw in kernel vertex fragment constant device threadgroup texture2d access half4 float4; do
    printf '%s' "$MAP" | grep -q "n=\"$kw\"" && { no "keyword leaked in as a symbol name: $kw"; junk=1; }
done
[ $junk -eq 0 ] && ok "no MSL keyword leaked in as a symbol name (kernel/vertex/fragment/constant/device/threadgroup/…)"

# ── 4) NO phantom scope: `vertex Out f()` recovers as a qualified_identifier with a MISSING `::`, which
#      would publish the RETURN TYPE as a class scope (`Out::f`). qualifierOf rejects a missing separator.
printf '%s' "$MAP" | grep -q 'GalleryVertexOut::gallery_vertexSphere' \
    && { no "phantom scope published: gallery_vertexSphere claims to be a member of its return type"; } \
    || ok "no phantom scope on a qualifier-prefixed entry point (return type is not published as a class)"

# ── 5) THE ACCEPTANCE CASE: a dual-compile header's symbol is reachable from BOTH halves ───────────────
"$BIN" "$FIX" --no-cache --callers=ml_styleFor >"$TMP/callers" 2>/dev/null
C="$( cat "$TMP/callers" )"
printf '%s' "$C" | grep -q 'GalleryShaders\.metal' \
    && ok "--callers=ml_styleFor names a .metal caller (was count=0 before Metal was indexed)" \
    || { no "--callers=ml_styleFor has no .metal caller"; printf '%s\n' "$C"; }
printf '%s' "$C" | grep -q 'galleryHost\.cpp' \
    && ok "--callers=ml_styleFor still names the C++ host caller (both graphs reach the shared header)" \
    || { no "--callers=ml_styleFor lost the C++ caller"; printf '%s\n' "$C"; }
CN="$( printf '%s' "$C" | sed -n 's/.*<callers [^>]*count="\([0-9]*\)".*/\1/p' )"
[ "${CN:-0}" -ge 4 ] \
    && ok "--callers=ml_styleFor count=$CN (2 shader + 2 host)" \
    || no "--callers=ml_styleFor count=${CN:-?} (want >= 4)"

# ── 6) --uses surfaces the .metal use-sites with a call role and file:line ────────────────────────────
"$BIN" "$FIX" --no-cache --uses=ml_styleFor >"$TMP/uses" 2>/dev/null
grep -q 'role="call" p="[^"]*GalleryShaders\.metal:[0-9]' "$TMP/uses" \
    && ok "--uses=ml_styleFor reports the .metal use-sites (role=call, file:line)" \
    || { no "--uses=ml_styleFor missing .metal use-sites"; head -c 700 "$TMP/uses"; }
UN="$( sed -n 's/.*<uses [^>]*count="\([0-9]*\)".*/\1/p' "$TMP/uses" )"
if [ "${UN:-0}" -ge 4 ]; then ok "--uses=ml_styleFor count=$UN"; else no "--uses=ml_styleFor count=${UN:-?} (want >= 4)"; fi

# ── 7) shader-internal call edges resolve (not just the cross-half one) ───────────────────────────────
"$BIN" "$FIX" --no-cache --callers=gallery_falloff >"$TMP/gf" 2>/dev/null
grep -q 'gallery_fragmentSphere' "$TMP/gf" && grep -q 'gallery_prefilter' "$TMP/gf" \
    && ok "shader-internal call edges resolve (gallery_falloff <- fragment + kernel)" \
    || { no "shader-internal call edges missing"; cat "$TMP/gf"; }

# ── 8) `#import` is an include edge. The C/C++ grammar has NO #import rule (the objc grammar does), so
#      it arrives as a generic preproc_call and must still be captured — this is what physically links a
#      shader to its FX headers. `#pragma`/`#error` share that node type and must NOT become edges.
"$BIN" "$FIX" --no-cache --deps >"$TMP/deps" 2>/dev/null
tr '<' '\n' < "$TMP/deps" | grep -A3 'GalleryShaders\.metal' | grep -q 'inc t="AAPLSharedTypes\.h"' \
    && ok '#import "AAPLSharedTypes.h" became an include edge from the .metal' \
    || { no '#import did not produce an include edge'; cat "$TMP/deps"; }
printf 'int probeFn( void ) { return 1; }\n' > "$TMP/np.cpp"
mkdir -p "$TMP/np"; mv "$TMP/np.cpp" "$TMP/np/np.cpp"
printf '#pragma once\n#error nope\n#warning meh\nint probeHdr( void );\n' > "$TMP/np/np.h"
"$BIN" "$TMP/np" --no-cache --deps 2>/dev/null | grep -q '<inc ' \
    && { no "a non-#import preproc_call (#pragma/#error/#warning) leaked in as an include edge"; } \
    || ok "#pragma / #error / #warning do NOT become include edges (only #import does)"

# ── 9) bodies are the VERBATIM source: no pre-parse scrub rewrote the shader text ─────────────────────
"$BIN" "$FIX" --no-cache --expand=gallery_prefilter >"$TMP/exp" 2>/dev/null
grep -q 'kernel void gallery_prefilter' "$TMP/exp" \
    && ok "--expand returns the verbatim MSL body (the qualifier is not blanked out)" \
    || { no "--expand body text was rewritten"; head -c 600 "$TMP/exp"; }

# ── 10) determinism + G4 well-formedness + minification ───────────────────────────────────────────────
"$BIN" "$FIX" --no-cache >"$TMP/a" 2>/dev/null
"$BIN" "$FIX" --no-cache >"$TMP/b" 2>/dev/null
if cmp -s "$TMP/a" "$TMP/b"; then ok "determinism (two cold runs byte-identical)"; else no "non-deterministic on a .metal corpus"; fi
"$BIN" "$FIX" >"$TMP/w1" 2>/dev/null; "$BIN" "$FIX" >"$TMP/w2" 2>/dev/null
if cmp -s "$TMP/w1" "$TMP/w2"; then ok "determinism (warm/cached runs byte-identical)"; else no "warm run differs from itself"; fi
cmp -s "$TMP/a" "$TMP/w2" && ok "warm run matches the cold run (cache carries .metal facts correctly)" \
                          || no "warm .metal run differs from cold — cache/parserVer mismatch"
# The same warm/cold identity on the CANONICAL-ID surface specifically. The per-def `scope` field is
# CACHED, so the phantom-scope guard is an extraction change: a blob written before it was added serves
# the old `Out::f` ids warm while a cold run says `f`. That really happened mid-development (kParserVer
# 29 → 30) — pin it on the verb that shows canonical ids, not just on the map.
"$BIN" "$FIX" --no-cache --uses=ml_styleFor >"$TMP/uc" 2>/dev/null
"$BIN" "$FIX"            --uses=ml_styleFor >"$TMP/uw" 2>/dev/null
cmp -s "$TMP/uc" "$TMP/uw" && ok "warm == cold on canonical ids (--uses; the cached scope field is not stale)" \
                           || { no "warm/cold canonical-id mismatch — a cached extraction field changed without a kParserVer bump"; diff "$TMP/uc" "$TMP/uw" | head -4; }
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/a" 2>/dev/null; then ok "G4: .metal map XML well-formed"; else no "G4: malformed XML on a .metal corpus"; fi
else
    ok "xmllint unavailable — G4 skipped"
fi
if [ "$( grep -c '' "$TMP/a" )" -le 1 ]; then ok "output is minified (no stray newlines)"; else no "newlines outside CDATA"; fi

# ── 11) the user-visible language list names Metal (doc/binary agreement) ─────────────────────────────
"$BIN" --help=all 2>&1 | grep -qi 'Metal' \
    && ok "--help advertises Metal" || no "--help does not mention Metal"
grep -qi 'Metal' "$ROOT/README.md" \
    && ok "README advertises Metal" || no "README does not mention Metal"

# ── 12) MSL shapes beyond test/metalfix (generated, so the committed fixture's pins stay put) ──────────
#     A function template is a definition and its call from a kernel an edge; the three entry-point kinds are
#     definitions. KNOWN-GAP (fails on the improvement, card METAL-CONSTANT-TABLE): a file-scope `constant` table is
#     not indexed and --uses calls it external — CUDA's `__constant__` twin is indexed (cudacheck §7b).
MS="$TMP/mslshapes"; mkdir -p "$MS"
cat >"$MS/shapes.metal" <<'MSL'
#include <metal_stdlib>
using namespace metal;
constant float ms_scaleTable[4] = { 1, 2, 3, 4 };
template <typename T> T ms_clampT( T v ) { return metal::clamp( v, T(0), T(1) ); }
struct MsOut { float4 position [[position]]; };
vertex MsOut ms_vertex( uint vid [[vertex_id]] ) { MsOut o; o.position = float4( ms_clampT( 0.5 ) ); return o; }
fragment float4 ms_fragment( MsOut in [[stage_in]] ) { return in.position; }
kernel void ms_compute( device float* out [[buffer(0)]], uint gid [[thread_position_in_grid]] ) { out[gid] = ms_clampT( ms_scaleTable[gid & 3] ); }
MSL
"$BIN" "$MS" --no-cache >"$TMP/msmap" 2>/dev/null
miss=""
for sym in ms_clampT ms_vertex ms_fragment ms_compute; do grep -q "n=\"$sym\"" "$TMP/msmap" || miss="$miss $sym"; done
if [ -z "$miss" ]; then ok "template + vertex/fragment/kernel entry points are definitions"; else no "MSL definitions missing:$miss"; fi
"$BIN" "$MS" --no-cache --callers=ms_clampT >"$TMP/msc" 2>/dev/null
grep -q 'n="ms_compute"' "$TMP/msc" && grep -q 'n="ms_vertex"' "$TMP/msc" \
    && ok "--callers=ms_clampT names the kernel and the vertex function (a template call is an edge)" \
    || { no "--callers=ms_clampT lost a template call edge"; head -c 400 "$TMP/msc"; }
"$BIN" "$MS" --no-cache --uses=ms_scaleTable --legend=full >"$TMP/msu" 2>/dev/null
if ! grep -q 'n="ms_scaleTable"' "$TMP/msmap" && grep -q 'uses of="ms_scaleTable" defs="0" external="1"' "$TMP/msu"; then
    ok "KNOWN-GAP METAL-CONSTANT-TABLE: a file-scope \`constant\` table is not indexed (--uses external=1), pinned as it stands"
else
    no "the MSL \`constant\` table changed: if it is now indexed, the gap closed: update this arm and card METAL-CONSTANT-TABLE"
    head -c 400 "$TMP/msu"
fi

# ── M) THE METAL QUALIFIER MASK (src/metalmask.h) — fixture test/metalmaskfix, ONE FILE PER CONSTRUCT ────────────────
#     The defect: MSL rides the C++ grammar, which has no keyword for a stage qualifier, an address space, an attribute
#     between `template` and an explicit instantiation, or a loop/pragma/specifier macro — each leaves ERROR nodes, and a reference
#     inside one is lost (measured on two real kernel trees: 3,332 ERROR nodes in 25 of 39 .metal files; a floor of
#     4,598 in 78 of 98 Metal .h files). The repair: a Metal source whose first parse holds error bytes is re-parsed
#     with those spans masked (same length, offsets unchanged) and the second tree adopted only with strictly fewer
#     error bytes. RED on the pre-change binary: (M1) every row says degraded-parse, (M4) the header-only helper file is
#     not recognised, (M6) the loop macro's header publishes a function named `for`.
#       (M1) each construct file parses CLEAN once masked: its --skipped <h> row carries macro_blanked= and no degraded-parse
#       (M2) every kernel is still a caller of the helper it calls — one per construct, plus the reference INSIDE a loop
#            macro's header (mm_loop_bound), which blanking the header would have lost
#       (M3) KNOWN-GAP (fails on the improvement): an explicit-instantiation line (both spellings) parses clean but is
#            not a use site of the template it instantiates — the extractor records no use for that declarator, in C++ too
#       (M4) a .h is a Metal source only on Metal-ONLY evidence (marked.h: `using namespace metal`); KNOWN-GAP: helpers.h,
#            qualifiers alone with no include or attribute, keeps its first parse (review e1 G2: `constant`/`thread` words
#            are C++ identifiers too, so they are no evidence)
#       (M5) CONTROL: a C++ header using device/thread/kernel/vertex/fragment as ordinary names keeps its first parse
#       (M6) definitions unchanged: every definition is present, bodies are verbatim, no MSL keyword became a symbol
#       (M7) cold == cold, warm == cold
#       (M8) references RECOVERED (zero before): a type behind `thread`, the typedef an explicit instantiation names
#       (M9) review e1 G1: no mask may lose a call the first parse had (region.metal: `MM_ACC_TYPE const scale = f(…)`)
#       (M10) review e1 G2: control/shared.h (C++ `struct thread`, two `constant int/float` lines, first parse erroneous)
#            keeps its first parse and `thread worker(…)` stays a use of the type
MF="$ROOT/test/metalmaskfix"
"$BIN" "$MF" --no-cache --skipped --legend=compact >"$TMP/mskip" 2>/dev/null
for f in stage.metal address.metal instantiate.metal pragma.metal loop.metal specifier.metal marked.h; do
    row="$( grep -o "<h p=\"$f\"[^>]*>" "$TMP/mskip" )"
    case "$f" in marked.h) arm="M4";; *) arm="M1";; esac
    if printf '%s' "$row" | grep -q 'macro_blanked="[1-9]' && ! printf '%s' "$row" | grep -q 'degraded-parse'; then
        ok "($arm) $f parses clean once its Metal constructs are masked"
    else
        no "($arm) $f is not repaired: ${row:-no <h> row}"
    fi
done
"$BIN" "$MF" --no-cache --callers=mm_scale --legend=compact >"$TMP/mcs" 2>/dev/null
"$BIN" "$MF" --no-cache --callers=mm_bias --legend=compact >"$TMP/mcb" 2>/dev/null
"$BIN" "$MF" --no-cache --callers=mm_loop_bound --legend=compact >"$TMP/mcl" 2>/dev/null
miss=""
for sym in mm_stage_kernel mm_stage_vertex mm_stage_fragment AddressPair::mm_address_span mm_address_kernel mm_inst_typed mm_pragma_kernel mm_loop_kernel mm_helper_unpack mm_spec_apply; do
    grep -q "n=\"$sym\"" "$TMP/mcs" || miss="$miss $sym"
done
for sym in mm_address_sum mm_inst_attr mm_helper_fold mm_loop_kernel mm_pragma_kernel SpecBox::mm_spec_get; do
    grep -q "n=\"$sym\"" "$TMP/mcb" || miss="$miss $sym(bias)"
done
grep -q 'n="mm_loop_kernel"' "$TMP/mcl" || miss="$miss mm_loop_kernel(loop-header)"
if [ -z "$miss" ]; then ok "(M2) every construct's kernel is a caller of its helper (17 callers, incl. the loop-macro header's)"; else no "(M2) callers missing:$miss"; fi
"$BIN" "$MF" --no-cache --uses=mm_inst_typed --legend=compact >"$TMP/mut" 2>/dev/null; rcut=$?
"$BIN" "$MF" --no-cache --uses=mm_inst_attr --legend=compact >"$TMP/mua" 2>/dev/null; rcua=$?
# premise: both queries answered (a failed query has no use sites either, and would read as the gap pinned below)
nU="$( cat "$TMP/mut" "$TMP/mua" | grep -o '<uses schema=' | grep -c . )"
if [ "$rcut" = 0 ] && [ "$rcua" = 0 ] && [ "$nU" = 2 ]; then ok "(M3) premise: both --uses queries exit 0 with a <uses> answer ($nU)"
else no "(M3) premise: --uses exit $rcut/$rcua, <uses> answers $nU of 2 — the missing-site arm below would pass on a failed query"; fi
miss=""
for line in 16 17; do grep -q "instantiate\.metal:$line\"" "$TMP/mut" || miss="$miss mm_inst_typed:$line"; done
for line in 26 27; do grep -q "instantiate\.metal:$line\"" "$TMP/mua" || miss="$miss mm_inst_attr:$line"; done
if [ "$miss" = " mm_inst_typed:16 mm_inst_typed:17 mm_inst_attr:26 mm_inst_attr:27" ]; then
    ok "(M3) KNOWN-GAP METAL-INSTANTIATION-USE: the four explicit-instantiation lines parse clean (M1) but are not use sites, pinned as it stands"
else
    no "(M3) the explicit-instantiation use sites changed (still missing:${miss:- none}): if they are now listed the gap closed: update this arm"
fi
row="$( grep -o '<h p="helpers\.h"[^>]*>' "$TMP/mskip" )"
if printf '%s' "$row" | grep -q 'why="degraded-parse"' && ! printf '%s' "$row" | grep -q 'macro_blanked'; then
    ok "(M4) KNOWN-GAP METAL-HEADER-NO-MARKER: helpers.h (qualifiers only, no Metal-only evidence) keeps its first parse"
else
    no "(M4) helpers.h was masked without Metal-only evidence, or lost its row: ${row:-no <h> row}"
fi
row="$( grep -o '<h p="control/host\.h"[^>]*>' "$TMP/mskip" )"
if printf '%s' "$row" | grep -q 'why="degraded-parse" err="1"' && ! printf '%s' "$row" | grep -q 'macro_blanked'; then
    ok "(M5) control/host.h (C++ using the same words as names) keeps its first parse: err=1, no macro_blanked"
else
    no "(M5) the control header was masked or its error count moved: ${row:-no <h> row}"
fi
"$BIN" "$MF" --no-cache >"$TMP/mmap" 2>/dev/null
miss=""
for sym in mm_scale mm_bias mm_stage_kernel mm_stage_vertex mm_stage_fragment mm_address_span mm_address_sum mm_address_kernel mm_inst_typed mm_inst_attr \
           mm_pragma_kernel mm_loop_bound mm_loop_kernel mm_spec_apply mm_spec_get mm_spec_fold mm_helper_unpack mm_helper_fold mm_host_start mm_host_broken; do
    grep -q "n=\"$sym\"" "$TMP/mmap" || miss="$miss $sym"
done
for kw in kernel vertex fragment constant threadgroup for; do   # `for`: the loop macro's header used to publish a fn named `for`
    grep -q "n=\"$kw\"" "$TMP/mmap" && miss="$miss keyword:$kw"
done
"$BIN" "$MF" --no-cache --expand=mm_address_kernel >"$TMP/mexp" 2>/dev/null
grep -q 'kernel void mm_address_kernel' "$TMP/mexp" || miss="$miss verbatim:kernel-qualifier"
grep -q 'device const  char   \* src' "$TMP/mexp" || miss="$miss verbatim:device-parameter"
grep -q 'device const float \* psrc = (device const float \*) (src + gid.x);' "$TMP/mexp" || miss="$miss verbatim:device-cast"
"$BIN" "$MF" --no-cache --expand=mm_loop_kernel >"$TMP/mexl" 2>/dev/null
grep -q 'MM_FOR_UNROLL (short i = 0; i < mm_loop_bound(args.count); ++i)' "$TMP/mexl" || miss="$miss verbatim:loop-macro"
if [ -z "$miss" ]; then ok "(M6) all 20 definitions present, bodies verbatim (qualifiers and the loop macro as written), no keyword symbol"; else no "(M6)$miss"; fi
# (M8) RECOVERED REFERENCES — zero on the pre-change binary: the type behind a `thread` local (`thread AddressPair pair;`)
#      and the typedef each explicit instantiation names (`template [[host_name(…)]] kernel mm_inst_typed_t …;`, two lines).
"$BIN" "$MF" --no-cache --uses=AddressPair --legend=compact >"$TMP/mup" 2>/dev/null
"$BIN" "$MF" --no-cache --uses=mm_inst_typed_t --legend=compact >"$TMP/mui" 2>/dev/null
if grep -q 'address\.metal:30"' "$TMP/mup" && grep -q 'instantiate\.metal:16"' "$TMP/mui" && grep -q 'instantiate\.metal:17"' "$TMP/mui"; then
    ok "(M8) references recovered: AddressPair at address.metal:30, mm_inst_typed_t at instantiate.metal:16 and :17"
else
    no "(M8) a reference inside a former ERROR region is not recorded"; grep -o '<uses [^>]*>' "$TMP/mup" "$TMP/mui"
fi
# (M9) the region rule: both call lines of mm_region_kernel stay, and the macro keeps its type use on line 7
#      (a caller row may carry attributes between p= and sites_at=, e.g. the caller's end line e= since #1057's caller range)
"$BIN" "$MF" --no-cache --callers=mm_region_helper --legend=compact >"$TMP/mrg" 2>/dev/null
"$BIN" "$MF" --no-cache --uses=MM_ACC_TYPE --legend=compact >"$TMP/mru" 2>/dev/null
if grep -q 'n="mm_region_kernel" p="region\.metal:5"[^>]* sites_at="6 7"' "$TMP/mrg" && grep -q 'region\.metal:7"' "$TMP/mru"; then
    ok "(M9) no call lost to a mask: mm_region_kernel calls mm_region_helper at 6 and 7, MM_ACC_TYPE used at 7"
else
    no "(M9) a mask lost a call or a type use the first parse had"; grep -o '<s [^>]*mm_region_kernel[^>]*>' "$TMP/mrg"; grep -o 'region\.metal:[0-9]*' "$TMP/mru" | sort -u
fi
# (M10) premise: shared.h's first parse holds an error (degraded-parse), so the mask WAS tried; it must be refused
row="$( grep -o '<h p="control/shared\.h"[^>]*>' "$TMP/mskip" )"
"$BIN" "$MF" --no-cache --uses=thread --legend=compact >"$TMP/mut2" 2>/dev/null
if printf '%s' "$row" | grep -q 'why="degraded-parse" err="[1-9]' && ! printf '%s' "$row" | grep -q 'macro_blanked' \
   && grep -q 'control/shared\.h:13"' "$TMP/mut2"; then
    ok "(M10) control/shared.h (no Metal-only evidence, erroneous first parse) is not masked; thread worker(…) stays a type use"
else
    no "(M10) control/shared.h was masked or lost its thread use: ${row:-no <h> row}"
fi
"$BIN" "$MF" --no-cache >"$TMP/mmap2" 2>/dev/null
"$BIN" "$MF" >"$TMP/mw1" 2>/dev/null; "$BIN" "$MF" >"$TMP/mw2" 2>/dev/null
if [ -s "$TMP/mmap" ] && grep -q 'n="mm_scale"' "$TMP/mmap" && cmp -s "$TMP/mmap" "$TMP/mmap2" && cmp -s "$TMP/mmap" "$TMP/mw2"; then ok "(M7) cold == cold and warm == cold on the mask fixture"; else no "(M7) the mask fixture is not deterministic or its warm read differs"; fi

[ $fail -eq 0 ] && echo "metalcheck: ALL PASS" || echo "metalcheck: FAILURES"
exit $fail
