#!/usr/bin/env bash
# blobcodeccheck.sh — the parse-cache COMPACT ROW CODEC (kCacheVersion 61, lane leaner-blob; ingest_cache.h, the note above
# RowCursor) is exact, small, and refuses what it cannot read.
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
#       families must hold rows in the fixture, or the arm would not reach that family's reader.
#   (D) LAYOUT. test/lib/cacheblob.py (the one Python reader of the format) walks every record of both blobs to its exact
#       last byte, each family's row count equals the head's copy, every row re-encoded by cacheblob.encode_row is the C++
#       writer's bytes exactly, and the writer's table invariants hold: no empty and no duplicate string-table entry, and
#       every entry is referenced by some row.
#   (A) ANSWERS. The warm map, --for, --callers, --defs and --uses are byte-identical to --no-cache.
#   (S) SIZE CEILING. The record bodies (record bytes less the fixed head and the subtoken dictionary, whose layout format 61
#       did not change, so the measure is the same for every format) average at most CEIL (24) bytes per fact row. Format 60
#       wrote 66 B per row on this fixture, format 61 writes 15 (measured 2026-12-08). RED on a format-60 binary.
#   (C) CORRUPTION. One field of one record is doctored and every recSum and the table digest rebuilt (cacheblob.splice),
#       so the only thing that can refuse the record is the row decoder: an eleven-byte varint, a varint past 64 bits, a
#       presence bit past the family's fields, a string index past the table, a delta that leaves u32, a 16-bit field
#       of 0x10000, a string-table count past the bytes left, a string entry longer than the record, and the record cut one
#       byte short. Each: exit 0, exactly that record refused (cached_records = N-1), output byte-identical to --no-cache.
#       Controls (an in-range 0xFFFF argCount, another valid string index): the record is ACCEPTED (cached_records = N), so
#       the refusals come from the decoder's checks and not from a digest the mutation failed to rebuild.
#
# Usage:  test/blobcodeccheck.sh   |   RIPWIRE_BIN=build/ripwire test/blobcodeccheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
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

# ── the fixture: every one of the nine families ───────────────────────────────────────────────────────────────────
FX="$TMP/fx"; mkdir -p "$FX/ffi" "$FX/routes" "$FX/cpp" "$FX/py" "$FX/rb"
cp -R "$ROOT/test/ffifix/." "$FX/ffi/"            # FFI aliases (pybind11, extern "C", ctypes)
cp -R "$ROOT/test/routeedgefix/." "$FX/routes/"   # route defs and uses
cp "$ROOT/src/pagerank.cpp" "$ROOT/src/pagerank.h" "$FX/cpp/"   # C++ defs, refs, binds, includes
cp "$ROOT/test/pargates.py" "$FX/py/"             # Python defs, refs, binds, imports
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
( cd "$FX" && git init -q && git add -A && git -c user.name=g -c user.email=g@example.invalid commit -qm fixture ) || { no "could not commit the fixture"; exit 1; }
W="$TMP/w"; mkdir -p "$W"
"$BIN" "$FX" --no-cache --no-stable >"$W/truth.map" 2>/dev/null
# a --quality-delta ingest is the one that records construct hits (ingest.h WantConstructHits); it also writes the blob
RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$W/b1.cache" --quality-delta --no-stable >/dev/null 2>"$W/cold.err"
cp "$W/b1.cache" "$W/b2.cache"
printf '\n# blobcodeccheck: touched\n' >> "$FX/py/pargates.py"
RIPWIRE_CACHE_STATS=1 "$BIN" "$FX" --cache="$W/b2.cache" --quality-delta --no-stable >/dev/null 2>"$W/warm.err"
WARM_REUSED="$( grep -oE 'reused=[0-9]+' "$W/warm.err" | head -1 | cut -d= -f2 )"   # records decoded and served (the touched file reparses)

python3 - "$ROOT/test/lib" "$W/b1.cache" "$W/b2.cache" "py/pargates.py" >"$W/rd.txt" 2>&1 <<'PY'
import sys
sys.path.insert(0, sys.argv[1]); import cacheblob
b1, b2, touched = open(sys.argv[2], "rb").read(), open(sys.argv[3], "rb").read(), sys.argv[4].encode()
def check(blob, tag):
    recs = cacheblob.records(blob)          # raises LayoutError unless every record decodes to its exact last byte
    rows = {f: 0 for f in cacheblob.FAMILIES}; bad = 0; entries = 0
    for rec in recs:
        for k, fam in enumerate(cacheblob.FAMILIES):
            n = len(rec.rows[fam]); rows[fam] += n
            if fam != "constructs" or rec.head["counts"][8] != 0xFFFFFFFF:
                if n != rec.head["counts"][k]:
                    bad += 1; print("LAYOUT %s %s: %s rows %d, head says %d" % (tag, rec.rel, fam, n, rec.head["counts"][k]))
        used = set()
        for fam in cacheblob.FAMILIES:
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
    for (_, off, _, ln, _) in entries:
        kl = struct.unpack_from("<I", blob, off)[0]; p = off + 4 + kl + 32 + 24
        counts = struct.unpack_from("<9I", blob, p); p += 36
        dc = struct.unpack_from("<I", blob, p)[0]; p += 4 + 8 * dc
        body += off + ln - p; rows_ += sum(c for c in counts[:8]) + (counts[8] if counts[8] != 0xFFFFFFFF else 0)
    return body, rows_
body, nrows = body_bytes(b1)
print("SIZE body=%d rows=%d perrow=%.2f" % (body, nrows, body / max(nrows, 1)))
try:
    a, rows, bad1 = check(b1, "b1"); b, _, bad2 = check(b2, "b2")
except cacheblob.LayoutError as e:
    print("LAYOUTERROR %s" % e); sys.exit(0)
same = sum(1 for k in a if k in b and a[k] == b[k]); differ = sorted(k.decode() for k in a if k in b and a[k] != b[k])
print("ROUNDTRIP records=%d same=%d differ=%d differing=%s only=%d" % (len(a), same, len(differ), ",".join(differ), len(set(a) ^ set(b))))
print("EMPTYFAMILIES %s" % ",".join(f for f in cacheblob.FAMILIES if rows[f] == 0))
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

# ── (A) warm answers equal --no-cache ─────────────────────────────────────────────────────────────────────────────
nA=0; k=0
for args in "" "--for=render widget" "--callers=total" "--defs=render" "--uses=helper"; do
    k=$(( k + 1 ))
    "$BIN" "$FX" --no-cache --no-stable ${args:+"$args"} >"$W/a_cold.$k" 2>/dev/null
    RIPWIRE_NO_WARMSNAP=1 "$BIN" "$FX" --cache="$W/b2.cache" --no-stable ${args:+"$args"} >"$W/a_warm.$k" 2>/dev/null
    if [ -s "$W/a_cold.$k" ] && cmp -s "$W/a_cold.$k" "$W/a_warm.$k"; then nA=$(( nA + 1 )); else no "(A) warm '${args:-map}' differs from --no-cache"; fi
done
[ "$nA" -eq 5 ] && ok "(A) 5 warm answers (map, --for, --callers, --defs, --uses) byte-identical to --no-cache"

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
