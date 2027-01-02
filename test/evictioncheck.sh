#!/usr/bin/env bash
# evictioncheck.sh — gate for A5 (cache-dir hygiene): the cache-ladder dir accumulates ripwire-* blobs
# (the main lean/rich parse-cache PLUS qsnap/qheadsnap) but only the qsnap/qheadsnap families ever
# evicted — the main family had NO evictor at all. --doctor measured ~11,914 blobs / 2.4 GB on a machine
# that runs ~20 parallel agent sessions across many repos.
#
# Policy under test (quality.h: evictOldCacheFamily generalized + sweepStaleCacheBlobsOnce; hooked from
# src/ingest.cpp's saveCache, right after the tmp->rename publish): at saveCache time, at most once per
# process, best-effort and silent — first delete any ripwire-* blob older than 30 days, THEN (only if the
# dir is still over budget) delete oldest-first until the dir total is under 2 GB. The blob this run just
# wrote/used is NEVER deleted by either pass.
#
# Y4 — BLOB-COUNT SHARDING: new blobs are written under a 2-hex-char shard subdir keyed on the
# blob's own filename hash (`resolveCacheBlobPath`/`blobShardHex`, quality.h); a pre-existing FLAT blob is
# still found and reused where it already sits (no migration step). evictOldCacheFamily now sweeps BOTH
# layouts. This gate seeds ONE of each family member in BOTH layouts (flat, the pre-Y4 shape; and inside a
# fixed shard dir, the new shape) to prove the sweep still finds+removes/keeps correctly across the mix, and
# confirms the run's OWN freshly-written blob lands in a shard dir (the new code path is really exercised,
# not just accidentally still flat).
#
# Checks (a private seeded TMPDIR so we own every byte the sweep can see):
#   (a) an OLD blob (mtime > 30 days, fixed past date) is swept by the age pass — in BOTH layouts.
#   (b) OVERSIZED filler — a single sparse blob that alone pushes the dir over 2 GB, with a mtime well
#       INSIDE the 30-day window (so only the size pass, not the age pass, can catch it) — is swept once
#       the dir total exceeds budget. This isolates the two mechanisms from each other.
#   (c) a FRESH, small blob (younger than the filler) survives both passes — in BOTH layouts.
#   (d) the blob THIS run itself just wrote (the real auto-cache for the seeded fixture repo) survives, AND
#       lands inside a shard subdir (not flat) — the Y4 write path is really exercised.
#   (e) the dir is back under budget after the sweep.
#   (f) concurrency smoke: two ripwire processes racing saveCache/eviction against the SAME seeded dir
#       (same fixture repo → same cache-file key) — neither crashes, both exit 0, both still emit
#       well-formed output. Matches the quality.h comment: loadCache self-heals a missing/torn file,
#       saveCache publishes via tmp-then-rename, and a double fs::remove of an already-gone file is a
#       benign ENOENT no-op — so two sweepers racing on the same stale blob is safe by construction.
#
#   (h) P1-1: the MRU root's SIBLING family is PINNED through a byte-budget sweep — the sweep takes another
#       root's blob instead, and says so once on stderr.
#  (h2) #334 follow-up: only THIS build's blobs of the MRU root are pinned; another build's (tagged or pre-tag)
#       are evictable.
#  (h3) …but only after every other root's blob: another build's MCP index of the MRU root survives when
#       evicting another root was enough.
#   (i) P1-1: when the pinned set ALONE exceeds the budget it is kept anyway, said once on stderr.
#   (j) P1-1: a sweep that evicts nothing writes ZERO bytes to stderr (the disclosure is conditional).
#   (k) ONE ROOT KEY FOR EVERY FAMILY: prime lean/rich/qheadsnap/qsnap/qchurn against one root; every blob
#       name must carry the SAME 16-hex root field, qchurn included (P1-1's stated gap).
#   (l) that key is a property of the ROOT, not its SPELLING: a trailing slash and a symlinked path add no
#       new key.
#   (s) CACHE-KEY: evicting a root's LAST parse blob takes its warm snapshots and VERB-FS records with it — a snapshot
#       is named by its blob's identity, so without the blob nothing can ever serve it (budget.sh S5 left a 308 MB one).
#  (s2) ...and inside one group a companion goes before the parse blob: one root over budget with three snapshot variants
#       gives up its oldest variants, not its blob.
#  (n2) RIPWIRE_CACHE_MAX_BLOBS counts this run's own blob (keepPath) within the limit: a NEWER other blob goes at limit 1.
#   (v) #1105: a killed run's materialized tree (ripwire-<tag>-<pid> directory) is reclaimed by the sweep
#       when it is at least a day old AND its <tree>.owner record names this boot and PID namespace AND no
#       process holds its pid. A real SIGKILLed run leaves such a tree and record (v0a) and loses both (v0b);
#       a run that ends normally leaves neither (v12). Seeded: dead owner reclaimed (v1); a fresh tree (v2),
#       a live pid (v3), a symlink (v4), forged names (v5), a regular file (v6) and a 23 h tree (v7) survive,
#       25 h goes (v7); no record (v8), another scope's or an empty record (v9) and a pid not ours to signal
#       (v11, needs a non-root uid) survive; pid 2147483647 is a pid and 2147483648 is not (v10). A run
#       SIGKILLed while it stages a changed-files tree also leaves <tree>.tar (v13a), reclaimed with the tree
#       (v13b); a kept tree keeps its archive (v13c). The lock sweep's age bound is the same day (c4).
#   (t) CACHE-KEY: least-recently-USED, per root. (t1) a run the snapshot serves refreshes the snapshot's mtime, not
#       the blob's (the blob's is the stat gate's racy-rule reference); (t2) the sweep dates a root's parse blob by its
#       group's newest member, so a root served today outlives a root merely written more recently.
#
# Sparse filler (truncate -s) keeps the ">2 GB" file logically oversized (what fs::file_size measures)
# without touching real disk, so the gate stays fast — which is also why arms (h)-(j) can exercise the REAL
# 2 GB budget rather than a test-only override. Does NOT edit regression.sh.
# Usage:  test/evictioncheck.sh   |   RIPWIRE_BIN=build_r2a1/ripwire test/evictioncheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
. "$ROOT/test/lib/statcompat.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" evictioncheck   # a binary that cannot run fails every arm: stop before them
command -v truncate >/dev/null 2>&1 || { echo "truncate required (sparse-file filler)"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
CACHEBASE="$TMP/cachebase"; CACHEDIR="$CACHEBASE/ripwire"; mkdir -p "$CACHEDIR"
REPO="$TMP/repo"; mkdir -p "$REPO"

# apparent (logical) byte size of a file — what fs::file_size measures, NOT `du`'s block-usage view
# (a sparse file's disk usage is ~0 but its apparent size is what the sweep's byte budget compares against).
apparentsize(){ size_of "$1" || echo 0; }
# Y4: shard-aware — every blob glob below now looks at both the flat top-level AND any 2-hex-char shard
# subdir (mindepth/maxdepth bound it to exactly the layouts the sweep itself understands; never an
# open-ended walk of a shared $TMPDIR).
allblobs(){ find "$CACHEDIR" -mindepth 1 -maxdepth 2 -name 'ripwire-*.bin' 2>/dev/null; }
dirapparentbytes(){
    local total=0 f sz
    while IFS= read -r f; do
        [ -e "$f" ] || continue
        sz="$( apparentsize "$f" )"
        total=$(( total + sz ))
    done < <( allblobs )
    echo "$total"
}

echo "evictioncheck: BIN=$BIN  CACHEDIR=$CACHEDIR"

# a tiny fixture so each run itself is fast; content only needs to parse cleanly.
printf 'int tiny( void )\n{\n    return 1;\n}\n' > "$REPO/f.cpp"

OLD="$CACHEDIR/ripwire-deadbeef0000aaaa-lean.bin"
FILLER="$CACHEDIR/ripwire-deadbeef0000bbbb-lean.bin"
FRESH="$CACHEDIR/ripwire-deadbeef0000cccc-lean.bin"
# Y4: a fixed shard dir seeded with its own old/fresh pair — proves the sweep reaches INTO the new layout,
# not just the flat legacy one, in the SAME run as the flat trio above (a realistic mixed-layout cache dir).
SHARDDIR="$CACHEDIR/7f"; mkdir -p "$SHARDDIR"
OLD_SH="$SHARDDIR/ripwire-deadbeef0000a1a1-lean.bin"
FRESH_SH="$SHARDDIR/ripwire-deadbeef0000c1c1-lean.bin"

# (a) an OLD blob — a fixed date far in the past, so it is always >30 days old regardless of when this
#     gate runs (no live date-arithmetic needed). Seeded in BOTH layouts.
printf 'stale-old-cache-blob' > "$OLD"
touch -t 202001010000 "$OLD"
printf 'stale-old-cache-blob-sharded' > "$OLD_SH"
touch -t 202001010000 "$OLD_SH"

# (b) OVERSIZED filler — a single sparse blob >2 GB on its own, mtime "now" (well inside the 30-day
#     window) so it can ONLY be swept by the size pass, never the age pass.
truncate -s 2600M "$FILLER"

sleep 1   # mtime-granularity separation: FRESH must sort newer than FILLER for the oldest-first size pass

# (c) a FRESH, small blob — must survive both passes. Seeded in BOTH layouts.
printf 'fresh-small-cache-blob' > "$FRESH"
printf 'fresh-small-cache-blob-sharded' > "$FRESH_SH"

beforecount="$( allblobs | wc -l | tr -d ' ' )"
if [ "$beforecount" -eq 5 ]; then ok "seed: 5 fake blobs in place (old/filler/fresh flat + old/fresh sharded)"; else no "seed setup wrong (count=$beforecount)"; fi
beforebytes="$( dirapparentbytes )"
[ "$beforebytes" -gt 2147483648 ] && ok "seed: dir already exceeds the 2 GB budget (~$beforebytes bytes)" \
    || no "seed: dir does not exceed budget yet (~$beforebytes bytes) — filler too small"

# Run pointed at the seeded dir via TMPDIR (the first rung of cacheDirLadder()) — no --cache/--no-cache,
# so ripwire takes its normal auto-cache path (defaultCachePath) and saveCache's hygiene hook fires for real.
env -u XDG_CACHE_HOME TMPDIR="$CACHEBASE" "$BIN" "$REPO" >"$TMP/run1.xml" 2>"$TMP/run1.err"
rc1=$?

if [ "$rc1" -eq 0 ]; then ok "run against the seeded dir exits 0"; else { no "run exited $rc1"; cat "$TMP/run1.err"; }; fi
if grep -q 'n="tiny"' "$TMP/run1.xml" 2>/dev/null; then ok "run output still correct (tiny present)"; else no "run output missing tiny()"; fi

if [ ! -e "$OLD" ]; then ok "OLD blob (flat, mtime > 30 days) swept"; else no "OLD flat blob survived — age sweep not working"; fi
if [ ! -e "$OLD_SH" ]; then ok "OLD blob (sharded, mtime > 30 days) swept"; else no "OLD sharded blob survived — age sweep does not reach the shard layout"; fi
if [ ! -e "$FILLER" ]; then ok "OVERSIZED filler swept once dir total exceeded 2 GB"; else no "oversized filler survived — size sweep not working"; fi
if [ -e "$FRESH" ]; then ok "FRESH small blob (flat) survives both passes"; else no "FRESH flat blob was wrongly swept"; fi
if [ -e "$FRESH_SH" ]; then ok "FRESH small blob (sharded) survives both passes"; else no "FRESH sharded blob was wrongly swept"; fi

aftercount="$( allblobs | wc -l | tr -d ' ' )"
# FRESH (both layouts) survive + exactly the real blob(s) this run just wrote/used remain (lean cache for the fixture repo).
[ "$aftercount" -ge 3 ] && ok "this run's own just-written cache blob survives alongside FRESH x2 ($aftercount file(s) remain)" \
    || no "this run's own cache blob is missing — keepPath not honored ($aftercount file(s) remain)"

ownblob="$( allblobs | grep -v -e "$FRESH" -e "$FRESH_SH" )"
if [ -n "$ownblob" ]; then ok "this run's own cache blob found: $( basename "$ownblob" )"; else no "could not locate this run's own cache blob at all"; fi
printf '%s' "$ownblob" | grep -qE '/[0-9a-f]{2}/ripwire-' \
    && ok "this run's own cache blob landed in a SHARD subdir (Y4 write path exercised, not just flat)" \
    || no "this run's own cache blob is still FLAT — resolveCacheBlobPath did not shard a fresh write ($ownblob)"

afterbytes="$( dirapparentbytes )"
[ "$afterbytes" -lt 2147483648 ] && ok "cache dir back under the 2 GB budget after the sweep (~$afterbytes bytes)" \
    || no "cache dir still over budget after the sweep (~$afterbytes bytes)"

# ── (f) concurrency smoke: reseed a stale + oversized blob, fire two ripwire processes at the SAME dir ────
# Win 2 (ingest.cpp) skips saveCache entirely on a no-change warm run — and the eviction sweep lives
# INSIDE saveCache — so the fixture must actually change here, or neither concurrent run would touch
# saveCache at all and this check would pass vacuously.
printf 'int tiny2( void )\n{\n    return 2;\n}\n' >> "$REPO/f.cpp"
OLD2="$CACHEDIR/ripwire-deadbeef0000dddd-lean.bin"
FILLER2="$CACHEDIR/ripwire-deadbeef0000eeee-lean.bin"
printf 'stale-old-cache-blob-2' > "$OLD2"; touch -t 202001010000 "$OLD2"
truncate -s 2600M "$FILLER2"

env -u XDG_CACHE_HOME TMPDIR="$CACHEBASE" "$BIN" "$REPO" >"$TMP/run2a.xml" 2>"$TMP/run2a.err" &
pid_a=$!
env -u XDG_CACHE_HOME TMPDIR="$CACHEBASE" "$BIN" "$REPO" >"$TMP/run2b.xml" 2>"$TMP/run2b.err" &
pid_b=$!
wait "$pid_a"; rc_a=$?
wait "$pid_b"; rc_b=$?

if [ "$rc_a" -eq 0 ]; then ok "concurrent run A exits 0"; else { no "concurrent run A exited $rc_a"; cat "$TMP/run2a.err"; }; fi
if [ "$rc_b" -eq 0 ]; then ok "concurrent run B exits 0"; else { no "concurrent run B exited $rc_b"; cat "$TMP/run2b.err"; }; fi
if grep -q 'n="tiny"' "$TMP/run2a.xml" 2>/dev/null; then ok "concurrent run A output well-formed (tiny present)"; else no "concurrent run A output malformed"; fi
if grep -q 'n="tiny"' "$TMP/run2b.xml" 2>/dev/null; then ok "concurrent run B output well-formed (tiny present)"; else no "concurrent run B output malformed"; fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/run2a.xml" 2>/dev/null; then ok "concurrent run A: xml well-formed"; else no "concurrent run A: xml malformed"; fi
    if xmllint --noout "$TMP/run2b.xml" 2>/dev/null; then ok "concurrent run B: xml well-formed"; else no "concurrent run B: xml malformed"; fi
fi
if [ ! -e "$OLD2" ]; then ok "concurrency: stale blob swept without either process crashing"; else no "concurrency: stale blob survived both sweeps"; fi
if [ ! -e "$FILLER2" ]; then ok "concurrency: oversized filler swept without either process crashing"; else no "concurrency: oversized filler survived both sweeps"; fi

# ── (g) W1-V4 (2026-08-11): the ".cache" arm and the locks/ invariant, neither previously gated ──────────
# evictOldCacheFamily's `matches()` lambda (src/quality.h) accepts EITHER ".bin" OR ".cache" as a family
# member suffix — every arm above only ever seeded ".bin", so the ".cache" half of that OR was never
# exercised by any gate. Separately, advisory edit locks (src/mcpedit.h editLockPath) deliberately live
# under `cacheDirLadder()/locks/` specifically so the sweep's shard walk — which only recurses into
# EXACTLY-2-hex-char subdirectory names — never descends into them, and their ".lock" suffix would fail
# `matches()` even if it did; the comment there says outright "cache eviction never scans or removes a
# possibly-live advisory-lock inode." No prior gate asserted either fact — this section is the first to.
#
# A fresh, ISOLATED cache dir (own TMPDIR): the byte-budget arithmetic in the arms above only counts
# "ripwire-*.bin" (see allblobs()/dirapparentbytes()), so a .cache file would silently fall outside their
# accounting either way — cleaner to give this its own directory than reason about interference.
TMP2="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2"' EXIT
CACHEBASE2="$TMP2/cachebase"; CACHEDIR2="$CACHEBASE2/ripwire"; mkdir -p "$CACHEDIR2"
REPO2="$TMP2/repo"; mkdir -p "$REPO2"
printf 'int tiny3( void )\n{\n    return 3;\n}\n' > "$REPO2/f.cpp"

OLDCACHE="$CACHEDIR2/ripwire-deadbeef0000f1f1-lean.cache"
FRESHCACHE="$CACHEDIR2/ripwire-deadbeef0000f2f2-lean.cache"
LOCKDIR="$CACHEDIR2/locks"; mkdir -p "$LOCKDIR"
# real editLockPath() shape: "ripwire-edit-<16 hex>.lock" — same "ripwire-" prefix the family sweep
# matches on everywhere else, so if the locks/ protection ever weakened this is exactly what would go.
OLDLOCK="$LOCKDIR/ripwire-edit-00000000deadbeef.lock"
# 2026-09-06 (stranger audit): the contract CHANGED. locks/ was "never reached" and one machine accumulated
# 45,765 lock files (one per path ever edited via the MCP edit verbs; the holder deliberately never unlinks).
# quality.h sweepStaleEditLocks now reclaims a lock that is (1) older than a day AND (2) not held — the
# flock(LOCK_EX|LOCK_NB) probe IS the liveness test. So the three cases below are the contract now: an
# ancient unheld lock goes; an ancient HELD lock stays (a peer's flock, held from a background python for
# the duration of the run); a fresh lock stays whatever its state.
HELDLOCK="$LOCKDIR/ripwire-edit-0000000000c0ffee.lock"
FRESHLOCK="$LOCKDIR/ripwire-edit-00000000f0e5f0e5.lock"

printf 'stale-old-cache-blob-dotcache' > "$OLDCACHE"
touch -t 202001010000 "$OLDCACHE"
printf 'ancient-advisory-lock-unheld' > "$OLDLOCK"
touch -t 202001010000 "$OLDLOCK"
printf 'ancient-advisory-lock-HELD' > "$HELDLOCK"
touch -t 202001010000 "$HELDLOCK"
printf 'fresh-advisory-lock' > "$FRESHLOCK"
LOCK23="$LOCKDIR/ripwire-edit-0000000000002300.lock"; LOCK25="$LOCKDIR/ripwire-edit-0000000000002500.lock"
printf 'unheld-23h' > "$LOCK23"; printf 'unheld-25h' > "$LOCK25"
python3 -c 'import os,sys,time; [os.utime(p,(time.time()-h*3600,)*2) for p,h in ((sys.argv[1],23),(sys.argv[2],25))]' "$LOCK23" "$LOCK25"
python3 - "$HELDLOCK" <<'PYHOLD' &
import fcntl, sys, time
f = open( sys.argv[1], "r+" )
fcntl.flock( f, fcntl.LOCK_EX )
time.sleep( 120 )
PYHOLD
HOLDER=$!
sleep 1   # let the holder take the flock before the run's sweep probes it
sleep 1
printf 'fresh-small-cache-blob-dotcache' > "$FRESHCACHE"

env -u XDG_CACHE_HOME TMPDIR="$CACHEBASE2" "$BIN" "$REPO2" >"$TMP2/run.xml" 2>"$TMP2/run.err"
rc3=$?
if [ "$rc3" -eq 0 ]; then ok "Y5: run against the seeded .cache/locks dir exits 0"; else { no "Y5: run exited $rc3"; cat "$TMP2/run.err"; }; fi
if grep -q 'n="tiny3"' "$TMP2/run.xml" 2>/dev/null; then ok "Y5: run output correct (tiny3 present)"; else no "Y5: run output missing tiny3()"; fi

[ ! -e "$OLDCACHE" ]  && ok "(a) an old .cache file IS evicted by the family eviction (age pass reaches .cache too)" \
                       || no "(a) old .cache blob survived — the .cache arm of matches() is not being swept"
[ -e "$FRESHCACHE" ]  && ok "(b) a fresh .cache file is NOT evicted" \
                       || no "(b) fresh .cache blob was wrongly swept"
kill "$HOLDER" 2>/dev/null; wait "$HOLDER" 2>/dev/null
[ ! -e "$OLDLOCK" ]   && ok "(c1) an ancient UNHELD lock under locks/ is reclaimed by the sweep (2026-09-06 contract)" \
                       || no "(c1) ancient unheld lock survived — sweepStaleEditLocks did not reach locks/"
[ -e "$HELDLOCK" ]    && ok "(c2) an ancient HELD lock survives the sweep (flock probe is the liveness test)" \
                       || no "(c2) a HELD lock was removed — the sweep unlinked a live advisory lock"
[ -e "$FRESHLOCK" ]   && ok "(c3) a fresh lock survives the sweep (age bound)" \
                       || no "(c3) a fresh lock was removed — the age bound is not binding"
if [ -e "$LOCK23" ] && [ ! -e "$LOCK25" ]; then ok "(c4) the lock age bound is a day: 25 h reclaimed, 23 h kept"
else no "(c4) lock age-bound wrong: 25 h lock $( [ -e "$LOCK25" ] && echo kept || echo gone ), 23 h lock $( [ -e "$LOCK23" ] && echo kept || echo gone )"; fi
# (d) .bin behavior unchanged: already covered above by the pre-existing OLD/FILLER/FRESH .bin arms (both
# flat and sharded layouts), which this section's separate TMPDIR/CACHEDIR does not touch or interact with.

# ── (h)(i)(j) P1-1 (2026-09-10 audit) — the MRU ROOT'S OWN FAMILIES ARE PINNED DURING A BUDGET SWEEP ────
# THE DEFECT. One llvm-project root needs 1.76 GB of cache for its OWN two families (rich 1.19 GB + lean
# 0.57 GB) against a dir-wide 2 GB oldest-first sweep. Add anything else — a second corpus, or one
# --edit-check HEAD snapshot (0.52 GB on llvm) — and the sweep evicts the SIBLING FAMILY OF THE SAME ROOT,
# because evictOldCacheFamily only ever protected `keepPath` (the one blob being written). Measured, same
# argv, same session, same binary: `--grep=SmallVector` 20 s → 206 s, `--for=...` 19 s → 268 s, and the
# ping-pong is self-sustaining (each cold run's save evicts the other family again). Zero disclosure: all
# four .err files were 0 bytes. The 2 GB constant is a blow-up guard and is NOT lowered (owner rule
# `quality-first-caps-are-blowup-guards`); the eviction ORDER is what changes.
#
# THE CONTRACT UNDER TEST (quality.h: cacheBlobRootKey + evictOldCacheFamily's size pass):
#   (h) every blob of the MRU root — lean, rich, qheadsnap, qsnap, … — is PINNED for the duration of a
#       byte-budget sweep; the sweep takes OTHER roots first, oldest-first, exactly as before. Red-first:
#       against the pre-change binary the pinned sibling is the FIRST thing deleted (it is the oldest).
#   (i) if the pinned set ALONE still exceeds the budget, it is kept anyway (evicting it would force the
#       full re-parse this whole change exists to prevent) and ONE `ripwire: cache …` line says so. That
#       line is a plain stderr emit, never DISCLOSE: NDEBUG compiles the alert out and the
#       whole point is that a Release binary discloses this too.
#   (j) the disclosure is CONDITIONAL: a run whose sweep evicts nothing writes ZERO bytes to stderr.
# The PIN KEY is the 16-hex root field that every family's filename carries — defaultCachePath's
# `ripwire-<rootKey>-{lean,rich}.bin`, mcpCachePath's `ripwire-mcp-<rootKey>.cache` and shaKeyedCachePath's
# `ripwire-<family>-<rootKey>-<exclHex>-<shaHex>.bin` alike, so no plumbing is needed: the sweep reads it
# off `keepPath` itself. That all three really do SPELL it the same way is arms (k)/(l) below — when these
# arms were written they did not, and (h) was pinning only half the dir.
#
# The AGE pass is deliberately NOT pinned — a blob nobody has touched in 30 days is stale by the hygiene
# policy's own definition, and its eviction costs one cold parse rather than a self-sustaining ping-pong.
# Every arm below therefore seeds mtimes inside the 30-day window, so only the size pass can fire.
#
# Sparse fillers again (truncate -s), so these arms exercise the REAL 2 GB budget — no test-only override
# env var is introduced, and the constant under test is the shipped one.

# apparent bytes of every ripwire-*.bin under an arbitrary cache dir (the arms below each own a private
# one, so the file-scope allblobs()/dirapparentbytes() — which are bound to $CACHEDIR — do not apply).
dirbytesof(){
    local total=0 f sz
    while IFS= read -r f; do
        [ -e "$f" ] || continue
        sz="$( apparentsize "$f" )"
        total=$(( total + sz ))
    done < <( find "$1" -mindepth 1 -maxdepth 2 -name 'ripwire-*.bin' 2>/dev/null )
    echo "$total"
}

# The names THIS build writes for a root's sibling families. Since ONE-PARSE (format 56) a root has ONE parse blob, which
# is the blob the run writes (keepPath) and so pinned by construction; the sibling the sweep must still not take is the
# same root's warm snapshot (`ripwire-warmsnap-<rootKey>-<optionsKey>-<blobIdentity>.bin`, here under an options key
# no run writes, so no run of this gate reads or rewrites it) and its MCP index, which carries the build tag read off
# this build's own parse blob (quality.h rootBlobTail, the RootBlobFamily::Mcp row).
ownsibname(){ printf 'ripwire-warmsnap-%s-00000000000000aa-00000000000000bb.bin' "$1"; }
ownmcpname(){ local tag; tag="$( printf '%s' "$2" | sed -nE 's/^ripwire-[0-9a-f]{16}-(c[0-9]+p[0-9]+)\.bin$/\1/p' )"
              printf 'ripwire-mcp-%s%s.cache' "$1" "${tag:+-$tag}"; }

# ---- (h) two roots, the MRU root's sibling family is the OLDEST blob in the dir --------------------
TMP3="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3"' EXIT
CB3="$TMP3/cachebase"; CD3="$CB3/ripwire"; mkdir -p "$CD3"
R3="$TMP3/repo"; mkdir -p "$R3"
printf 'int pinme( void )\n{\n    return 1;\n}\n' > "$R3/f.cpp"

env -u XDG_CACHE_HOME TMPDIR="$CB3" "$BIN" "$R3" >/dev/null 2>"$TMP3/prime.err"
# The parse blob's exact shape (`ripwire-<16hex>-c<n>p<n>.bin`), not 'ripwire-*.bin' (CodeRabbit #127 / 3985249724): the
# priming run also leaves a warm snapshot beside it, and `head -1` over the wider glob returns whichever the filesystem
# lists first, so the 16-hex check would go red for a directory-ordering reason.
OWN3="$( find "$CD3" -mindepth 1 -maxdepth 2 -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
ROOTHEX3="$( basename "${OWN3:-none}" | sed -E 's/^ripwire-([0-9a-f]{16})-c[0-9]+p[0-9]+\.bin$/\1/' )"
if printf '%s' "$ROOTHEX3" | grep -qE '^[0-9a-f]{16}$'; then
    ok "(h) primed: this root's parse blob names root key $ROOTHEX3"
else
    no "(h) could not read a 16-hex root key off the primed blob (own='$OWN3')"
fi

# the SIBLING family of the SAME root — seeded FLAT (the sweep must find it in either layout) and made
# the OLDEST blob in the dir, which is exactly what the pre-change oldest-first sweep deletes first. Until format 56 it
# was the other verb class's parse blob; since ONE-PARSE it is the root's warm snapshot (ownsibname). A sibling under
# another build's name is exactly what the pin must NOT hold ((h2) below).
SIB3="$CD3/$( ownsibname "$ROOTHEX3" )"
truncate -s 1200M "$SIB3"
# …and the SAME root's MCP index blob. It is the one family whose name is nothing but a root key, and it
# is the only one that ends `.cache` rather than `-<something>.bin` — so quality.h::cacheBlobRootKey, which
# split on '-' alone, read its last field as `<rootKey>.cache` (22 bytes, not hex16) and returned an EMPTY
# key. An empty key pins nothing: the sweep kept this root's lean and rich blobs and evicted the MCP index
# of the very root it was serving, and the MCP server paid a full re-parse for it. Zero-size on purpose —
# survival is the question, not bytes (CodeRabbit #127 / 3985249706).
MCP3="$CD3/$( ownmcpname "$ROOTHEX3" "$( basename "$OWN3" )" )"
: > "$MCP3"
sleep 1
# a DIFFERENT root's blob, newer and bigger — the one an oldest-first sweep would keep, and the one the
# fixed sweep must take instead.
OTHER3="$CD3/ripwire-00000000deadf00d-lean.bin"
truncate -s 1500M "$OTHER3"

b3="$( dirbytesof "$CD3" )"
[ "$b3" -gt 2147483648 ] && ok "(h) seed: dir exceeds the 2 GB budget (~$b3 bytes: 1200M sibling + 1500M other root)" \
    || no "(h) seed: dir does not exceed budget (~$b3 bytes) — fillers too small"

printf 'int pinme2( void )\n{\n    return 2;\n}\n' >> "$R3/f.cpp"   # Win-2: saveCache (and the sweep) only run when something changed
env -u XDG_CACHE_HOME TMPDIR="$CB3" "$BIN" "$R3" >"$TMP3/run.xml" 2>"$TMP3/run.err"
rc4=$?
if [ "$rc4" -eq 0 ]; then ok "(h) run exits 0"; else { no "(h) run exited $rc4"; cat "$TMP3/run.err"; }; fi
if grep -q 'n="pinme"' "$TMP3/run.xml" 2>/dev/null; then ok "(h) run output still correct (pinme present)"; else no "(h) run output missing pinme()"; fi

[ -e "$SIB3" ] && ok "(h) the MRU root's SIBLING family survives a budget sweep (pinned) — P1-1's 206 s ping-pong" \
    || no "(h) the MRU root's sibling family was EVICTED — the sweep still takes the blob this root is about to need"
[ ! -e "$OTHER3" ] && ok "(h) the OTHER root's blob is what the sweep took instead" \
    || no "(h) the other root's blob survived — the sweep did not free the bytes it needed"
[ -e "$MCP3" ] && ok "(h) the MRU root's MCP index blob survives too — ripwire-mcp-<key>[-<tag>].cache reads as THIS root" \
    || no "(h) the MRU root's ripwire-mcp-<key>[-<tag>].cache was EVICTED — cacheBlobRootKey cannot read its key field"

[ -s "$TMP3/run.err" ] && ok "(h) the eviction is DISCLOSED on stderr (was 0 bytes before this change)" \
    || no "(h) an eviction happened with ZERO disclosure — the honesty rule does not reach the cache layer"
grep -q '^ripwire: cache ' "$TMP3/run.err" 2>/dev/null && ok "(h) the disclosure uses the house 'ripwire: cache …' shape" \
    || { no "(h) no 'ripwire: cache …' line on stderr"; cat "$TMP3/run.err"; }
errlines3="$( wc -l < "$TMP3/run.err" | tr -d ' ' )"
[ "$errlines3" -eq 1 ] && ok "(h) exactly ONE disclosure line (not one per evicted blob)" \
    || no "(h) expected 1 stderr line, got $errlines3"

# ---- (h2) #334 follow-up: ANOTHER BUILD's blobs of the MRU root are NOT pinned ------------------------
# The auto names carry a build tag (quality.h rootBlobTail), so one root can hold a blob per format that ran on it.
# Pinning those with this build's would leave every upgraded-from version pinned for the 30 days the age pass waits —
# on llvm-project 1.76 GB of them against the 2 GB budget. So only THIS build's blobs of the root are pinned: another
# build's tagged blob and a pre-tag name (`ripwire-<key>-rich.bin`, which only a release before the tag writes) are
# evicted oldest-first like another root's. Red-first: the pre-change binary pins every blob by root key alone, so
# both survive and the sweep reports the pinned set "kept anyway".
TMP7="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3" "$TMP7"' EXIT
CB7="$TMP7/cachebase"; CD7="$CB7/ripwire"; mkdir -p "$CD7"
R7="$TMP7/repo"; mkdir -p "$R7"
printf 'int twobuilds( void )\n{\n    return 1;\n}\n' > "$R7/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB7" "$BIN" "$R7" >/dev/null 2>/dev/null
OWN7="$( find "$CD7" -mindepth 1 -maxdepth 2 -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
ROOTHEX7="$( basename "${OWN7:-none}" | sed -E 's/^ripwire-([0-9a-f]{16})-c[0-9]+p[0-9]+\.bin$/\1/' )"
if printf '%s' "$ROOTHEX7" | grep -qE '^[0-9a-f]{16}$'; then
    ok "(h2) primed: root key $ROOTHEX7"
else
    no "(h2) could not read a 16-hex root key off the primed blob (own='$OWN7')"
fi
SIB7="$CD7/$( ownsibname "$ROOTHEX7" )"          # THIS build's warm-snapshot sibling: oldest, must be kept
truncate -s 1200M "$SIB7"
sleep 1
LEGACY7="$CD7/ripwire-$ROOTHEX7-rich.bin"           # a release before the build tag wrote this root's rich blob
[ "$LEGACY7" = "$SIB7" ] && LEGACY7="$CD7/ripwire-$ROOTHEX7-rich-legacy-seed-collides.bin"   # pre-change binary: its own name IS the pre-tag one
truncate -s 400M "$LEGACY7"
sleep 1
OTHERB7="$CD7/ripwire-$ROOTHEX7-lean-c1p1.bin"      # another format's lean blob of this SAME root (c1p1: no real build)
truncate -s 1500M "$OTHERB7"
printf 'int twobuilds2( void )\n{\n    return 2;\n}\n' >> "$R7/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB7" "$BIN" "$R7" >"$TMP7/run.xml" 2>"$TMP7/run.err"
rc7=$?
if [ "$rc7" -eq 0 ]; then ok "(h2) run exits 0"; else { no "(h2) run exited $rc7"; cat "$TMP7/run.err"; }; fi
[ -e "$SIB7" ] && ok "(h2) THIS build's sibling family of the MRU root survives (pinned)" \
    || no "(h2) this build's own sibling family was evicted"
[ ! -e "$OTHERB7" ] && ok "(h2) another build's tagged blob of the SAME root is evicted, not pinned" \
    || no "(h2) another build's blob of this root was PINNED — every upgrade would keep the old version's blobs for 30 days"
[ ! -e "$LEGACY7" ] && ok "(h2) a pre-tag blob of the SAME root is evicted, not pinned" \
    || no "(h2) a pre-tag blob of this root was PINNED — the one-time upgrade leaves it holding the budget"
grep -q '^ripwire: cache .* evicted 2 blob(s) of other roots or other ripwire builds' "$TMP7/run.err" 2>/dev/null \
    && ok "(h2) the eviction line says other BUILDS as well as other roots" \
    || { no "(h2) no 'evicted 2 blob(s) of other roots or other ripwire builds' line"; cat "$TMP7/run.err"; }

# ---- (h3) the #334 review, F1: another build's blobs of the MRU root go AFTER every other root's -------------------
# (h2)'s first cut took another build's blobs oldest-first TOGETHER with other roots' blobs, and that evicted blobs still in
# use: a live MCP server of another build indexing this very root (a 0.6.4 server during the upgrade window, or a server
# of a newer format), while evicting another root alone would have freed enough. The review measured the server's next
# rebuild at reparsed=5 of 5 instead of 1. Tiered order: other roots first, then other builds' blobs of this root, then
# nothing. Seed: this root's MCP index as two OTHER builds write it (tagged and pre-tag), two days old; another root's
# blob, one hour old and big enough that evicting it alone reaches the low-water mark. Red-first: a079f26c (untiered)
# evicts both indexes first because they are the oldest.
TMP8="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3" "$TMP7" "$TMP8"' EXIT
CB8="$TMP8/cachebase"; CD8="$CB8/ripwire"; mkdir -p "$CD8"
R8="$TMP8/repo"; mkdir -p "$R8"
printf 'int tiered( void )\n{\n    return 1;\n}\n' > "$R8/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB8" "$BIN" "$R8" >/dev/null 2>/dev/null
OWN8="$( find "$CD8" -mindepth 1 -maxdepth 2 -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
ROOTHEX8="$( basename "${OWN8:-none}" | sed -E 's/^ripwire-([0-9a-f]{16})-c[0-9]+p[0-9]+\.bin$/\1/' )"
if printf '%s' "$ROOTHEX8" | grep -qE '^[0-9a-f]{16}$'; then
    ok "(h3) primed: root key $ROOTHEX8"
else
    no "(h3) could not read a 16-hex root key off the primed blob (own='$OWN8')"
fi
MCPOLD8="$CD8/ripwire-mcp-$ROOTHEX8.cache"            # a 0.6.4 MCP server's index of THIS root
MCPOTH8="$CD8/ripwire-mcp-$ROOTHEX8-c1p1.cache"       # another format's MCP server's index of THIS root (c1p1: no real build)
truncate -s 40M "$MCPOLD8"; truncate -s 40M "$MCPOTH8"
touch -t "$( date -v-2d +%Y%m%d%H%M 2>/dev/null || date -d '2 days ago' +%Y%m%d%H%M )" "$MCPOLD8" "$MCPOTH8"
OTHER8="$CD8/ripwire-00000000feedf00d-lean.bin"      # another root, newer, and alone enough to free
truncate -s 2500M "$OTHER8"
touch -t "$( date -v-1H +%Y%m%d%H%M 2>/dev/null || date -d '1 hour ago' +%Y%m%d%H%M )" "$OTHER8"
printf 'int tiered2( void )\n{\n    return 2;\n}\n' >> "$R8/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB8" "$BIN" "$R8" >"$TMP8/run.xml" 2>"$TMP8/run.err"
rc8=$?
if [ "$rc8" -eq 0 ]; then ok "(h3) run exits 0"; else { no "(h3) run exited $rc8"; cat "$TMP8/run.err"; }; fi
[ ! -e "$OTHER8" ] && ok "(h3) the other root's blob is evicted first" \
    || no "(h3) the other root's blob survived — the sweep freed nothing from the tier that goes first"
{ [ -e "$MCPOLD8" ] && [ -e "$MCPOTH8" ]; } \
    && ok "(h3) other builds' MCP indexes of THIS root survive when evicting the other root was enough (a live server keeps its index)" \
    || no "(h3) another build's MCP index of this root was evicted although evicting the other root sufficed (old='$( [ -e "$MCPOLD8" ] && echo kept || echo gone )' other='$( [ -e "$MCPOTH8" ] && echo kept || echo gone )')"
grep -q '^ripwire: cache .* evicted 1 blob(s) of other roots or other ripwire builds' "$TMP8/run.err" 2>/dev/null \
    && ok "(h3) exactly one blob evicted, and said so" \
    || { no "(h3) expected 'evicted 1 blob(s)'"; cat "$TMP8/run.err"; }

# ---- (i) the pinned set ALONE exceeds the budget → kept anyway, said once ---------------------------
TMP4="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3" "$TMP4" "$TMP7" "$TMP8"' EXIT
CB4="$TMP4/cachebase"; CD4="$CB4/ripwire"; mkdir -p "$CD4"
R4="$TMP4/repo"; mkdir -p "$R4"
printf 'int solo( void )\n{\n    return 1;\n}\n' > "$R4/f.cpp"

env -u XDG_CACHE_HOME TMPDIR="$CB4" "$BIN" "$R4" >/dev/null 2>/dev/null
OWN4="$( find "$CD4" -mindepth 1 -maxdepth 2 -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
ROOTHEX4="$( basename "${OWN4:-none}" | sed -E 's/^ripwire-([0-9a-f]{16})-c[0-9]+p[0-9]+\.bin$/\1/' )"
SIB4="$CD4/$( ownsibname "$ROOTHEX4" )"
if printf '%s' "$ROOTHEX4" | grep -qE '^[0-9a-f]{16}$'; then
    truncate -s 2600M "$SIB4"   # this root's own sibling ALONE blows the 2 GB budget (llvm's rich blob is 1.19 GB; a second root doubles it)
    ok "(i) primed: root key $ROOTHEX4, sibling family seeded at 2600M (over budget on its own)"
else
    no "(i) could not read a 16-hex root key off the primed blob (own='$OWN4')"
fi

printf 'int solo2( void )\n{\n    return 2;\n}\n' >> "$R4/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB4" "$BIN" "$R4" >"$TMP4/run.xml" 2>"$TMP4/run.err"
rc5=$?
if [ "$rc5" -eq 0 ]; then ok "(i) run exits 0 even with the pinned set over budget"; else { no "(i) run exited $rc5"; cat "$TMP4/run.err"; }; fi
if grep -q 'n="solo"' "$TMP4/run.xml" 2>/dev/null; then ok "(i) run output still correct (solo present)"; else no "(i) run output missing solo()"; fi
[ -e "$SIB4" ] && ok "(i) the pinned set is KEPT even though it alone exceeds the budget" \
    || no "(i) the pinned set was evicted when nothing else could be freed — the ping-pong is back"
grep -q '^ripwire: cache ' "$TMP4/run.err" 2>/dev/null && ok "(i) the over-budget pinned set is said once on stderr" \
    || { no "(i) the pinned set exceeded the budget with no disclosure"; cat "$TMP4/run.err"; }
errlines4="$( wc -l < "$TMP4/run.err" | tr -d ' ' )"
if [ "$errlines4" -eq 1 ]; then ok "(i) exactly ONE stderr line"; else no "(i) expected 1 stderr line, got $errlines4"; fi

# ---- (j) nothing evicted → ZERO stderr bytes -------------------------------------------------------
# The disclosure must be conditional, or every warm run in every gate that compares stderr grows a line.
TMP5="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3" "$TMP4" "$TMP5" "$TMP7" "$TMP8"' EXIT
CB5="$TMP5/cachebase"; CD5="$CB5/ripwire"; mkdir -p "$CD5"
R5="$TMP5/repo"; mkdir -p "$R5"
printf 'int quiet( void )\n{\n    return 1;\n}\n' > "$R5/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB5" "$BIN" "$R5" >/dev/null 2>/dev/null
printf 'int quiet2( void )\n{\n    return 2;\n}\n' >> "$R5/f.cpp"
env -u XDG_CACHE_HOME TMPDIR="$CB5" "$BIN" "$R5" >"$TMP5/run.xml" 2>"$TMP5/run.err"
rc6=$?
if [ "$rc6" -eq 0 ]; then ok "(j) run exits 0"; else no "(j) run exited $rc6"; fi
[ ! -s "$TMP5/run.err" ] && ok "(j) a sweep that evicts nothing writes ZERO bytes to stderr" \
    || { no "(j) stderr is not empty on a no-eviction run — the disclosure is unconditional"; cat "$TMP5/run.err"; }

# ---- (k)(l) ONE ROOT KEY FOR EVERY CACHE FAMILY -----------------------------------------------------
#
# THE DEFECT (2026-09-10, the follow-up to P1-1's stated gap). The pin in (h) is only as wide as the set of
# blobs that SPELL the root the same way, and two spellings shipped. Both builders hash realpath(root) with
# FNV-1a, but with DIFFERENT offset bases:
#   main.cpp::defaultCachePath        seeded 1469598103934665603   (17 digits — a truncated basis)
#   quality.h::cacheRootKeyHex        seeded 14695981039346656037  (the real FNV-1a 64 basis)
# so ONE root produced TWO key families, always, on every corpus. Measured on llvm-project: lean/rich carried
# 4280d3ca01d82374 while qchurn carried 6b73c58ba5897c7a. Reproduced on a four-file fixture in one command:
# `ripwire-844a155665d606eb-{lean,rich}.bin` beside `ripwire-qchurn-526f2ad625b9f069--….bin`. Consequence:
# the byte-budget pin covers lean+rich and leaves qheadsnap/qsnap/qbody/qhist/qms/qchurn/stier unpinned — a
# git-metadata family that grew large under the divergent spelling is still evicted out from under the very
# root that is writing.
#
#   (k) prime EVERY family a normal session writes (default map, --for, --edit-check, --quality-delta,
#       --cochange) against ONE root, then read the 16-hex root field off every blob name by the SAME rule
#       cacheBlobRootKey uses (the first '-'-delimited field that is exactly 16 hex digits). There must be
#       EXACTLY ONE distinct value, and a qchurn blob must be among the blobs carrying it. Red-first: the
#       pre-change binary yields two.
#   (l) the key is a property of the ROOT, not of its SPELLING: the same tree addressed with a trailing
#       slash and through a symlink must not add a single new key (realpath-normalized before hashing).
#
# git is required for the qchurn/qheadsnap/qsnap families to exist at all; without it those verbs degrade to
# the uncached walk and write no blob, so the arm would compare one family against itself and pass blind.
if ! command -v git >/dev/null 2>&1; then
    no "(k)(l) git is required to prime the qchurn/qheadsnap/qsnap families — cannot run"
else

# TWO families carry a 16-hex field that is NOT a root key and must be read as unowned: `ripwire-docmd-`
# is content-addressed (the document's bytes) and `ripwire-stier-` is file-addressed (one span-tier memo
# per source file above 32 KiB — an llvm --for leaves ~30 of them). quality.h names them in
# `kNonRootKeyedBlobPrefixes`; this list is the shell mirror, and the arm below FAILS if the two disagree,
# so a family added later with a non-root 16-hex field cannot quietly join the pin.
NONROOT_PREFIXES='ripwire-docmd- ripwire-stier-'

# the root field, by cacheBlobRootKey's own rule: FIRST '-'-delimited field of the basename that is
# exactly 16 hex digits, EXCEPT for the non-root-keyed families above. Prints nothing when there is none.
blobrootkey(){
    local b p
    b="$( basename "$1" )"
    for p in $NONROOT_PREFIXES; do
        case "$b" in "$p"*) return 0;; esac
    done
    printf '%s' "$b" | sed -E 's/\.(bin|cache)$//' | awk -F- '{ for( i = 1; i <= NF; ++i ) if( $i ~ /^[0-9a-f]{16}$/ ) { print $i; exit } }'
}
# every distinct root key present under a cache dir, sorted+uniqued
allrootkeys(){
    local f
    while IFS= read -r f; do
        blobrootkey "$f"
    done < <( find "$1" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-*' 2>/dev/null ) | sort -u
}
# prime every family a normal session writes, against root spelling $2, cache base $1
primeallfamilies(){
    local cb="$1" rt="$2"
    env -u XDG_CACHE_HOME TMPDIR="$cb" "$BIN" "$rt"                            >/dev/null 2>&1
    env -u XDG_CACHE_HOME TMPDIR="$cb" "$BIN" "$rt" --for="how does pinme work" >/dev/null 2>&1
    env -u XDG_CACHE_HOME TMPDIR="$cb" "$BIN" "$rt" --edit-check=pinme          >/dev/null 2>&1
    env -u XDG_CACHE_HOME TMPDIR="$cb" "$BIN" "$rt" --quality-delta             >/dev/null 2>&1
    env -u XDG_CACHE_HOME TMPDIR="$cb" "$BIN" "$rt" --cochange=f.cpp            >/dev/null 2>&1
}

# the two lists must name the SAME families, or this arm reads a key the binary does not.
SRC_NONROOT="$( sed -n 's/^inline constexpr std::string_view kNonRootKeyedBlobPrefixes\[\] = {\(.*\)};$/\1/p' "$ROOT/src/quality.h" \
                | tr ',' '\n' | sed -E 's/[^"]*"([^"]*)".*/\1/' | grep . | sort | tr '\n' ' ' )"
WANT_NONROOT="$( printf '%s\n' $NONROOT_PREFIXES | sort | tr '\n' ' ' )"
[ -n "$SRC_NONROOT" ] && [ "$SRC_NONROOT" = "$WANT_NONROOT" ] \
    && ok "(k) the non-root-keyed family list matches quality.h::kNonRootKeyedBlobPrefixes ($WANT_NONROOT)" \
    || no "(k) family-list drift: quality.h says '$SRC_NONROOT', this gate reads '$WANT_NONROOT'"

TMP6="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMP3" "$TMP4" "$TMP5" "$TMP6" "$TMP7" "$TMP8"' EXIT
CB6="$TMP6/cachebase"; CD6="$CB6/ripwire"; mkdir -p "$CD6"
R6="$TMP6/repo"; mkdir -p "$R6"
cat > "$R6/f.cpp" <<'EOF_K'
int pinme( void )
{
    return 1;
}
int other( void )
{
    return pinme() + 1;
}
EOF_K
( cd "$R6" && git init -q . && git add -A && git -c user.email=g@g -c user.name=g commit -qm init ) >/dev/null 2>&1

primeallfamilies "$CB6" "$R6"

# The MCP index family, seeded by hand: `ripwire wrap` is not something this gate can drive, but the family
# exists (mcpindex.h::mcpCachePath → quality::rootKeyedCachePath( root, RootBlobFamily::Mcp ), ripwire-mcp-<key>-<tag>.cache) and it is
# the one whose key field is terminated by '.' rather than '-'. Without it in the dir the key-agreement arm
# below never asked the question that #127/3985249706 answered.
MCPBLOB6="$( find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
MCPKEY6="$( basename "${MCPBLOB6:-none}" | sed -E 's/^ripwire-([0-9a-f]{16})-c[0-9]+p[0-9]+\.bin$/\1/' )"
if printf '%s' "$MCPKEY6" | grep -qE '^[0-9a-f]{16}$'; then
    MCPNAME6="$( ownmcpname "$MCPKEY6" "$( basename "$MCPBLOB6" )" )"
    : > "$CD6/$MCPNAME6"
    ok "(k) the MCP index family is present ($MCPNAME6) — the key field it ends with '.' or a build tag"
else
    no "(k) could not derive this root's key from its parse blob, so the MCP family could not be seeded"
fi

blobs6="$( find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-*' 2>/dev/null | wc -l | tr -d ' ' )"
[ "$blobs6" -ge 4 ] && ok "(k) primed $blobs6 cache blobs across the families one session writes" \
    || no "(k) only $blobs6 blob(s) written — the families under test were never primed"

find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-qchurn-*' 2>/dev/null | grep -q . \
    && ok "(k) the qchurn family is present (the family P1-1 named as unpinned)" \
    || no "(k) no qchurn blob was written — --cochange did not memoize, arm proves nothing"

keys6="$( allrootkeys "$CD6" )"
nkeys6="$( printf '%s\n' "$keys6" | grep -c . )"
if [ "$nkeys6" -eq 1 ]; then
    ok "(k) ONE root key for every family: $keys6"
else
    no "(k) $nkeys6 distinct root keys for ONE root — a family outside the winning key is unpinnable:"
    find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-*' 2>/dev/null | while IFS= read -r f; do
        printf '          %s  key=%s\n' "$( basename "$f" )" "$( blobrootkey "$f" )"
    done
fi

# OPENCLAW-SNAP (warmsnap kVersion 19): the verb class is not part of the snapshot's name, so the lean map and --for share ONE
# warm snapshot per root — one eviction-group member, pinned by the same root key. Until 18 there were two, one per class.
CB6S="$TMP6/cachebase-share"; mkdir -p "$CB6S/ripwire"
env -u XDG_CACHE_HOME TMPDIR="$CB6S" "$BIN" "$R6"                            >/dev/null 2>&1   # status: the file census below is the verdict
env -u XDG_CACHE_HOME TMPDIR="$CB6S" "$BIN" "$R6" --for="how does pinme work" >/dev/null 2>&1   # status: as above
snaps6="$( find "$CB6S" -type f -name 'ripwire-warmsnap-*' ! -name '*.tmp.*' 2>/dev/null )"
nsnaps6="$( printf '%s\n' "$snaps6" | grep -c . )"
if [ "$nsnaps6" -eq 1 ] && [ "$( blobrootkey "$snaps6" )" = "$( allrootkeys "$CB6S/ripwire" )" ]; then
    ok "(k) the map and --for share ONE warm snapshot, under the root's key ($( basename "$snaps6" ))"
else
    no "(k) $nsnaps6 warm snapshot file(s) after the map and --for (expected one, under the root's key): $( printf '%s\n' "$snaps6" | xargs -n1 basename 2>/dev/null | tr '\n' ' ' )"
fi

# the qchurn blob must carry the SAME key as the main parse cache, by name — the specific gap P1-1 stated.
lean6="$( find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
churn6="$( find "$CD6" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-qchurn-*' 2>/dev/null | head -1 )"
if [ -n "$lean6" ] && [ -n "$churn6" ]; then
    kl6="$( blobrootkey "$lean6" )"; kc6="$( blobrootkey "$churn6" )"
    [ -n "$kl6" ] && [ "$kl6" = "$kc6" ] && ok "(k) qchurn carries the main parse cache's root key ($kl6)" \
        || no "(k) qchurn key '$kc6' != lean key '$kl6' — the pin cannot reach it"
else
    no "(k) missing a lean or a qchurn blob to compare (lean='$lean6' churn='$churn6')"
fi

# ---- (l) trailing slash and a symlinked spelling of the SAME tree add no new key --------------------
ln -s "$R6" "$TMP6/link"
primeallfamilies "$CB6" "$R6/"
primeallfamilies "$CB6" "$TMP6/link"
keysl="$( allrootkeys "$CD6" )"
nkeysl="$( printf '%s\n' "$keysl" | grep -c . )"
[ "$nkeysl" -eq 1 ] && ok "(l) trailing-slash and symlinked spellings of one root keep ONE key ($keysl)" \
    || { no "(l) $nkeysl distinct root keys after re-priming through '\$R/' and a symlink — the key follows the SPELLING, not the tree:"; printf '          %s\n' $keysl; }

fi

# ── (m) #326's sibling: the sweep scans the directory the cache REALLY uses, on every platform ─────────────
# Every arm above runs on POSIX, where cacheDirLadder()'s answer is already a directory std::filesystem can open,
# so no arm here can observe the Windows defect: the ladder's third tier "/tmp/ripwire-<uid>" (the tier a plain
# cmd.exe/PowerShell user lands on — neither TMPDIR nor XDG_CACHE_HOME is set there) is Git for Windows' /tmp,
# which os::mkdir/os::lstat/os::chmod rebase onto the real user temp directory internally, but which
# evictOldCacheFamily's std::filesystem::directory_iterator (and resolveCacheBlobPath's shard mkdir, and the
# per-run temp roots) resolved against the CURRENT DRIVE — a directory that does not exist, so the sweep's
# error_code path returned early and evicted nothing, silently, forever. The fix (#326's structural follow-up)
# resolves the spelling at the source: every value cacheDirLadder() RETURNS — the ladder's answer and the
# fail-closed sentinel alike — passes through os::rebased_path (identity on POSIX; idempotent, so the os:: calls
# its consumers then make on the resolved answer see no second rewrite — test/verify_os_win32_logic.cpp pins
# that). This arm pins that in the source, since the behaviour itself is only observable on the windows CI job
# (ci.yml: "the cache-eviction sweep must really evict on Windows"): within cacheDirLadder()'s body, EVERY
# `return` must hand back `os::rebased_path( … )`, never a bare spelling.
# RED on the pre-fix source (two bare returns, no rebase in the body at all), GREEN on the fixed one.
# cacheDirLadder() lives in src/cachedir.h since WALK-CLOCK-SILENCE (the git walk log shares the directory).
QH="$ROOT/src/cachedir.h"
ladderbody="$( awk '/^inline std::string cacheDirLadder\(/{f=1} f{print} f&&/^}/{exit}' "$QH" )"
if [ -z "$ladderbody" ]; then
    no "(m) could not extract cacheDirLadder()'s body from src/cachedir.h — the arm is not observing what it claims"
else
    returns="$( printf '%s\n' "$ladderbody" | grep -c -E '^[[:space:]]*return[[:space:]]'                   || true )"
    rebased="$( printf '%s\n' "$ladderbody" | grep -c -E '^[[:space:]]*return os::rebased_path\('          || true )"
    if [ "$returns" -eq 0 ]; then
        no "(m) cacheDirLadder() has no return statement this arm can see — its anchor moved; re-derive it"
    elif [ "$rebased" -eq 0 ]; then
        no "(m) cacheDirLadder() never resolves its spelling through os::rebased_path — on Windows the eviction sweep scans a directory the cache does not use and evicts nothing"
    elif [ "$rebased" -eq "$returns" ]; then
        ok "(m) every return in cacheDirLadder() ($rebased of $returns) hands back os::rebased_path's spelling — the directory every consumer reads is the one the cache uses"
    else
        no "(m) $(( returns - rebased )) of cacheDirLadder()'s $returns returns hand back an un-rebased spelling — a consumer on that path scans a directory the cache does not use"
    fi
fi

# (n) Exercise the actual save and eviction path with a symlinked override parent.
echo "  ARM   override dir + env caps (#303)"
scratch="$TMP/override-check"
parent="$scratch/cachebase"
override="$scratch/override-link"
ignored="$scratch/tmp"
mkdir -p "$parent" "$ignored"
chmod 0755 "$parent"
ln -s "$parent" "$override"
mkdir -m 0700 "$parent/ripwire"
# Reuse the build tag from the earlier real cache write so the seed exercises
# the count limit rather than cleanup of another ripwire version's blobs.
seed="$parent/ripwire/ripwire-0000000000000001-${ownblob##*-}"
touch "$seed"
env -u XDG_CACHE_HOME RIPWIRE_CACHE_DIR="$override" TMPDIR="$ignored" RIPWIRE_CACHE_MAX_BLOBS=1 \
    "$BIN" "$REPO" >"$scratch/run.out" 2>"$scratch/run.err"
run_rc=$?
new_blob="$( find "$parent/ripwire" -mindepth 2 -maxdepth 2 -type f -name 'ripwire-*-c*p*.bin' -print -quit )"
if [ "$run_rc" -eq 0 ] && grep -q 'n="tiny"' "$scratch/run.out" \
    && [ -n "$new_blob" ] && [ ! -e "$seed" ] && [ ! -e "$ignored/ripwire" ]; then
    ok "(n) wrote a sharded blob under the override, evicted the seeded blob, and left TMPDIR unused"
else
    no "(n) expected a new blob and eviction under the override only (exit=$run_rc)"
fi
if [ "$( mode_of "$parent" )" = 755 ] && [ "$( mode_of "$parent/ripwire" )" = 700 ]; then
    ok "(n) symlinked parent retains its permissions and the cache child is private"
else
    no "(n) override parent permissions changed or the cache child is not private"
fi

# (n2) CR 4882519957 on #1030: the blob this run writes (keepPath) holds one of the RIPWIRE_CACHE_MAX_BLOBS slots wherever its
# mtime sorts. A blob NEWER than it (another process published it after this one wrote; a future mtime stands in for that)
# must go under a limit of 1: kept beside keepPath, the dir would hold 2 blobs past a limit of 1.
parent2="$scratch/cachebase2"
mkdir -p "$parent2" && mkdir -m 0700 "$parent2/ripwire"
newer="$parent2/ripwire/ripwire-0000000000000002-${ownblob##*-}"
touch "$newer" && touch -t 209901010000 "$newer"
env -u XDG_CACHE_HOME RIPWIRE_CACHE_DIR="$parent2" TMPDIR="$ignored" RIPWIRE_CACHE_MAX_BLOBS=1 \
    "$BIN" "$REPO" >"$scratch/run2.out" 2>"$scratch/run2.err"
run2_rc=$?
own2="$( find "$parent2/ripwire" -mindepth 2 -maxdepth 2 -type f -name 'ripwire-*-c*p*.bin' -print -quit )"
if [ "$run2_rc" -ne 0 ] || [ -z "$own2" ]; then
    no "(n2) premise: the run did not write its own blob under the limit-1 override (exit=$run2_rc)"
elif [ ! -e "$newer" ]; then
    ok "(n2) RIPWIRE_CACHE_MAX_BLOBS=1 counts this run's own blob: it stays, the newer other blob went"
else
    no "(n2) RIPWIRE_CACHE_MAX_BLOBS=1 kept the newer other blob beside this run's own — keepPath sat outside the count"
fi

env -u XDG_CACHE_HOME PATH="$( dirname "$BIN" ):$PATH" RIPWIRE_CACHE_DIR="$override" TMPDIR="$ignored" \
    RIPWIRE_CACHE_MAX_BYTES=1MB RIPWIRE_CACHE_MAX_AGE_DAYS=1 RIPWIRE_CACHE_MAX_BLOBS=7 \
    "$BIN" "$REPO" --doctor >"$scratch/doctor.out" 2>"$scratch/doctor.err"
doctor_rc=$?
doctor_row="$( grep -oE '<c n="cache-dir"[^>]*/>' "$scratch/doctor.out" )"
if [ "$doctor_rc" -eq 0 ] && printf '%s\n' "$doctor_row" | grep -F "dir=\"$override/ripwire\"" \
    | grep -q 'dir_source="override" cap_bytes="1048576" cap_age_days="1" cap_blobs="7"'; then
    ok "(n) --doctor reports the override and all effective caps"
else
    no "(n) --doctor did not report the override and effective caps (exit=$doctor_rc)"
fi

env -u XDG_CACHE_HOME PATH="$( dirname "$BIN" ):$PATH" RIPWIRE_CACHE_DIR="$override" TMPDIR="$ignored" \
    RIPWIRE_CACHE_MAX_BYTES=18446744073709551615G RIPWIRE_CACHE_MAX_AGE_DAYS=0.25 RIPWIRE_CACHE_MAX_BLOBS=-1 \
    "$BIN" "$REPO" --doctor >"$scratch/caps.out" 2>"$scratch/caps.err"
caps_rc=$?
caps_row="$( grep -oE '<c n="cache-dir"[^>]*/>' "$scratch/caps.out" )"
if [ "$caps_rc" -eq 0 ] && printf '%s\n' "$caps_row" | grep -q 'cap_bytes="2147483648" cap_age_days="30" cap_blobs="4096"' \
    && grep -Fq "rejected RIPWIRE_CACHE_MAX_BYTES='18446744073709551615G'" "$scratch/caps.err" \
    && grep -Fq "rejected RIPWIRE_CACHE_MAX_AGE_DAYS='0.25'" "$scratch/caps.err" \
    && grep -Fq "rejected RIPWIRE_CACHE_MAX_BLOBS='-1'" "$scratch/caps.err"; then
    ok "(n) invalid caps are reported and each shipped default is restored"
else
    no "(n) an invalid cap was accepted or rejected without disclosure (exit=$caps_rc)"
fi

touch "$scratch/not-a-directory"
for bad_override in "$scratch/not-a-directory" 'relative-cache'; do
    (
        cd "$scratch" || exit 2
        env -u XDG_CACHE_HOME PATH="$( dirname "$BIN" ):$PATH" RIPWIRE_CACHE_DIR="$bad_override" TMPDIR="$ignored" \
            "$BIN" "$REPO" --doctor
    ) >"$scratch/invalid.out" 2>"$scratch/invalid.err"
    invalid_rc=$?
    invalid_row="$( grep -oE '<c n="cache-dir"[^>]*/>' "$scratch/invalid.out" )"
    if [ "$invalid_rc" -eq 1 ] && printf '%s\n' "$invalid_row" | grep '<c n="cache-dir" ok="0"' \
        | grep -q 'dir_source="override"' && [ ! -e "$ignored/ripwire" ] && [ ! -e "$scratch/relative-cache" ]; then
        ok "(n) unusable override ($bad_override) fails closed"
    else
        no "(n) unusable override ($bad_override) was accepted or fell back (exit=$invalid_rc)"
    fi
done
grep -Fxq "ripwire: RIPWIRE_CACHE_DIR must be an absolute path — got 'relative-cache'" "$scratch/invalid.err" \
    && ok "(n) relative override is reported on a complete stderr line" \
    || no "(n) relative override did not produce the expected stderr line"

# (n) the relative-override error prints ONCE per process: a --for asks the cache directory many times (15 on the
# 12-02 measurement, each one printed the line), and the reader needs it once. RED on cab2d73d0 (#532's head).
(
    cd "$scratch" || exit 2
    env -u XDG_CACHE_HOME RIPWIRE_CACHE_DIR='relative-cache' TMPDIR="$ignored" "$BIN" "$REPO" --for="where is main defined"
) >"$scratch/relfor.out" 2>"$scratch/relfor.err"
relfor_lines="$( grep -c 'RIPWIRE_CACHE_DIR must be an absolute path' "$scratch/relfor.err" )"
relfor_bytes="$( wc -c <"$scratch/relfor.out" | tr -d ' ' )"
if [ "$relfor_lines" -eq 1 ] && [ "$relfor_bytes" -gt 0 ]; then
    ok "(n) a --for under a relative override prints the error once (1 line) and still answers ($relfor_bytes B)"
else
    no "(n) a --for under a relative override printed the error $relfor_lines time(s), answer $relfor_bytes B (want 1 and > 0)"
fi

# ── (s)/(t) CACHE-KEY: a root's served group (parse blobs + warm snapshots + VERB-FS records) is evicted and dated as one ──
# Fake roots with sparse members, so the real 2 GiB budget is crossed without disk. Every date is inside the 30-day window:
# only the byte-budget pass acts. Budget 2147483648, low water 7/8 of it = 1879048192. truncate's M is MiB (1048576).
daysago(){ date -v-"$1"d +%Y%m%d%H%M 2>/dev/null || date -d "$1 days ago" +%Y%m%d%H%M; }
sweeprun(){ env -u XDG_CACHE_HOME TMPDIR="$1" "$BIN" "$REPO" >"$1.out" 2>"$1.err"; }   # a cold run of the tiny root: its save sweeps
gone(){ [ ! -e "$1" ]; }

# (s) root A: its blob (6 days), its snapshot and grep record (4 days), against root B's blob (1 day). 2.32e9 is over
#     budget and A's companions alone (15 MiB) do not reach low water, so A's blob must go; evicting it alone does, so the
#     old sweep stopped there and left A's snapshot and grep record behind, reachable by nothing.
# The planted parse blobs carry THIS build's tag (read off the blob arm (h) wrote): another build's tag is not a parse
# blob of the group at all (PRECR-A 01: another build's blob never borrows the group's date), so a fixed tag would stop
# meaning "the root's parse blob" at the next kCacheVersion or kParserVer bump.
BTAG="$( basename "$OWN3" 2>/dev/null | sed -nE 's/^ripwire-[0-9a-f]{16}-(c[0-9]+p[0-9]+)\.bin$/\1/p' )"
if [ -n "$BTAG" ]; then ok "(s) premise: this build's blob tag is $BTAG"; else no "(s) premise: no build tag read off '$OWN3'"; BTAG=c0p0; fi
CBN="$TMP/cachebase-orphan"; CDN="$CBN/ripwire"; mkdir -p "$CDN"
AN=a7a7a7a7a7a7a7a7; BN=b8b8b8b8b8b8b8b8
ABLOB="$CDN/ripwire-$AN-$BTAG.bin"; ASNAP="$CDN/ripwire-warmsnap-$AN-0123456789abcdef-fedcba9876543210.bin"
AGREP="$CDN/ripwire-verbfs-$AN-grep-00112233445566ff.bin"; BBLOB="$CDN/ripwire-$BN-$BTAG.bin"
truncate -s 1500M "$ABLOB"; truncate -s 10M "$ASNAP"; truncate -s 5M "$AGREP"; truncate -s 700M "$BBLOB"
touch -t "$( daysago 6 )" "$ABLOB"; touch -t "$( daysago 4 )" "$ASNAP" "$AGREP"; touch -t "$( daysago 1 )" "$BBLOB"
nseed=0; for f in "$ABLOB" "$ASNAP" "$AGREP" "$BBLOB"; do [ -e "$f" ] && nseed=$(( nseed + 1 )); done
if [ "$nseed" -eq 4 ]; then ok "(s) seed: root A's blob, snapshot and grep record + root B's blob in place"; else no "(s) seed: $nseed of 4 files planted"; fi
sweeprun "$CBN"
if ! gone "$ABLOB"; then
    no "(s) VACUOUS: the sweep did not evict root A's parse blob, so the arm saw no eviction to follow ($( grep -c . "$CBN.err" ) stderr line(s))"
else
    ok "(s) premise: the byte-budget sweep evicted root A's parse blob (the oldest group)"
    left=""; for f in "$ASNAP" "$AGREP"; do gone "$f" || left="$left $( basename "$f" )"; done
    [ -z "$left" ] && ok "(s) ...and took root A's warm snapshot and grep record with it: nothing left orphaned" \
        || no "(s) evicting root A's last parse blob left$left behind, which no run can serve any more"
fi
[ -e "$BBLOB" ] && ok "(s) root B's newer blob survives: root A's group was enough" \
    || no "(s) root B's blob was evicted too, though root A's group alone reached low water"

# (s2) inside one group a companion goes before the parse blob: root C's blob (6 days) and three snapshot variants (5, 4
#      and 3 days), 2.41e9 in all. One variant (0.31e9) does not reach low water and two (0.63e9) do, so the blob and the
#      newest variant stay; the old sweep took the blob first and left all three variants unservable.
CBV="$TMP/cachebase-variants"; CDV="$CBV/ripwire"; mkdir -p "$CDV"; CN=c9c9c9c9c9c9c9c9
VBLOB="$CDV/ripwire-$CN-$BTAG.bin"; truncate -s 1400M "$VBLOB"; touch -t "$( daysago 6 )" "$VBLOB"
for v in 1 2 3; do truncate -s 300M "$CDV/ripwire-warmsnap-$CN-000000000000000$v-00000000000000aa.bin"; done
touch -t "$( daysago 5 )" "$CDV/ripwire-warmsnap-$CN-0000000000000001-00000000000000aa.bin"
touch -t "$( daysago 4 )" "$CDV/ripwire-warmsnap-$CN-0000000000000002-00000000000000aa.bin"
touch -t "$( daysago 3 )" "$CDV/ripwire-warmsnap-$CN-0000000000000003-00000000000000aa.bin"
sweeprun "$CBV"
vleft="$( find "$CDV" -maxdepth 1 -name "ripwire-*$CN*" | sed "s#.*/ripwire-##; s/^$CN-$BTAG.bin/blob/; s/-$CN//; s/-00000000000000aa.bin//; s/-00000000000000/-/" | sort | tr '\n' ' ' )"
if [ "$vleft" = "blob warmsnap-03 " ]; then ok "(s2) one root over budget gave up its two oldest snapshot variants and kept its blob and newest variant"
elif [ -e "$VBLOB" ] && [ "$( printf '%s' "$vleft" | wc -w | tr -d ' ' )" -eq 4 ]; then no "(s2) VACUOUS: the sweep evicted nothing of root C"
else no "(s2) root C kept [$vleft], expected [blob warmsnap-03 ]: the sweep took the parse blob before its companions"; fi

# (t1) a SERVED run refreshes its snapshot's mtime, and leaves the blob's alone.
CBO="$TMP/cachebase-served"; mkdir -p "$CBO/ripwire"
servedrun(){ env -u XDG_CACHE_HOME TMPDIR="$CBO" RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$REPO" >"$CBO.out" 2>"$CBO.err"; }
servedrun; sleep 2; servedrun; servedrun                                 # record, leave the racy window, be served
OSNAP="$( find "$CBO/ripwire" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-warmsnap-*.bin' 2>/dev/null | head -1 )"
OBLOB="$( find "$CBO/ripwire" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
if [ -z "$OSNAP" ] || [ -z "$OBLOB" ]; then
    no "(t1) VACUOUS: no warm snapshot ('$OSNAP') or parse blob ('$OBLOB') was recorded for the tiny root"
else
    touch -t "$( daysago 6 )" "$OSNAP"; snapwas="$( mtime_of "$OSNAP" )"; blobwas="$( mtime_of "$OBLOB" )"
    servedrun
    if ! grep -q 'model=loaded' "$CBO.err"; then
        no "(t1) VACUOUS: the run was not served from the snapshot: $( grep -o 'snapshot-stats.*' "$CBO.err" )"
    else
        snapnow="$( mtime_of "$OSNAP" )"
        [ "$snapnow" -gt "$snapwas" ] && ok "(t1) a served run refreshed its snapshot's mtime (6 days ago -> now)" \
            || no "(t1) a served run left its snapshot's mtime at 6 days ago: the sweep dates a root in use by its last rewrite"
        [ "$( mtime_of "$OBLOB" )" = "$blobwas" ] && ok "(t1) ...and left the parse blob's mtime alone (the stat gate's racy-rule reference)" \
            || no "(t1) a served run moved the parse blob's mtime: the stat gate's racy reference moved with it"
    fi
fi

# (t2) the sweep dates a root's blob by its group's newest member. Root A: blob written 6 days ago, snapshot served now.
#      Root B: blob written 3 days ago, never served since. 2.41e9 is over budget and either blob alone reaches low water:
#      least-recently-WRITTEN takes A's (the root in use), least-recently-USED takes B's.
CBL="$TMP/cachebase-lru"; CDL="$CBL/ripwire"; mkdir -p "$CDL"
LBLOB="$CDL/ripwire-$AN-$BTAG.bin"; LSNAP="$CDL/ripwire-warmsnap-$AN-0123456789abcdef-fedcba9876543210.bin"; LB="$CDL/ripwire-$BN-$BTAG.bin"
truncate -s 1500M "$LBLOB"; printf 'served-snapshot' >"$LSNAP"; truncate -s 800M "$LB"
touch -t "$( daysago 6 )" "$LBLOB"; touch -t "$( daysago 3 )" "$LB"
sweeprun "$CBL"
if [ -e "$LBLOB" ] && [ -e "$LB" ]; then
    no "(t2) VACUOUS: the sweep evicted neither root's blob ($( grep -c . "$CBL.err" ) stderr line(s))"
else
    [ -e "$LBLOB" ] && [ -e "$LSNAP" ] && ok "(t2) the root served now keeps its blob and snapshot, though its blob was written first" \
        || no "(t2) the sweep evicted the root served now (its blob written 6 days ago) and kept a root unused for 3 days"
    if gone "$LB"; then ok "(t2) ...and evicted the root unused for 3 days instead"; else no "(t2) the root unused for 3 days kept its blob"; fi
fi

# (u) PRECR-A: another BUILD's parse blob of a root in use is never served by this build, so it does not borrow the group's
#     last-use date: the 30-day age pass evicts it. A root of a tiny repo is recorded and served by this build (its own blob
#     and snapshot, both in use); beside them sits a 69-day-old parse blob of the SAME root written by another build
#     (format c50p300). Another root's cold save sweeps the directory. NEGATIVE: the root's own blob and snapshot are kept.
CBU="$TMP/cachebase-otherbuild"; mkdir -p "$CBU/ripwire"; UREPO="$TMP/repo-otherbuild"; cp -R "$REPO" "$UREPO"
urun(){ env -u XDG_CACHE_HOME TMPDIR="$CBU" "$BIN" "$UREPO" >"$CBU.out" 2>"$CBU.err"; }
urun; sleep 2; urun; urun
UOWN="$( find "$CBU/ripwire" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-????????????????-c*p*.bin' 2>/dev/null | head -1 )"
USNAP="$( find "$CBU/ripwire" -mindepth 1 -maxdepth 2 -type f -name 'ripwire-warmsnap-*.bin' 2>/dev/null | head -1 )"
if [ -z "$UOWN" ] || [ -z "$USNAP" ]; then
    no "(u) VACUOUS: no own parse blob ('$UOWN') or snapshot ('$USNAP') was recorded for the tiny root"
else
    UKEY="$( basename "$UOWN" | sed -E 's/^ripwire-([0-9a-f]{16})-c.*/\1/' )"
    UOTHER="$CBU/ripwire/ripwire-$UKEY-c50p300.bin"
    if [ "$( basename "$UOWN" )" = "$( basename "$UOTHER" )" ]; then no "(u) VACUOUS: this build's own blob tail is c50p300"; else
    printf 'another build' >"$UOTHER"; touch -t "$( daysago 69 )" "$UOTHER"
    SREPO="$TMP/repo-sweeper"; mkdir -p "$SREPO"; printf 'int sweeper( void )\n{\n    return 3;\n}\n' >"$SREPO/s.cpp"
    env -u XDG_CACHE_HOME TMPDIR="$CBU" "$BIN" "$SREPO" >"$CBU.s.out" 2>"$CBU.s.err"   # another root's cold save sweeps the dir
    if [ -e "$UOWN" ] && [ -e "$USNAP" ]; then ok "(u) the root in use keeps its own parse blob and snapshot"
    else no "(u) the sweep evicted the root in use's own blob ($( [ -e "$UOWN" ] && echo kept || echo gone )) or snapshot ($( [ -e "$USNAP" ] && echo kept || echo gone ))"; fi
    if gone "$UOTHER"; then ok "(u) another build's 69-day-old parse blob of that root is age-evicted"
    else no "(u) another build's 69-day-old parse blob of the root in use survived the age pass: it borrowed the group's last-use date"; fi
    fi
fi


# ── (v) #1105 — A KILLED RUN'S MATERIALIZED TREE IS RECLAIMED ONCE ITS OWNER IS GONE ────────────────────
# commitTreeTmpRoot puts the extracted tree at cacheDirLadder()/ripwire-<tag>-<pid> and TmpTreeGuard's
# destructor removes it; a signal-killed run never runs the destructor, and listCacheFamily matches only
# ".bin"/".cache" names, so the sweep never even listed the directory. sweepStaleTmpTrees now joins the
# once-per-process sweep: age >= 1 day AND the owner record beside the tree is this run's scope AND its pid
# is gone. Every arm that must SURVIVE carries a record that would let it go, so only the guard it names
# keeps it. Own isolated TMPDIR, like the locks section.
TMPV="$( mktemp -d )"; trap 'rm -rf "$TMP" "$TMP2" "$TMPV"' EXIT
CBV2="$TMPV/cachebase"; CDV2="$CBV2/ripwire"; mkdir -p "$CDV2"

# A git repo with an uncommitted change: --quality-delta then materializes HEAD under the cache dir.
GV="$TMPV/grepo"; mkdir -p "$GV"
printf 'int one( int a )\n{\n    return a + 1;\n}\n' > "$GV/a.cpp"
( cd "$GV" && git init -q . && git add -A && git -c user.email=g@g -c user.name=g -c commit.gpgsign=false commit -qm init ) >/dev/null 2>&1
printf 'int two( int a )\n{\n    return a + 2;\n}\n' >> "$GV/a.cpp"

# A `tar` in front of the real one: after the extraction it copies the owner record it finds beside the
# tree, notes the tree's path, and with KILLIT=1 SIGKILLs the ripwire that owns it (the pid in the name);
# KILLON=<text> limits the kill to a tree whose name holds that text.
REALTAR="$( command -v tar )"; mkdir -p "$TMPV/shim"
cat > "$TMPV/shim/tar" <<SHIM
#!/usr/bin/env bash
"$REALTAR" "\$@"; rc=\$?
tree=""; prev=""
for a in "\$@"; do [ "\$prev" = "-C" ] && tree="\$a"; prev="\$a"; done
case "\$tree" in
    */cachebase/ripwire/ripwire-*)
        printf '%s' "\$tree" > "$TMPV/tree.path"
        [ -f "\$tree.owner" ] && cp "\$tree.owner" "$TMPV/owner.copy"
        if [ "\${KILLIT:-0}" = 1 ]; then
            case "\${tree##*/}" in *"\${KILLON:-}"*) kill -9 "\${tree##*-}" ;; esac
        fi ;;
esac
exit \$rc
SHIM
chmod +x "$TMPV/shim/tar"
vrun(){ env -u XDG_CACHE_HOME TMPDIR="$CBV2" PATH="$TMPV/shim:$PATH" "$BIN" "$@" >"$TMPV/run.xml" 2>"$TMPV/run.err"; }
# The sweep runs from a cache WRITE, so each sweeping run starts cold: a warm run writes nothing, sweeps
# nothing, and would let every "survives" arm pass without being tested. (v1) is that run's own proof.
vsweep(){ find "$CDV2" -maxdepth 2 -type f -name 'ripwire-*.bin' -delete; vrun "$REPO"; }

KILLIT=1 vrun "$GV" --quality-delta; krc=$?
KTREE="$( cat "$TMPV/tree.path" 2>/dev/null )"
SCOPE="$( cat "$TMPV/owner.copy" 2>/dev/null )"
if [ "$krc" -eq 137 ] && [ -n "$KTREE" ] && [ -d "$KTREE" ] && [ -s "$KTREE.owner" ] && [ -n "$SCOPE" ]; then
    ok "(v0a) a run SIGKILLed while its tree exists leaves the tree and its owner record"
    touch -t 202001010000 "$KTREE"
    vsweep
    [ ! -e "$KTREE" ] && [ ! -e "$KTREE.owner" ] && ok "(v0b) the next sweep reclaims the killed run's tree and its record" \
                       || no "(v0b) the killed run's aged tree or record survived the sweep"
else
    no "(v0a) no killed run with tree + owner record (rc=$krc tree='${KTREE:-none}' scope='${SCOPE:-none}')"
fi

# (v12) the ordinary end of a run removes the tree AND the record it had while extracting.
rm -f "$TMPV/tree.path" "$TMPV/owner.copy"
vrun "$GV" --quality-delta
NTREE="$( cat "$TMPV/tree.path" 2>/dev/null )"
if [ -n "$NTREE" ] && [ -s "$TMPV/owner.copy" ] && [ ! -e "$NTREE" ] && [ ! -e "$NTREE.owner" ]; then
    ok "(v12) a run that ends normally leaves neither its tree nor its record"
else
    no "(v12) normal run: tree='${NTREE:-none}' left=$( ls -d "$CDV2"/ripwire-* 2>/dev/null | grep -c -v '\.bin$' ) record-seen=$( [ -s "$TMPV/owner.copy" ] && echo yes || echo no )"
fi

# (v13) the changed-files form (RIPWIRE_TEST_MEMGUARD=project:1 sends a range there, qddegradecheck.sh) stages
# <tree>.tar beside the tree while it extracts; a kill then leaves all three.
( cd "$GV" && git -c user.email=g@g -c user.name=g -c commit.gpgsign=false commit -qam two ) >/dev/null 2>&1
rm -f "$TMPV/tree.path"
RIPWIRE_TEST_MEMGUARD=project:1 KILLIT=1 KILLON=-changed- vrun "$GV" --quality-delta=HEAD~1..HEAD --no-cache; src=$?
STREE="$( cat "$TMPV/tree.path" 2>/dev/null )"
if [ "$src" -eq 137 ] && [ -d "$STREE" ] && [ -s "$STREE.owner" ] && [ -s "$STREE.tar" ]; then
    ok "(v13a) a run SIGKILLed while it stages a changed-files tree leaves the tree, its record and its archive"
    touch -t 202001010000 "$STREE"
    vsweep
    [ ! -e "$STREE" ] && [ ! -e "$STREE.tar" ] && [ ! -e "$STREE.owner" ] && ok "(v13b) the next sweep reclaims the tree, its archive and its record" \
                       || no "(v13b) left behind:$( for f in "$STREE" "$STREE.tar" "$STREE.owner"; do [ -e "$f" ] && printf ' %s' "${f##*/}"; done )"
else
    no "(v13a) no killed run with tree + record + archive (rc=$src tree='${STREE:-none}')"
fi

# Seeded arms use the scope string the binary itself wrote above (no second spelling of its format here).
[ -n "$SCOPE" ] || SCOPE="no-scope-captured"
# a certainly-dead pid: a child we spawn, kill and reap (retry if the pid is somehow already reused).
deadpid(){
    local p
    while :; do
        sleep 30 & p=$!
        kill "$p" 2>/dev/null; wait "$p" 2>/dev/null
        kill -0 "$p" 2>/dev/null || { echo "$p"; return; }
    done
}
DEAD1="$( deadpid )"; DEAD2="$( deadpid )"; DEAD3="$( deadpid )"; DEAD4="$( deadpid )"; DEAD5="$( deadpid )"
sleep 120 & LIVE=$!
baretree(){ mkdir -p "$1/sub"; printf 'extracted' > "$1/sub/f.cpp"; touch -t 202001010000 "$1"; }
seedtree(){ baretree "$1"; printf '%s' "$SCOPE" > "$1.owner"; }
seedtree "$CDV2/ripwire-qdpair-target-$DEAD1"                       # (v1) ancient, dead owner: reclaimed
seedtree "$CDV2/ripwire-qhead-$DEAD2"; touch "$CDV2/ripwire-qhead-$DEAD2"   # (v2) fresh: kept
seedtree "$CDV2/ripwire-qref-$LIVE"                                 # (v3) ancient, live pid: kept
mkdir -p "$TMPV/outside"; printf 'not yours' > "$TMPV/outside/keep.cpp"; touch -t 202001010000 "$TMPV/outside"
ln -s "$TMPV/outside" "$CDV2/ripwire-qhead-$DEAD3"                  # (v4) ancient symlink: link and target kept
python3 -c 'import os,sys,time; os.utime(sys.argv[1],(time.time()-90000,)*2,follow_symlinks=False)' "$CDV2/ripwire-qhead-$DEAD3"
printf '%s' "$SCOPE" > "$CDV2/ripwire-qhead-$DEAD3.owner"
# (v5) forged names, all kept. The ones built on $DEAD4 would be reclaimed if their guard were dropped: a tag that
# starts with a digit, ends in '-' (which is also the only way to spell a negative pid) or holds a capital after
# its first letter; a signed or zero-padded pid.
FORGED=( "ripwire-qhead-abc" "ripwire-qhead-0" "ripwire-qhead-0123" "ripwire-qhead-99999999999"
         "ripwire-QHEAD-$DEAD4" "ripwire--$DEAD4" "ripwire-qhead-" "ripwire-qhead-$DEAD4.tmp"
         "ripwire-0qhead-$DEAD4" "ripwire-qhead--$DEAD4" "ripwire-qHead-$DEAD4" "ripwire-qhead-+$DEAD4" "ripwire-qhead-0$DEAD4" )
for forged in "${FORGED[@]}"; do
    seedtree "$CDV2/$forged"
done
printf 'a file, not a tree' > "$CDV2/ripwire-dmm-$DEAD5"; touch -t 202001010000 "$CDV2/ripwire-dmm-$DEAD5"  # (v6) regular file: kept
printf '%s' "$SCOPE" > "$CDV2/ripwire-dmm-$DEAD5.owner"
seedtree "$CDV2/ripwire-qms-$DEAD5"
python3 -c 'import os,sys,time; t=time.time()-25*3600; os.utime(sys.argv[1],(t,t))' "$CDV2/ripwire-qms-$DEAD5"  # (v7) 25 h: over the bound
DEAD6="$( deadpid )"
seedtree "$CDV2/ripwire-slicediff-$DEAD6"
python3 -c 'import os,sys,time; t=time.time()-23*3600; os.utime(sys.argv[1],(t,t))' "$CDV2/ripwire-slicediff-$DEAD6"  # (v7) 23 h: under it
DEAD7="$( deadpid )"
baretree "$CDV2/ripwire-qhead-$DEAD7"                               # (v8) no record: kept
baretree "$CDV2/ripwire-qref-$DEAD7"; printf 'x%s' "$SCOPE" > "$CDV2/ripwire-qref-$DEAD7.owner"   # (v9) another scope: kept
baretree "$CDV2/ripwire-qms-$DEAD7"; : > "$CDV2/ripwire-qms-$DEAD7.owner"                         # (v9) empty record: kept
seedtree "$CDV2/ripwire-qref-2147483647"                            # (v10) INT_MAX is a pid, and nothing holds it
seedtree "$CDV2/ripwire-qhead-2147483648"                           # (v10) one past it is not a pid
seedtree "$CDV2/ripwire-qdpair-base-1"                              # (v11) pid 1: not ours to signal
printf 'staged' > "$CDV2/ripwire-qref-$LIVE.tar"; printf 'staged' > "$CDV2/ripwire-qhead-$DEAD7.tar"   # (v13c) live pid; no record

vsweep
rcv=$?
kill "$LIVE" 2>/dev/null; wait "$LIVE" 2>/dev/null
if [ "$rcv" -eq 0 ]; then ok "(v) run against the seeded tmp-tree dir exits 0"; else { no "(v) run exited $rcv"; cat "$TMPV/run.err"; }; fi
if [ ! -e "$CDV2/ripwire-qdpair-target-$DEAD1" ] && [ ! -e "$CDV2/ripwire-qdpair-target-$DEAD1.owner" ]; then ok "(v1) an ancient tree of a dead owner is reclaimed, record included (#1105)"
else no "(v1) ancient dead-owner tree or its record survived — sweepStaleTmpTrees did not reclaim it"; fi
[ -e "$CDV2/ripwire-qhead-$DEAD2/sub/f.cpp" ] && ok "(v2) a fresh dead-owner tree survives (age bound)" \
                       || no "(v2) a fresh tree was removed — the age bound is not binding"
[ -e "$CDV2/ripwire-qref-$LIVE/sub/f.cpp" ] && ok "(v3) an ancient tree whose pid is alive survives (pid probe)" \
                       || no "(v3) a live peer's tree was removed — the pid probe is not binding"
if [ -L "$CDV2/ripwire-qhead-$DEAD3" ] && [ -e "$TMPV/outside/keep.cpp" ]; then ok "(v4) an ancient symlink with a tree name is left alone, target untouched"
else no "(v4) the symlink or its target was touched — the sweep followed a link out of the cache dir"; fi
v5gone=""
for forged in "${FORGED[@]}"; do
    [ -e "$CDV2/$forged/sub/f.cpp" ] || v5gone="$v5gone $forged"
done
[ -z "$v5gone" ] && ok "(v5) forged tree names (non-numeric/zero/signed/leading-zero/overflow pid, malformed or empty tag, suffix) all survive" \
                       || no "(v5) the name parser accepts more than ripwire-<tag>-<pid>; removed:$v5gone"
[ -e "$CDV2/ripwire-dmm-$DEAD5" ] && ok "(v6) a regular file with a tree name survives (the blob sweep owns files)" \
                       || no "(v6) a regular file with a tree name was removed"
if [ ! -e "$CDV2/ripwire-qms-$DEAD5" ] && [ -e "$CDV2/ripwire-slicediff-$DEAD6/sub/f.cpp" ]; then ok "(v7) the age bound is a day: 25 h reclaimed, 23 h kept"
else no "(v7) age-bound boundary wrong: 25 h tree $( [ -e "$CDV2/ripwire-qms-$DEAD5" ] && echo kept || echo gone ), 23 h tree $( [ -e "$CDV2/ripwire-slicediff-$DEAD6" ] && echo kept || echo gone )"; fi
[ -e "$CDV2/ripwire-qhead-$DEAD7/sub/f.cpp" ] && ok "(v8) an ancient dead-pid tree with no owner record survives (ownership unknown)" \
                       || no "(v8) a tree with no owner record was removed — an unknown owner must be kept"
if [ -e "$CDV2/ripwire-qref-$DEAD7/sub/f.cpp" ] && [ -e "$CDV2/ripwire-qms-$DEAD7/sub/f.cpp" ]; then ok "(v9) another scope's record, or an empty one, keeps the tree (PID namespace / host)"
else no "(v9) a tree owned outside this scope was removed: foreign $( [ -e "$CDV2/ripwire-qref-$DEAD7" ] && echo kept || echo gone ), empty $( [ -e "$CDV2/ripwire-qms-$DEAD7" ] && echo kept || echo gone )"; fi
if [ ! -e "$CDV2/ripwire-qref-2147483647" ] && [ -e "$CDV2/ripwire-qhead-2147483648/sub/f.cpp" ]; then ok "(v10) pid bound is INT_MAX: 2147483647 reclaimed, 2147483648 refused"
else no "(v10) pid bound wrong: 2147483647 $( [ -e "$CDV2/ripwire-qref-2147483647" ] && echo kept || echo gone ), 2147483648 $( [ -e "$CDV2/ripwire-qhead-2147483648" ] && echo kept || echo gone )"; fi
if [ -e "$CDV2/ripwire-qref-$LIVE.tar" ] && [ -e "$CDV2/ripwire-qhead-$DEAD7.tar" ]; then ok "(v13c) the archive beside a kept tree (live pid, no record) is kept"
else no "(v13c) the archive beside a kept tree was removed"; fi
if [ "$( id -u )" -eq 0 ]; then
    echo "  SKIP  (v11) running as root: kill( 1, 0 ) succeeds, so the not-ours-to-signal (EPERM) answer cannot be produced"
else
    [ -e "$CDV2/ripwire-qdpair-base-1/sub/f.cpp" ] && ok "(v11) a pid that is not ours to signal keeps its tree (EPERM is not gone)" \
                       || no "(v11) the tree of a pid we may not signal was removed"
fi

[ "$fail" -eq 0 ] && echo "evictioncheck: ALL PASS" || { echo "evictioncheck: SOME CHECKS FAILED"; exit 1; }
