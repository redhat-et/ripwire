#!/usr/bin/env bash
# scaling.sh OUTDIR [EXTRA] — how far the pooled stage-2 recipe can go, offline, tune -> dev-A only (dev-B and held-out sets never read):
#   data curve      the chosen recipe (EXTRA columns, depth 3, 350 trees, early-stopped on dev-A) on 12.5 / 25 / 50 % of each language's tune
#                   repositories, three repo draws each (--seed 1..3), and 100 % once (deterministic)
#   capacity sweep  100 % of tune, depth 3 / 4 / 6 up to 3,000 trees, dev-A read every 50 trees, stopped once dev-A has not improved for
#                   300 trees (prefix tables written at 100, 300, 1000, 3000 when reached), and depth 4 with each tree on a seeded half of the
#                   features (--ff=0.5), same rule
# SCALING_JOBS fits at a time (default 2, the sprint's worker cap). Each fit is claimed with mkdir OUTDIR/<name>.claim before it starts, so a
# second instance started later (SCALING_JOBS=1 next to another job) takes only fits nobody has claimed; a failed fit drops its .claim so a
# later run retries it, and the script exits nonzero. Every fit writes OUTDIR/<name>.txt/.json/.log; scaling_report.py reads them. The longest fits are listed first.
set -u
OUT="$1"; EXTRA="${2:-nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files}"
HERE="$( cd "$( dirname "$0" )" && pwd )"
mkdir -p "$OUT"
{
    echo "cap_d6 --trees=3000 --depth=6 --every=50 --patience=300 --dump-at=100,300,1000,3000"
    echo "cap_d4 --trees=3000 --depth=4 --every=50 --patience=300 --dump-at=100,300,1000,3000"
    echo "cap_d3 --trees=3000 --depth=3 --every=50 --patience=300 --dump-at=100,300,1000,3000"
    echo "cap_d4_ff05 --trees=3000 --depth=4 --every=50 --patience=300 --ff=0.5 --dump-at=100,300,1000,3000"
    echo "data_f1 --trees=350 --depth=3"
    for f in 0.5 0.25 0.125; do
        for s in 1 2 3; do
            echo "data_f${f}_s${s} --trees=350 --depth=3 --frac=$f --seed=$s"
        done
    done
} | xargs -P "${SCALING_JOBS:-2}" -L 1 sh -c 'name="$0"; mkdir "'"$OUT"'/$name.claim" 2>/dev/null || exit 0; python3 "'"$HERE"'/train_pool.py" "'"$OUT"'/$name.txt" --minleaf=50 --lr=0.1 --extra="'"$EXTRA"'" "$@" > "'"$OUT"'/$name.log" 2>&1; rc=$?; echo "$name exit=$rc"; [ "$rc" -eq 0 ] || rmdir "'"$OUT"'/$name.claim"; exit $rc'
