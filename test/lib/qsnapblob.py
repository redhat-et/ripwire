# qsnapblob.py — read and forge a qsnap blob by STRUCTURE, not by fixed offsets (test/qsnapproducercheck.sh,
# test/qdcouplingcheck.sh). Exit 3 = cannot parse: a parse that does not land exactly on the trailer is a FAIL, never a guess.
import struct, sys

M64 = (1 << 64) - 1
def fnv1a64(data):
    h = 14695981039346656037
    for c in data:
        h = ((h ^ c) * 1099511628211) & M64
    return h

def coupling(body, cur):
    u32 = lambda at: struct.unpack_from("<I", body, at)[0]
    def text(at): return at + 4 + u32(at)
    def words(at): return at + 4 + 8 * u32(at)
    unread = u32(cur + 1); cur += 5                             # known u8, unreadLangs u32
    paths = u32(cur); cur += 4
    for _ in range(paths): cur = text(cur)
    for _ in range(4): cur = words(cur)                         # edges, cut, deferred (v46, #995), fileHashes
    cur += 8 * bin(unread).count("1")                           # one digest per unread language, no count (#990 fix round)
    dirsAt = cur
    dirs = u32(cur); cur += 4
    for _ in range(dirs): cur = text(cur) + 17                  # ca ce totalTypes abstractTypes (u32 each) + unknown u8
    cur += 9                                                    # classKnown u8, classUnreadLangs u32, classNameEdges u32
    classAt = cur                                               # classCount u32, then the type ids, then classEdges
    classes = u32(cur); cur += 4
    for _ in range(classes): cur = text(cur) + 4                # the type id + its RFC
    return words(cur), classAt, dirsAt                          # classEdges

defectAt = -1   # set by parse(): where the defect-site record (u32 count, then the pairs) starts (test/cachefuzzcheck.sh)

def parse(path, sha):
    blob = open(path, "rb").read()
    if len(blob) < 32:
        print("blob too short: %d bytes" % len(blob)); sys.exit(3)
    body = bytearray(blob[:-8])
    if struct.unpack("<Q", blob[-8:])[0] != fnv1a64(body) or body[:4] != b"QSNP":
        print("bad magic or trailer"); sys.exit(3)
    shaField = struct.pack("<Q", fnv1a64(sha.encode()))
    shaAt = body.find(shaField, 16, 64)
    if shaAt < 16:
        print("fnv1a64(sha) not found in the header"); sys.exit(3)
    cur = shaAt + 8
    for recBytes in (12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 0, 12, 16, 16, 16, 16, 0, 16, 0, 136, 8):   # ccx loc nest params defs mask maskReport failureDefault (v31) placeholder debug (v51) + its known byte, perfShape (v50) | bodyHash | moveCid (v28) | bodyCid (v30) | tangle (v36) + its known byte | tangleCap (v40) + its known byte | moveSketch key+128 B (v29) | cloneGroups
        if recBytes == 0:
            cur += 1; continue   # v51 / v36 / v40: the debug, tangle and tangleCap maps' known byte (a u8, no count)
        n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * recBytes
    deadAt = cur
    n = struct.unpack_from("<I", body, cur)[0]
    dead = [struct.unpack_from("<Q", body, cur + 4 + 8 * i)[0] for i in range(n)]
    cur += 4 + n * 8
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * 8   # publicApi
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * 12 + 1   # publicParamsBySym (v45) + its known byte
    global defectAt
    defectAt = cur
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * 16  # defectSites (v18): anchor + site per record
    cur, classAt, dirsAt = coupling(body, cur)                              # the coupling record (v44, src/qcoupling.h appendCouplingBlob)
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4                    # v47 bodySetBySym: key, count, count sorted hashes per key
    for _ in range(n):
        cur += 8; m = struct.unpack_from("<I", body, cur)[0]; cur += 4 + 8 * m
    cur += 1                                                                # its known byte
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * 16 + 1       # v49 superLinearSites: anchor + site per record, then superLinearKnown
    n = struct.unpack_from("<I", body, cur)[0]; cur += 4 + n * 8            # v53 blockGroups (BLOCK-HELD): the baseline's block-pair hashes
    if cur != len(body):
        print("structure does not end on the trailer (%d != %d)" % (cur, len(body))); sys.exit(3)
    return body, shaAt, deadAt, dead, classAt, dirsAt

def forgeClassEdge(body, classAt, dirsAt, out):
    # A record with ZERO class ids gains one class edge (0 -> 1): both endpoints outside the zero-entry index.
    # Only a blob whose class record is an empty known one (classKnown 1, classCount 0, no class edges) is forged; else exit 3.
    classes = struct.unpack_from("<I", body, classAt)[0]
    edges = struct.unpack_from("<I", body, classAt + 4)[0] if classes == 0 else -1
    known = body[classAt - 9]                                      # classKnown: the comparison reads class edges only when set
    if known != 1 or classes != 0 or edges != 0:
        print("class record not an empty known one (known=%d classes=%d edges=%d)" % (known, classes, edges)); sys.exit(3)
    # The v47 body sets follow the coupling record, so the forged edge is spliced in and the bytes after the class record kept.
    newBody = body[:classAt] + struct.pack("<II", 0, 1) + struct.pack("<Q", (0 << 32) | 1) + body[classAt + 8:]
    open(out, "wb").write(bytes(newBody) + struct.pack("<Q", fnv1a64(newBody)))
    print("class_edges_fed=1")

def writeForged(body, out, premise):
    open(out, "wb").write(bytes(body) + struct.pack("<Q", fnv1a64(body)))
    print(premise)

def firstDirCounts(body, dirsAt):
    # The offset of the first directory record's ca (then ce, totalTypes, abstractTypes, u32 each) and the record count.
    # A blob with no directory record cannot be forged: exit 3.
    dirs = struct.unpack_from("<I", body, dirsAt)[0]
    if dirs == 0:
        print("no directory record to forge"); sys.exit(3)
    return dirsAt + 8 + struct.unpack_from("<I", body, dirsAt + 4)[0], dirs

def forgeDirAbstract(body, classAt, dirsAt, out):
    # The first directory record claims one more abstract type than it has types (abstractTypes = totalTypes + 1).
    caAt, _ = firstDirCounts(body, dirsAt)
    struct.pack_into("<I", body, caAt + 12, struct.unpack_from("<I", body, caAt + 8)[0] + 1)
    writeForged(body, out, "dir_abstract_over_total=1")

def forgeDirCa(body, classAt, dirsAt, out):
    # The first directory record's ca names as many directories as the record holds (ca = dirCount): one more than can exist.
    caAt, dirs = firstDirCounts(body, dirsAt)
    struct.pack_into("<I", body, caAt, dirs)
    writeForged(body, out, "dir_ca_at_count=1")

def forgeClassId(body, classAt, dirsAt, out):
    # The first class id loses its "path\x1fname" separator (rewritten to '/', same length): a blob with no class id exits 3.
    if struct.unpack_from("<I", body, classAt)[0] == 0:
        print("no class id to forge"); sys.exit(3)
    textAt = classAt + 8
    sep = body.find(b"\x1f", textAt, textAt + struct.unpack_from("<I", body, classAt + 4)[0])
    if sep < 0:
        print("the first class id has no separator to drop"); sys.exit(3)
    body[sep] = ord("/")
    writeForged(body, out, "class_id_separator_dropped=1")

RECORD_FORGES = {"class-edge-forge": forgeClassEdge, "dir-abstract-forge": forgeDirAbstract, "dir-ca-forge": forgeDirCa,
                 "class-id-forge": forgeClassId}   # one coupling record each

def main():
    cmd, path, sha = sys.argv[1], sys.argv[2], sys.argv[3]
    body, shaAt, deadAt, dead, classAt, dirsAt = parse(path, sha)
    if cmd == "producer":
        print(body[16:shaAt].hex())
    elif cmd == "dead":
        for k in dead:
            print("%016x" % k)
    elif cmd == "forge":
        out, mode, flip = sys.argv[4], sys.argv[5], sys.argv[6] == "flip"
        keys = [] if mode == "drop-all" else sorted(set(dead) | {int(x, 16) for x in mode.split(",")})
        rec = struct.pack("<I", len(keys)) + b"".join(struct.pack("<Q", k) for k in keys)
        newBody = body[:deadAt] + rec + body[deadAt + 4 + 8 * len(dead):]
        if flip:
            for i in range(16, shaAt):
                newBody[i] ^= 0xFF
        open(out, "wb").write(bytes(newBody) + struct.pack("<Q", fnv1a64(newBody)))
        print("producer_bytes_flipped=%d" % (shaAt - 16 if flip else 0))
    elif cmd in RECORD_FORGES:
        RECORD_FORGES[cmd](body, classAt, dirsAt, sys.argv[4])
if __name__ == "__main__":   # test/cachefuzzcheck.sh imports parse()
    main()
