#!/usr/bin/env bash
# families.sh OUTDIR — variant (c), one table per language family (each fit and selected on its own languages' tune / dev-A), two at a time.
set -u
OUT="$1"; HERE="$( cd "$( dirname "$0" )" && pwd )"; mkdir -p "$OUT"
for f in python c,cpp java,csharp; do n=$( echo $f | tr , _ ); python3 "$HERE/train_pool.py" "$OUT/fam_$n.txt" --trees=300 --extra=nest,twin --family=$f > "$OUT/fam_$n.log" 2>&1; done &
for f in go,rust js,ts ruby; do n=$( echo $f | tr , _ ); python3 "$HERE/train_pool.py" "$OUT/fam_$n.txt" --trees=300 --extra=nest,twin --family=$f > "$OUT/fam_$n.log" 2>&1; done &
wait
