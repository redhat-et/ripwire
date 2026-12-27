"""cacheblob.py — the ONE Python reader of ripwire's parse-cache blob (kCacheVersion 66: format 61's compact row codec, the
v62 FileHealth minifiedLineBytes slot, the v63 pruned-lex family and the v65 FileHealth copyrightHolder slot; v66 only
appends three LocalBindKind values, RubyGroupSelf, RubyGroupMixin and RubyBlockTaker, so every record walks as at v65).

It mirrors src/ingest_cache.h field by field: readRecordHead, the subtoken dictionary, the record's string table, and each
family's row reader (readDef, readRef, readInclude, readBind, readFfi, readRouteDef, readRouteUse, readConstOpen,
readConstruct), then the raw-framed pruned-lex family (readPrunedLexFamily). Every record must decode to its exact last byte; anything else raises LayoutError — a layout this reader
no longer understands is a failure, never a guess. Gates import it instead of carrying their own walker:
    sys.path.insert(0, ROOT + "/test/lib"); import cacheblob
    for rec in cacheblob.records(blob_bytes): rec.rel, rec.head, rec.dict, rec.strings, rec.rows["refs"][0]["name"]
Each row is a dict of its fields (names as in the C++ structs) plus "@": the byte offset of every fixed enum byte and of
the first byte of every varint, keyed by field — so a mutation planner can find a field without re-deriving the layout.
Bump CACHE_VERSION together with kCacheVersion when the record layout changes.
"""
import struct

CACHE_VERSION = 66
HEADER_BYTES, TRAILER_BYTES, ENTRY_BYTES = 25, 24, 32
FAMILIES = ("defs", "refs", "incs", "binds", "ffis", "routeDefs", "routeUses", "constOpens", "constructs")   # the head counts' order
TAIL_FAMILIES = ("prunedLex",)   # v63 (MINIFIED-NEUTRAL): after the row-codec families, raw framing, no head count
ALL_FAMILIES = FAMILIES + TAIL_FAMILIES
HEALTH_U32S = 8                  # FileHealth: errNodes .. useBoundsBlanked, minifiedLineBytes (v62; v61 held nlBytes), copyrightHolder (v65)
TANGLE_NO_CAP, WHOLE_RESULT, EV_WHY_TAGS = 0xFFFFFFFF, 0xFF, 8

# presence-mask bit order per family (ingest_cache.h DefBit, RefBit, IncBit, BindBit, FfiBit, RouteBit, ConstOpenBit)
DEF_BITS = ("name", "dlWeighted", "tokens", "loc", "bodyByte", "cx", "cloneKey", "ev", "params", "arityExact", "paramsMin", "ccx",
            "maxNest", "fnScopeStart", "fnScopeEnd", "testScope", "scope", "locals", "ppAlt", "humps", "deepLoc", "steer",
            "deepDispatch", "nestArmCut", "maxBlock10", "cross", "recovered", "internalLinkage", "scopeRootsStd", "entryDecl") \
    + tuple("evWhy%d" % k for k in range(EV_WHY_TAGS))
REF_BITS = ("name", "argCountKnown", "argCount", "valueUse", "memberCall", "memberRoot", "recvVar", "fieldName", "qualifier",
            "composeRel", "memberPath", "isInherit", "isDocLink", "isCompose", "viaArrow", "qualifierRootsStd", "memberCtor",
            "memberVia", "memberFactory", "forwarded", "trailingLambda")
INC_BITS = ("target", "isAngle", "isLazy", "isSymbolic", "isValueUse", "isDeferred")
BIND_BITS = ("var", "typeName", "importedName", "resultIndex", "isFromAssignment", "unwrapDepth")
FFI_BITS = ("lowConf", "aliasName", "targetName", "targetScope")
ROUTE_BITS = ("path", "handlerName")
CONSTOPEN_BITS = ("namespaceOnly", "written")
DEF_STRINGS, DEF_FLAGS = {"name", "scope"}, {"entryDecl"}
REF_STRINGS = {"name", "memberRoot", "recvVar", "fieldName", "qualifier", "composeRel", "memberPath", "memberCtor", "memberVia"}
REF_FLAGS = {"argCountKnown", "valueUse", "memberCall", "isDocLink", "isCompose", "viaArrow", "qualifierRootsStd", "memberFactory",
             "forwarded", "trailingLambda"}


class LayoutError(Exception):
    pass


class Reader:
    def __init__(self, data, pos, end):
        self.b, self.p, self.end = data, pos, end

    def need(self, n):
        if self.p + n > self.end:
            raise LayoutError("read past the record end at %d" % self.p)

    def u8(self):
        self.need(1); v = self.b[self.p]; self.p += 1; return v

    def u32(self):
        self.need(4); v = struct.unpack_from("<I", self.b, self.p)[0]; self.p += 4; return v

    def u64(self):
        self.need(8); v = struct.unpack_from("<Q", self.b, self.p)[0]; self.p += 8; return v

    def str32(self):
        n = self.u32(); self.need(n); v = bytes(self.b[self.p:self.p + n]); self.p += n; return v

    def vu(self):
        v = shift = 0
        while True:
            byte = self.u8(); v |= (byte & 0x7F) << shift
            if not byte & 0x80:
                if v >> 64:
                    raise LayoutError("varint past 64 bits")
                return v
            shift += 7
            if shift > 63:
                raise LayoutError("varint longer than ten bytes")

    def vdelta(self, base):
        z = self.vu(); v = base + ((-(z >> 1) - 1) if z & 1 else (z >> 1))
        if not 0 <= v <= 0xFFFFFFFF:
            raise LayoutError("delta leaves u32")
        return v


def varint(v):
    """The bytes ByteW::vu writes for v."""
    out = bytearray()
    while v >= 0x80:
        out.append((v & 0x7F) | 0x80); v >>= 7
    out.append(v)
    return bytes(out)


def zigzag(delta):
    return delta << 1 if delta >= 0 else ((-delta) << 1) - 1


class Record:
    """One decoded record: rel (bytes), head (dict), dict (list of u64), strings (list of bytes), rows {family: [row dict]},
    offset/length in the blob, and the offsets "@" of the string-table count and each family count."""


def _row(r, at):
    return {"@": at}


def _mask(r, row, bits):
    row["@"]["mask"] = r.p
    m = r.vu()
    if m >> len(bits):
        raise LayoutError("presence bit past the family's fields")
    return {name: bool(m >> k & 1) for k, name in enumerate(bits)}


def _text(r, row, strings, field):
    row["@"][field] = r.p
    i = r.vu()
    if i >= len(strings):
        raise LayoutError("string index past the table")
    return strings[i]


def _num(r, row, field):
    row["@"][field] = r.p
    return r.vu()


def read_def(r, strings, cur, dict_count):
    row = _row(r, {})
    at = row["@"]
    at["kind"] = r.p; row["kind"] = r.u8()
    at["lang"] = r.p; row["lang"] = r.u8()
    at["line"] = r.p; row["line"] = r.vdelta(cur[1])
    at["startByte"] = r.p; row["startByte"] = r.vdelta(cur[0])
    cur[0], cur[1] = row["startByte"], row["line"]
    at["endByte"] = r.p; row["endByte"] = r.vdelta(row["startByte"])
    at["nameByte"] = r.p; row["nameByte"] = r.vdelta(row["startByte"])
    on = _mask(r, row, DEF_BITS)
    for f in DEF_BITS:
        row.setdefault(f, 0)
    row["name"] = row["scope"] = b""; row["maxBlock10"] = TANGLE_NO_CAP; row["cloneKey"] = 0
    for f in DEF_BITS:
        if not on[f]:
            continue
        if f in DEF_STRINGS:
            row[f] = _text(r, row, strings, f)
        elif f in DEF_FLAGS:
            row[f] = 1
        elif f == "bodyByte":
            at[f] = r.p; row[f] = r.vdelta(row["startByte"])
        elif f == "cloneKey":
            at[f] = r.p; row[f] = r.u64()
        else:
            row[f] = _num(r, row, f)
    row["evWhy"] = tuple(row.pop("evWhy%d" % k) for k in range(EV_WHY_TAGS))
    tokens = row.pop("tokens")
    idx_w = 1 if dict_count <= 0x100 else 2 if dict_count <= 0x10000 else 4
    row["postings"] = ()
    if tokens:
        at["tfWidth"] = r.p; tf_w = r.u8()
        if tf_w not in (1, 2, 4):
            raise LayoutError("tf width")
        r.need(tokens * (idx_w + tf_w))
        idx = [int.from_bytes(r.b[r.p + k * idx_w:r.p + (k + 1) * idx_w], "little") for k in range(tokens)]; r.p += tokens * idx_w
        tfs = [int.from_bytes(r.b[r.p + k * tf_w:r.p + (k + 1) * tf_w], "little") for k in range(tokens)]; r.p += tokens * tf_w
        row["postings"] = tuple(zip(idx, tfs))
        at["postingsBytes"] = bytes(r.b[at["tfWidth"]:r.p])
    return row


def read_ref(r, strings, cur, _dict_count):
    row = _row(r, {}); at = row["@"]
    for f in ("lang", "role", "recv"):
        at[f] = r.p; row[f] = r.u8()
    at["startByte"] = r.p; row["startByte"] = r.vdelta(cur[0])
    at["line"] = r.p; row["line"] = r.vdelta(cur[1])
    cur[0], cur[1] = row["startByte"], row["line"]
    on = _mask(r, row, REF_BITS)
    row["baseBind"] = 0
    for f in REF_BITS:
        if f in REF_STRINGS:
            row[f] = _text(r, row, strings, f) if on[f] else b""
        elif f in REF_FLAGS:
            row[f] = on[f]
        elif f == "argCount":
            row[f] = _num(r, row, f) if on[f] else 0
        elif f == "isInherit":
            row[f] = on[f]
            if on[f]:
                row["baseBind"] = _num(r, row, "baseBind")
    return row


def _family_row(fixed, bits, strings_of, numbers_of, deltas=()):
    """A small family's reader: fixed u8 fields, then varint/delta fields, then the mask and its payloads."""
    def read(r, strings, cur, _dict_count):
        row = _row(r, {}); at = row["@"]
        for f in fixed:
            at[f] = r.p; row[f] = r.u8()
        for f, base in deltas:
            at[f] = r.p
            row[f] = r.vdelta(cur[0] if base == "cursor.start" else cur[1] if base == "cursor.line" else row[base]) if base else r.vu()
            if base == "cursor.start":
                cur[0] = row[f]
            elif base == "cursor.line":
                cur[1] = row[f]
        on = _mask(r, row, bits)
        for f in bits:
            if f in strings_of:
                row[f] = _text(r, row, strings, f) if on[f] else b""
            elif f in numbers_of:
                row[f] = _num(r, row, f) if on[f] else numbers_of[f]
            else:
                row[f] = on[f]
        return row
    return read


def read_construct(r, strings, cur, _dict_count):
    row = _row(r, {}); at = row["@"]
    at["tag"] = r.p; row["tag"] = r.u8()
    at["startByte"] = r.p; row["startByte"] = r.vdelta(cur[0])
    at["line"] = r.p; row["line"] = r.vdelta(cur[1])
    cur[0], cur[1] = row["startByte"], row["line"]
    return row


def read_pruned_lex(r, strings, cur, _dict_count):
    """ingest_cache.h readPrunedLexFamily's one row: u32 defCount, u64 dlWeighted, u32 n, n x u64 hash, n x u32 df. The
    hashes are strictly ascending and every df is in [1, defCount], or the C++ reader refuses the record."""
    row = _row(r, {}); at = row["@"]
    at["defCount"] = r.p; row["defCount"] = r.u32()
    at["dlWeighted"] = r.p; row["dlWeighted"] = r.u64()
    at["n"] = r.p; n = r.u32()
    r.need(12 * n)
    at["tokenHashes"] = r.p; row["tokenHashes"] = struct.unpack_from("<%dQ" % n, r.b, r.p); r.p += 8 * n
    at["tokenDfs"] = r.p; row["tokenDfs"] = struct.unpack_from("<%dI" % n, r.b, r.p); r.p += 4 * n
    hs, dfs = row["tokenHashes"], row["tokenDfs"]
    if any(hs[k] >= hs[k + 1] for k in range(n - 1)) or any(not 1 <= df <= row["defCount"] for df in dfs):
        raise LayoutError("pruned-lex row out of shape (hashes not ascending, or a df outside [1, defCount])")
    return row


READERS = {
    "defs": read_def,
    "refs": read_ref,
    "incs": _family_row((), INC_BITS, {"target"}, {}, (("byte", "cursor.start"),)),
    "binds": _family_row(("lang", "kind"), BIND_BITS, {"var", "typeName", "importedName"}, {"resultIndex": WHOLE_RESULT, "unwrapDepth": 0},
                         (("startByte", "cursor.start"), ("spanStart", "startByte"), ("spanEnd", "spanStart"))),
    "ffis": _family_row(("kind",), FFI_BITS, {"aliasName", "targetName", "targetScope"}, {}),
    "routeDefs": _family_row(("method",), ROUTE_BITS, {"path", "handlerName"}, {}, (("line", None),)),
    "routeUses": _family_row(("method",), ROUTE_BITS[:1], {"path"}, {}, (("startByte", None), ("line", None))),
    "constOpens": _family_row((), CONSTOPEN_BITS, {"written"}, {}, (("startByte", None), ("endByte", "startByte"))),
    "constructs": read_construct,
    "prunedLex": read_pruned_lex,
}


def frame(blob):
    """(version, entries) — entries are (pathHash, recOffset, contentHash, recLength, recSum) in table order."""
    if len(blob) < HEADER_BYTES + TRAILER_BYTES or blob[:4] != b"CTPK":
        raise LayoutError("not a parse-cache blob")
    version = struct.unpack_from("<I", blob, 4)[0]
    table, n = struct.unpack_from("<QI", blob, len(blob) - TRAILER_BYTES)
    if table + n * ENTRY_BYTES != len(blob) - TRAILER_BYTES:
        raise LayoutError("table bounds")
    return version, [struct.unpack_from("<QQQII", blob, table + i * ENTRY_BYTES) for i in range(n)]


def read_record(blob, off, length):
    r = Reader(blob, off, off + length); rec = Record()
    rec.offset, rec.length = off, length
    rec.rel = r.str32()
    rec.head = {"hash": r.u64(), "size": r.u64(), "mtime": r.u64(), "ctime": r.u64(),
                "health": tuple(r.u32() for _ in range(HEALTH_U32S)), "counts": tuple(r.u32() for _ in range(9))}
    n = r.u32(); r.need(8 * n)
    rec.dict = [struct.unpack_from("<Q", blob, r.p + 8 * k)[0] for k in range(n)]; r.p += 8 * n
    rec.at = {"strings": r.p}
    n = r.u32(); rec.strings = []
    for _ in range(n):
        ln = r.vu(); r.need(ln); rec.strings.append(bytes(blob[r.p:r.p + ln])); r.p += ln
    rec.rows = {}
    for fam in ALL_FAMILIES:
        rec.at[fam] = r.p
        cur = [0, 0]
        rows = rec.rows[fam] = []
        for _ in range(r.u32()):
            before, start = tuple(cur), r.p
            row = READERS[fam](r, rec.strings, cur, len(rec.dict))
            row["@"]["row"], row["@"]["cursor"] = (start, r.p), before
            rows.append(row)
    if len(rec.rows["prunedLex"]) > 1:
        raise LayoutError("record %r carries %d pruned-lex rows; the writer emits at most one" % (rec.rel, len(rec.rows["prunedLex"])))
    if r.p != off + length:
        raise LayoutError("record %r ends at %d, its table entry says %d" % (rec.rel, r.p, off + length))
    return rec


def records(blob):
    """Every record of a version-CACHE_VERSION blob, in table order."""
    version, entries = frame(blob)
    if version != CACHE_VERSION:
        raise LayoutError("blob format %d, this reader knows %d — update test/lib/cacheblob.py with kCacheVersion" % (version, CACHE_VERSION))
    return [read_record(blob, e[1], e[3]) for e in entries]


def fnv_lanes(data):
    """ingest_cache.h blobChecksum / recordSum32's digest (recSum is its low 32 bits)."""
    P, M = 1099511628211, (1 << 64) - 1
    lane = [1469598103934665603, 1099511628211, 0x100000001b3, 0x9e3779b97f4a7c15,
            0xc2b2ae3d27d4eb4f, 0x165667b19e3779f9, 0xff51afd7ed558ccd, 0xc4ceb9fe1a85ec53]
    k8 = len(data) - len(data) % 8
    for i in range(0, k8, 8):
        for k in range(8):
            lane[k] = ((lane[k] ^ data[i + k]) * P) & M
    for k, i in enumerate(range(k8, len(data))):
        lane[k] = ((lane[k] ^ data[i]) * P) & M
    h = 1469598103934665603
    for k in range(8):
        h = ((h ^ lane[k]) * P) & M
    return h


def splice(blob, off, old_len, new_bytes):
    """A copy of `blob` with bytes [off, off+old_len) of ONE record replaced by new_bytes (any length): the record's length,
    every later record's offset, the table offset, every recSum and the table digest are rebuilt, so the only thing that
    can refuse the result is the record decoder itself."""
    _, entries = frame(blob)
    table = struct.unpack_from("<Q", blob, len(blob) - TRAILER_BYTES)[0]
    shift = len(new_bytes) - old_len
    body = bytearray(blob[:table]); body[off:off + old_len] = new_bytes
    rows = []
    for (ph, ro, ch, rl, rs) in entries:
        if ro <= off < ro + rl:
            rl += shift
        elif ro > off:
            ro += shift
        rows.append([ph, ro, ch, rl, 0])
    for row in rows:
        row[4] = fnv_lanes(bytes(body[row[1]:row[1] + row[3]])) & 0xFFFFFFFF
    tbl = b"".join(struct.pack("<QQQII", *row) for row in rows)
    new_table = len(body)
    digest = fnv_lanes(bytes(body[:HEADER_BYTES]) + tbl)
    return bytes(body) + tbl + struct.pack("<QIIQ", new_table, len(rows), 0, digest)


def _vdelta(v, base):
    return varint(zigzag(v - base))


def encode_row(family, row, strings):
    """The bytes ingest_cache.h's writer emits for `row` (a dict as the readers return it, possibly edited), given its
    record's string table and the cursor the row was read against (row["@"]["cursor"]). A string not in the table raises."""
    cur = row["@"]["cursor"]
    sid = lambda v: varint(strings.index(v))
    out = bytearray()
    def mask(bits, on):
        out.extend(varint(sum(1 << k for k, f in enumerate(bits) if on[f])))
    if family == "defs":
        out += bytes([row["kind"], row["lang"]]) + _vdelta(row["line"], cur[1]) + _vdelta(row["startByte"], cur[0])
        out += _vdelta(row["endByte"], row["startByte"]) + _vdelta(row["nameByte"], row["startByte"])
        vals = dict(row); vals["tokens"] = len(row["postings"])
        for k in range(EV_WHY_TAGS):
            vals["evWhy%d" % k] = row["evWhy"][k]
        on = {f: (vals[f] != TANGLE_NO_CAP if f == "maxBlock10" else bool(vals[f])) for f in DEF_BITS}
        mask(DEF_BITS, on)
        for f in DEF_BITS:
            if not on[f] or f in DEF_FLAGS:
                continue
            out += sid(vals[f]) if f in DEF_STRINGS else _vdelta(vals[f], row["startByte"]) if f == "bodyByte" \
                else struct.pack("<Q", vals[f]) if f == "cloneKey" else varint(vals[f])
        if row["postings"]:
            out += row["@"]["postingsBytes"]
    elif family == "refs":
        out += bytes([row["lang"], row["role"], row["recv"]]) + _vdelta(row["startByte"], cur[0]) + _vdelta(row["line"], cur[1])
        on = {f: bool(row[f]) for f in REF_BITS}
        mask(REF_BITS, on)
        for f in REF_BITS:
            if on[f] and f in REF_STRINGS:
                out += sid(row[f])
            elif on[f] and f == "argCount":
                out += varint(row[f])
            elif on[f] and f == "isInherit":
                out += varint(row["baseBind"])
    elif family == "prunedLex":
        hs, dfs = row["tokenHashes"], row["tokenDfs"]
        out += struct.pack("<IQI", row["defCount"], row["dlWeighted"], len(hs)) + struct.pack("<%dQ" % len(hs), *hs) + struct.pack("<%dI" % len(dfs), *dfs)
    elif family == "constructs":
        out += bytes([row["tag"]]) + _vdelta(row["startByte"], cur[0]) + _vdelta(row["line"], cur[1])
    else:
        spec = {"incs": ((), INC_BITS, (("byte", "cursor.start"),)), "binds": (("lang", "kind"), BIND_BITS, (("startByte", "cursor.start"), ("spanStart", "startByte"), ("spanEnd", "spanStart"))),
                "ffis": (("kind",), FFI_BITS, ()), "routeDefs": (("method",), ROUTE_BITS, (("line", None),)),
                "routeUses": (("method",), ROUTE_BITS[:1], (("startByte", None), ("line", None))), "constOpens": ((), CONSTOPEN_BITS, (("startByte", None), ("endByte", "startByte")))}[family]
        fixed, bits, deltas = spec
        out += bytes(row[f] for f in fixed)
        for f, base in deltas:
            out += _vdelta(row[f], cur[0] if base == "cursor.start" else cur[1] if base == "cursor.line" else row[base]) if base else varint(row[f])
        defaults = {"resultIndex": WHOLE_RESULT}
        on = {f: row[f] != defaults.get(f, 0) and row[f] != b"" and row[f] is not False for f in bits}
        mask(bits, on)
        for f in bits:
            if on[f] and isinstance(row[f], bytes):
                out += sid(row[f])
            elif on[f] and not isinstance(row[f], bool):
                out += varint(row[f])
    return bytes(out)
