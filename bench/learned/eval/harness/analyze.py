#!/usr/bin/env python3
# analyze.py — re-aggregate a run_locbench.py --json-out (+ sidecar_run.py sidecar) into the tables of README.md here.
#
# usage: python3 analyze.py RUN.json SIDECAR.json ROWS_560.json
#
# Every file number is recomputed from the harness's own per-instance file_worst/file_first, and the all-split rows
# must equal the harness's printed aggregate (asserted below). Function Acc@k is recomputed LocAgent-style from the
# sidecar: ALL gold edit functions (parser-uncovered ones included, as misses) within the top-k candidate rows.
import hashlib, json, os, random, sys
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", ".." ) )
from benchkit import gold_lists   # bench/learned/benchkit.py: compare.py's gold canon, one copy

run, side, rows = ( json.load( open( p ) ) for p in sys.argv[1:4] )
inst = run["instances"]
assert run["n_scored"] == len( inst ) == 560, ( run["n_scored"], len( inst ) )
repo_of = { r["instance_id"]: r["repo"] for r in rows }

def salt_split( salt ):
    return lambda repo: "train" if hashlib.sha256( ( salt + "\0" + repo.lower() ).encode() ).digest()[0] < 128 else "heldout"
# The pre-rename salt (the 317/243 split the routed ranker was tuned/accepted on) is the project's pre-release name plus
# "-a7-v2". That name stays out of the public tree, so the salt comes from LEARNED_PRERENAME_SALT and is checked against its
# sha256; unset, the two pre-rename rows are left out and the output says so. Set, the output is byte-identical to the original.
PRERENAME_SALT_SHA256 = "9f64e261e3ed21868ac367f9e521e81c847f54f3d8b8cd1b6723fb9d23ef6067"
_pre = os.environ.get( "LEARNED_PRERENAME_SALT" )
if _pre is not None and hashlib.sha256( _pre.encode() ).hexdigest() != PRERENAME_SALT_SHA256:
    sys.exit( "LEARNED_PRERENAME_SALT does not hash to the pinned pre-rename salt" )
tuning = salt_split( _pre ) if _pre is not None else None
if tuning is None:
    print( "# pre-rename split rows omitted: set LEARNED_PRERENAME_SALT (see the sha256 pin in this file)" )
current = salt_split( "ripwire-a7-v2" )     # the salt run_locbench.py uses today (254/306)

def strict( a, k ): return a["file_worst"] is not None and a["file_worst"] < k
def anyhit( a, k ): return a["file_first"] is not None and a["file_first"] < k

def fn_strict( iid, k ):
    s = side[iid]
    if not s["gold_funcs"]: return None                       # no existing gold function (added-only) → not scorable
    ranks = s["arms"][0].get( "all_gold_func_ranks" ) if s["arms"] else None
    if ranks is None: ranks = [ None ] * len( s["gold_funcs"] )   # harness skipped: zero covered → all misses
    return all( r is not None and r < k for r in ranks )

def fn_any( iid, k ):
    s = side[iid]
    if not s["gold_funcs"]: return None
    ranks = ( s["arms"][0].get( "all_gold_func_ranks" ) if s["arms"] else None ) or []
    return any( r is not None and r < k for r in ranks )

def module_strict( iid, k ):
    # LocAgent "module" = the class for a method, the function itself for a top-level function. Ranked unique modules
    # are derived from the top-50 candidate rows (canonical id path::Class::name → (path, Class)).
    s = side[iid]
    if not s["gold_funcs"] or not s["arms"]: return None if not s["gold_funcs"] else False
    gold = { ( f, sc.split( "::" )[0] if sc else n ) for f, sc, n in s["gold_funcs"] }
    mods = []
    for path, name, canon in s["arms"][0]["top"]:
        parts = canon.split( "::" )
        mod = ( path, parts[1] if len( parts ) >= 3 else name )
        if mod not in mods: mods.append( mod )
    return all( g in mods[:k] for g in gold )

def rate( xs ):
    xs = [ x for x in xs if x is not None ]
    return ( 100.0 * sum( xs ) / len( xs ), len( xs ) ) if xs else ( float( "nan" ), 0 )

def boot_ci( items, fn, B=2000, seed=20261210 ):
    # repository-clustered percentile bootstrap (resample repositories, keep all their instances)
    by = {}
    for i in items: by.setdefault( i["repo"], [] ).append( i )
    repos = sorted( by ); rnd = random.Random( seed ); vals = []
    for _ in range( B ):
        pick = [ x for _ in repos for x in by[repos[rnd.randrange( len( repos ) )]] ]
        v = [ fn( x ) for x in pick ]; v = [ y for y in v if y is not None ]
        vals.append( 100.0 * sum( v ) / len( v ) )
    vals.sort()
    return vals[int( 0.025 * B )], vals[int( 0.975 * B ) - 1]

def row( label, items ):
    a = lambda i: i["arms"]["for"]
    single = [ i for i in items if len( i["primary_files"] ) == 1 ]
    multi = [ i for i in items if len( i["primary_files"] ) > 1 ]
    f = { k: rate( [ strict( a( i ), k ) for i in items ] )[0] for k in ( 1, 3, 5, 10 ) }
    len10 = rate( [ anyhit( a( i ), 10 ) for i in items ] )[0]
    fn = { k: rate( [ fn_strict( i["instance_id"], k ) for i in items ] ) for k in ( 5, 10, 15 ) }
    mod = { k: rate( [ module_strict( i["instance_id"], k ) for i in items ] ) for k in ( 10, 15 ) }
    fany = rate( [ fn_any( i["instance_id"], 10 ) for i in items ] )[0]
    lo, hi = boot_ci( items, lambda i: strict( a( i ), 10 ) )
    repos = len( { i["repo"] for i in items } )
    return dict( label=label, n=len( items ), repos=repos, f=f, ci10=( lo, hi ), len10=len10, fn=fn, mod=mod, fany=fany,
                 single=( rate( [ strict( a( i ), 10 ) for i in single ] )[0], len( single ) ),
                 multi=( rate( [ strict( a( i ), 10 ) for i in multi ] )[0], len( multi ) ),
                 mrr=sum( 1.0 / ( a( i )["func_first"] + 1 ) for i in items if a( i )["func_first"] is not None ) / len( items ),
                 wall=sum( a( i )["wall_median"] for i in items ) / len( items ),
                 tok=sum( a( i )["output_tokens_ceiling"] for i in items ) / len( items ) )

R = [ row( "all 560", inst ) ] + ( [
      row( "tuning-split held-out (pre-rename salt)", [ i for i in inst if tuning( i["repo"] ) == "heldout" ] ),
      row( "tuning-split train (pre-rename salt)", [ i for i in inst if tuning( i["repo"] ) == "train" ] ) ] if tuning else [] ) + [
      row( "current-salt held-out", [ i for i in inst if current( i["repo"] ) == "heldout" ] ),
      row( "current-salt train", [ i for i in inst if current( i["repo"] ) == "train" ] ) ]

# cross-check: the all-560 row must equal the harness's own aggregate
m = run["arms"]["for"]
for k, key in ( ( 1, "f1" ), ( 3, "f3" ), ( 5, "f5" ), ( 10, "f10" ) ):
    assert abs( R[0]["f"][k] - 100.0 * m[key] / m["n"] ) < 1e-9, ( k, R[0]["f"][k], m[key] )
assert abs( R[0]["len10"] - 100.0 * m["anyf10"] / m["n"] ) < 1e-9

p = lambda x: f"{x:.1f}%"
print( "| slice | N (repos) | file@1 | file@3 | file@5 | **file@10** [95% repo-clustered CI] | lenient file@10 | single-file strict@10 (n) | multi-file strict@10 (n) |" )
print( "|---|---|---|---|---|---|---|---|---|" )
for r in R:
    print( f"| {r['label']} | {r['n']} ({r['repos']}) | {p(r['f'][1])} | {p(r['f'][3])} | {p(r['f'][5])} | **{p(r['f'][10])}** [{r['ci10'][0]:.1f}, {r['ci10'][1]:.1f}] | {p(r['len10'])} | {p(r['single'][0])} ({r['single'][1]}) | {p(r['multi'][0])} ({r['multi'][1]}) |" )
print()
print( "| slice | func Acc@5 | func Acc@10 | func Acc@15 | scorable N | module Acc@10 | module Acc@15 | func any@10 | fn first-hit MRR | wall/inst | tok-ceil/inst |" )
print( "|---|---|---|---|---|---|---|---|---|---|---|" )
for r in R:
    print( f"| {r['label']} | {p(r['fn'][5][0])} | {p(r['fn'][10][0])} | {p(r['fn'][15][0])} | {r['fn'][10][1]} | {p(r['mod'][10][0])} | {p(r['mod'][15][0])} | {p(r['fany'])} | {r['mrr']:.3f} | {r['wall']:.2f}s | {r['tok']:.0f} |" )
print()
cov = run["coverage"]; sk = run["skipped"]
print( f"parse coverage {cov['covered']}/{cov['gold']} = {100.0*cov['covered']/cov['gold']:.2f}% gold edit functions; added_functions excluded: {cov['added']}; skipped {sk}" )
print( f"harness covered-only func@5/@10 (all 560): {100.0*m['fn5']/m['n']:.1f}% / {100.0*m['fn10']/m['n']:.1f}%; all-patch strict file@10: {100.0*m['allf10']/m['n']:.1f}%" )
cat_of = { r["instance_id"]: r.get( "category", "?" ) for r in rows }
print()
print( "| Loc-Bench category | N | file@5 | file@10 | func Acc@10 |" )
print( "|---|---|---|---|---|" )
for c in sorted( { cat_of[i["instance_id"]] for i in inst } ):
    r = row( c, [ i for i in inst if cat_of[i["instance_id"]] == c ] )
    print( f"| {c} | {r['n']} | {p(r['f'][5])} | {p(r['f'][10])} | {p(r['fn'][10][0])} |" )
print()
nogold = sum( 1 for i in inst if not side[i['instance_id']]['gold_funcs'] )
print( f"instances with no existing gold function (added-only, excluded from function Acc): {nogold}" )

# ── LocAgent-exact scoring (evaluation/eval_metric.py, gersteinlab/LocAgent @ master) ─────────────────────────────────
# Gold comes ONLY from edit_functions: file = part before ':'; module = file + ':' + first '.'-segment of the qualified
# name; function = file + ':' + qualified name with a trailing '.__init__' stripped. A hit at k = (#gold ids among the
# top-k predicted ids) == min(k, |gold|). Predictions: ripwire's candidate rows in rank order, mapped to the same ids
# (canonical id path::A::B::name → qualified name A.B.name; a top-level row → its name), deduplicated in order.
# Files use the harness's per-gold-file rank over the top-200 rows; modules/functions use the stored top-50 rows.
def qual( path, name, canon ):
    parts = canon.split( "::" )
    q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q

def la_hit( pred, gold, k ):
    top = pred[:k]
    return sum( g in top for g in gold ) == min( k, len( gold ) )

row_by = { r["instance_id"]: r for r in rows }
def la_scores( items ):
    out = { ( "file", 5 ): [], ( "file", 10 ): [], ( "mod", 10 ): [], ( "mod", 15 ): [], ( "fn", 10 ): [], ( "fn", 15 ): [] }
    short = 0
    for i in items:
        gfile, gmod, gfn = gold_lists( row_by[i["instance_id"]]["edit_functions"] )
        ar = side[i["instance_id"]]["arms"][0]
        fr = ar["primary_file_ranks"]
        for k in ( 5, 10 ):
            hits = sum( fr.get( f ) is not None and fr[f] < k for f in gfile )
            out[( "file", k )].append( hits == min( k, len( gfile ) ) )
        pm, pf = [], []
        for path, name, canon in ar["top"]:
            q = qual( path, name, canon )
            m = path + ":" + q.split( "." )[0]; fn = path + ":" + q
            if m not in pm: pm.append( m )
            if fn not in pf: pf.append( fn )
        short += len( pf ) < 15
        for k in ( 10, 15 ):
            out[( "mod", k )].append( la_hit( pm, gmod, k ) ); out[( "fn", k )].append( la_hit( pf, gfn, k ) )
    return { key: 100.0 * sum( v ) / len( v ) for key, v in out.items() }, short

print()
print( "LocAgent-exact scoring (gold from edit_functions only; hit = min(k,|gold|) gold in top-k):" )
print( "| slice | N | file@5 | file@10 | mod@10 | mod@15 | fn@10 | fn@15 |" )
print( "|---|---|---|---|---|---|---|---|" )
for label, items in ( ( "all 560", inst ), ) + ( (
                      ( "tuning-split held-out", [ i for i in inst if tuning( i["repo"] ) == "heldout" ] ),
                      ( "tuning-split train", [ i for i in inst if tuning( i["repo"] ) == "train" ] ) ) if tuning else () ) + (
                      ( "current-salt held-out", [ i for i in inst if current( i["repo"] ) == "heldout" ] ),
                      ( "current-salt train", [ i for i in inst if current( i["repo"] ) == "train" ] ) ):
    s, short = la_scores( items )
    print( f"| {label} | {len(items)} | {p(s[('file',5)])} | {p(s[('file',10)])} | {p(s[('mod',10)])} | {p(s[('mod',15)])} | {p(s[('fn',10)])} | {p(s[('fn',15)])} |" + ( f" ({short} instances had <15 unique fn ids in the stored top-50 rows: a floor)" if short else "" ) )
def la_file10( i ):
    fr = side[i["instance_id"]]["arms"][0]["primary_file_ranks"]
    g = list( dict.fromkeys( e.split( ":", 1 )[0] for e in row_by[i["instance_id"]]["edit_functions"] if ":" in e ) )
    return sum( fr.get( f ) is not None and fr[f] < 10 for f in g ) == min( 10, len( g ) )
lo, hi = boot_ci( inst, la_file10 )
print( f"LocAgent-exact file@10, all 560: 95% repo-clustered CI [{lo:.1f}, {hi:.1f}]" )
