#!/usr/bin/env python3
# paired.py — compare.py's repository-clustered paired percentile bootstrap (B=2000, seed 20261210) over a cv.py output's per-instance
# base vs cand verdicts (or two lbscore-style dicts).   paired.py <cv.json> [rows.json]
import json, os, sys
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore
from benchkit import cluster_boot   # on sys.path through lbscore: bench/learned/benchkit.py
if len( sys.argv ) > 2: lbscore.ROWS = sys.argv[2]
d = json.load( open( sys.argv[1] ) )
B, C = d["base"], d["cand"]
use = sorted( set( B ) & set( C ) )
by_repo = {}
for i in use: by_repo.setdefault( lbscore.row_by()[i]["repo"], [] ).append( i )
repos = sorted( by_repo )
def rate( S, items, m ): return 100.0 * sum( S[i][m] for i in items ) / len( items )
def ci( m, nboot=2000, seed=20261210 ):
    return cluster_boot( by_repo, lambda pick: rate( C, pick, m ) - rate( B, pick, m ), nboot, seed )
print( f"n={len( use )} instances, {len( repos )} repos   {sys.argv[1]}" )
print( "| metric | base | reranked | delta (pp) | 95% paired repo-clustered CI | flips +/- |" )
print( "|---|---|---|---|---|---|" )
for m in ( "file@10", "fn@10", "module@10", "file@1", "file@5", "fn@5" ):
    lo, hi = ci( m )
    up = sum( 1 for i in use if not B[i][m] and C[i][m] ); dn = sum( 1 for i in use if B[i][m] and not C[i][m] )
    print( f"| {m} | {rate( B, use, m ):.1f}% | {rate( C, use, m ):.1f}% | {rate( C, use, m ) - rate( B, use, m ):+.2f} | [{lo:+.2f}, {hi:+.2f}] | +{up}/-{dn} |" )
