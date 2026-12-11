#!/usr/bin/env bash
# ci-xplat-outputs.sh — the fixed verb set whose output must be the SAME BYTES on Windows and on Linux.
#
# The strongest check a project with no Windows machine has on its Windows binary: run one fixed set of verbs over one
# fixed, committed fixture on both platforms, and diff the bytes (scripts/ci-xplat-diff.sh, in ci.yml's xplat-diff
# job). The map, the ranker, the resolver, the git miner and the MCP server are all platform-neutral code; a Windows
# difference in any of them — a path spelled with '\', a CRLF read as content, a sort keyed on a native path, a
# child process that did not run — shows up here as a byte diff, not as a count that happens to clear a floor.
#
# Three copies of the same fixture, each run through the same five verbs (map, --for, --callers, --impact, --expand):
#   repo-*   test/fixture inside the checkout: git present, so --for's churn=/amp= and at= come from real history
#            (both CI checkouts are full-history, fetch-depth 0, of the same commit; the churn window is anchored to
#            HEAD's commit date, not the wall clock). The window being anchored is NOT on its own enough for two runs
#            to agree — see the RIPWIRE_GIT_WALK_COMMITS note below, which is the bound that actually makes them.
#   tree-*   an LF copy outside any git work tree: the same answers with no git at all.
#   crlf-*   a CRLF copy of tree/ (every "\n" rewritten "\r\n"), made the same way on both platforms. It is how a
#            Windows clone with core.autocrlf=true (the Git for Windows default) reads the fixture.
# plus repo-mcp-* (one MCP stdio session: initialize, tools/list, tools/call impact) and, with --windows, bslash-map
# (the in-repo map with the root spelled test\fixture, the way cmd and PowerShell users type it).
# Every verb gets <name>.xml (stdout) and <name>.rc; stderr goes to <name>.err and is NOT compared (it carries
# platform-specific notes by design). --no-cache everywhere: the cache is (g)'s subject, not this one's.
#
# Usage (from the repo root, under bash — Git Bash on Windows):
#   bash scripts/ci-xplat-outputs.sh <ripwire binary> <out dir> [--windows]
# Exits non-zero when a verb could not run at all or the MCP handshake is malformed; a verb's own non-zero rc is
# recorded, not fatal, so the diff job sees it on both sides.
set -euo pipefail

BIN="${1:?usage: ci-xplat-outputs.sh <ripwire binary> <out dir> [--windows]}"
OUT="${2:?usage: ci-xplat-outputs.sh <ripwire binary> <out dir> [--windows]}"
MODE="${3:-}"
[ -f test/fixture/geometry.cpp ] || { echo "ci-xplat-outputs: run from the repo root (no test/fixture/geometry.cpp here)" >&2; exit 2; }
case "$BIN" in /*|[A-Za-z]:*) ;; *) BIN="$PWD/$BIN" ;; esac
[ -f "$BIN" ] || { echo "ci-xplat-outputs: no binary at $BIN" >&2; exit 2; }
mkdir -p "$OUT"
OUT="$( cd "$OUT" && pwd )"

# `python` first: it is what the Windows image puts on PATH (ci.yml's windows job already relies on it), and a bare
# `python3` there can be the Microsoft Store stub. Ubuntu has only python3.
PY=""
for c in python python3; do
    if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)' 2>/dev/null; then
        PY="$c"; break
    fi
done
[ -n "$PY" ] || { echo "ci-xplat-outputs: no python 3 on PATH" >&2; exit 2; }
# Python on Windows is a native program: hand it Windows spellings (C:/...) rather than rely on Git Bash's argument
# conversion. cygpath exists only under Git Bash/MSYS; elsewhere a path is already the native spelling.
native() { if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }

TASK="compute the perimeter of a polygon"

# THE GIT WALK IS BOUNDED BY A COMMIT COUNT HERE, NOT BY ITS CLOCK (2026-11-30). The header above was right that the
# churn WINDOW is anchored to HEAD's commit date, and wrong that this alone makes two runs agree: the window decides
# which commits COUNT, while a separate wall-clock budget decides how far the walk GETS. Measured on a loaded runner,
# the walk reached 9,927 commits in one run and 9,941 in the other — out of 9,942, i.e. cut just short both times, at
# DIFFERENT points. So `churn=`/`amp=` differed and one side carried the `history_unread=1` clause the other did not:
# a byte diff in a check whose whole job is byte identity, with no platform difference behind it. It reddened
# `windows-package` and `xplat-diff` on an unrelated train PR, where it reads as that PR's fault.
#
# RIPWIRE_GIT_WALK_COMMITS is the tool's own answer, in the words of the legend that discloses it: it "bounds the walk
# by a commit count instead, which cuts at the same commit on every machine and is served as a floor".
#
# THE VALUE MUST EXCEED THE REPOSITORY'S COMMIT COUNT, and that is the whole subtlety. A bound BELOW it is perfectly
# deterministic and useless here: measured at 5,000 on this 9,942-commit repo, the answer carries `history_unread=1`
# and NO `churn=` at all, so the diff would pass while comparing nothing about the git miner — one of the five
# subsystems this script exists to compare. A bound ABOVE it cuts at "every commit" on both platforms: measured at
# 20,000 and at 100,000, `churn=` is present and byte-identical to the unbounded run. So this is a STRENGTHENING,
# not a relaxation: it replaces a cut that moves with load by one that cannot move, and keeps the data.
# The assertion below is what stops it degrading silently when this repository outgrows the number.
export RIPWIRE_GIT_WALK_COMMITS="${RIPWIRE_GIT_WALK_COMMITS:-200000}"

# AND THE CLOCK, WHICH IS THE ONE THAT WAS ACTUALLY CUTTING (2026-11-30, correcting the commit above). The two budgets in
# src/gitmine.h are INDEPENDENT -- GitWalkCut::Commits and GitWalkCut::Time -- and the commit cap above is set to
# kGitWalkMaxCommits's own value, 200'000, so on a ~10,000-commit repository it never binds and exporting it changed
# nothing. The binding budget is kGitWalkMaxSeconds = 20, and nothing in scripts/ or .github/ set it. Measured on the same
# job before and after the cap was exported: `after the newest 9963 commits` vs `9904`, then `9996` vs `9981` -- still cut,
# still at different points, with the cap in force.
#
# 0 is "no limit" in gitBudgetValue's own validation message. Removing the clock makes the walk COMPLETE rather than be
# disclosed as a floor, so no output carries history_unread at all and the two runs have nothing to differ about. It costs
# about a second here: gitmine.h's own rate table has kubernetes walking 142,000 commits in 9.8 s.
#
# It unbounds the WALK and nothing else. The `git diff` reads in src/prcontext.h used to share this clock, so this export
# left them with no deadline either (CodeRabbit on #907); they keep their own RIPWIRE_GIT_READ_SECONDS now, finite by
# default, and this script deliberately does not touch it -- a git that hangs in a diff read should still be cut.
#
# Why the cap line above stays: a cap BELOW the history silently empties `churn=`, measured at 5,000 on this repo, and the
# guard below is what stops that going unnoticed. It guards a hazard; it never fixed the flake.
#
# AND THE CLOCK CUT CANNOT BE REPRODUCED LOCALLY, SO NO LOCAL CHECK CAN CONFIRM THIS CHANGE. The seconds budget is an
# integer and 0 already means no limit, so the smallest value that could cut, 1, does not -- and this repository's ~10 K
# commits walk in under a second on a dev machine anyway, so no local run ever discloses the cut. Two byte-identical
# local runs are therefore CONSISTENT WITH this fix and equally consistent with its absence; they are not evidence
# either way. The evidence is a CI pair disclosing `history_unread=1 ... after the newest N commits` at DIFFERING N,
# with the commit cap already in force. (The env plumbing alone IS checkable locally: RIPWIRE_GIT_WALK_COMMITS=100 does
# disclose a cut, and both budgets are read by the same gitWalkBudgetValue.) Two sessions in a row drew the wrong
# conclusion from a passing local or single-run check here; the defect only exists under load.
export RIPWIRE_GIT_WALK_SECONDS="${RIPWIRE_GIT_WALK_SECONDS:-0}"
if _xplat_commits="$( git rev-list --count HEAD 2>/dev/null )" && [ -n "$_xplat_commits" ]; then
    if [ "$RIPWIRE_GIT_WALK_COMMITS" -le "$_xplat_commits" ]; then
        echo "ci-xplat-outputs: RIPWIRE_GIT_WALK_COMMITS=$RIPWIRE_GIT_WALK_COMMITS does not exceed this repository's" \
             "$_xplat_commits commits, so the walk would be cut and churn=/amp= would drop out of every answer — the" \
             "diff would then compare nothing about the git miner. Raise it above the commit count." >&2
        exit 2
    fi
fi

# run NAME ROOT [ARGS...] — cwd is the caller's.
run()
{
    local name="$1" root="$2"; shift 2
    local rc=0
    "$BIN" "$root" --no-cache "$@" >"$OUT/$name.xml" 2>"$OUT/$name.err" || rc=$?
    printf '%s\n' "$rc" >"$OUT/$name.rc"
    [ -s "$OUT/$name.xml" ] || { echo "ci-xplat-outputs: $name printed nothing (rc=$rc); stderr:" >&2; cat "$OUT/$name.err" >&2; exit 1; }
}
verbs()   # PREFIX ROOT
{
    run "$1-map"     "$2"
    run "$1-for"     "$2" --for="$TASK"
    run "$1-callers" "$2" --callers=distance
    run "$1-impact"  "$2" --impact=distance
    run "$1-expand"  "$2" --expand=geometry.cpp:perimeter
}

verbs repo test/fixture
if [ "$MODE" = --windows ]; then
    run bslash-map 'test\fixture'
fi

WORK="$( mktemp -d )"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/lf" "$WORK/crlf"
cp -R test/fixture "$WORK/lf/fx"
cp -R test/fixture "$WORK/crlf/fx"
"$PY" - "$( native "$WORK/crlf/fx" )" <<'PY'
import os, sys
for d, _, files in os.walk(sys.argv[1]):
    for f in files:
        p = os.path.join(d, f)
        b = open(p, "rb").read()
        if b"\r" in b:
            sys.exit("ci-xplat-outputs: %s already has CR bytes; the fixture is expected to be LF" % p)
        open(p, "wb").write(b.replace(b"\n", b"\r\n"))
PY
( cd "$WORK/lf"   && verbs tree fx )
( cd "$WORK/crlf" && verbs crlf fx )

# One MCP stdio session against the same binary: the handshake an agent host performs, then one real tool call.
"$PY" - "$( native "$BIN" )" "$( native "$OUT" )" <<'PY'
import json, subprocess, sys
bin_, out = sys.argv[1], sys.argv[2]
msgs = [
    {"jsonrpc": "2.0", "id": 1, "method": "initialize",
     "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "ci-xplat", "version": "1"}}},
    {"jsonrpc": "2.0", "method": "notifications/initialized"},
    {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
    {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "impact", "arguments": {"path": "test/fixture", "symbol": "distance"}}},
]
stdin = "".join(json.dumps(m) + "\n" for m in msgs).encode()
p = subprocess.run([bin_, "--mcp"], input=stdin, capture_output=True, timeout=120)
lines = [l for l in p.stdout.decode("utf-8").splitlines() if l.strip()]
byid = {}
for l in lines:
    r = json.loads(l)
    if "id" in r:
        byid[r["id"]] = r
def need(cond, why):
    if not cond:
        sys.stderr.write("ci-xplat-outputs: MCP handshake: %s\nrc=%d stdout=%r\nstderr=%r\n" % (why, p.returncode, lines[:4], p.stderr[-800:]))
        sys.exit(1)
need(set(byid) == {1, 2, 3}, "expected responses to ids 1, 2, 3, got %s" % sorted(byid))
need(byid[1].get("result", {}).get("serverInfo", {}).get("name") == "ripwire", "initialize did not answer serverInfo.name=ripwire")
tools = [t["name"] for t in byid[2].get("result", {}).get("tools", [])]
need("impact" in tools, "tools/list does not offer impact: %s" % tools)
text = byid[3].get("result", {}).get("content", [{}])[0].get("text", "")
need("<impact" in text and 'n="perimeter"' in text, "tools/call impact did not return the impact of distance (perimeter missing)")
open(out + "/repo-mcp-init.json", "w", encoding="utf-8", newline="\n").write(json.dumps(byid[1]["result"], sort_keys=True) + "\n")
open(out + "/repo-mcp-tools.txt", "w", encoding="utf-8", newline="\n").write("\n".join(tools) + "\n")
open(out + "/repo-mcp-impact.xml", "w", encoding="utf-8", newline="\n").write(text)
print("MCP handshake ok: serverInfo.name=ripwire, %d tools, impact(distance) %d bytes" % (len(tools), len(text)))
PY

n="$( find "$OUT" -name '*.xml' | wc -l | tr -d ' ' )"
echo "ci-xplat-outputs: $n outputs in $OUT ($( "$BIN" --version | head -1 ))"
