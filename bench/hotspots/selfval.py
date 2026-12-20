#!/usr/bin/env python3
"""--hotspots self-validation: does a ranking made at commit T name the files whose code needed touching again soon,
or undoing, in the window after T? (R14/Q1 + Q2, research survey 2026-12-18; protocol in bench/hotspots/README.md.)

Each run checks out cutoff commits T in a --shared clone (the source repository is never written), runs
`ripwire --hotspots` there (its 12-month window is anchored on HEAD, which is T, so it sees no commit after T), and
labels files with outcome_label.py over (T, T + horizon]. Every ranking is scored over ONE population, the files
--hotspots ranked at T, so the arms differ only in how they order the same files:

  score    churn x ccx, the --hotspots ranking
  churn    churn alone (the churn_rk= sibling)
  fn_loc   size alone (the loc_rk= sibling): the lines of the functions ccx= sums
  ccx      complexity alone, the per-file sum
  ccx_max  the file's largest single-function cognitive complexity (top_ccx=, Q6's cognitive_max)
  over_bar functions at or over the absolute bar (over_bar=, Q6)

Size as a covariate (the survey's cross-cutting rule): every arm also reports its partial Spearman correlation with
the label controlling for fn_loc, and its AUC WITHIN fn_loc quartiles. The fn_loc arm itself is the size baseline:
an arm that does not beat it on precision@k is, on this history, a size ranking.

    selfval.py run --repo R --tip SHA --ripwire BIN --work DIR --out F.json [--label NAME] [--root SUBDIR]
                   [--cutoffs 3] [--horizon-days 90] [--step-days 90]
    selfval.py report F.json [F2.json ...]
"""
import argparse
import bisect
import html
import json
import math
import os
import posixpath
import re
import statistics
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import outcome_label  # noqa: E402

KS = ( 10, 20, 50 )
ARMS = ( "score", "churn", "fn_loc", "ccx", "ccx_max", "over_bar" )
ROW = re.compile( r"<f ([^>]*)/>" )
ATTR = re.compile( r'([a-z_]+)="([^"]*)"' )


def git( repo, *args ):
    r = subprocess.run( [ "git", "-C", repo, "-c", "core.quotepath=false", *args ], capture_output=True, text=True, check=True,
                        env=outcome_label.no_lazy_fetch_env() )
    return r.stdout.strip()


# ── statistics: midranks, Spearman, partial correlation, AUC, expected precision@k ──────────────────────────────────

def midranks( values ):
    """1-based ascending midranks: a value's rank is the mean of the positions its equals occupy in sorted order,
    (#smaller + #smaller-or-equal + 1) / 2, read off the sorted list by bisection."""
    ordered = sorted( values )
    return [ ( bisect.bisect_left( ordered, v ) + bisect.bisect_right( ordered, v ) + 1 ) / 2.0 for v in values ]


def pearson( a, b ):
    n = len( a )
    if n < 3:
        return None
    ma, mb = sum( a ) / n, sum( b ) / n
    sab = sum( ( x - ma ) * ( y - mb ) for x, y in zip( a, b ) )
    saa = sum( ( x - ma ) ** 2 for x in a )
    sbb = sum( ( y - mb ) ** 2 for y in b )
    if saa <= 0 or sbb <= 0:
        return None
    return sab / math.sqrt( saa * sbb )


def spearman( a, b ):
    return pearson( midranks( a ), midranks( b ) )


def partial( rxy, rxz, ryz ):
    if None in ( rxy, rxz, ryz ) or abs( rxz ) >= 1 or abs( ryz ) >= 1:
        return None
    return ( rxy - rxz * ryz ) / math.sqrt( ( 1 - rxz * rxz ) * ( 1 - ryz * ryz ) )


def auc( scores, labels ):
    """Mann-Whitney AUC with midranks: P(a positive outranks a negative), ties count one half."""
    pos = sum( labels )
    neg = len( labels ) - pos
    if pos == 0 or neg == 0:
        return None, 0
    r = midranks( scores )
    rank_sum = sum( ri for ri, y in zip( r, labels ) if y )
    return ( rank_sum - pos * ( pos + 1 ) / 2.0 ) / ( pos * neg ), pos * neg


def size_strata( size, strata=4 ):
    """A stratum per file: equal-count size strata, except that files of EQUAL size always share one. A file's
    position is its size group's mean position in sorted order, so no other order (the arm's own, the headline
    score's, the path's) can split a tie group; with no ties this is exactly the plain equal-count split."""
    n = len( size )
    ordered = sorted( size )
    bounds = [ s * n // strata for s in range( strata ) ]
    return [ bisect.bisect_right( bounds, ( bisect.bisect_left( ordered, v ) + bisect.bisect_right( ordered, v ) - 1 ) / 2.0 ) - 1
             for v in size ]


def stratified_auc( scores, labels, size, strata=4 ):
    """AUC within size strata (size_strata: equal-count, ties kept together), pooled by pair count: does the arm
    separate files of SIMILAR size?"""
    of = size_strata( size, strata )
    total, weight = 0.0, 0
    for s in range( strata ):
        idx = [ i for i in range( len( size ) ) if of[i] == s ]
        a, w = auc( [ scores[i] for i in idx ], [ labels[i] for i in idx ] )
        if a is not None:
            total += a * w
            weight += w
    return total / weight if weight else None


def expected_precision_at( scores, labels, k ):
    """Precision of the top k when ties at the cut are broken uniformly at random (the expectation, so no path order
    decides a published number)."""
    if len( scores ) < k:
        return None
    groups = {}
    for s, y in zip( scores, labels ):
        g = groups.setdefault( s, [ 0, 0 ] )
        g[0] += 1
        g[1] += y
    taken, hits = 0, 0.0
    for s in sorted( groups, reverse=True ):
        n, p = groups[s]
        if taken + n <= k:
            taken += n
            hits += p
        else:
            hits += ( k - taken ) * p / n
            taken = k
        if taken >= k:
            break
    return hits / k


# ── one cutoff ──────────────────────────────────────────────────────────────────────────────────────────────────────

def run_hotspots( binary, crawl ):
    r = subprocess.run( [ binary, crawl, "--hotspots", "--limit=1000000", "--legend=compact" ], capture_output=True, text=True )
    if r.returncode != 0:
        raise RuntimeError( "ripwire --hotspots failed (%d): %s" % ( r.returncode, r.stderr[-400:] ) )
    root = dict( ATTR.findall( re.search( r"<hotspots ([^>]*)>", r.stdout ).group( 1 ) ) )
    rows = []
    for m in ROW.finditer( r.stdout ):
        a = dict( ATTR.findall( m.group( 1 ) ) )
        rows.append( { "p": html.unescape( a["p"] ), "churn": int( a["churn"] ), "ccx": int( a["ccx"] ), "score": int( a["score"] ),
                       "fn_loc": int( a["fn_loc"] ), "ccx_max": int( a["top_ccx"] ), "over_bar": int( a.get( "over_bar", "0" ) ),
                       "churn_rk": int( a["churn_rk"] ), "loc_rk": int( a["loc_rk"] ) } )
    return root, rows


def score_cutoff( rows, file_labels, prefix ):
    labels = [ int( file_labels.get( prefix + r["p"], {} ).get( "positive", False ) ) for r in rows ]
    size = [ r["fn_loc"] for r in rows ]
    rho_size_label = spearman( size, labels )
    arms = {}
    for arm in ARMS:
        vals = [ r[arm] for r in rows ]
        a, _ = auc( vals, labels )
        rxy = spearman( vals, labels )
        arms[arm] = { "auc": a, "auc_within_size": stratified_auc( vals, labels, size ),
                      "rho_label": rxy, "partial_rho_label_given_size": partial( rxy, spearman( vals, size ), rho_size_label ) }
        for k in KS:
            arms[arm]["p@%d" % k] = expected_precision_at( vals, labels, k )
    return labels, arms


def cutoff_commits( repo, tip, count, horizon_days, step_days ):
    """Up to `count` distinct (sha, epoch) cutoffs on the tip's first-parent line: the newest at or before
    tip - horizon, then each the newest at or before the PREVIOUS SELECTED commit's epoch - step. Anchoring each step on
    the commit actually chosen (not on a calendar bound) is what keeps the cutoffs distinct and step_days apart on a
    history with gaps, so with step >= horizon no two outcome windows overlap. Fewer than `count` when history runs out."""
    if step_days <= 0 or horizon_days <= 0:
        raise ValueError( "--horizon-days and --step-days must be positive" )
    tip_epoch = int( git( repo, "log", "-1", "--format=%ct", tip ) )
    bound = tip_epoch - horizon_days * 86400
    out, seen = [], set()
    while len( out ) < count:
        sha = git( repo, "rev-list", "-1", "--first-parent", "--before=@%d" % bound, tip )
        if not sha or sha in seen:
            break
        seen.add( sha )
        out.append( ( sha, int( git( repo, "log", "-1", "--format=%ct", sha ) ) ) )
        bound = min( bound, out[-1][1] ) - step_days * 86400
    return out


def root_prefix( root ):
    """The repository-relative prefix that turns a --hotspots row path (relative to the crawl root) into a label key
    (relative to the repository): "" for no root and for ".", "src/" for "src", "./src" or "src/"."""
    norm = posixpath.normpath( root.replace( os.sep, "/" ) ) if root else "."
    return "" if norm == "." else norm + "/"


def run( args ):
    # The source repository is only ever READ: it is cloned --shared, and every later git call (checkouts, the label's
    # git log) runs in that clone with lazy fetch disabled. A partial clone is refused before anything runs.
    outcome_label.refuse_partial_clone( args.repo )
    clone = os.path.join( args.work, "clone" )
    if not os.path.isdir( os.path.join( clone, ".git" ) ):
        os.makedirs( args.work, exist_ok=True )
        subprocess.run( [ "git", "clone", "-q", "--shared", "--no-checkout", args.repo, clone ], check=True )
    tip = git( args.repo, "rev-parse", args.tip )
    result = { "label": args.label or os.path.basename( os.path.abspath( args.repo ) ), "repo": os.path.abspath( args.repo ), "tip": tip,
               "root": args.root, "horizon_days": args.horizon_days, "retouch_days": outcome_label.RETOUCH_DAYS,
               "cutoffs_requested": args.cutoffs, "step_days": args.step_days,
               "ripwire_version": subprocess.run( [ args.ripwire, "--version" ], capture_output=True, text=True, check=True ).stdout.strip(), "cutoffs": [] }
    prefix = root_prefix( args.root )
    for sha, epoch in cutoff_commits( args.repo, tip, args.cutoffs, args.horizon_days, args.step_days ):
        subprocess.run( [ "git", "-C", clone, "checkout", "-q", "--detach", "-f", sha ], check=True, env=outcome_label.no_lazy_fetch_env() )
        crawl = os.path.join( clone, args.root ) if args.root else clone
        root, rows = run_hotspots( args.ripwire, crawl )
        until = epoch + args.horizon_days * 86400
        mined = outcome_label.mine( clone, sha, tip, until, args.root )
        labels, arms = score_cutoff( rows, mined["files"], prefix )
        # Cross-check the binary's own rho against an independent recomputation over the same rows.
        rho_check = { "churn_rho": ( root.get( "churn_rho" ), spearman( [ r["score"] for r in rows ], [ r["churn"] for r in rows ] ) ),
                      "loc_rho": ( root.get( "loc_rho" ), spearman( [ r["score"] for r in rows ], [ r["fn_loc"] for r in rows ] ) ) }
        result["cutoffs"].append( { "sha": sha, "epoch": epoch, "until": until, "ranked": len( rows ), "positives": sum( labels ),
                                    "base_rate": sum( labels ) / len( labels ) if labels else None, "window_commits": mined["commits"],
                                    "window_reverts": mined["reverts"], "arms": arms, "rho_check": rho_check } )
        print( "%s %s ranked=%d positives=%d commits=%d" % ( result["label"], sha[:10], len( rows ), sum( labels ), mined["commits"] ), file=sys.stderr )
    with open( args.out, "w" ) as fh:
        json.dump( result, fh, indent=1, sort_keys=True )


# ── report ──────────────────────────────────────────────────────────────────────────────────────────────────────────

def fmt( v ):
    return "  -  " if v is None else "%5.2f" % v


def mean( vals ):
    """The mean of the measured values; None when nothing was measured (a metric undefined on every cutoff)."""
    try:
        return statistics.fmean( v for v in vals if v is not None )
    except statistics.StatisticsError:
        return None


METRICS = [ "p@10", "p@20", "p@50", "auc", "auc_within_size", "partial_rho_label_given_size" ]
HEADS = [ "p@10", "p@20", "p@50", "AUC", "AUC|size", "pρ|size" ]


def print_table( title, cells, base_rate ):
    """cells: {arm: [value per METRICS column]}"""
    print( title )
    print( "| arm | " + " | ".join( HEADS ) + " |" )
    print( "|---|" + "---|" * len( HEADS ) )
    for arm in ARMS:
        print( "| %s | %s |" % ( arm, " | ".join( fmt( v ) for v in cells[arm] ) ) )
    print( "| base rate | %s |" % fmt( base_rate ) )


def rho_disagreement( cuts ):
    """The largest |binary rho - recomputed rho| over every cutoff (two-decimal rounding allows 0.005)."""
    gaps = [ abs( float( got ) - want ) for c in cuts for got, want in c["rho_check"].values() if got is not None and want is not None ]
    return max( gaps, default=0.0 )


def report( paths ):
    per_repo = []
    for path in paths:
        with open( path ) as fh:
            res = json.load( fh )
        cuts = res["cutoffs"]
        print( "\n## %s  (tip %s, %d cutoffs, horizon %dd, retouch %dd)" % ( res["label"], res["tip"][:10], len( cuts ), res["horizon_days"], res["retouch_days"] ) )
        print( "cutoffs: " + "; ".join( "%s ranked=%d pos=%d base=%.2f reverts=%d" % ( c["sha"][:9], c["ranked"], c["positives"], c["base_rate"] or 0, c["window_reverts"] ) for c in cuts ) )
        print( "rho cross-check (binary vs independent recomputation): max |diff| = %.3f" % rho_disagreement( cuts ) )
        cells = { arm: [ mean( [ c["arms"][arm][m] for c in cuts ] ) for m in METRICS ] for arm in ARMS }
        base = mean( [ c["base_rate"] for c in cuts ] )
        print_table( "", cells, base )
        per_repo.append( ( cells, base ) )
    if len( per_repo ) > 1:
        cells = { arm: [ mean( [ r[0][arm][i] for r in per_repo ] ) for i in range( len( METRICS ) ) ] for arm in ARMS }
        print_table( "\n## macro mean over %d repos" % len( per_repo ), cells, mean( [ r[1] for r in per_repo ] ) )


def main():
    ap = argparse.ArgumentParser( description=__doc__.split( "\n" )[0] )
    sub = ap.add_subparsers( dest="cmd", required=True )
    r = sub.add_parser( "run" )
    r.add_argument( "--repo", required=True )
    r.add_argument( "--tip", default="HEAD" )
    r.add_argument( "--ripwire", required=True )
    r.add_argument( "--work", required=True )
    r.add_argument( "--out", required=True )
    r.add_argument( "--label", default="" )
    r.add_argument( "--root", default="" )
    r.add_argument( "--cutoffs", type=int, default=3 )
    r.add_argument( "--horizon-days", type=int, default=90 )
    r.add_argument( "--step-days", type=int, default=90 )
    p = sub.add_parser( "report" )
    p.add_argument( "paths", nargs="+" )
    args = ap.parse_args()
    if args.cmd == "run":
        run( args )
    else:
        report( args.paths )


if __name__ == "__main__":
    main()
