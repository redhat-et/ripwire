#!/usr/bin/env python3
# report.py — score several runs on one row set with compare.py's OWN metric functions (qual, la_hit, score — pulled
# out of compare.py's source by ast and exec'd unchanged), then:
#   * per tool: rate + 95% repository-clustered percentile bootstrap CI (B=2000, seed 20261210, analyze.py's scheme)
#   * per pair (candidate vs baseline): paired delta + 95% paired repo-clustered bootstrap CI + flips, over the
#     instances BOTH runs scored (the ripwire harness leaves an instance unscored when no gold file is indexable)
#   report.py --rows ROWS.json --run NAME=PREFIX ... --pair CAND:BASE ... [--ids IDS] [--md OUT.md] [--verdict-margin 5]
import argparse, ast, json, os, sys

HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, ".." ) )
from benchkit import gold_lists, cluster_boot   # bench/learned/benchkit.py: the gold canon compare.py's score() calls, and the bootstrap
ap = argparse.ArgumentParser()
ap.add_argument( "--rows", required=True ); ap.add_argument( "--run", action="append", default=[] ); ap.add_argument( "--pair", action="append", default=[] )
ap.add_argument( "--ids", default="" ); ap.add_argument( "--md", default="" ); ap.add_argument( "--verdict-margin", type=float, default=5.0 )
ap.add_argument( "--metrics", default="file@1,file@5,file@10,module@10,fn@5,fn@10,multi-file all@10" )
a = ap.parse_args()

src = open( os.path.join( HERE, "compare.py" ) ).read()
ns = { "row_by": { r["instance_id"]: r for r in json.load( open( a.rows ) ) }, "gold_lists": gold_lists }
for node in ast.parse( src ).body:
    if isinstance( node, ast.FunctionDef ) and node.name in ( "qual", "la_hit", "score" ):
        exec( compile( ast.Module( body=[ node ], type_ignores=[] ), "compare.py", "exec" ), ns )
score0, row_by, qual, la_hit = ns["score"], ns["row_by"], ns["qual"], ns["la_hit"]

def score( iid, inst, side ):
    # compare.py's score(), plus @15 for module/function (the k LocAgent's Loc-Bench table also prints), built the same way
    out = score0( iid, inst, side )
    _, gmod, gfn = gold_lists( row_by[iid]["edit_functions"] )
    s = side[iid]; ar = s["arms"][0] if s["arms"] else dict( top=[] )
    pm, pf = [], []
    for path, name, canon in ar["top"]:
        q = qual( path, name, canon ); m = path + ":" + q.split( "." )[0]; fn = path + ":" + q
        if m not in pm: pm.append( m )
        if fn not in pf: pf.append( fn )
    out["fn@15"] = la_hit( pf, gfn, 15 ); out["module@15"] = la_hit( pm, gmod, 15 )
    return out

runs = {}
for spec in a.run:
    name, prefix = spec.split( "=", 1 )
    run = json.load( open( prefix + ".json" ) ); side = json.load( open( prefix + "_sidecar.json" ) )
    inst = { i["instance_id"]: i for i in run["instances"] }
    runs[name] = dict( inst=inst, side=side, S={ i: score( i, inst, side ) for i in side if i in inst } )
ids = [ l.strip() for l in open( a.ids ) if l.strip() ] if a.ids else list( row_by )
metrics = a.metrics.split( "," )

def rate( S, items, m ):
    v = [ S[i][m] for i in items if S[i][m] is not None ]
    return ( 100.0 * sum( v ) / len( v ), len( v ) ) if v else ( None, 0 )

def clusters( items ):
    by = {}
    for i in items: by.setdefault( row_by[i]["repo"], [] ).append( i )
    return by

def boot( items, fn, nboot=2000, seed=20261210 ):
    return cluster_boot( clusters( items ), fn, nboot, seed )

lines = []
def P( s="" ): lines.append( s ); print( s )
common_all = [ i for i in ids if all( i in R["S"] for R in runs.values() ) ]
P( f"rows={a.rows}  ids={len( ids )}  scored by every run={len( common_all )}  repos={len( clusters( common_all ) )}" )
for name, R in runs.items():
    P( f"  {name}: scored {sum( 1 for i in ids if i in R['S'] )}/{len( ids )}" )
P()
P( "### Per tool (instances every run scored; 95% repo-clustered bootstrap CI)" )
P()
P( "| metric | n | " + " | ".join( runs ) + " |" )
P( "|---|---|" + "---|" * len( runs ) )
for m in metrics:
    cells = []
    n = 0
    for name, R in runs.items():
        r, n = rate( R["S"], common_all, m )
        if r is None: cells.append( "n/a" ); continue
        lo, hi = boot( common_all, lambda pick, S=R["S"]: rate( S, pick, m )[0] )
        cells.append( f"{r:.1f}% [{lo:.1f}, {hi:.1f}]" )
    P( f"| {m} | {n} | " + " | ".join( cells ) + " |" )
P()
for pair in a.pair:
    c, b = pair.split( ":" )
    C, B = runs[c]["S"], runs[b]["S"]
    use = [ i for i in ids if i in C and i in B ]
    P( f"### Paired: {c} minus {b}  (n={len( use )} instances, {len( clusters( use ) )} repos)" )
    P()
    P( f"| metric | n | {b} | {c} | delta (pp) | 95% paired repo-clustered CI | flips +/- | verdict (margin {a.verdict_margin:g} pp) |" )
    P( "|---|---|---|---|---|---|---|---|" )
    for m in metrics:
        ( rb, n ), ( rc, _ ) = rate( B, use, m ), rate( C, use, m )
        if rb is None: continue
        lo, hi = boot( use, lambda pick: ( rate( C, pick, m )[0] - rate( B, pick, m )[0] ) if rate( B, pick, m )[0] is not None else None )
        up = sum( 1 for i in use if B[i][m] is False and C[i][m] is True ); dn = sum( 1 for i in use if B[i][m] is True and C[i][m] is False )
        verdict = "beats" if lo > 0 else ( "non-inferior" if lo > -a.verdict_margin else ( "worse" if hi < 0 else "inconclusive" ) )
        P( f"| {m} | {n} | {rb:.1f}% | {rc:.1f}% | {rc-rb:+.2f} | [{lo:+.2f}, {hi:+.2f}] | +{up}/-{dn} | {verdict} |" )
    P()
if a.md: open( a.md, "w" ).write( "\n".join( lines ) + "\n" )
