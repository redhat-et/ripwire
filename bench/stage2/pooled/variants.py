#!/usr/bin/env python3
# variants.py MODELDIR — every train_pool.py fit in MODELDIR as a markdown row: the command that reproduces it (from the opts its OUT.json
# recorded), the chosen tree count, the dev-A objective (mean over languages of (fn@5 + fn@10) / 2, gain over stage 2 off) and the
# dev-A macro fn@1 / fn@10. Fits written before --frac/--ff (or --patience/--every/--q/--redump) were recorded ran with the defaults; a
# --redump fit records its OUT directory's name only: give its full path when replaying.
import sys, os, glob, json, statistics as st

D = sys.argv[1]
print( "| fit | command (after `train_pool.py OUT.txt`) | trees | dev-A objective | macro fn@1 | macro fn@10 |" )
print( "|---|---|---|---|---|---|" )
for p in sorted( glob.glob( os.path.join( D, "*.json" ) ) ):
    j = json.load( open( p ) )
    if "opts" not in j or "best" not in j: continue
    o = j["opts"]
    cmd = f"--trees={o['trees']} --depth={o['depth']} --minleaf={o['minleaf']} --lr={o['lr']}"
    if o.get( "pyw", 1.0 ) != 1.0: cmd += f" --pyw={o['pyw']}"
    if o.get( "langw", "equal" ) != "equal": cmd += f" --langw={o['langw']}"
    if o.get( "extra" ): cmd += " --extra=" + ",".join( o["extra"] )
    if len( o.get( "langs", [] ) ) < 10: cmd += " --family=" + ",".join( o["langs"] )
    if o.get( "frac", 1.0 ) != 1.0: cmd += f" --frac={o['frac']} --seed={o['seed']}"
    if o.get( "ff", 1.0 ) != 1.0: cmd += f" --ff={o['ff']}"
    if o.get( "patience", 0 ): cmd += f" --patience={o['patience']}"
    if o.get( "every", 25 ) != 25: cmd += f" --every={o['every']}"
    if o.get( "q", "qfull" ) != "qfull": cmd += f" --q={o['q']}"
    if o.get( "redump" ): cmd += f" --redump={o['redump']}"
    per = j["best"]["per"]
    print( f"| {os.path.basename( p )[:-5]} | `{cmd}` | {j['chosen']} | {j['best']['obj']:+.2f} | {st.mean( v['fn@1'] for v in per.values() ):+.2f} | "
           f"{st.mean( v['fn@10'] for v in per.values() ):+.2f} |" )
