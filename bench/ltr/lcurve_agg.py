# Aggregate lcurve seed files: mean and min..max over seeds of each metric delta vs base, per (model, N).
import json, glob, sys, collections
files = sorted( glob.glob( sys.argv[1] ) )
acc = collections.defaultdict( list )
for f in files:
    d = json.load( open( f ) )
    for r in d["runs"]:
        acc[( r["model"], r["N"] )].append( { k: r["metrics"][k] - d["base"][k] for k in r["metrics"] } | { "ntrain": sum( r["ntrain"] ) / 5 } )
mets = sys.argv[2].split( "," ) if len( sys.argv ) > 2 else [ "file@10", "fn@10", "file@1", "fn@5" ]
models = sorted( { m for m, _ in acc }, key=lambda m: ( m.rstrip( "0123456789" ), m ) )
print( "| model | N train (mean/fold) | seeds | " + " | ".join( f"{m} Δ mean [min, max]" for m in mets ) + " |" )
print( "|---|---|---|" + "---|" * len( mets ) )
for m in models:
    for N in sorted( { n for mm, n in acc if mm == m }, key=lambda n: n or 10**9 ):
        rs = acc[( m, N )]
        cells = [ f"{sum( r[k] for r in rs ) / len( rs ):+.2f} [{min( r[k] for r in rs ):+.2f}, {max( r[k] for r in rs ):+.2f}]" for k in mets ]
        print( f"| {m} | {sum( r['ntrain'] for r in rs ) / len( rs ):.0f} | {len( rs )} | " + " | ".join( cells ) + " |" )
