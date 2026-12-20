#!/usr/bin/env python3
# score_dev.py — LocAgent-exact file@10 / fn@5 / fn@10 (lbscore.score_sidecar == compare.py score()) per id list, overall and by named
# bucket (named.py's rule: all / some / none of the gold leaf names, constructor -> class name, appear as words in the issue).
#   COMPARE_ROWS=<rows.json> score_dev.py <run-prefix> <label>=<ids-file> [<label>=<ids-file> ...]
import sys, os, re, json, collections
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "ltr" ) )   # bench/ltr/lbscore.py
import lbscore as L

def words( t ): return set( w.lower() for w in re.findall( r"[A-Za-z_][A-Za-z0-9_]*", t ) )
def bucket( row ):
    W = words( row["problem_statement"] )
    leaves = []
    for e in [ e for e in row["edit_functions"] if ":" in e ]:
        q = e.split( ":", 1 )[1]; leaf = q.split( "." )[-1]
        if leaf == "__init__" and "." in q: leaf = q.split( "." )[-2]
        leaves.append( leaf.lower() )
    named = sum( l in W for l in leaves )
    return "all named" if named == len( leaves ) else ( "none named" if named == 0 else "some named" )

def tune_shaped( row ):
    ef = [ e for e in row["edit_functions"] if ":" in e ]
    return 1 <= len( ef ) <= 10 and len( { e.split( ":" )[0] for e in ef } ) <= 5

def main():
    prefix = sys.argv[1]
    side = json.load( open( prefix + "_sidecar.json" ) )
    rows = L.row_by()
    M = ( "file@10", "fn@5", "fn@10" )
    for spec in sys.argv[2:]:
        label, f = spec.split( "=", 1 )
        ids = [ l.strip() for l in open( f ) if l.strip() ]
        miss = [ i for i in ids if i not in side ]
        use = [ i for i in ids if i in side ]
        S = { i: L.score_sidecar( i, side[i] ) for i in use }
        groups = collections.OrderedDict( [ ( "overall", use ) ] )
        for b in ( "all named", "some named", "none named" ): groups[b] = [ i for i in use if bucket( rows[i] ) == b ]
        groups["tune-shaped (<=10 fns, <=5 files)"] = [ i for i in use if tune_shaped( rows[i] ) ]
        print( f"\n## {label}: {len( use )} scored of {len( ids )} ids" + ( f" ({len( miss )} not in sidecar)" if miss else "" ) )
        print( "| group | n | share | " + " | ".join( M ) + " |" ); print( "|---|---|---|" + "---|" * len( M ) )
        for g, lst in groups.items():
            if not lst: print( f"| {g} | 0 | | " + " | ".join( "" for _ in M ) + " |" ); continue
            print( f"| {g} | {len( lst )} | {100.0 * len( lst ) / len( use ):.1f}% | " + " | ".join( f"{100.0 * sum( S[i][m] for i in lst ) / len( lst ):.1f}" for m in M ) + " |" )

if __name__ == "__main__": main()
