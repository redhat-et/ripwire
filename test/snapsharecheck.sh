#!/usr/bin/env bash
# snapsharecheck.sh — OPENCLAW-SNAP gate (warmsnap kVersion 19): ONE warm snapshot per (root, options, --ignore-tests) serves
# BOTH verb classes. Until kVersion 18 the verb class was part of the snapshot's name (warmsnap.h viewKeyOf), so a graph
# verb straight after --for found no snapshot of its class (`why=absent`) and rebuilt the model and the graph: 26 s on a
# 66k-file tree where its own snapshot answers in 3-6 s. Now MODEL holds the lean projection, MODEL-RICH the rows only the
# rich ingest has (value-use references, the lexical statistics), and GRAPH is stored in the lean reference numbering.
#
# The corpus is every test/*fix directory copied into one tree (C, C++, ObjC, Python, JS/TS, Ruby, Go, ...): the value-use
# pass is armed for C++/ObjC/Python, so MODEL-RICH has rows to splice. XDG_CACHE_HOME is redirected (TMPDIR unset) so the
# auto-cache and the snapshot land in a directory this gate owns.
#
# ARMS (each counts what it parsed and FAILs on zero; the binary before kVersion 19 FAILs (A), (B) and (D))
#   (P) premise: the rich model holds more references than the lean one, and lexical statistics the lean one does not
#       (RIPWIRE_STATS `[mem] family` lines), so there is something for MODEL-RICH to hold.
#   (A) parity: --for, then --callers: the --callers run is served (`model=loaded graph=loaded why=ok`).
#   (B) reverse: --callers first, then --for: the --for run loads the GRAPH and builds only its rich rows (`rich=built`);
#       a second --for loads all of it (`model=loaded graph=loaded rich=loaded`).
#   (C) byte identity: after both orders, every lean verb (map, --callers, --callees, --around, --impact, --expand) and the
#       rich ones (--for, --uses) answer byte-identically to --no-cache.
#   (D) disk: exactly ONE `ripwire-warmsnap-*` file per cache directory after both classes ran, and its MODEL-RICH section
#       (the third row of the header's section table) is not empty.
#   (F) a lean verb never reads MODEL-RICH: with one byte of that section flipped, a lean verb is still served whole
#       (`why=ok`), and --for refuses only that section (`rich_why=checksum`) and answers as --no-cache does.
#   (G) order: the rich model a --for loads (MODEL + MODEL-RICH spliced) holds its reference rows in the order a --for
#       that built it holds them (RIPWIRE_SNAP_MODEL_PROBE=1 digests the rows; the answers alone cannot see the order).
#   (E) memory: a lean verb's peak FOOTPRINT (macOS `peak memory footprint`) on the shared snapshot is at most 1.05x its
#       peak on a snapshot only lean verbs wrote (best of three each). Where there is no footprint reading (Linux), the
#       max-RSS pair is printed as INFO, report-only; a run that read no peak at all still FAILs.
#
# Usage:
#   bash test/snapsharecheck.sh [BIN]
#   RIPWIRE_BIN=build_w2a/ripwire bash test/snapsharecheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check; prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )" && [ -n "$TMP" ] && [ -d "$TMP" ] || { echo "snapsharecheck: mktemp -d failed"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" snapsharecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "snapsharecheck: python3 is required (the section table and the byte flip)"; exit 2; }
echo "snapsharecheck: BIN=$BIN  TMP=$TMP"

W="$TMP/w"; mkdir -p "$W"
for d in "$ROOT"/test/*fix; do cp -R "$d" "$W/" 2>/dev/null; done
# Settle the copy past warmsnap's racy window (kRacySlackNs, 2 s) before any run records: on a fast machine arm (A)
# recorded nothing (unsaved_why=racy) and (E) then read 46 MB against 13.5 MB. The rule reads ctime as well as mtime,
# and `touch -t` back-dates only mtime (it sets ctime to now; measured: unsaved_why=racy on both runs), so wait it out.
sleep 3
NF="$( find "$W" -type f | wc -l | tr -d ' ' )"
echo "snapsharecheck: corpus $NF files"
FOR='distance between two points'

# run XDG ARGS... — the auto-cache under $XDG; stdout to $TMP/o, stderr to $TMP/e (the snapshot-stats line is on it)
run(){ local xdg="$1"; shift; ( cd "$W" && env -u TMPDIR XDG_CACHE_HOME="$xdg" RIPWIRE_SNAPSHOT_STATS=1 "$BIN" . "$@" >"$TMP/o" 2>"$TMP/e" </dev/null ); }
cold(){ ( cd "$W" && env -u TMPDIR XDG_CACHE_HOME="$TMP/nocache" "$BIN" . --no-cache "$@" >"$TMP/cold" 2>/dev/null </dev/null ); }
statline(){ grep -m1 '^ripwire: snapshot-stats ' "$TMP/e"; }
lines=0   # snapshot-stats lines parsed by (A), (B) and (F): zero means the gate read nothing
# has FIELD=VALUE...: the last run's stats line carries every pair
has()
{
    local l; l="$( statline )"
    [ -n "$l" ] || return 1
    lines=$(( lines + 1 ))
    local kv; for kv in "$@"; do printf ' %s \n' "${l#ripwire: snapshot-stats }" | grep -q " $kv " || return 1; done
    return 0
}
snaps(){ find "$1" -type f -name 'ripwire-warmsnap-*' ! -name '*.tmp.*' 2>/dev/null; }

# ── (P) premise ──────────────────────────────────────────────────────────────────────────────────────────────────────
fam(){ grep -o "family $1 size=[0-9]*" "$TMP/e" | grep -o '[0-9]*$'; }
( cd "$W" && RIPWIRE_STATS=1 "$BIN" . --no-cache >/dev/null 2>"$TMP/e" </dev/null ); RL="$( fam references )"   # status: the [mem] lines are the verdict
( cd "$W" && RIPWIRE_STATS=1 "$BIN" . --no-cache --for="$FOR" >/dev/null 2>"$TMP/e" </dev/null ); RR="$( fam references )"; LX="$( fam lexTokenIds )"   # status: as above
if [ -n "$RL" ] && [ -n "$RR" ] && [ "$RR" -gt "$RL" ] && [ "${LX:-0}" -gt 0 ]; then
    ok "(P) premise: the rich model holds $RR references against the lean $RL, and $LX subtoken rows"
else
    no "(P) premise: references rich=${RR:-?} lean=${RL:-?}, lexTokenIds=${LX:-?} — no rich-only row, the split is vacuous"
fi

# a symbol with callers, from the --no-cache map
( cd "$W" && "$BIN" . --no-cache >"$TMP/map.cold" 2>/dev/null </dev/null )   # status: the symbol pick below is checked
SYM="$( grep -o '<s [^>]*n="[A-Za-z_][A-Za-z0-9_]*"' "$TMP/map.cold" | head -1 | sed -E 's/.*n="([^"]*)".*/\1/' )"
if [ -n "$SYM" ]; then ok "(P) symbol under test: $SYM"
else no "(P) no symbol in the --no-cache map"; SYM=distance; fi

# ── (A) --for, then --callers ────────────────────────────────────────────────────────────────────────────────────────
XA="$TMP/xa"; mkdir -p "$XA"
run "$XA" --for="$FOR"   # status: the stats line below is the verdict
run "$XA" --for="$FOR"   # the second rich call: the first may record inside the racy window
run "$XA" --callers="$SYM"
if has model=loaded graph=loaded why=ok; then
    ok "(A) --callers after --for is served from the snapshot --for wrote ($( statline | cut -c30- ))"
else
    no "(A) --callers after --for is not served: $( statline || echo 'no snapshot-stats line' )"
fi

# ── (B) --callers first, then --for ──────────────────────────────────────────────────────────────────────────────────
XB="$TMP/xb"; mkdir -p "$XB"
run "$XB" --callers="$SYM"   # status: the stats lines below are the verdict
run "$XB" --callers="$SYM"   # past the racy window: TREE, MODEL and GRAPH on disk, no MODEL-RICH
run "$XB" --for="$FOR"
if has graph=loaded rich=built; then
    ok "(B) --for after --callers loads the GRAPH and builds only its rich rows ($( statline | cut -c30- ))"
else
    no "(B) --for after --callers: $( statline || echo 'no snapshot-stats line' )"
fi
run "$XB" --for="$FOR"
if has model=loaded graph=loaded rich=loaded why=ok; then
    ok "(B) the next --for loads MODEL, MODEL-RICH and GRAPH"
else
    no "(B) the second --for after --callers: $( statline || echo 'no snapshot-stats line' )"
fi

# ── (D) one file per cache directory, with a MODEL-RICH section ──────────────────────────────────────────────────────
# section i's {offset, length, digest} row is at 56 + 24 i (warmsnap.h kHeaderBytes); MODEL-RICH is row 2
richlen(){ python3 -c 'import struct,sys; b=open(sys.argv[1],"rb").read(56+24*4+8); print(struct.unpack_from("<QQ",b,56+24*2)[1] if struct.unpack_from("<I",b,12)[0]==4 else -1)' "$1"; }
for x in "$XA" "$XB"; do
    n="$( snaps "$x" | wc -l | tr -d ' ' )"
    f="$( snaps "$x" | head -1 )"
    rl="$( [ -n "$f" ] && richlen "$f" || echo -1 )"
    if [ "$n" = 1 ] && [ "${rl:-0}" -gt 0 ]; then
        ok "(D) $( basename "$x" ): one warm snapshot after both verb classes, MODEL-RICH $rl B"
    else
        no "(D) $( basename "$x" ): $n warm snapshot file(s), MODEL-RICH length ${rl:-?}: $( snaps "$x" | xargs -n1 basename 2>/dev/null | tr '\n' ' ' )"
    fi
done

# ── (C) byte identity after both orders ──────────────────────────────────────────────────────────────────────────────
USYM="$( grep -o '<s [^>]*n="[A-Za-z_][A-Za-z0-9_]*"' "$TMP/map.cold" | sed -n 2p | sed -E 's/.*n="([^"]*)".*/\1/' )"
checks=0
for args in "" "--callers=$SYM" "--callees=$SYM" "--around=$SYM" "--impact=$SYM" "--expand=$SYM" "--for=$FOR" "--uses=${USYM:-$SYM}"; do
    a=(); [ -n "$args" ] && a=( "$args" )
    cold ${a[@]+"${a[@]}"}; crc=$?
    for x in "$XA" "$XB"; do
        run "$x" ${a[@]+"${a[@]}"}; wrc=$?
        checks=$(( checks + 1 ))
        if [ "$wrc" != 0 ] || [ "$crc" != 0 ]; then
            no "(C) '${args:-map}' ($( basename "$x" )): exit status warm=$wrc --no-cache=$crc"
        elif [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/o"; then
            ok "(C) '${args:-map}' ($( basename "$x" ), $( statline | grep -o 'model=[a-z]* graph=[a-z]*' )) == --no-cache ($( wc -c <"$TMP/cold" | tr -d ' ' ) B)"
        else
            no "(C) '${args:-map}' ($( basename "$x" )) diverges from --no-cache (or is empty)"; diff "$TMP/cold" "$TMP/o" | head -6
        fi
    done
done
[ "$checks" -ge 16 ] || no "(C) ran $checks comparisons, expected 16"
for x in "$XA" "$XB"; do
    n="$( snaps "$x" | wc -l | tr -d ' ' )"
    if [ "$n" = 1 ]; then ok "(D) $( basename "$x" ): still one warm snapshot after every verb in (C)"
    else no "(D) $( basename "$x" ): $n warm snapshot files after (C)"; fi
done

# ── (F) a lean verb never reads MODEL-RICH; a rich one refuses a corrupt one alone ───────────────────────────────────
f="$( snaps "$XA" | head -1 )"
if [ -n "$f" ] && python3 - "$f" <<'EOF_FLIP'
import struct, sys
p = sys.argv[1]
b = bytearray(open(p, "rb").read())
off, length = struct.unpack_from("<QQ", b, 56 + 24 * 2)
if length == 0:
    sys.exit(1)
b[off + length // 2] ^= 0x40   # the section's digest no longer matches; the header's does
open(p, "wb").write(b)
EOF_FLIP
then
    run "$XA" --callers="$SYM"
    if has model=loaded graph=loaded why=ok rich=unread; then
        ok "(F) a lean verb is served whole beside a corrupt MODEL-RICH (it never reads it)"
    else
        no "(F) a lean verb beside a corrupt MODEL-RICH: $( statline || echo 'no snapshot-stats line' )"
    fi
    run "$XA" --for="$FOR"; wrc=$?; cp "$TMP/o" "$TMP/forwarm"
    if has graph=loaded rich=built rich_why=checksum; then
        ok "(F) --for refuses the corrupt MODEL-RICH alone (graph still loaded, rich_why=checksum)"
    else
        no "(F) --for beside a corrupt MODEL-RICH: $( statline || echo 'no snapshot-stats line' )"
    fi
    cold --for="$FOR"
    if [ "$wrc" = 0 ] && [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/forwarm"; then ok "(F) ...and answers as --no-cache does"
    else no "(F) --for beside a corrupt MODEL-RICH diverges from --no-cache"; fi
else
    no "(F) no snapshot with a MODEL-RICH section to corrupt in $( basename "$XA" )"
fi
if [ "$lines" -ge 5 ]; then ok "(A)(B)(F) parsed $lines snapshot-stats lines"
else no "(A)(B)(F) parsed $lines snapshot-stats lines — the arms read nothing"; fi

# ── (G) the spliced rich model holds its rows in the order the build makes ──────────────────────────────────────────
# Every answer above maps graph indices through the valueUse flags, so a splice that put the value-use rows anywhere
# else would still answer the same on this corpus; the order itself is the contract (warmsnap_model.h readRich).
# RIPWIRE_SNAP_MODEL_PROBE=1 prints the model's reference rows as one digest: a rich=built run's and a rich=loaded run's
# must be equal, and both must hold value-use rows (else the comparison is vacuous).
XG="$TMP/xg"; mkdir -p "$XG"
probe(){ grep -m1 '^ripwire: model-probe ' "$TMP/e" | sed 's/^ripwire: model-probe //'; }
pb=""; pl=""
for k in 1 2 3; do
    RIPWIRE_SNAP_MODEL_PROBE=1 run "$XG" --for="$FOR"   # status: the stats and probe lines are the verdict
    if has rich=built; then pb="$( probe )"; elif has rich=loaded; then pl="$( probe )"; fi
done
vu="$( printf '%s\n' "$pb" | grep -o 'value_use_rows=[0-9]*' | grep -o '[0-9]*$' )"
if [ -n "$pb" ] && [ -n "$pl" ] && [ "${vu:-0}" -gt 0 ] && [ "$pb" = "$pl" ]; then
    ok "(G) the loaded rich model's reference order is the built one's ($pl)"
else
    no "(G) built rich model [${pb:-none}] vs loaded [${pl:-none}]: missing, vacuous, or the splice reordered the rows"
fi

# ── (E) memory: the shared snapshot costs a lean verb nothing ────────────────────────────────────────────────────────
# The contract is the memory a lean verb OWNS. The snapshot is mapped read-only (os::file_map), and the shared one is longer
# by its MODEL-RICH section, which a lean verb never reads. macOS `peak memory footprint` (phys_footprint) leaves clean
# file-backed pages out, so it is the reading that FAILs. Linux has no peak reading without them: max RSS counts every page
# of the mapping the kernel put in the page table, read or not (fault-around, large folios), and the ratio wanders between
# runs: the gcc Release leg read 1.072x, then 1.056x, with no change to the code a --callers runs (train-072b, 12-09),
# while the heap families a --callers builds (RIPWIRE_STATS `[mem] family`) are the same on both snapshots. There the pair
# is INFO, as warmpeakcheck W/F and largeallocpeakcheck read the footprint only. Proven: a lean run that splices MODEL-RICH
# (ingest.cpp loadWarmModel taking the rich arguments whenever the section is there) FAILs the footprint arm, and only it:
# 15712 KiB against 13296 KiB, 1.18x (macOS, 12-09); the unmutated binary reads 13184 against 13216 KiB.
TIMEV=""
if /usr/bin/time -l true >/dev/null 2>&1; then TIMEV="-l"; elif /usr/bin/time -v true >/dev/null 2>&1; then TIMEV="-v"; fi
peak()   # XDG: the best of three --callers runs, as "FOOTPRINT RSS" in KiB (0: no such reading on this host)
{
    local bf="" br="" i f r
    for i in 1 2 3; do
        ( cd "$W" && env -u TMPDIR XDG_CACHE_HOME="$1" /usr/bin/time "$TIMEV" "$BIN" . --callers="$SYM" >/dev/null 2>"$TMP/t" </dev/null )
        if [ "$TIMEV" = -l ]; then
            f="$( awk '/peak memory footprint/ { print int( $1 / 1024 ) }' "$TMP/t" )"
            r="$( awk '/maximum resident set size/ { print int( $1 / 1024 ) }' "$TMP/t" )"
        else
            f=""; r="$( awk '/Maximum resident set size/ { print $NF }' "$TMP/t" )"
        fi
        [ -n "$f" ] && { [ -z "$bf" ] || [ "$f" -lt "$bf" ]; } && bf="$f"
        [ -n "$r" ] && { [ -z "$br" ] || [ "$r" -lt "$br" ]; } && br="$r"
    done
    echo "${bf:-0} ${br:-0}"
}
if [ -z "$TIMEV" ]; then
    echo "  SKIP  (E) no /usr/bin/time with -l or -v on this host"
else
    XL="$TMP/xl"; mkdir -p "$XL"
    run "$XL" --callers="$SYM"; run "$XL" --callers="$SYM"   # status: a lean-only snapshot (no MODEL-RICH); (E) compares against it
    run "$XB" --for="$FOR"                                   # status: XB's snapshot is whole again after (C)
    read -r fl rl <<<"$( peak "$XL" )"; read -r fs rs <<<"$( peak "$XB" )"
    if [ "$fl" -gt 0 ] && [ "$fs" -gt 0 ]; then
        if [ "$fs" -le $(( fl * 105 / 100 )) ]; then
            ok "(E) --callers peak footprint on the shared snapshot ${fs} KiB <= 1.05 x its lean-only-snapshot peak ${fl} KiB"
        else
            no "(E) --callers peak footprint on the shared snapshot ${fs} KiB against ${fl} KiB on a lean-only one (limit 1.05x)"
        fi
    elif [ "$rl" -gt 0 ] && [ "$rs" -gt 0 ]; then
        echo "  INFO  (E) report-only, no peak-footprint reading here: --callers max RSS on the shared snapshot ${rs} KiB, lean-only ${rl} KiB ($( awk -v a="$rs" -v b="$rl" 'BEGIN { printf "%.3f", a / b }' )x; RSS counts the mapping's clean pages)"
    else
        no "(E) read no peak: footprint ${fs}/${fl} KiB, max RSS ${rs}/${rl} KiB (shared/lean-only)"
    fi
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
