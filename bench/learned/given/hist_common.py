# hist_common.py — shared scoring for the commit-history arms: LocAgent-exact metrics from a row order (s2sim.py's score(), fn@1 added),
# the named buckets (devset/score_dev.py's rule), and compare.py's paired repo-clustered bootstrap (B=2000, seed 20261210).
import gzip, json, os, random, re, sys, math
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
H = LP.at( "LEARNED_HISTORY", "history" )                 # the commit-history research signal (load_signal only)
ROWS = os.path.join( LP.DEV, "frozen", "ds", "rows_dev_mined.json" )
os.environ["COMPARE_ROWS"] = ROWS
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "ltr" ) )   # bench/ltr/lbscore.py
import lbscore
lbscore.ROWS = ROWS
ROW = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }
METRICS = ( "fn@1", "fn@5", "fn@10", "file@1", "file@10" )

def ids_of( name ):   # devA / devB / dev: `pipeline.py ids --set dev --out <LEARNED_DEV>` writes the files
    return [ l.strip() for l in open( os.path.join( LP.DEV, f"{name}_eval_ids_now.txt" ) ) if l.strip() ]

def keyrow( r ): return r[1] + ":" + lbscore.qual( r[1], r[2], r[3] )

def score( iid, rows, side ):
    # rows: [(path, name, canon, ...)] in rank order
    s = side[iid]; bc = s.get( "gold_basename_counts", {} )
    primary = sorted( ( s["arms"][0].get( "primary_file_ranks" ) or {} ).keys() ) if s["arms"] else []
    fr = lbscore.file_ranks( [ r[0] for r in rows[:200] ], primary, lambda b: bc.get( b, 0 ) == 1 )
    out = lbscore.score_rows( iid, [ ( r[0], r[1], r[2] ) for r in rows[:50] ], fr )
    _, _, gfn = lbscore.gold_of( iid )
    pf = []
    for path, name, canon in [ ( r[0], r[1], r[2] ) for r in rows[:50] ]:
        q = path + ":" + lbscore.qual( path, name, canon )
        if q not in pf: pf.append( q )
    out["fn@1"] = lbscore.la_hit( pf, gfn, 1 )
    return { k: bool( out[k] ) for k in METRICS }

def words( t ): return set( w.lower() for w in re.findall( r"[A-Za-z_][A-Za-z0-9_]*", t ) )
def bucket( iid ):
    row = ROW[iid]; W = words( row["problem_statement"] ); leaves = []
    for e in [ e for e in row["edit_functions"] if ":" in e ]:
        q = e.split( ":", 1 )[1]; leaf = q.split( "." )[-1]
        if leaf == "__init__" and "." in q: leaf = q.split( "." )[-2]
        leaves.append( leaf.lower() )
    named = sum( l in W for l in leaves )
    return "all named" if named == len( leaves ) else ( "none named" if named == 0 else "some named" )

def paired( B, C, ids, m, nboot=2000, seed=20261210 ):
    by = {}
    for i in ids: by.setdefault( ROW[i]["repo"], [] ).append( i )
    repos = sorted( by ); rnd = random.Random( seed ); vals = []
    for _ in range( nboot ):
        pick = [ x for _ in repos for x in by[repos[rnd.randrange( len( repos ) )]] ]
        vals.append( 100.0 * ( sum( C[i][m] for i in pick ) - sum( B[i][m] for i in pick ) ) / len( pick ) )
    vals.sort()
    return vals[int( 0.025 * len( vals ) )], vals[int( 0.975 * len( vals ) ) - 1]

def table( title, B, C, ids, ci=True ):
    # markdown: per metric baseline, candidate, delta, CI, won/lost; then fn@10 / file@10 by bucket
    L = [ f"**{title}** (n={len( ids )}, {len( { ROW[i]['repo'] for i in ids } )} repos)", "",
          "| metric | baseline | arm | delta | 95% paired repo-clustered CI | won / lost |", "|---|---|---|---|---|---|" ]
    for m in METRICS:
        b = 100.0 * sum( B[i][m] for i in ids ) / len( ids ); c = 100.0 * sum( C[i][m] for i in ids ) / len( ids )
        lo, hi = paired( B, C, ids, m ) if ci else ( float( "nan" ), float( "nan" ) )
        up = sum( 1 for i in ids if C[i][m] and not B[i][m] ); dn = sum( 1 for i in ids if B[i][m] and not C[i][m] )
        L.append( f"| {m} | {b:.2f} | {c:.2f} | {c-b:+.2f} | [{lo:+.2f}, {hi:+.2f}] | {up} / {dn} |" )
    L += [ "", "| bucket | n | fn@10 base → arm (Δ, won/lost) | fn@5 Δ | fn@1 Δ | file@10 Δ |", "|---|---|---|---|---|---|" ]
    for bk in ( "all named", "some named", "none named" ):
        s = [ i for i in ids if bucket( i ) == bk ]
        if not s: continue
        f = lambda X, m: 100.0 * sum( X[i][m] for i in s ) / len( s )
        up = sum( 1 for i in s if C[i]["fn@10"] and not B[i]["fn@10"] ); dn = sum( 1 for i in s if B[i]["fn@10"] and not C[i]["fn@10"] )
        L.append( f"| {bk} | {len( s )} | {f( B, 'fn@10' ):.1f} → {f( C, 'fn@10' ):.1f} ({f( C, 'fn@10' ) - f( B, 'fn@10' ):+.1f}, {up}/{dn}) | "
                  f"{f( C, 'fn@5' ) - f( B, 'fn@5' ):+.1f} | {f( C, 'fn@1' ) - f( B, 'fn@1' ):+.1f} | {f( C, 'file@10' ) - f( B, 'file@10' ):+.1f} |" )
    return "\n".join( L ) + "\n"

def load_signal( tag="base" ):
    d = json.load( gzip.open( os.path.join( H, "signal", f"hist_{tag}.json.gz" ) ) )
    return d
