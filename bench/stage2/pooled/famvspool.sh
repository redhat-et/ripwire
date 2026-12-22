#!/usr/bin/env bash
# famvspool.sh MODELS OUTDIR — per language on dev-A: its family table (fam_*.txt, families.sh) against the pooled nt table
# (nt_d3.txt = model_pooled.txt), both against stage 2 off; one screen.py run per family, serial (one worker).
set -u
M="$1"; O="$2"; HERE="$( cd "$( dirname "$0" )" && pwd )"; mkdir -p "$O"
EX=nested,n_inner,twin_files,twin_otherdir,twin_bigger,decl_def_elsewhere,file_twin_share,file_twin_files
rc=0
for f in python c,cpp java,csharp go,rust js,ts ruby; do
    n=$( echo $f | tr , _ )
    python3 "$HERE/screen.py" devA "$M/nt_d3.txt:$EX" "$M/fam_$n.txt:$EX" --langs=$f --refoff=1 --json="$O/famvspool_$n.json" > "$O/famvspool_$n.md" \
        || { echo "famvspool_$n failed" >&2; rc=1; }
done
exit $rc
