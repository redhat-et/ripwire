#!/usr/bin/env bash
# cacheidentitycheck.sh — the INDEX-IDENTITY disclosure contract: ripwire must say, in a user-visible
# surface, which extraction identity this binary carries and whether the cache artifact a run would
# consume is usable BY THIS BINARY — and when it is not, WHICH guard refused it.
#
# THE DEFECT THIS GATE EXISTS FOR (measured on db6a416d, harvest-B lane R3).
# `src/ingest_cache.h`'s CacheFrame comment states the fusion in its own words: *"`ok == false` means
# 'there is no usable cache here' FOR EVERY REASON — absent, wrong shape, foreign version/parserVer/arch,
# torn, or a table that failed its checksum or its bounds."* Twelve distinct refusals collapse into one
# bool, and NONE of them reaches the user:
#   - `kCacheVersion` (15), `kParserVer` (77) and `kArtifactArch` are INTERNAL. `--doctor`, `--help` and the
#     map header name none of them, so there is no index-version contract a consumer can pin or compare —
#     the codanna half of harvest-B card C3.
#   - `ripwire DIR --cache=/does/not/exist` exits 0, prints NOTHING on either stream, and emits output
#     byte-identical to a run with a valid artifact. The `--index-out` -> `--cache=` CI workflow that
#     `--help` recommends therefore has no way to verify the artifact was used at all — the cocoindex half
#     ("only re-indexes changed files" as a CONTRACT rather than an implementation detail).
#   - the version/parserVer/arch refusals do speak, but only through DISCLOSE, which
#     `src/infra/Diagnostics.h` compiles to `do { } while (0)` under NDEBUG. Every binary `install.sh`
#     produces is `-DCMAKE_BUILD_TYPE=Release`, so on the binary users actually run the refusal is
#     COMPLETELY silent. `test/portablecachecheck.sh`'s own header already names this failure mode as the
#     thing that "defeats the entire point of a COMMITTED cache artifact" — it fixed the hit, not the
#     disclosure of the miss.
#
# WHAT THIS GATE DOES *NOT* RE-LITIGATE. `docs/EVALS.md` "card A3" REJECTED a freshness attribute on the
# CLI map root, with a measurement: the CLI re-crawls every invocation, warm output is asserted
# byte-identical to cold, so nothing varying with cache state may be emitted on stdout. Arm (F) below
# asserts that rejection is still in force. This gate is about a DIFFERENT question that A3 did not
# cover: not "does the index still describe the tree" (re-validated per invocation, per A3) but "can this
# binary read the artifact you handed it at all, and if not, which guard said no".
#
# FAMILY, NOT INSTANCE (lane-brief rule 4). The family is every refusal branch inside
# `openCacheFrame()`. Arm (C)'s first question is "which member is missing from this list?": it counts the
# refusal sites in the source and requires the reason vocabulary to cover each one, so a new guard added
# later without a reason label goes RED here rather than silently rejoining the fused bool.
#
# Usage:
#   bash test/cacheidentitycheck.sh
#   RIPWIRE_BIN=asan/ripwire bash test/cacheidentitycheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check; prints ALL PASS on success.
# Does NOT edit regression.sh.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" cacheidentitycheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required (blob doctoring)"; exit 2; }

echo "cacheidentitycheck: BIN=$BIN  TMP=$TMP"

CACHE_SRC="$ROOT/src/ingest_cache.h"
DOCTOR_SRC="$ROOT/src/verbs_doctor.h"
[ -f "$CACHE_SRC" ]  || { echo "missing $CACHE_SRC"; exit 2; }
[ -f "$DOCTOR_SRC" ] || { echo "missing $DOCTOR_SRC"; exit 2; }

# A private TMPDIR so the AUTO blob this gate reasons about is this gate's own, never the developer's
# warm per-user cache (which another ripwire process may rewrite mid-run).
export TMPDIR="$TMP/tmpdir"
mkdir -p "$TMPDIR"

FIXTURE="$TMP/tree"
mkdir -p "$FIXTURE"
printf 'int alphaaa( int x ) { return x + 1; }\nint caller( void ) { return alphaaa( 2 ); }\n' > "$FIXTURE/a.c"
printf 'int betaaaa( int x ) { return x + 2; }\n' > "$FIXTURE/b.c"

# The row every arm below reads. Kept as a function so a missing row fails LOUDLY (empty string) instead
# of silently matching an empty grep. Split on '<' (never on '/' or '>' — attribute VALUES here carry
# filesystem paths, and the legend carries both characters); escapeXml guarantees no '<' inside a value.
row(){ tr '<' '\n' < "$1" | grep '^c n="index-cache"' | head -1; }
attr(){ printf '%s' "$2" | grep -o " $1=\"[^\"]*\"" | head -1 | sed "s/^ $1=\"//; s/\"$//"; }
# The leading legend comment: everything before the <doctor root.
legend(){ sed 's/<doctor .*//' "$1" | head -c 20000; }

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (A) THE ROW EXISTS — --doctor carries an index-cache check at all, and doctor's own checks= denominator
#     counts it (a row that does not move the denominator is a row half the parsers will never see).
# ════════════════════════════════════════════════════════════════════════════════════════════════════
# L1 (2026-09-19): the CLI default legend is compact; (A) reads the full-posture root shape and (C) the FULL legend's prose, so this run asks for it.
"$BIN" "$FIXTURE" --doctor --legend=full > "$TMP/doc_auto.xml" 2> "$TMP/doc_auto.err"
R_AUTO="$( row "$TMP/doc_auto.xml" )"
if [ -n "$R_AUTO" ]; then
    ok "(A) --doctor emits <c n=\"index-cache\">"
else
    no "(A) --doctor emits NO index-cache row — the extraction identity that decides every artifact reuse has no user-visible surface"
fi

CHECKS="$( grep -o '<doctor checks="[0-9]*"' "$TMP/doc_auto.xml" | head -1 | grep -o '[0-9]*' )"
ROWS="$( grep -o '<c n="' "$TMP/doc_auto.xml" | wc -l | tr -d ' ' )"
if [ -n "$CHECKS" ] && [ "$CHECKS" = "$ROWS" ]; then
    ok "(A) checks=\"$CHECKS\" equals the emitted row count ($ROWS) — the new row is inside the denominator"
else
    no "(A) checks=\"${CHECKS:-?}\" disagrees with the emitted row count ($ROWS)"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (B) IDENTITY IS DERIVED, NOT PINNED — the emitted numbers must equal the SOURCE constants. Pinning
#     literals here would make the gate agree with a stale mirror; deriving makes a forgotten bump red.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
SRC_CACHEVER="$( grep -o 'kCacheVersion *= *[0-9]*' "$CACHE_SRC" | head -1 | grep -o '[0-9]*$' )"
SRC_PARSERVER="$( grep -o 'kParserVer *= *[0-9]*' "$CACHE_SRC" | head -1 | grep -o '[0-9]*$' )"
# The BUILD's extraction identity: kBuildParserVer, read as BIN was compiled (test/lib/optgrammar.py). It is kParserVer
# itself in a default build. In one with an optional grammar (-DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON) it must be DERIVED from
# kParserVer (kParserVer + quality::kSvIdentityOffset), so a common extraction bump on main moves it too: a pinned literal
# (round 1's 438) let an ON binary at kParserVer 437 accept a blob an ON binary at 436 wrote (CodeRabbit 4990586379).
SRC_KPARSERVER="$SRC_PARSERVER"
BUILDVER_LINE="$( python3 -I "$ROOT/test/lib/optgrammar.py" source "$BIN" "$CACHE_SRC" | grep -o 'kBuildParserVer = [^;]*;' | head -1 )"
case "$BUILDVER_LINE" in
    'kBuildParserVer = kParserVer;') ;;
    'kBuildParserVer = kParserVer + quality::kSvIdentityOffset;')
        SV_OFFSET="$( python3 -I "$ROOT/test/lib/optgrammar.py" svoffset "$ROOT/src/quality.h" )"
        if [ -n "$SV_OFFSET" ] && [ "$SV_OFFSET" -gt 0 ] && [ -n "$SRC_KPARSERVER" ] && [ "$SRC_KPARSERVER" -lt "$SV_OFFSET" ]; then
            SRC_PARSERVER=$(( SRC_KPARSERVER + SV_OFFSET ))
            ok "(B0) this build's kBuildParserVer is DERIVED from kParserVer: $SRC_KPARSERVER + kSvIdentityOffset $SV_OFFSET = $SRC_PARSERVER (moves with every kParserVer bump, never meets a default identity)"
        else
            no "(B0) could not read quality.h's kSvIdentityOffset (got '${SV_OFFSET:-nothing}') above kParserVer ($SRC_KPARSERVER)"; SRC_PARSERVER=""
        fi ;;
    'kBuildParserVer = '[0-9]*';')
        no "(B0) this build's kBuildParserVer is a pinned literal ($BUILDVER_LINE): it does not move when kParserVer does, so an ON cache outlives a common extraction change"
        SRC_PARSERVER="$( printf '%s' "$BUILDVER_LINE" | grep -o '[0-9][0-9]*' )" ;;
    *) no "(B) could not read this build's kBuildParserVer from src/ingest_cache.h (got '${BUILDVER_LINE:-nothing}')"; SRC_PARSERVER="" ;;
esac
# kArtifactArch = (big-endian ? 1 : 0) | (sizeof(void*) << 1) — computed the same way the header does.
SRC_ARCH="$( python3 -c 'import sys,struct;print((1 if sys.byteorder=="big" else 0) | (struct.calcsize("P") << 1))' )"

G_CACHEVER="$( attr cache_version "$R_AUTO" )"
G_LEAN="$(     attr parser_ver_lean "$R_AUTO" )"
G_RICH="$(     attr parser_ver_rich "$R_AUTO" )"
G_ARCH="$(     attr artifact_arch "$R_AUTO" )"

if [ -n "$SRC_CACHEVER" ] && [ "$G_CACHEVER" = "$SRC_CACHEVER" ]; then
    ok "(B) cache_version=\"$G_CACHEVER\" matches src/ingest_cache.h's kCacheVersion"
else
    no "(B) cache_version=\"${G_CACHEVER:-<absent>}\" != kCacheVersion (${SRC_CACHEVER:-?}) — the index-version contract is unstated or wrong"
fi
if [ -n "$SRC_PARSERVER" ] && [ "$G_LEAN" = "$SRC_PARSERVER" ]; then
    ok "(B) parser_ver_lean=\"$G_LEAN\" matches this build's kBuildParserVer (kParserVer=$SRC_KPARSERVER)"
else
    no "(B) parser_ver_lean=\"${G_LEAN:-<absent>}\" != kParserVer (${SRC_PARSERVER:-?})"
fi
# ONE-PARSE (kCacheVersion 56): one blob family, so the rich class carries the same stamp (it was kParserVer + 1).
if [ -n "$SRC_PARSERVER" ] && [ "$G_RICH" = "$SRC_PARSERVER" ]; then
    ok "(B) parser_ver_rich=\"$G_RICH\" matches this build's kBuildParserVer (one blob family since format 56)"
else
    no "(B) parser_ver_rich=\"${G_RICH:-<absent>}\" != kParserVer (${SRC_PARSERVER:-?})"
fi
if [ "$G_ARCH" = "$SRC_ARCH" ]; then
    ok "(B) artifact_arch=\"$G_ARCH\" matches this host's (endianness | sizeof(void*)<<1)"
else
    no "(B) artifact_arch=\"${G_ARCH:-<absent>}\" != $SRC_ARCH"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (C) FAMILY COMPLETENESS — "which member is missing from this list?". Every refusal branch inside
#     openCacheFrame() must carry a reason label, and every label must be named in doctor's legend so a
#     reader can decode the value without the source. Counted from the SOURCE, never pinned.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
FRAME_BODY="$TMP/openCacheFrame.txt"
awk '/^inline CacheFrame openCacheFrame\(/{f=1} f{print} f&&/^}$/{exit}' "$CACHE_SRC" > "$FRAME_BODY"
SITES="$( grep -c 'return frame;' "$FRAME_BODY" )"
LABELLED="$( grep -c 'frame.reason *= *CacheReject::' "$FRAME_BODY" )"
# The last `return frame;` is the SUCCESS return (frame.ok = true), so refusals = sites - 1.
REFUSALS=$(( SITES - 1 ))
if [ "$SITES" -ge 2 ] && [ "$LABELLED" -eq "$REFUSALS" ]; then
    ok "(C) every one of openCacheFrame()'s $REFUSALS refusal branches sets a CacheReject reason ($LABELLED labelled)"
else
    no "(C) openCacheFrame() has $REFUSALS refusal branches but only $LABELLED carry a CacheReject reason — a refusal is still collapsing into the fused bool"
fi

# The vocabulary as the ENUM declares it, vs the vocabulary the legend documents. Neither may exceed the
# other: an undocumented value is unreadable, a documented-but-unreachable value is a false promise.
ENUM_VALS="$( awk '/enum class CacheReject/{f=1} f{print} f&&/};/{exit}' "$CACHE_SRC" \
              | grep -o 'reason="[a-z-]*"' | sed 's/reason="//; s/"//' | sort -u )"
LEGEND_ALL="$( legend "$TMP/doc_auto.xml" )"
missing_doc=""
for v in $ENUM_VALS; do
    printf '%s' "$LEGEND_ALL" | grep -q "$v" || missing_doc="$missing_doc $v"
done
if [ -n "$ENUM_VALS" ] && [ -z "$missing_doc" ]; then
    ok "(C) every CacheReject value is named in doctor's legend ($( printf '%s' "$ENUM_VALS" | tr '\n' ' ' ))"
else
    no "(C) CacheReject values missing from doctor's legend:${missing_doc:- <no enum found in source>}"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (D) PER-REASON FIXTURES — each doctored artifact must be refused with the RIGHT name. A gate that only
#     asserted "unusable" would pass on a single fused reason and buy nothing over the bool it replaces.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
"$BIN" "$FIXTURE" --index-out="$TMP/idx" >/dev/null 2>&1
GOOD="$TMP/idx.lean.ripwirecache"
RICH="$TMP/idx.rich.ripwirecache"
if [ -s "$GOOD" ] && [ -s "$RICH" ]; then
    ok "(D) --index-out produced both families to doctor"
else
    no "(D) --index-out produced no artifact — cannot run the per-reason fixtures"
fi

doctor_reason(){                     # $1 = artifact path -> the lean verdict for it
    "$BIN" "$FIXTURE" --cache="$1" --doctor > "$TMP/d.xml" 2>/dev/null
    attr lean "$( row "$TMP/d.xml" )"
}
expect(){                            # $1 = label  $2 = artifact  $3 = expected reason
    got="$( doctor_reason "$2" )"
    if [ "$got" = "$3" ]; then
        ok "(D) $1 -> lean=\"$3\""
    else
        no "(D) $1 -> lean=\"${got:-<absent>}\", expected \"$3\""
    fi
}

cp "$GOOD" "$TMP/f_ok.bin"
expect "a valid same-binary lean artifact" "$TMP/f_ok.bin" "ok"
expect "a path with no file at it"         "$TMP/nothing_here.bin" "absent"
mkdir -p "$TMP/f_dir.bin"
expect "a directory"                       "$TMP/f_dir.bin" "not-regular"
head -c 8 "$GOOD" > "$TMP/f_short.bin"
expect "a file too short to hold a frame"  "$TMP/f_short.bin" "truncated"
cp "$FIXTURE/a.c" "$TMP/f_notcache.bin"
expect "some other file entirely"          "$TMP/f_notcache.bin" "not-a-cache"

patch_u32(){ python3 -c "
import struct,sys,shutil
shutil.copyfile(sys.argv[1], sys.argv[2])
b=bytearray(open(sys.argv[2],'rb').read())
b[int(sys.argv[3]):int(sys.argv[3])+4]=struct.pack('<I', int(sys.argv[4]))
open(sys.argv[2],'wb').write(bytes(b))
" "$1" "$2" "$3" "$4"; }

patch_u32 "$GOOD" "$TMP/f_ver.bin" 4 $(( SRC_CACHEVER - 1 ))
expect "a blob of an older kCacheVersion" "$TMP/f_ver.bin" "format-version"

patch_u32 "$GOOD" "$TMP/f_parser.bin" 8 $(( SRC_PARSERVER - 3 ))
expect "a blob of an older kParserVer"    "$TMP/f_parser.bin" "parser-version"

python3 -c "
import sys,shutil
shutil.copyfile(sys.argv[1], sys.argv[2])
b=bytearray(open(sys.argv[2],'rb').read()); b[12]=(b[12]^1)   # flip the endianness bit
open(sys.argv[2],'wb').write(bytes(b))
" "$GOOD" "$TMP/f_arch.bin"
expect "a foreign-arch blob" "$TMP/f_arch.bin" "artifact-arch"

python3 -c "
import sys,shutil
shutil.copyfile(sys.argv[1], sys.argv[2])
b=bytearray(open(sys.argv[2],'rb').read()); b[-1]^=0xFF       # damage the trailer's tableSum
open(sys.argv[2],'wb').write(bytes(b))
" "$GOOD" "$TMP/f_sum.bin"
expect "a damaged header+table checksum" "$TMP/f_sum.bin" "checksum"

# ONE-PARSE (kCacheVersion 56): the two --index-out files are one blob family, so either serves both verb classes. Until 56
# a team that committed only one family got no warm hit on the verbs the other served, and this row named the mismatch.
"$BIN" "$FIXTURE" --cache="$RICH" --doctor > "$TMP/d_rich.xml" 2>/dev/null
RR="$( row "$TMP/d_rich.xml" )"
if [ "$( attr lean "$RR" )" = "ok" ] && [ "$( attr rich "$RR" )" = "ok" ] && cmp -s "$GOOD" "$RICH"; then
    ok "(D) the rich --index-out artifact reads lean=\"ok\" rich=\"ok\", and the two --index-out files are the same bytes (one family)"
else
    no "(D) the rich artifact reads lean=\"$( attr lean "$RR" )\" rich=\"$( attr rich "$RR" )\" (expected ok / ok), or the two --index-out files differ"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (D2) #334 — A REFUSED VERSION NAMES BOTH NUMBERS. A Windows tester alternating 0.6.2 and 0.6.3 on one tree saw
#      `format-version — not used` on every CLI run: the auto blob's path was keyed by root and verb class only, so a
#      blob another build wrote was refused and rewritten every time. (D3) below proves the path is now keyed by build
#      too; this arm doctors THIS build's own auto blob in place (a hand-copied foreign file), so the refusal still
#      fires: the notice must name both numbers, and the next run must be a real hit.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
TH="$TMP/thrash"; mkdir -p "$TH"; cp "$FIXTURE"/*.c "$TH/"
"$BIN" "$TH" >/dev/null 2>&1
AUTO="$( find "$TMPDIR" -name 'ripwire-*-c*p*.bin' -newer "$TH/a.c" 2>/dev/null | grep -E '/ripwire-[0-9a-f]{16}-c[0-9]+p[0-9]+\.bin$' | head -1 )"
if [ -n "$AUTO" ]; then
    ok "(D2) a cold run wrote the auto blob"
else
    no "(D2) no auto blob after a cold run"
fi
if [ -n "$AUTO" ]; then
    patch_u32 "$AUTO" "$TMP/th_other.bin" 4 $(( SRC_CACHEVER - 1 )) && cp "$TMP/th_other.bin" "$AUTO"
    RIPWIRE_CACHE_STATS=1 "$BIN" "$TH" 2>"$TMP/th1.err" >/dev/null
    grep -qF "format-version — not used; this run parses from source and rewrites it (blob format $(( SRC_CACHEVER - 1 )), this binary $SRC_CACHEVER: another ripwire build wrote it" "$TMP/th1.err" \
        && ok "(D2) a blob another build wrote is refused with both format numbers on the line" \
        || no "(D2) the refusal does not name the blob's format and this binary's: $( grep -m1 'not used' "$TMP/th1.err" )"
    RIPWIRE_CACHE_STATS=1 "$BIN" "$TH" 2>"$TMP/th2.err" >/dev/null
    reused="$( sed -n 's/.*cache-stats reparsed=0 reused=\([0-9]*\) .*/\1/p' "$TMP/th2.err" | head -1 )"
    { ! grep -q 'not used' "$TMP/th2.err" && [ "${reused:-0}" -ge 2 ]; } \
        && ok "(D2) the next run of this build reuses the blob it rewrote (reparsed=0 reused=$reused, no 'not used')" \
        || no "(D2) the next run did not reuse the rewritten blob: $( grep -m1 'cache' "$TMP/th2.err" )"
    patch_u32 "$AUTO" "$TMP/th_parser.bin" 8 $(( SRC_PARSERVER - 3 )) && cp "$TMP/th_parser.bin" "$AUTO"
    RIPWIRE_CACHE_STATS=1 "$BIN" "$TH" 2>"$TMP/th3.err" >/dev/null
    grep -qF "parser-version — not used; this run parses from source and rewrites it (blob parser $(( SRC_PARSERVER - 3 )), this binary $SRC_PARSERVER: another ripwire build wrote it" "$TMP/th3.err" \
        && ok "(D2) a parser-version refusal names both parser numbers too" \
        || no "(D2) the parser-version refusal does not name both numbers: $( grep -m1 'not used' "$TMP/th3.err" )"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (D3) #334 follow-up — THE AUTO NAME IS KEYED BY BUILD, so two builds alternating on one tree both stay warm.
#      Red on the pre-change binary: its auto name is `ripwire-<rootKey>-lean.bin` for every build, so "another
#      build's blob" sits at the very path this build reads, and every round below re-parses (reparsed=N reused=0).
#      "Another build" is simulated the way it really lands: this build's blob with the header stamp of another
#      format, written FLAT (resolveCacheBlobPath uses a flat blob before its shard) under the name THAT build would
#      write — this binary's own name with the other format in its tag, and the pre-tag name every release up to
#      0.6.4 writes. Each round re-plants both, as the other build's own run would.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
TK="$TMP/buildkey"; mkdir -p "$TK"; cp "$FIXTURE"/*.c "$TK/"
"$BIN" "$TK" >/dev/null 2>&1
"$BIN" "$TK" --doctor > "$TMP/tk_doc.xml" 2>/dev/null
TK_LEAN="$( attr lean_path "$( row "$TMP/tk_doc.xml" )" )"
TK_RICH="$( attr rich_path "$( row "$TMP/tk_doc.xml" )" )"
TK_LB="$( basename "${TK_LEAN:-none}" )"
TK_RB="$( basename "${TK_RICH:-none}" )"
printf '%s' "$TK_LB" | grep -qE "^ripwire-[0-9a-f]{16}-c${SRC_CACHEVER}p${SRC_PARSERVER}\.bin\$" \
    && ok "(D3) the auto name carries this build's tag: $TK_LB" \
    || no "(D3) the auto name '$TK_LB' does not carry c${SRC_CACHEVER}p${SRC_PARSERVER} — another format would read and rewrite this path"
[ "$TK_RB" = "$TK_LB" ] \
    && ok "(D3) both verb classes name the one blob (ONE-PARSE): $TK_RB" \
    || no "(D3) the rich class names '$TK_RB', not the one blob '$TK_LB'"
if [ -f "$TK_LEAN" ]; then
    TK_KEY="$( printf '%s' "$TK_LB" | sed -E 's/^ripwire-([0-9a-f]{16})-.*/\1/' )"
    TK_FLAT="$( dirname "$( dirname "$TK_LEAN" )" )"       # the cache dir: <dir>/<2-hex shard>/<name>
    TK_OTHER="$TK_FLAT/$( printf '%s' "$TK_LB" | sed -E "s/-c${SRC_CACHEVER}p${SRC_PARSERVER}\.bin\$/-c$(( SRC_CACHEVER - 1 ))p${SRC_PARSERVER}.bin/" )"
    TK_LEGACY="$TK_FLAT/ripwire-$TK_KEY-lean.bin"
    patch_u32 "$TK_LEAN" "$TMP/tk_foreign.bin" 4 $(( SRC_CACHEVER - 1 ))
    tk_hits=0
    for round in 1 2 3; do
        cp "$TMP/tk_foreign.bin" "$TK_OTHER"; cp "$TMP/tk_foreign.bin" "$TK_LEGACY"       # the other builds ran
        RIPWIRE_CACHE_STATS=1 "$BIN" "$TK" 2>"$TMP/tk_$round.err" >/dev/null
        st="$( grep -o 'cache-stats reparsed=[0-9]* reused=[0-9]* files=[0-9]*' "$TMP/tk_$round.err" | head -1 )"
        if ! grep -q 'not used' "$TMP/tk_$round.err" && [ "$st" = "cache-stats reparsed=0 reused=2 files=2" ]; then
            tk_hits=$(( tk_hits + 1 ))
        else
            printf '          round %s: %s %s\n' "$round" "${st:-no cache-stats line}" "$( grep -m1 'not used' "$TMP/tk_$round.err" )"
        fi
    done
    [ "$tk_hits" -eq 3 ] \
        && ok "(D3) alternating with two other builds' blobs, every round of this build is a full hit (reparsed=0 reused=2, 3 of 3)" \
        || no "(D3) only $tk_hits of 3 rounds reused this build's blob — builds alternating on one tree still re-parse"
    { cmp -s "$TMP/tk_foreign.bin" "$TK_OTHER" && cmp -s "$TMP/tk_foreign.bin" "$TK_LEGACY"; } \
        && ok "(D3) this build left the other builds' blobs byte-identical (neither read-and-rewritten)" \
        || no "(D3) this build rewrote another build's blob — the next run of that build pays a full parse"
else
    no "(D3) --doctor's lean_path '$TK_LEAN' is not a file after a cold run — cannot test build keying"
fi

# (D3) an explicit --cache=PATH is the user's file and keeps the user's name: no tag is added or looked for.
"$BIN" "$TK" --cache="$TMP/named.ripwirecache" >/dev/null 2>&1
{ [ -f "$TMP/named.ripwirecache" ] && [ -z "$( find "$TMP" -maxdepth 1 -name 'named.ripwirecache?*' 2>/dev/null )" ]; } \
    && ok "(D3) --cache=PATH writes exactly the file the user named (not build-keyed)" \
    || no "(D3) --cache=PATH did not write the named file verbatim"

# (D3) the #334 review, M1 — ONE --cache file shared by a lean verb and a rich verb of THIS build. Until format 56 the two
#      classes stamped different parser numbers and each refused the other's file; since ONE-PARSE every record is the
#      rich one, so the class switch is a full hit both ways and prints no refusal.
rm -f "$TMP/shared.ripwirecache"
"$BIN" "$TK" --cache="$TMP/shared.ripwirecache" >/dev/null 2>&1
RIPWIRE_CACHE_STATS=1 "$BIN" "$TK" --cache="$TMP/shared.ripwirecache" --for=alphaaa >/dev/null 2>"$TMP/m1_rich.err"   # status: the cache-stats line is the verdict; a failed run prints none and the M1 arms below FAIL
RIPWIRE_CACHE_STATS=1 "$BIN" "$TK" --cache="$TMP/shared.ripwirecache" >/dev/null 2>"$TMP/m1_lean.err"   # status: the cache-stats line is the verdict; a failed run prints none and the M1 arms below FAIL
for k in rich lean; do
    st="$( grep -o 'cache-stats reparsed=[0-9]* reused=[0-9]* files=[0-9]*' "$TMP/m1_$k.err" | head -1 )"
    { ! grep -q 'not used' "$TMP/m1_$k.err" && [ "$st" = "cache-stats reparsed=0 reused=2 files=2" ]; } \
        && ok "(D3) a $k run over the other class's --cache file is a full hit, no refusal ($st)" \
        || no "(D3) a $k run over the other class's --cache file did not share it: ${st:-no cache-stats line} $( grep -m1 'not used' "$TMP/m1_$k.err" )"
done
# (D3) OPENCLAW-SNAP (warm snapshot v19) — the one --cache file names ONE warm snapshot for both classes too: the snapshot is
#      named after the blob's identity and the configuration, no longer the verb class. Red before v19: two files, one per
#      class. Its own TMPDIR, so the census counts this arm's snapshots alone; the racy rule (warmsnap.h kRacySlackNs)
#      records nothing keyed on a file younger than two seconds, hence the wait.
TS="$TMP/snapshare"; mkdir -p "$TS/tmp"; cp "$FIXTURE"/*.c "$TS/"; sleep 3
TMPDIR="$TS/tmp/" "$BIN" "$TS" --cache="$TMP/snapshare.ripwirecache" >/dev/null 2>&1               # status: the file census below is the verdict
TMPDIR="$TS/tmp/" "$BIN" "$TS" --cache="$TMP/snapshare.ripwirecache" --for=alphaaa >/dev/null 2>&1   # status: as above
nsnap="$( find "$TS/tmp" -type f -name 'ripwire-warmsnap-*' ! -name '*.tmp.*' 2>/dev/null | wc -l | tr -d ' ' )"
[ "$nsnap" = 1 ] && ok "(D3) a lean and a rich run over one --cache file share ONE warm snapshot" \
    || no "(D3) a lean and a rich run over one --cache file left $nsnap warm snapshot file(s), expected one"

# (D3) the #334 review, N1 — the advice follows WHO named the file. An AUTOMATIC blob carries this build's own name, so
#      another parser stamp there means a hand-copied file; "two builds alternating on one cache file" would be advice
#      about a flag the user never passed.
if [ -f "$TK_LEAN" ]; then
    patch_u32 "$TK_LEAN" "$TMP/tk_rich_stamp.bin" 8 $(( SRC_PARSERVER + 1 )) && cp "$TMP/tk_rich_stamp.bin" "$TK_LEAN"
    rm -f "$TK_OTHER" "$TK_LEGACY"
    "$BIN" "$TK" >/dev/null 2>"$TMP/n1_auto.err"
    grep -qF "parser-version — not used; this run parses from source and rewrites it (blob parser $(( SRC_PARSERVER + 1 )), this binary $SRC_PARSERVER: another ripwire build wrote it; an automatic cache file holds that only when copied in by hand)" "$TMP/n1_auto.err" \
        && ok "(D3) on an automatic blob the parser-stamp refusal says 'copied in by hand', not '--cache' advice" \
        || no "(D3) the automatic-blob refusal gives the wrong advice: $( grep -m1 'not used' "$TMP/n1_auto.err" )"
else
    no "(D3) N1: no automatic blob to stamp"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (E) ok= AND THE EXIT CODE — a self-healing miss on the AUTO blob is normal and must never fail doctor
#     (a first run on a cold machine has no blob). An artifact the USER NAMED and this binary cannot read
#     is a stated expectation that was not met: that, and only that, is ok="0".
# ════════════════════════════════════════════════════════════════════════════════════════════════════
"$BIN" "$FIXTURE" --cache="$TMP/nothing_here.bin" --doctor > "$TMP/d_named.xml" 2>/dev/null
if [ "$( attr ok "$( row "$TMP/d_named.xml" )" )" = "0" ]; then
    ok "(E) an explicitly named artifact this binary cannot read is ok=\"0\""
else
    no "(E) an explicitly named unreadable artifact is not ok=\"0\" — the user's --cache= expectation fails silently"
fi
if [ "$( attr ok "$( row "$TMP/d_named.xml" )" )" = "0" ] && [ "$( attr source "$( row "$TMP/d_named.xml" )" )" = "cache-flag" ]; then
    ok "(E) source=\"cache-flag\" distinguishes the named artifact from the auto blob"
else
    no "(E) source= does not say the artifact was explicitly named"
fi

# A cold auto blob (this gate's private TMPDIR was empty at (A)) must NOT fail doctor.
rm -rf "$TMPDIR"; mkdir -p "$TMPDIR"
"$BIN" "$FIXTURE" --doctor > "$TMP/d_cold.xml" 2>/dev/null
if [ "$( attr ok "$( row "$TMP/d_cold.xml" )" )" = "1" ]; then
    ok "(E) a cold machine with no auto blob keeps ok=\"1\" (a self-healing miss is not sickness)"
else
    no "(E) a cold auto blob makes doctor fail — a first run on any machine would report sick"
fi

# --no-cache is neither fresh nor stale: it is the third state, and must be named, never collapsed.
"$BIN" "$FIXTURE" --no-cache --doctor > "$TMP/d_off.xml" 2>/dev/null
RO="$( row "$TMP/d_off.xml" )"
if [ "$( attr source "$RO" )" = "disabled" ] && [ "$( attr lean "$RO" )" = "disabled" ]; then
    ok "(E) --no-cache reads source=\"disabled\" lean=\"disabled\" — no artifact was consulted, and the row says so rather than claiming ok or absent"
else
    no "(E) --no-cache reads source=\"$( attr source "$RO" )\" lean=\"$( attr lean "$RO" )\" — the 'no verdict possible' state is collapsed into a verdict"
fi

# Multi-root: a workspace consumes ONE blob PER ROOT, so a single lean=/rich= verdict could only ever be
# root[0]'s presented as the workspace's. --doctor REFUSES a multi-root workspace outright, which is what
# makes the row safe to emit unqualified — pinned here, because the day that refusal is relaxed this row
# silently starts under-reporting and nothing else in the tree would notice.
"$BIN" "$FIXTURE" "$ROOT/test/fixture" --doctor > "$TMP/d_multi.xml" 2> "$TMP/d_multi.err"
if ! grep -q 'n="index-cache"' "$TMP/d_multi.xml" && grep -qi 'single-root' "$TMP/d_multi.err"; then
    ok "(E) --doctor refuses a multi-root workspace, so no per-root verdict can be reported as the workspace's"
else
    no "(E) --doctor answered a multi-root workspace — the index-cache row now reports root[0]'s artifact as if it covered N roots"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (F) THE card-A3 REJECTION STAYS IN FORCE — nothing about cache state may reach stdout's map. Warm
#     output is asserted byte-identical to cold (docs/ARCHITECTURE.md §2), so an identity attribute on
#     the map root is illegal however useful it would be on --doctor.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
"$BIN" "$FIXTURE" --no-cache > "$TMP/m_cold.xml" 2>/dev/null
"$BIN" "$FIXTURE"            > "$TMP/m_warm1.xml" 2>/dev/null
"$BIN" "$FIXTURE"            > "$TMP/m_warm2.xml" 2>/dev/null
if diff -q "$TMP/m_cold.xml" "$TMP/m_warm1.xml" >/dev/null 2>&1 && diff -q "$TMP/m_warm1.xml" "$TMP/m_warm2.xml" >/dev/null 2>&1; then
    ok "(F) cold == warm == warm byte-identical — the disclosure did not leak cache state into the map"
else
    no "(F) cold/warm map bytes diverged — cache state reached stdout"
fi
if grep -o '<r [^>]*>' "$TMP/m_warm1.xml" | head -1 | grep -qE 'cache_version|parser_ver|artifact_arch|usable='; then
    no "(F) the map root grew an identity attribute — docs/EVALS.md card A3 REJECTED exactly that, with a measurement"
else
    ok "(F) the map root carries no cache/identity attribute (card A3's rejection still holds)"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (G) VOLATILITY IS DECLARED — the row reads live per-user disk state that any concurrent ripwire process
#     may rewrite. It must name its own live fields the way cache-dir does, so a determinism comparison
#     strips the named attributes and never the row (test/lib/doctorvolatile.sh reads this).
# ════════════════════════════════════════════════════════════════════════════════════════════════════
VOL="$( attr volatile "$R_AUTO" )"
if printf '%s' "$VOL" | grep -q 'lean' && printf '%s' "$VOL" | grep -q 'rich'; then
    ok "(G) the row declares volatile=\"$VOL\""
else
    no "(G) the row declares volatile=\"${VOL:-<absent>}\" — its live-state fields are not named"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (H) MUTATION CONTROL — prove (D) is live, not vacuously true, by showing the SAME assertion machinery
#     reports a DIFFERENT reason for a different mutation of the same artifact.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
r1="$( doctor_reason "$TMP/f_ver.bin" )"
r2="$( doctor_reason "$TMP/f_notcache.bin" )"
r3="$( doctor_reason "$TMP/f_ok.bin" )"
if [ -n "$r1" ] && [ "$r1" != "$r2" ] && [ "$r2" != "$r3" ] && [ "$r1" != "$r3" ]; then
    ok "(H) three mutations of the same path yield three distinct reasons ($r1 / $r2 / $r3) — the assertions discriminate"
else
    no "(H) mutations do not discriminate ($r1 / $r2 / $r3) — (D) may be passing vacuously"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (I) G4 WELL-FORMEDNESS — the legend that documents the vocabulary is an XML COMMENT, and an XML comment
#     may not contain a double hyphen. Naming eleven reason values next to flag spellings is exactly the
#     text most likely to reintroduce one, on every shape the row takes (this arm caught it once already).
# ════════════════════════════════════════════════════════════════════════════════════════════════════
if command -v xmllint >/dev/null 2>&1; then
    xml_fail=0
    for a in "$TMP/doc_auto.xml" "$TMP/d_named.xml" "$TMP/d_off.xml" "$TMP/d_cold.xml" "$TMP/d_rich.xml"; do
        xmllint --noout "$a" >/dev/null 2>&1 || { xml_fail=1; echo "      (bad: $a)"; }
    done
    if [ "$xml_fail" -eq 0 ]; then
        ok "(I) every --doctor shape (auto / cache-flag / disabled / cold / rich) is well-formed XML"
    else
        no "(I) a --doctor shape is not well-formed XML — most likely a double hyphen inside the legend comment"
    fi
else
    ok "(I) xmllint unavailable — well-formedness arm skipped"
fi

# ════════════════════════════════════════════════════════════════════════════════════════════════════
# (K) THE WARM SNAPSHOT'S NAME KEYS WHAT DECIDES, NOT HOW IT WAS SPELLED (CACHE-KEY, src/warmsnap.h optionsKeyOf).
#     Until CACHE-KEY the options key folded in the PATH string, the cwd and $PWD, so a venv `activate`, an agent
#     harness's own PATH, or the same absolute root from another directory found no snapshot and rebuilt the model
#     and the graph (openclaw: 24-27 s against a 5-8 s served run). The key now names the git and the markitdown
#     PATH resolves to (path, realpath, stat signature), not PATH; and not the cwd: a replay recomputes the
#     cwd-relative selector prefixes for the process that reads it.
#     Every arm reads one stderr line, `ripwire: snapshot-stats ... graph=loaded|built ... why=...`; the arms
#     COUNT those lines and FAIL on zero, so a build that prints none cannot pass as "served" or as "refused".
#       (K0) premise: an unchanged tree's third run from the recording cwd is served (graph=loaded tree=replayed).
#       (K1) PATH with a directory prepended that holds no git and no markitdown: served, stdout byte-identical.
#       (K2) the same absolute root from ANOTHER cwd: served, stdout byte-identical to the first run AND to that
#            cwd's own --no-cache run.
#       (K3) a selector spelled from the reading cwd (`ktree/a.c:alphaaa`, which only that cwd's prefixes
#            resolve): served, and byte-identical to that cwd's --no-cache run (the recording cwd cannot see it).
#       (K4) variables no stage reads — RIPWIRE_DEV set EMPTY, GIT_EDITOR, GIT_AUTHOR_NAME, GIT_PAGER: served.
#       (K5) what still decides is still keyed: a PATH whose git is ANOTHER file (a shim that execs the real
#            one), and a stage variable (RIPWIRE_NO_PARENT_CACHE=1), each find no snapshot (why=absent) and
#            print the --no-cache bytes.
#       (K7) disk: after K0-K4 the cache dir holds ONE snapshot, not one per variant (each variant used to keep its
#            own, evicted only by the byte budget).
#       (K6) the root SPELLING is still keyed (the MODEL and the GRAPH carry root-spelled paths, and every verb
#            prints root= as typed): the relative spelling of the same root misses, and prints its --no-cache bytes.
# ════════════════════════════════════════════════════════════════════════════════════════════════════
K="$TMP/k"; KT="$K/ktree"; KTMP="$K/tmpdir"
mkdir -p "$KT" "$K/c1" "$K/c2" "$KTMP" "$K/emptybin" "$K/shimbin"
printf 'int alphaaa( int x ) { return x + 1; }\nint caller( void ) { return alphaaa( 2 ); }\n' > "$KT/a.c"
printf 'int alphaaa( int x ) { return x + 3; }\nint other( void ) { return alphaaa( 4 ); }\n' > "$KT/b.c"
REALGIT="$( command -v git )"
printf '#!/bin/sh\nexec %s "$@"\n' "$REALGIT" > "$K/shimbin/git"; chmod +x "$K/shimbin/git"
KLINES=0
# krun OUT CWD ROOT VERB [VAR=VALUE...] — one cached run in the K cache dir; stdout to OUT, the stats line to OUT.stats
krun()
{
    local out="$1" cwd="$2" root="$3" verb="$4"; shift 4
    ( cd "$cwd" && env "$@" TMPDIR="$KTMP" RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$root" "$verb" >"$out" 2>"$out.err" )
    grep '^ripwire: snapshot-stats ' "$out.err" >"$out.stats" || : >"$out.stats"
    KLINES=$(( KLINES + $( wc -l <"$out.stats" ) ))
}
kfull(){ ( cd "$2" && TMPDIR="$KTMP" "$BIN" "$3" --no-cache "$4" >"$1" 2>/dev/null ); }
kstat(){ sed 's/^ripwire: snapshot-stats //' "$1.stats" | tr -d '\n'; }
served(){ grep -q 'graph=loaded' "$1.stats" && grep -q 'tree=replayed' "$1.stats" && grep -q 'why=ok' "$1.stats"; }
# kserved LABEL OUT REF — served AND byte-identical to REF (a non-empty reference)
kserved()
{
    if [ ! -s "$2.stats" ]; then no "$1 — no snapshot-stats line"; return; fi
    if ! served "$2"; then no "$1 — not served: $( kstat "$2" )"; return; fi
    if [ ! -s "$3" ]; then no "$1 — the reference printed nothing"; return; fi
    if cmp -s "$2" "$3"; then ok "$1 ($( kstat "$2" ))"; else no "$1 — served, but stdout differs from $( basename "$3" )"; fi
}
# kmissed LABEL OUT REF — no snapshot found for this key (why=absent), and the --no-cache bytes
kmissed()
{
    if [ ! -s "$2.stats" ]; then no "$1 — no snapshot-stats line"; return; fi
    if ! grep -q 'why=absent' "$2.stats"; then no "$1 — a snapshot of another key was found: $( kstat "$2" )"; return; fi
    if [ -s "$3" ] && cmp -s "$2" "$3"; then ok "$1 ($( kstat "$2" ))"; else no "$1 — stdout differs from its --no-cache run"; fi
}
sleep 2   # the racy rule: a tree younger than two seconds records no TREE section
krun "$K/r0" "$K/c1" "$KT" --callers=alphaaa
sleep 2
krun "$K/r1" "$K/c1" "$KT" --callers=alphaaa
krun "$K/r2" "$K/c1" "$KT" --callers=alphaaa
kfull "$K/f1" "$K/c1" "$KT" --callers=alphaaa
kserved "(K0) premise: the third run from the recording cwd is served" "$K/r2" "$K/f1"
krun "$K/rp" "$K/c1" "$KT" --callers=alphaaa PATH="$K/emptybin:$PATH"
kserved "(K1) PATH with a git-less directory prepended is served, stdout byte-identical" "$K/rp" "$K/r2"
krun "$K/rc" "$K/c2" "$KT" --callers=alphaaa
kfull "$K/fc" "$K/c2" "$KT" --callers=alphaaa
kserved "(K2) the same absolute root from another cwd is served, stdout byte-identical to the first run" "$K/rc" "$K/r2"
kserved "(K2) ... and to that cwd's own --no-cache run" "$K/rc" "$K/fc"
krun "$K/rs" "$K" "$KT" --callers=ktree/a.c:alphaaa
kfull "$K/fs" "$K" "$KT" --callers=ktree/a.c:alphaaa
kfull "$K/fs1" "$K/c1" "$KT" --callers=ktree/a.c:alphaaa
if cmp -s "$K/fs" "$K/fs1"; then no "(K3) premise: the cwd-spelled selector reads the same from both cwds, so the arm proves nothing"
else ok "(K3) premise: the cwd-spelled selector resolves from its own cwd and not from the recording one"; fi
kserved "(K3) a selector spelled from the reading cwd is served with that cwd's --no-cache bytes" "$K/rs" "$K/fs"
krun "$K/re" "$K/c1" "$KT" --callers=alphaaa RIPWIRE_DEV= GIT_EDITOR=vi GIT_AUTHOR_NAME=someone GIT_PAGER=cat
kserved "(K4) RIPWIRE_DEV= (empty), GIT_EDITOR, GIT_AUTHOR_NAME, GIT_PAGER are served" "$K/re" "$K/r2"
KSNAPS="$( find "$KTMP" -name 'ripwire-warmsnap-*.bin' 2>/dev/null | wc -l | tr -d ' ' )"
if [ "$KSNAPS" = 1 ]; then ok "(K7) the five configurations above share ONE snapshot file (a variant no longer adds a 1x copy to the cache dir)"
else no "(K7) the cache dir holds $KSNAPS snapshots after K0-K4, one configuration's worth expected"; fi
krun "$K/rg" "$K/c1" "$KT" --callers=alphaaa PATH="$K/shimbin:$PATH"
kmissed "(K5) a PATH whose git is another file finds no snapshot" "$K/rg" "$K/f1"
krun "$K/rv" "$K/c1" "$KT" --callers=alphaaa RIPWIRE_NO_PARENT_CACHE=1
kmissed "(K5) a stage variable (RIPWIRE_NO_PARENT_CACHE=1) finds no snapshot" "$K/rv" "$K/f1"
krun "$K/rr" "$K" ktree --callers=alphaaa
kfull "$K/fr" "$K" ktree --callers=alphaaa
kmissed "(K6) the relative spelling of the same root is its own key" "$K/rr" "$K/fr"
if [ "$KLINES" -gt 0 ]; then ok "(K) $KLINES snapshot-stats lines read across the K arms"
else no "(K) VACUOUS: no K run printed a snapshot-stats line"; fi

echo
if [ "$fail" -eq 0 ]; then echo "cacheidentitycheck: ALL PASS"; else echo "cacheidentitycheck: FAILURES"; fi
exit "$fail"
