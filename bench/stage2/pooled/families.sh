#!/usr/bin/env bash
# families.sh OUTDIR — variant (c), one table per language family (each fit and selected on its own languages' tune / dev-A), two at a time.
set -u
OUT="$1"; HERE="$( cd "$( dirname "$0" )" && pwd )"; mkdir -p "$OUT"
# Exits nonzero if any fit failed (each worker keeps going, then reports its own failures).
fit() { rc=0; for f in "$@"; do n=$( echo $f | tr , _ ); python3 "$HERE/train_pool.py" "$OUT/fam_$n.txt" --trees=300 --extra=nest,twin --family=$f > "$OUT/fam_$n.log" 2>&1 || { echo "fam_$n failed (see $OUT/fam_$n.log)" >&2; rc=1; }; done; return $rc; }
fit python c,cpp java,csharp & p1=$!
fit go,rust js,ts ruby & p2=$!
rc=0; wait $p1 || rc=1; wait $p2 || rc=1
exit $rc
