#!/usr/bin/env bash
# censusfuzzcheck.sh: every call the writer put into a random tree ends in exactly one bucket (#1138; oracle 5 of #149).
#
#   test/censusfuzzcheck.sh                          # uses build/ripwire
#   RIPWIRE_BIN=asan/ripwire test/censusfuzzcheck.sh
#   test/censusfuzzcheck.sh other/ripwire            # any other binary
#
# test/declinecheck.sh arm (F) balances the `# dispositions` line of --pin-census on one fixture, one shape per language.
# This gate balances it on 120 generated trees, in the same 17 languages, against call counts the generator knows: a call
# that never reached the census balances perfectly, so calls= is compared with what was WRITTEN, not only with the buckets.
#
# test/censusfuzz.py writes the trees and holds the oracle; its header says what a tree is. A tree is a pure function of its
# seed, and test/censusfuzz.tsv commits seed, file count, call count and tree hash, so the gate never draws a random seed.
#   (A) the table: every seed still writes the committed tree
#   (B) per tree: calls= is the writer's count, the buckets sum to it, unaccounted=0, no DISCLOSE on stderr, exit 0, and
#       the map header's declined= / external= / unresolved= equal their buckets. On every eighth tree --callers of every
#       name: graph_unresolved= equals the bucket, and the declined_calls= of all names together equal declined=
#   (C) premise: enough trees and calls, every language wrote calls, and every bucket a tree can reach was reached
#   (D) known gaps: calls by name ripwire does not count today, pinned at 0, so closing one asks for a new pin
#   (E) the oracle refuses a lost call, a bucket counted twice, a call in no bucket and a census that is not there
#
# RED, on deliberately broken builds of b073362a7:
#   undefined counted twice                 114 of 120 trees: "seed 0: the buckets sum to 83 of calls=64"
#   declined falls into no bucket           78 of 120 trees: "seed 1: unaccounted=7; map header declined=7, the census has 0"
#   calls at startByte % 97 == 0 dropped    47 of 120 trees: "seed 0: calls=63, the writer wrote 64"
#     before the census sees them           (its buckets still sum to calls=, so declinecheck's balance alone stays green)
#
# After a change to the generator:  python3 -I test/censusfuzz.py table > test/censusfuzz.tsv
# To try seeds the table does not hold (a failing tree stays in DIR):
#   python3 -I test/censusfuzz.py sweep build/ripwire 1000 500 --keep DIR
set -uo pipefail

ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN: build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" censusfuzzcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }

python3 -I "$ROOT/test/censusfuzz.py" check "$BIN" "$ROOT/test/censusfuzz.tsv"
rc=$?   # 0: every arm passed, 1: an arm failed, anything else: the harness crashed
fail=0
if [ "$rc" -ne 0 ]; then
    printf '  FAIL  the oracle exited %s (an arm failed above, or it crashed)\n' "$rc"
    fail=1
fi
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
