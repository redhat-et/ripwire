#!/usr/bin/env python3
# ltr_cascade.py — can a deep head (R = 200) add its deep gold to the top 10 without displacing the gold a shallow head (R = 50) keeps?
# Offline, on one split, from two tables: SHALLOW (its order is the base) and DEEP (its scores judge the rows of rank 51..200 against the
# base's top 10). Every check works on the first 10 distinct ids (fn@10's list); "deep" = a row ranked past SHALLOW's R before the pass.
#   diag              for each gold function the deep table's top 10 lost: the rows that took its place (pre-rerank rank, deep or not, same
#                     file as the gold, same file as the base's top row) and, per feature, the standardized mean difference displacer vs
#                     lost gold; plus how much of each side's DEEP score is the residual start (rank_log x -2) and how much the trees
#   margin M,...      admit deep rows best-first (DEEP score) while one beats the base's weakest top-10 row (by DEEP score) by more than M
#   protect K,...     keep the base's first K ids; the other 10 - K slots go to the best of the base's remaining head and the deep rows (by
#                     DEEP score)
#   relate M,...      margin, but a deep row is admitted only if it is linked to the pre-rerank top five: a direct call (hop_top5 = 1), the
#                     top row's class (same_scope_top1), or a name twin (its leaf name is a top-five row's in another file)
# Each admission check reports, per language: deep rows admitted, how many are gold, gold displaced, fn@10 base -> after (net).
#   ltr_cascade.py SPLIT SHALLOW.json DEEP.json diag|margin=0,1,2|protect=7,8,9|relate=0,1 [--langs=...]
import sys, collections
import numpy as np
import ltr_data
from ltr_eval import load_model, predict, rerank, MIN_CHARS
from pool_eval import la_hit
from pool_feats import leaf   # path:qual -> the name after the last . or :

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
SPLIT, SH, DP = ARGS[0], load_model( ARGS[1] ), load_model( ARGS[2] )
USE = OPT.get( "langs", ",".join( ltr_data.LANGS ) ).split( "," )
UNIT = float( 1 << 20 )

def ids_of( inst, rows, n=10 ):
    """the first n distinct ids of a row sequence's first 50 rows (ltr_eval.metrics' fn list), with the row that first carries each"""
    out = {}
    for r in rows[:50]:
        if inst["mid"][r] not in out: out[inst["mid"][r]] = int( r )
        if len( out ) == n: break
    return out

_PREP = {}
def prepare( inst ):
    """the base order, the deep table's scores (score units), and the deep head rows (computed once per issue)"""
    k = inst["lang"] + ":" + inst["iid"]
    if k not in _PREP: _PREP[k] = _prepare( inst )
    return _PREP[k]

def _prepare( inst ):
    base = rerank( inst, predict( SH, inst["X"] ), SH["R"] )
    s = predict( DP, inst["X"] ) / UNIT
    deep = [ int( r ) for r in np.flatnonzero( inst["head"] )[: DP["R"]] if inst["rank"][r] > SH["R"] ]
    return base, s, sorted( deep, key=lambda r: ( -s[r], r ) )

def linked( inst, r, names ):
    f = NAMES
    return ( inst["X"][r, f.index( "hop_top5" )] == 1 or inst["X"][r, f.index( "same_scope_top1" )] == 1
             or leaf( inst["mid"][r] ) in names.get( "leaf", set() ) and inst["path"][r] not in names.get( "paths", set() ) )

def admit( inst, top, s, deep, margin, gate=None ):
    """margin cascade: top is the base's {id: row}; returns the new {id: row} and the admitted deep rows"""
    top = dict( top ); got = []
    for d in deep:
        if inst["mid"][d] in top: continue
        if gate is not None and not gate( d ): continue
        weakest = min( top, key=lambda k: ( s[top[k]], -top[k] ) )
        if s[d] - s[top[weakest]] <= margin: break
        del top[weakest]; top[inst["mid"][d]] = d; got.append( d )
    return top, got

def protect( inst, base, s, deep, k ):
    top = ids_of( inst, base, k )
    rest = [ int( r ) for r in base if inst["head"][r] and inst["mid"][r] not in top ][: SH["R"]] + deep
    for r in sorted( rest, key=lambda r: ( -s[r], r ) ):
        if len( top ) == 10: break
        if inst["mid"][r] not in top: top[inst["mid"][r]] = r
    return top, [ r for r in top.values() if inst["rank"][r] > SH["R"] ]

def run_admission( kind, values ):
    print( f"| {kind} | language | issues | deep rows admitted | of them gold | gold displaced | fn@10 base | fn@10 after | net |" )
    print( "|---|---|---|---|---|---|---|---|---|" )
    for v in values:
        tot = collections.Counter()
        for lang in USE + [ "9 langs" ]:
            if lang == "9 langs": c = tot
            else:
                c = collections.Counter()
                for inst in DATA[lang]:
                    if not inst["gfn"]: continue
                    c["issues"] += 1
                    base, s, deep = prepare( inst )
                    top0 = ids_of( inst, base )
                    g = set( inst["gfn"] )
                    c["fn10_base"] += la_hit( list( top0 ), inst["gfn"], 10 )
                    if inst["chars"] < MIN_CHARS:
                        c["fn10_after"] += la_hit( list( top0 ), inst["gfn"], 10 ); continue
                    if kind == "protect": top, got = protect( inst, base, s, deep, int( v ) )
                    elif kind == "margin": top, got = admit( inst, top0, s, deep, float( v ) )
                    else:
                        t5 = ids_of( inst, sorted( range( len( inst["rank"] ) ), key=lambda r: inst["rank"][r] ), 5 )
                        names = dict( leaf={ leaf( k ) for k in t5 }, paths={ inst["path"][r] for r in t5.values() } )
                        top, got = admit( inst, top0, s, deep, float( v ), gate=lambda d: linked( inst, d, names ) )
                    c["admitted"] += len( got ); c["admitted_gold"] += sum( 1 for d in got if inst["mid"][d] in g )
                    c["displaced"] += sum( 1 for k in top0 if k in g and k not in top )
                    c["fn10_after"] += la_hit( list( top ), inst["gfn"], 10 )
                tot.update( c )
            n = max( c["issues"], 1 )
            print( f"| {kind} {v} | {lang} | {c['issues']} | {c['admitted']} | {c['admitted_gold']} | {c['displaced']} | "
                   f"{100.0 * c['fn10_base'] / n:.1f} | {100.0 * c['fn10_after'] / n:.1f} | {100.0 * ( c['fn10_after'] - c['fn10_base'] ) / n:+.2f} |", flush=True )

def diag():
    disp, lost, rows = [], [], collections.Counter()
    start = lambda inst, r: -2.0 * float( inst["X"][r, NAMES.index( "rank_log" )] )
    parts = collections.defaultdict( list )
    for lang in USE:
        for inst in DATA[lang]:
            if not inst["gfn"] or inst["chars"] < MIN_CHARS: continue
            base, s, _ = prepare( inst )
            ta = ids_of( inst, base )
            tb = ids_of( inst, rerank( inst, s, DP["R"] ) )
            g = set( inst["gfn"] )
            gone = [ k for k in ta if k in g and k not in tb ]
            if not gone: continue
            newc = [ k for k in tb if k not in ta ]
            top_path = inst["path"][int( base[0] )]
            for k in gone:
                lost.append( inst["X"][ta[k]] ); parts["lost start"].append( start( inst, ta[k] ) ); parts["lost trees"].append( s[ta[k]] - start( inst, ta[k] ) )
            for k in newc:
                r = tb[k]
                disp.append( inst["X"][r] ); parts["displacer start"].append( start( inst, r ) ); parts["displacer trees"].append( s[r] - start( inst, r ) )
                rows["displacers"] += 1; rows["deep"] += inst["rank"][r] > SH["R"]; rows["gold"] += k in g
                rows["same file as a lost gold"] += any( inst["path"][r] == k2.split( ":", 1 )[0] for k2 in gone )
                rows["same file as the base top row"] += inst["path"][r] == top_path
                rows[f"lang {lang}"] += 1
            rows["lost gold"] += len( gone )
    if not lost:
        print( "no gold function left the deep table's top 10: nothing to compare" )
        return
    D, L = np.array( disp, dtype=np.float64 ), np.array( lost, dtype=np.float64 )
    print( "| count | n |\n|---|---|\n" + "\n".join( f"| {k} | {v} |" for k, v in rows.items() ) )
    print( "\n| DEEP score part | lost gold (mean) | displacer (mean) |\n|---|---|---|" )
    for p in ( "start", "trees" ):
        print( f"| {p} | {np.mean( parts['lost ' + p] ):+.2f} | {np.mean( parts['displacer ' + p] ):+.2f} |" )
    sd = np.sqrt( ( D.var( axis=0 ) + L.var( axis=0 ) ) / 2 ) + 1e-12
    smd = ( D.mean( axis=0 ) - L.mean( axis=0 ) ) / sd
    print( "\n| feature | displacer mean | lost gold mean | standardized difference |\n|---|---|---|---|" )
    for f in np.argsort( -np.abs( smd ) )[:15]:
        print( f"| {NAMES[f]} | {D[:, f].mean():.3f} | {L[:, f].mean():.3f} | {smd[f]:+.2f} |" )

DATA = { l: [ i for i in ltr_data.load( l )["inst"] if i["split"] == SPLIT ] for l in USE }
NAMES = ltr_data.load( USE[0] )["names"]
for a in ARGS[3:]:
    if a == "diag": diag()
    else:
        kind, vals = a.split( "=", 1 )
        run_admission( kind, vals.split( "," ) )
    print()
