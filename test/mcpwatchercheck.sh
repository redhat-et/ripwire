#!/usr/bin/env bash
# mcpwatchercheck.sh — gate for A3-F4: FsWatcher's `healthy` flag must honor its own contract
# ("true only when kq is open AND every dir fd registered cleanly"). Pre-fix, arm() set healthy=true
# even when a per-dir ::open failed, so the dir-mtime sweep — the ONLY detector of file ADDITIONS —
# was skipped for exactly the dirs the watcher could not see: a permanent new-file blind spot. With
# one fd per dir and no cap, fd exhaustion past RLIMIT_NOFILE makes this the COMMON case past a few
# hundred dirs.
#
# Four scenarios (A, B, C, D below), all on a long-lived --mcp server over a FIFO (mcpstalecheck/mcpreloadcheck pattern):
#
#   A (deterministic pre-fix reproducer) — one UNOPENABLE dir (mode 0333: no read → ::open fails, but
#     w+x → files can still be created inside). Pre-fix: healthy stayed true, the unregistered dir
#     produced no kqueue event, the sweep was skipped, and a file added there was NEVER detected.
#     Post-fix: any registration failure ⇒ unhealthy ⇒ the FULL dir sweep runs on every verb ⇒ the
#     add is detected (the exact pre-Feature-1 degrade path).
#
#   B (fd-pressure regression guard) — MORE dirs than the fd soft limit (ulimit -n), the audited
#     common case. At least one dir registration MUST fail, so post-fix the watcher must degrade to
#     the always-sweep path and a new file in an existing dir must be detected. (Which specific dirs
#     lose their fds is iteration-order-dependent, so only Scenario A is a deterministic PRE-fix
#     reproducer; this scenario pins the POST-fix behavior against regressions.)
#
#   C (watch-list == crawl list) — a write into captures/, which the crawl prunes, must not rebuild the index. The
#     watcher's directory walk uses ingest.h isSkippedCrawlDir; its private copy of that table once omitted "captures",
#     so it watched a dir the crawl never indexes (a needless rebuild, never a wrong answer). Observed through the
#     RIPWIRE_MCP_TIMINGS rebuilt= line; the control is a write into src/ on the same server, which must rebuild.
#
#   D (dir cap) — 33,000 dirs under a raised fd limit: past mcpindex.h kMaxWatchedDirs the watcher is not armed, so no
#     descriptor lands past macOS fopen()'s 32767 ceiling and fetch_body / grep still read the source file.
#
# Usage:
#   test/mcpwatchercheck.sh
#   RIPWIRE_BIN=asan/ripwire test/mcpwatchercheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.
# Does NOT edit regression.sh or golden.xml.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" mcpwatchercheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required for JSON assertions"; exit 2; }

echo "mcpwatchercheck: BIN=$BIN"

# ─── helpers (mcpreloadcheck pattern) ─────────────────────────────────────────────────────────────
inner_for_id() {
    grep -E "\"id\":$2[,}]" "$1" | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin)
if "error" in r: print("__ERROR__:" + r["error"].get("message",""))
else:            print(r["result"]["content"][0]["text"])
'
}
stamp_for_id() {
    grep -E "\"id\":$2[,}]" "$1" | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin); print(r.get("result",{}).get("_index",""))
'
}
wait_for_id() {
    local i
    for i in $( seq 1 200 ); do
        grep -Eq "\"id\":$2[,}]" "$1" 2>/dev/null && return 0
        sleep 0.05
    done
    return 1
}

# ═══════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== Scenario A: one unopenable dir (mode 0333) — new file there MUST still be detected ==="
# ═══════════════════════════════════════════════════════════════════════════════════════════════
if [ "$( id -u )" = "0" ]; then
    echo "  (running as root — mode 0333 does not block open(); skipping scenario A)"
else
    WORK="$TMP/worka"
    mkdir -p "$WORK/alpha" "$WORK/blind"
    printf 'def alpha_probe():\n    return 1\n' >"$WORK/alpha/a.py"
    chmod 0333 "$WORK/blind"          # no read → watcher ::open fails; w+x → creating files inside still works

    FIFO="$WORK/in.fifo"; mkfifo "$FIFO"
    "$BIN" --mcp <"$FIFO" >"$WORK/out.txt" 2>/dev/null &
    SRV=$!
    exec 9>"$FIFO"

    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' >&9
    # warm the index (arms the watcher; blind/ fails to register) and probe the not-yet-existing symbol.
    printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$WORK\",\"symbol\":\"zzz_watcher_probe\"}}}" >&9
    wait_for_id "$WORK/out.txt" 2 || no "scenario A: server never answered the warm-up probe (id=2)"
    case "$( inner_for_id "$WORK/out.txt" 2 )" in
        __ERROR__*) ok "scenario A warm-up: 'zzz_watcher_probe' correctly absent before the add";;
        *)          no "scenario A warm-up: probe unexpectedly found before the add";;
    esac
    STAMP_BEFORE="$( stamp_for_id "$WORK/out.txt" 2 )"

    # the ADD the pre-fix server permanently missed: restore perms, create a new file in the blind dir.
    chmod 0755 "$WORK/blind"
    printf 'def zzz_watcher_probe():\n    return 42\n' >"$WORK/blind/new.py"

    printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$WORK\",\"symbol\":\"zzz_watcher_probe\"}}}" >&9
    wait_for_id "$WORK/out.txt" 3 || no "scenario A: server never answered the post-add probe (id=3)"
    case "$( inner_for_id "$WORK/out.txt" 3 )" in
        __ERROR__*) no "scenario A: new file in the unwatchable dir NOT detected (the A3-F4 blind spot)";;
        "")         no "scenario A: post-add probe returned empty text";;
        *)          ok "scenario A: new file in the unwatchable dir detected — degraded watcher fell back to the full sweep";;
    esac
    STAMP_AFTER="$( stamp_for_id "$WORK/out.txt" 3 )"
    [ -n "$STAMP_AFTER" ] && [ "$STAMP_BEFORE" != "$STAMP_AFTER" ] \
        && ok "scenario A: _index stamp moved (a real rebuild happened)" \
        || no "scenario A: _index stamp did not move (no rebuild — answered from the stale warm index)"

    exec 9>&-
    kill "$SRV" 2>/dev/null; wait "$SRV" 2>/dev/null
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== Scenario B: more dirs than the fd limit — degrade to always-sweep, adds still detected ==="
# ═══════════════════════════════════════════════════════════════════════════════════════════════
WORKB="$TMP/workb"
mkdir -p "$WORKB"
# 400 dirs (+ root = 401 watch candidates) against a 128-fd soft limit: at least one dir registration
# MUST fail, whatever the iteration order — post-fix the watcher must therefore report unhealthy and
# every verb must run the full dir sweep.
for i in $( seq -w 0 399 ); do
    mkdir "$WORKB/d$i"
    printf 'def fn_%s():\n    return %s\n' "$i" "$i" >"$WORKB/d$i/f.py"
done

FIFOB="$WORKB/in.fifo"; mkfifo "$FIFOB"
( ulimit -n 128; exec "$BIN" --mcp ) <"$FIFOB" >"$WORKB/out.txt" 2>/dev/null &
SRVB=$!
exec 8>"$FIFOB"

printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' >&8
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$WORKB\",\"symbol\":\"zzz_pressure_probe\"}}}" >&8
wait_for_id "$WORKB/out.txt" 2 || no "scenario B: server never answered the warm-up probe (id=2) — fd limit too tight for normal operation?"
case "$( inner_for_id "$WORKB/out.txt" 2 )" in
    __ERROR__*) ok "scenario B warm-up: 'zzz_pressure_probe' correctly absent before the add";;
    *)          no "scenario B warm-up: probe unexpectedly found before the add";;
esac

# add a NEW file to an EXISTING dir (an add in a fresh dir would bump the always-watched root and be
# caught even by a broken watcher — the blind spot is precisely adds inside existing, unwatched dirs).
printf 'def zzz_pressure_probe():\n    return 7\n' >"$WORKB/d377/new.py"

printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$WORKB\",\"symbol\":\"zzz_pressure_probe\"}}}" >&8
wait_for_id "$WORKB/out.txt" 3 || no "scenario B: server never answered the post-add probe (id=3)"
case "$( inner_for_id "$WORKB/out.txt" 3 )" in
    __ERROR__*) no "scenario B: new file NOT detected under fd pressure (watcher claimed health it does not have)";;
    "")         no "scenario B: post-add probe returned empty text";;
    *)          ok "scenario B: new file detected under fd pressure (degraded watcher → full sweep)";;
esac

exec 8>&-
kill "$SRVB" 2>/dev/null; wait "$SRVB" 2>/dev/null

# ═══════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== Scenario C: a crawl-pruned dir (captures/) is NOT on the watch-list — a file added there rebuilds nothing ==="
# ═══════════════════════════════════════════════════════════════════════════════════════════════
# The watcher's directory walk (mcpindex.h collectDirMtimes) prunes with the crawl's own table (ingest.h
# isSkippedCrawlDir, "one table, both walkers"). It once kept a private copy of that table that lacked "captures", so it
# watched a directory the crawl never indexes: any write there moved a watched dir mtime and cost a needless rebuild.
# That cannot make an answer wrong (the index is the same), so the observable is the server's own timing line
# (RIPWIRE_MCP_TIMINGS, stderr): rebuilt=0 for the request after a captures/ write; RED on the pre-change binary (rebuilt=1).
# The control is a write into src/ on the same server: it MUST rebuild and be found, or an unmoved rebuilt= proves nothing.
WORKC="$TMP/workc"
mkdir -p "$WORKC/src" "$WORKC/captures"
printf 'def live_probe():\n    return 1\n'               >"$WORKC/src/live.py"
printf 'def zzz_captured_before():\n    return 2\n'       >"$WORKC/captures/old.py"      # present at warm-up, never indexed

FIFOC="$WORKC/in.fifo"; mkfifo "$FIFOC"
RIPWIRE_MCP_TIMINGS=1 "$BIN" --mcp <"$FIFOC" >"$WORKC/out.txt" 2>"$WORKC/err.txt" &
SRVC=$!
exec 7>"$FIFOC"
# the Nth `ripwire-timing` line is printed after request N's response, so wait for it to read THAT request's rebuilt=
timing_rebuilt() {   # $1 = the 1-based find_symbol request ordinal
    local i v
    for i in $( seq 1 200 ); do
        v="$( grep '^ripwire-timing verb=find_symbol ' "$WORKC/err.txt" 2>/dev/null | sed -n "${1}p" | sed -n 's/.* rebuilt=\([01]\) .*/\1/p' )"
        [ -n "$v" ] && { printf '%s' "$v"; return 0; }
        sleep 0.05
    done
    printf 'none'
}
reqc() { printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":$1,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$WORKC\",\"symbol\":\"$2\"}}}" >&7; }

printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' >&7
reqc 2 live_probe
wait_for_id "$WORKC/out.txt" 2 || no "scenario C: server never answered the warm-up (id=2)"
[ "$( timing_rebuilt 1 )" = "1" ] && ok "scenario C warm-up: the first request built the index (rebuilt=1)" \
    || no "scenario C warm-up: no rebuilt=1 timing line — the instrument is blind (RIPWIRE_MCP_TIMINGS line missing?)"
reqc 3 live_probe        # a settled second request: the baseline — a warm reuse, rebuilt=0
wait_for_id "$WORKC/out.txt" 3 || no "scenario C: server never answered the settled request (id=3)"
[ "$( timing_rebuilt 2 )" = "0" ] && ok "scenario C baseline: an untouched tree is a warm reuse (rebuilt=0)" \
    || no "scenario C baseline: an untouched tree rebuilt (rebuilt=$( timing_rebuilt 2 )) — the arm below cannot discriminate"

printf 'def zzz_captured_after():\n    return 3\n' >"$WORKC/captures/new.py"      # a write into the crawl-pruned dir
reqc 4 zzz_captured_after
wait_for_id "$WORKC/out.txt" 4 || no "scenario C: server never answered the post-captures-write request (id=4)"
case "$( inner_for_id "$WORKC/out.txt" 4 )" in
    __ERROR__*) ok "scenario C: a symbol under captures/ is not indexed (the crawl prunes it)";;
    *)          no "scenario C: a captures/ symbol was found — the crawl no longer prunes captures/, the premise of this arm is gone";;
esac
[ "$( timing_rebuilt 3 )" = "0" ] && ok "scenario C: a write into captures/ cost no rebuild (rebuilt=0) — the watch-list omits what the crawl omits" \
    || no "scenario C: a write into captures/ rebuilt the index (rebuilt=$( timing_rebuilt 3 )) — the watcher watches a dir the crawl never indexes"

printf 'def zzz_src_after():\n    return 4\n' >"$WORKC/src/more.py"             # CONTROL: a write into a crawled dir
reqc 5 zzz_src_after
wait_for_id "$WORKC/out.txt" 5 || no "scenario C: server never answered the control request (id=5)"
case "$( inner_for_id "$WORKC/out.txt" 5 )" in
    __ERROR__*|"") no "scenario C control: a new file under src/ was NOT detected";;
    *)             ok "scenario C control: a new file under src/ is detected";;
esac
[ "$( timing_rebuilt 4 )" = "1" ] && ok "scenario C control: that write rebuilt the index (rebuilt=1) — the rebuilt= reading above is live" \
    || no "scenario C control: a src/ write did not rebuild (rebuilt=$( timing_rebuilt 4 ))"

exec 7>&-
kill "$SRVC" 2>/dev/null; wait "$SRVC" 2>/dev/null

# ═══════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "=== Scenario D: more dirs than fopen() can live with — the server must still READ its files ==="
# ═══════════════════════════════════════════════════════════════════════════════════════════════
# 33,000 empty dirs under a high fd soft limit: every dir registers, so a watcher with no dir cap arms
# cleanly and pushes every later descriptor past 32767 — where macOS fopen() refuses it (FILE keeps the
# fd in a short). Pre-fix that server could not read one source file: fetch_body "cannot read file",
# grep total=0 (the r1204 report on the primary checkout's 45K-dir untracked bench/). Post-fix the watcher
# is not armed past kMaxWatchedDirs and every read works. Arms only where a kqueue watcher exists
# (macOS/BSD); elsewhere no watcher fd is opened and the scenario passes without exercising the cap.
WORKD="$TMP/workc"
mkdir -p "$WORKD/src" "$WORKD/many"
printf 'int watch_cap_probe( int x )\n{\n    return x + 1; // watch-cap-literal\n}\n' >"$WORKD/src/probe.c"
python3 -c 'import os,sys
for i in range( 33000 ): os.mkdir( os.path.join( sys.argv[1], "d%05d" % i ) )' "$WORKD/many"
if ( ulimit -n 200000 ) 2>/dev/null; then
    REQD="$( printf '%s\n%s\n%s\n' \
        '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"fetch_body\",\"arguments\":{\"path\":\"$WORKD\",\"handle\":\"watch_cap_probe\"}}}" \
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$WORKD\",\"pattern\":\"watch-cap-literal\"}}}" )"
    printf '%s\n' "$REQD" | ( ulimit -n 200000; exec "$BIN" "$WORKD" --mcp ) >"$WORKD/out.txt" 2>/dev/null
    case "$( inner_for_id "$WORKD/out.txt" 2 )" in
        *watch-cap-literal*) ok "scenario D: fetch_body read the source file past 33,000 watched-dir candidates";;
        *)                   no "scenario D: fetch_body could not read the source file (watcher fds past the fopen ceiling?): $( inner_for_id "$WORKD/out.txt" 2 | head -c 200 )";;
    esac
    case "$( inner_for_id "$WORKD/out.txt" 3 )" in
        *'"total":0,'*|"")  no "scenario D: grep found nothing — the server could not read the file it indexed";;
        *'"total":'*)       ok "scenario D: grep read the file and found the literal";;
        *)                  no "scenario D: grep answered something unexpected: $( inner_for_id "$WORKD/out.txt" 3 | head -c 200 )";;
    esac
else
    echo "  (cannot raise ulimit -n to 200000 here — scenario D not exercised)"
fi

# ─── Summary ──────────────────────────────────────────────────────────────────────────────────────
echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
