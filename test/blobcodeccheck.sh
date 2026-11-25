#!/usr/bin/env bash
# blobcodeccheck.sh — the parse-cache COMPACT ROW CODEC (format 61, lane leaner-blob; ingest_cache.h, the note above RowCursor)
# and the record's tail family, the pruned-def statistics (format 63, MINIFIED-NEUTRAL; readPrunedLexFamily), are exact, small,
# and refuse what they cannot read. kCacheVersion 65 also carries Rust fixture readers.
#
# WHY. Through format 60 every row spelled each integer as a u32, each flag as a byte and each string as a u32 length + its
# bytes; openclaw's blob was 974 MB, 531 MB of it reference rows at ~79 B each. Format 61 writes varint/zigzag-delta numbers,
# one presence mask per row and per-record string-table indices. A codec like that is easy to get subtly wrong — a field the
# reader forgets, a payload read in the wrong bit order, a delta against the wrong base — and the warm answer can still look
# right on a small fixture, because many fields reach no default answer. So the arms below judge FIELDS, not answers alone.
#
# Arms (each counts what it judged and FAILS on zero):
#   (R) ROUND TRIP through the shipped binary. Cold run -> blob 1. One file gains a comment; the warm run decodes every other
#       record with readFileRecord and saveCache re-encodes it from those DECODED facts -> blob 2. Every record but the
#       touched file must be byte-identical between the two blobs: any field the reader drops, misreads or reorders changes
#       the re-encoded bytes. The touched file's record must differ (the arm can see a change). Every one of the nine
#       row-codec families and the pruned-lex family must hold rows in the fixture, or the arm would not reach that reader.
#   (D) LAYOUT. test/lib/cacheblob.py (the one Python reader of the format) walks every record of both blobs to its exact
#       last byte, each family's row count equals the head's copy, every row re-encoded by cacheblob.encode_row is the C++
#       writer's bytes exactly, and the writer's table invariants hold: no empty and no duplicate string-table entry, and
#       every entry is referenced by some row.
#   (P) PRUNED-LEX FIELDS. The fixture's packed bundle line (web/widget-runtime-bundle.js) drops its nested defs from the
#       index (ingest_parsepool.h pruneMinifiedLineFacts) and its record carries their statistics row. The same tree run
#       with the keep seam (RIPWIRE_TEST_MINIFIED_DROPS=keep) indexes those defs instead, so their own def rows, postings and
#       dlWeighted land in that blob. Field by field, the pruned row must equal what those rows give: defCount = the kept
#       nested defs (and `[mem] minified defs_dropped`), every token hash with the same document frequency, and dlWeighted
#       = their summed dlWeighted plus the name weight (x3) of each one-subtoken name `qN`, which a def row does not hold.
#   (A) ANSWERS. The warm map, --for (twice: once on the bundle's tokens, so the carried statistics reach the score),
#       --callers, --defs and --uses are byte-identical to --no-cache.
#   (S) SIZE CEILING. The record bodies (record bytes less the fixed head and the subtoken dictionary, whose layout format 61
#       did not change, so the measure is the same for every format) average at most CEIL (24) bytes per fact row. Format 60
#       wrote 66 B per row on this fixture, format 61 writes 15 (measured 2026-12-08). RED on a format-60 binary.
#   (C) CORRUPTION. One field of one record is doctored and every recSum and the table digest rebuilt (cacheblob.splice),
#       so the only thing that can refuse the record is the row decoder: an eleven-byte varint, a varint past 64 bits, a
#       presence bit past the family's fields, a string index past the table, a delta that leaves u32, a 16-bit field
#       of 0x10000, a string-table count past the bytes left, a string entry longer than the record, the record cut one
#       byte short, and in the pruned-lex row: two hashes swapped (not ascending), a df of 0, a df above the row's def
#       count, a hash count past the bytes left and a row count past the bytes left. Each: exit 0, exactly that record refused (cached_records = N-1), output byte-identical to --no-cache.
#       Controls (an in-range 0xFFFF argCount, another valid string index, a pruned row's dlWeighted + 1): the record is ACCEPTED (cached_records = N), so
#       the refusals come from the decoder's checks and not from a digest the mutation failed to rebuild.
#
# Usage:  test/blobcodeccheck.sh   |   RIPWIRE_BIN=build/ripwire test/blobcodeccheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
CEIL="${BLOBCODEC_CEIL:-24}"   # bytes per fact row; see arm (S)
TMP="$( mktemp -d )"; trap '[ -n "${KEEP_TMP:-}" ] || rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "blobcodeccheck: BIN=$BIN  TMP=$TMP"

# ── the fixture: every row-codec family, and a pruned-lex row ─────────────────────────────────────
FX="$TMP/fx"; mkdir -p "$FX/ffi" "$FX/routes" "$FX/cpp" "$FX/py" "$FX/rb" "$FX/web" "$FX/rust"
cp -R "$ROOT/test/ffifix/." "$FX/ffi/"            # FFI aliases (pybind11, extern "C", ctypes)
cp -R "$ROOT/test/routeedgefix/." "$FX/routes/"   # route defs and uses
cp "$ROOT/src/pagerank.cpp" "$ROOT/src/pagerank.h" "$FX/cpp/"   # C++ defs, refs, binds, includes
cp "$ROOT/test/pargates.py" "$FX/py/"             # Python defs, refs, binds, imports
cat > "$FX/rust/lib.rs" <<'RS'
#[cfg(test)]
mod tests {
    #[test]
    fn reads_fixtures() {
        let _ = std::fs::read_dir(std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("fixtures"));
    }
}
RS
cat > "$FX/rb/widget.rb" <<'RB'
require 'json'

module Outer
  class Widget
    def render( x )
      JSON.generate( x )
    end

    def to_s
      render( { name: 'w' } )
    end
  end
end
RB
cat > "$FX/py/debugged.py" <<'PY'
def total( items ):
    print( "debug", items )
    try:
        return sum( items )
    except Exception:
        return 0
PY
# one packed line (>= 1000 bytes, no whitespace: ingest.h kMinifiedMinLineBytes / kMinifiedWsPerMille), an IIFE nesting 60
# functions: each one a nested def on a minified line, dropped from the index with its statistics kept. Not named .min.js,
# which is never crawled.
python3 - "$FX/web/widget-runtime-bundle.js" <<'PY'
import sys
depth = 60
open(sys.argv[1], "w").write("!function(){var widgetBlockTable={};" + "".join("function q%d(e,t){var n%d=e.x%d+t.y%d;" % (i, i, i % 31, i % 29) for i in range(depth))
                             + "}" * depth + "return widgetBlockTable}();\n")
PY
( cd "$FX" && git init -q && git add -A && git -c user.name=g -c user.email=g@example.invalid commit -qm fixture ) || { no "could not commit the fixture"; exit 1; }
W="$TMP/w"; mkdir -p "$W"
"$BIN" "$FX" --no-cache --no-stable >"$W/truth.map" 2>/dev/null
# a --quality-delta ingest is the one that records construct hits (ingest.h WantConstructHits); it also writes the blob
RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$W/b1.cache" --quality-delta --no-stable >/dev/null 2>"$W/cold.err"
cp "$W/b1.cache" "$W/b2.cache"
RIPWIRE_STATS=1 "$BIN" "$FX" --cache="$W/k.cache" --no-stable >/dev/null 2>"$W/prune.err"   # (P): the default prune, its [mem] line
RIPWIRE_TEST_MINIFIED_DROPS=keep "$BIN" "$FX" --cache="$W/keep.cache" --no-stable >/dev/null 2>"$W/keep.err"   # (P): the keep seam
DROPPED="$( grep -E '^\[mem\] minified ' "$W/prune.err" | grep -oE 'defs_dropped=[0-9]+' | head -1 | cut -d= -f2 )"
printf '\n# blobcodeccheck: touched\n' >> "$FX/py/pargates.py"
RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$W/b2.cache" --quality-delta --no-stable >/dev/null 2>"$W/warm.err"
WARM_REUSED="$( grep -oE 'reused=[0-9]+' "$W/warm.err" | head -1 | cut -d= -f2 )"   # records decoded and served (the touched file reparses)

python3 - "$ROOT/test/lib" "$W/b1.cache" "$W/b2.cache" "py/pargates.py" >"$W/rd.txt" 2>&1 <<'PY'
import sys
sys.path.insert(0, sys.argv[1]); import cacheblob
b1, b2, touched = open(sys.argv[2], "rb").read(), open(sys.argv[3], "rb").read(), sys.argv[4].encode()
def check(blob, tag):
    recs = cacheblob.records(blob)          # raises LayoutError unless every record decodes to its exact last byte
    rows = {f: 0 for f in cacheblob.ALL_FAMILIES}; bad = 0; entries = 0
    for rec in recs:
        for k, fam in enumerate(cacheblob.ALL_FAMILIES):
            n = len(rec.rows[fam]); rows[fam] += n
            if fam in cacheblob.TAIL_FAMILIES:
                continue   # the pruned-lex tail has no head count
            if fam != "constructs" or rec.head["counts"][k] != 0xFFFFFFFF:
                if n != rec.head["counts"][k]:
                    bad += 1; print("LAYOUT %s %s: %s rows %d, head says %d" % (tag, rec.rel, fam, n, rec.head["counts"][k]))
        used = set()
        for fam in cacheblob.ALL_FAMILIES:
            for row in rec.rows[fam]:
                start, end = row["@"]["row"]
                if cacheblob.encode_row(fam, row, rec.strings) != blob[start:end]:   # the Python writer agrees with the C++ one
                    bad += 1; print("REENCODE %s %s %s row at %d" % (tag, rec.rel, fam, start))
                for field, value in row.items():
                    if isinstance(value, bytes) and value:
                        used.add(value)
        entries += len(rec.strings)
        if any(not s for s in rec.strings) or len(set(rec.strings)) != len(rec.strings) or set(rec.strings) != used:
            bad += 1; print("TABLE %s %s: empty, duplicate or unreferenced string-table entry" % (tag, rec.rel))
    print("DECODED %s records=%d strings=%d bad=%d rows %s" % (tag, len(recs), entries, bad, " ".join("%s=%d" % kv for kv in rows.items())))
    return {r.rel: blob[r.offset:r.offset + r.length] for r in recs}, rows, bad
# arm (S): body bytes per fact row, from the frame alone (head and dictionary layouts are the same in every format)
import struct
def body_bytes(blob):
    _, entries = cacheblob.frame(blob); body = rows_ = 0
    try:   # the pruned-lex tail is no fact row: left out, so the measure is the row codec's alone
        tails = {r.offset: r.offset + r.length - r.at["prunedLex"] for r in cacheblob.records(blob)}
    except cacheblob.LayoutError:
        tails = {}
    for (_, off, _, ln, _) in entries:
        kl = struct.unpack_from("<I", blob, off)[0]; p = off + 4 + kl + 32 + 4 * cacheblob.HEALTH_U32S
        count_fields = len(cacheblob.FAMILIES)
        counts = struct.unpack_from("<%dI" % count_fields, blob, p); p += 4 * count_fields
        dc = struct.unpack_from("<I", blob, p)[0]; p += 4 + 8 * dc
        body += off + ln - p - tails.get(off, 0); rows_ += sum(c for c in counts if c != 0xFFFFFFFF)
    return body, rows_
body, nrows = body_bytes(b1)
print("SIZE body=%d rows=%d perrow=%.2f" % (body, nrows, body / max(nrows, 1)))
try:
    a, rows, bad1 = check(b1, "b1"); b, _, bad2 = check(b2, "b2")
except cacheblob.LayoutError as e:
    print("LAYOUTERROR %s" % e); sys.exit(0)
same = sum(1 for k in a if k in b and a[k] == b[k]); differ = sorted(k.decode() for k in a if k in b and a[k] != b[k])
print("ROUNDTRIP records=%d same=%d differ=%d differing=%s only=%d" % (len(a), same, len(differ), ",".join(differ), len(set(a) ^ set(b))))
print("EMPTYFAMILIES %s" % ",".join(f for f in cacheblob.ALL_FAMILIES if rows[f] == 0))
print("BAD %d" % (bad1 + bad2))
PY
cat "$W/rd.txt" | sed 's/^/    /' | cut -c1-220
if grep -q '^LAYOUTERROR' "$W/rd.txt" || ! grep -q '^BAD' "$W/rd.txt"; then
    no "(D) test/lib/cacheblob.py could not walk the blob: $( grep -m1 -E 'LAYOUTERROR|Error' "$W/rd.txt" )"
else
    recs="$( sed -n 's/^DECODED b1 records=\([0-9]*\).*/\1/p' "$W/rd.txt" )"
    bad="$( sed -n 's/^BAD //p' "$W/rd.txt" )"
    if [ "${recs:-0}" -gt 0 ] && [ "$bad" = 0 ]; then
        ok "(D) both blobs decode to every record's last byte ($recs records), every row re-encodes to its bytes, family counts equal the heads, string tables minimal"
    else
        no "(D) layout or table invariant broken (records=${recs:-0}, bad=$bad)"
    fi
    empty="$( sed -n 's/^EMPTYFAMILIES //p' "$W/rd.txt" )"
    read -r _ rtot rsame rdiff rdiffing ronly <<<"$( sed -n 's/^ROUNDTRIP records=\([0-9]*\) same=\([0-9]*\) differ=\([0-9]*\) differing=\([^ ]*\) only=\([0-9]*\)/x \1 \2 \3 \4 \5/p' "$W/rd.txt" )"
    if [ -n "$empty" ]; then
        no "(R) the fixture holds no rows of: $empty — the round trip would not reach those readers"
    elif [ "${rtot:-0}" -gt 1 ] && [ "$rsame" = $(( rtot - 1 )) ] && [ "$rdiffing" = "py/pargates.py" ] && [ "$ronly" = 0 ] && [ "$WARM_REUSED" = $(( rtot - 1 )) ]; then
        ok "(R) round trip: $rsame of $rtot records decoded (reused=$WARM_REUSED) and re-encoded byte-identically; the touched file's record differs"
    else
        no "(R) round trip: records=${rtot:-0} same=${rsame:-0} differ=${rdiff:-?} (${rdiffing:-}) only=${ronly:-?} warm reused=${WARM_REUSED:-none} — a field does not survive decode + re-encode"
    fi
fi

perrow="$( sed -n 's/^SIZE .* perrow=\([0-9.]*\)/\1/p' "$W/rd.txt" )"
if python3 -c "import sys; v=float(sys.argv[1]); sys.exit(0 if 0 < v <= float(sys.argv[2]) else 1)" "${perrow:-0}" "$CEIL"; then
    ok "(S) record bodies average $perrow B per fact row (ceiling $CEIL)"
else
    no "(S) record bodies average ${perrow:-?} B per fact row, over the ceiling $CEIL (format 60 wrote 66 on this fixture, format 61 15)"
fi

# ── (P) the pruned-lex row, field by field, against the keep seam's own def rows ─────────────────────────────────────
python3 - "$ROOT/test/lib" "$W/k.cache" "$W/keep.cache" "web/widget-runtime-bundle.js" >"$W/pl.txt" 2>&1 <<'PY'
import sys
sys.path.insert(0, sys.argv[1]); import cacheblob
from collections import Counter
rel = sys.argv[4].encode()
try:
    prune = next(r for r in cacheblob.records(open(sys.argv[2], "rb").read()) if r.rel == rel)
    keep = next(r for r in cacheblob.records(open(sys.argv[3], "rb").read()) if r.rel == rel)
except (cacheblob.LayoutError, StopIteration) as e:
    print("PLERROR %r" % e); sys.exit(0)
if len(prune.rows["prunedLex"]) != 1:
    print("PLERROR the bundle record holds %d pruned-lex rows" % len(prune.rows["prunedLex"])); sys.exit(0)
row = prune.rows["prunedLex"][0]
kept = [d for d in keep.rows["defs"] if d["name"].startswith(b"q") and d["name"][1:].isdigit()]
df = Counter(); dl = 0
for d in kept:
    dl += d["dlWeighted"]
    df.update(set(keep.dict[i] for i, _ in d["postings"]))
want = {"defCount": len(kept), "dlWeighted": dl + 3 * len(kept), "tokenHashes": tuple(sorted(df)), "tokenDfs": tuple(df[h] for h in sorted(df))}
judged = bad = 0
for f, v in want.items():
    judged += 1
    if row[f] != v:
        bad += 1; print("FIELD %s: pruned row %s, keep rows give %s" % (f, str(row[f])[:80], str(v)[:80]))
print("PL defCount=%d hashes=%d dl=%d judged=%d bad=%d keptDefs=%d prunedDefsInPrune=%d" % (row["defCount"], len(row["tokenHashes"]), row["dlWeighted"], judged, bad, len(kept),
      sum(1 for d in prune.rows["defs"] if d["name"].startswith(b"q") and d["name"][1:].isdigit())))
PY
sed 's/^/    /' "$W/pl.txt" | cut -c1-220
read -r pdc phs pdl pj pb pk pp <<<"$( sed -n 's/^PL defCount=\([0-9]*\) hashes=\([0-9]*\) dl=\([0-9]*\) judged=\([0-9]*\) bad=\([0-9]*\) keptDefs=\([0-9]*\) prunedDefsInPrune=\([0-9]*\)/\1 \2 \3 \4 \5 \6 \7/p' "$W/pl.txt" )"
if grep -q '^PLERROR' "$W/pl.txt" || [ -z "${pj:-}" ]; then
    no "(P) no pruned-lex row to judge: $( grep -m1 -E 'PLERROR|Error' "$W/pl.txt" )"
elif [ "$pj" -eq 4 ] && [ "$pb" = 0 ] && [ "${pk:-0}" -ge 60 ] && [ "$pdc" = "${DROPPED:-x}" ] && [ "$pp" = 0 ] && [ "${phs:-0}" -gt 0 ]; then
    ok "(P) the bundle's pruned-lex row equals its $pk kept defs field by field (defCount=$pdc = defs_dropped, $phs hashes with their dfs, dlWeighted=$pdl); the pruned blob holds none of those defs"
else
    no "(P) pruned-lex row: judged=${pj:-0} bad=${pb:-?} keptDefs=${pk:-?} defCount=${pdc:-?} defs_dropped=${DROPPED:-none} defs left in the pruned blob=${pp:-?}"
fi

# ── (A) warm answers equal --no-cache ─────────────────────────────────────────────────────────────────────────────
nA=0; k=0
for args in "" "--for=render widget" "--for=widget block table runtime" "--callers=total" "--defs=render" "--uses=helper"; do
    k=$(( k + 1 ))
    "$BIN" "$FX" --no-cache --no-stable ${args:+"$args"} >"$W/a_cold.$k" 2>/dev/null
    RIPWIRE_NO_WARMSNAP=1 "$BIN" "$FX" --cache="$W/b2.cache" --no-stable ${args:+"$args"} >"$W/a_warm.$k" 2>/dev/null
    if [ -s "$W/a_cold.$k" ] && cmp -s "$W/a_cold.$k" "$W/a_warm.$k"; then nA=$(( nA + 1 )); else no "(A) warm '${args:-map}' differs from --no-cache"; fi
done
[ "$nA" -eq 6 ] && ok "(A) 6 warm answers (map, --for x2, --callers, --defs, --uses) byte-identical to --no-cache"

# ── (C) doctored records are refused, controls accepted ───────────────────────────────────────────────────────────
C="$TMP/c"; mkdir -p "$C"
"$BIN" "$FX" --no-cache --no-stable >"$C/truth.map" 2>/dev/null
"$BIN" "$FX" --cache="$C/good.cache" --no-stable >/dev/null 2>&1
cp "$C/good.cache" "$C/run.cache"
RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$C/run.cache" --no-stable >/dev/null 2>"$C/good.err"
N="$( grep -oE 'cached_records=[0-9]+' "$C/good.err" | head -1 | cut -d= -f2 )"
python3 - "$ROOT/test/lib" "$C/good.cache" "$C" >"$C/plan.tsv" 2>"$C/plan.err" <<'PY'
import sys
sys.path.insert(0, sys.argv[1]); import cacheblob
from cacheblob import varint, zigzag
blob = open(sys.argv[2], "rb").read(); out = sys.argv[3]
recs = cacheblob.records(blob)
# the first record whose first ref has a name and a nonzero argCount, and a string table of >= 2 entries
rec = next(r for r in recs if r.rows["refs"] and r.rows["refs"][0]["name"] and r.rows["refs"][0]["argCount"] and len(r.strings) >= 2)
ref = rec.rows["refs"][0]; at = ref["@"]
def vlen(off):
    n = 1
    while blob[off + n - 1] & 0x80: n += 1
    return n
def emit(name, kind, off, new, old_len=None):
    open("%s/%s.cache" % (out, name), "wb").write(cacheblob.splice(blob, off, old_len or vlen(off), new))
    print("%s\t%s" % (name, kind))
mask = cacheblob.Reader(blob, at["mask"], rec.offset + rec.length).vu()
emit("varint-eleven-bytes", "refuse", at["startByte"], b"\x80" * 10 + b"\x00")
emit("varint-past-64-bits", "refuse", at["startByte"], b"\x80" * 9 + b"\x02")
emit("mask-bit-past-family", "refuse", at["mask"], varint(mask | 1 << len(cacheblob.REF_BITS)))
emit("string-index-past-table", "refuse", at["name"], varint(len(rec.strings)))
emit("delta-below-zero", "refuse", at["startByte"], varint(zigzag(-(ref["startByte"] + 1))))
emit("u16-field-wide", "refuse", at["argCount"], varint(0x10000))
emit("string-count-past-bytes", "refuse", rec.at["strings"], b"\xff\xff\xff\x7f", 4)   # a fixed u32
p = rec.at["strings"] + 4
emit("string-entry-past-record", "refuse", p, varint(rec.length))
open("%s/record-cut-short.cache" % out, "wb").write(cacheblob.splice(blob, rec.offset + rec.length - 1, 1, b"")); print("record-cut-short\trefuse")
emit("control-u16-max", "accept", at["argCount"], varint(0xFFFF))
other = next(k for k in range(len(rec.strings)) if rec.strings[k] != ref["name"])
emit("control-other-string", "accept", at["name"], varint(other))
# the pruned-lex row (raw framing): a fixed-width count rewritten in place, or the row re-encoded (cacheblob.encode_row)
import struct
prec = next(r for r in recs if r.rows["prunedLex"]); prow = prec.rows["prunedLex"][0]; pat = prow["@"]
def emit_row(name, kind, edits):
    edited = dict(prow); edited.update(edits); start, end = pat["row"]
    open("%s/%s.cache" % (out, name), "wb").write(cacheblob.splice(blob, start, end - start, cacheblob.encode_row("prunedLex", edited, prec.strings)))
    print("%s\t%s" % (name, kind))
hs, dfs = list(prow["tokenHashes"]), list(prow["tokenDfs"])
emit_row("pruned-hashes-not-ascending", "refuse", {"tokenHashes": tuple([hs[1], hs[0]] + hs[2:]), "tokenDfs": tuple([dfs[1], dfs[0]] + dfs[2:])})
emit_row("pruned-df-zero", "refuse", {"tokenDfs": tuple([0] + dfs[1:])})
emit_row("pruned-df-above-count", "refuse", {"tokenDfs": tuple([prow["defCount"] + 1] + dfs[1:])})
emit("pruned-hash-count-past-bytes", "refuse", pat["n"], struct.pack("<I", 0x7FFFFFFF), 4)
emit("pruned-row-count-past-bytes", "refuse", prec.at["prunedLex"], struct.pack("<I", 0x7FFFFFFF), 4)
emit_row("control-pruned-dl", "accept", {"dlWeighted": prow["dlWeighted"] + 1})
# the writer emits one pruned row per file: a second copy of it (row count 2) would be summed twice by tallyPrunedLex
pend = prec.offset + prec.length; prow_bytes = blob[prec.at["prunedLex"] + 4:pend]
emit("pruned-row-twice", "refuse", prec.at["prunedLex"], struct.pack("<I", 2) + prow_bytes + prow_bytes, 4 + len(prow_bytes))
# the last family ends the record (cacheblob.read_record holds the same): one byte past it is a layout this reader does not know
emit("record-trailing-byte", "refuse", pend - 1, blob[pend - 1:pend] + b"\x00", 1)
PY
if [ -z "$N" ] || [ "$N" -lt 2 ] || [ ! -s "$C/plan.tsv" ]; then
    no "(C) no baseline to doctor (cached_records='${N:-none}', planner: $( head -c 200 "$C/plan.err" ))"
else
    judged=0
    while IFS="$( printf '\t' )" read -r name kind; do
        cp "$C/$name.cache" "$C/run.cache"
        RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$C/run.cache" --no-stable >"$C/out.map" 2>"$C/out.err"; rc=$?
        got="$( grep -oE 'cached_records=[0-9]+' "$C/out.err" | head -1 | cut -d= -f2 )"
        want=$N; [ "$kind" = refuse ] && want=$(( N - 1 ))
        if [ "$rc" -ne 0 ]; then no "(C) $name: exit $rc"
        elif [ "$got" != "$want" ]; then no "(C) $name: cached_records=${got:-none}, expected $want of $N ($kind)"
        elif ! cmp -s "$C/out.map" "$C/truth.map"; then no "(C) $name: output differs from --no-cache"
        else ok "(C) $name: cached_records=$got of $N ($kind), output byte-identical to --no-cache"; judged=$(( judged + 1 )); fi
    done <"$C/plan.tsv"
    [ "$judged" -gt 0 ] || no "(C) no corruption arm was judged"
fi

[ "$fail" -eq 0 ] && echo "blobcodeccheck: ALL PASS" || { echo "blobcodeccheck: SOME CHECKS FAILED"; exit 1; }
