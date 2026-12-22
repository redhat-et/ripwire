#!/usr/bin/env python3
# ifm_screen.py — the screens of bench/learned/INPUTS_FROM_MISSES.md for ifm_signals.py's six inputs. Tune designs, dev-A screens.
#   ifm_screen.py auc    SPLIT OUT.json            (c)  residual AUC inside the stage-2 block, and over the first 200 rows
#   ifm_screen.py linfit OUT_W.json                (e)  tune: the weight w of  -ln(1+place) + w*signal  with the best tune fn@10
#   ifm_screen.py lin    W.json OUT.json           (e)  dev-A: fn@10 of that order against the final order
#   ifm_screen.py s2oof  OUT.json                  (d)  tune, design only: the same tables out of fold (5 repo folds, fn073-cv)
#   ifm_screen.py s2fit  OUTDIR                    (d)  tune: a stage-2 table on the 22 shipped columns, and one per added signal
#   ifm_screen.py s2     OUTDIR OUT.json           (d)  dev-A: fn@10 of each table against the 22-column refit
# --body=SRC (ifm_fetch.py's output): only the instances whose block files were fetched, with ifm_body.py's three signals added.
# SPLIT is tune or devA (ifm_data refuses any other). Sets: every set of that split the re-dump holds, or --sets=a,b.
# Candidates of an instance: the first 200 rows of the first-pass order plus the stage-2 block's rows; a signal's document
# frequencies are counted over them. "final" is the order after the shipped stage-2 table, replayed promote-only.
# CIs: repo-clustered bootstrap, B 2000, seed 20261210 (pool_eval.paired's draws); fn@10 deltas are paired.
import os, sys, json, math, pickle, random, collections
import numpy as np
import ifm_data as D, ifm_signals as S

HERE = os.path.dirname( os.path.abspath( __file__ ) )
WORK = os.environ.get( "IFM_WORK", "" )
FMC = ( "fn", "method", "cls" )
GRID = ( 0.25, 0.5, 1.0, 2.0, 4.0 )
NB, SEED, BASE_F, TREES = 2000, 20261210, 22, 100
TUNE = [ *D.LANGS, "ruby_r2_tune", "java_r2_tune", "rust_r2_tune", "cpp_r2_tune", "py2_tune", "lb_tune" ]
DEVA = [ *D.LANGS, "ruby_r2_devA", "java_r2_devA", "rust_r2_devA", "cpp_r2_devA", "py2_devA", "lb_devA" ]

def compact( inst ):
    """keep the candidates only (first 200 first-pass rows + block rows), re-indexed in first-pass order; add gold flags and signals"""
    ext = inst["ext"]; keep = set( range( min( 200, len( ext ) ) ) ); blk = []
    if inst["key"] is not None:
        pos = collections.defaultdict( list )
        for j, x in enumerate( ext ): pos[( x[1], x[6], x[2] )].append( j )
        used = set()
        for k in inst["key"]:
            j = next( ( j for j in pos.get( k, () ) if j not in used ), None )
            if j is not None: used.add( j )
            blk.append( j )
        keep |= used
    order = sorted( keep ); new = { j: n for n, j in enumerate( order ) }
    inst["ext"] = [ ext[j] for j in order ]
    inst["blk"] = [ new[j] if j is not None else None for j in blk ]          # block row -> candidate index
    inst["final"] = D.final_order( inst["ext"], inst["X"], inst["key"], inst["names"], inst["sc"] )
    inst["_g"] = set( inst["gold"] )
    inst["isg"] = [ D.is_gold( inst, x ) for x in inst["ext"] ]
    inst["sig"] = { s: np.array( v, dtype=np.float32 ) for s, v in S.signals( inst, list( range( len( inst["ext"] ) ) ) ).items() }
    inst["ngold"] = max( len( inst["gold"] ), len( inst["gspans"] ) )
    for k in ( "_iss", "sc" ): inst.pop( k, None )
    return inst

def load( split, sets=None ):
    D.EXT_CUT = 3000
    out = []
    for s in sets or ( TUNE if split == "tune" else DEVA ):
        f = os.path.join( WORK, "cache", f"{split}_{s}.pkl" )
        if os.path.exists( f ): out += pickle.load( open( f, "rb" ) ); continue
        I = D.load( [ s ], split )
        if not I: print( f"# {s}: no {split} rows in the re-dump", file=sys.stderr ); continue
        I = [ compact( i ) for i in I ]
        os.makedirs( os.path.dirname( f ), exist_ok=True )
        with open( f + f".{os.getpid()}.tmp", "wb" ) as fh: pickle.dump( I, fh )
        os.replace( f + f".{os.getpid()}.tmp", f )
        out += I
    return out

def add_body( I, split, src ):
    """the instances whose block files ifm_fetch.py read (SRC/<set>/<iid>.json.gz), with ifm_body's signals added per candidate"""
    import gzip, ifm_body as B
    cf = os.path.join( WORK, "cache", f"body_{split}.pkl" ); C = pickle.load( open( cf, "rb" ) ) if os.path.exists( cf ) else {}; out, new = [], 0
    for i in I:
        f = os.path.join( src, i["set"], i["iid"].replace( "/", "__" ) + ".json.gz" )
        if i["key"] is None or not os.path.exists( f ): continue
        k = ( i["set"], i["iid"] )
        if k not in C:
            C[k] = B.body_signals( i, json.load( gzip.open( f, "rt" ) ), S.Issue( i["task"] ) ); new += 1
        for s, v in C[k].items():
            a = np.full( len( i["ext"] ), 0.5 if s == "body_prose" else 0.0, dtype=np.float32 )
            for j, x in zip( i["blk"], v ):
                if j is not None: a[j] = x
            i["sig"][s] = a
        out.append( i )
    if new:
        with open( cf + f".{os.getpid()}.tmp", "wb" ) as fh: pickle.dump( C, fh )
        os.replace( cf + f".{os.getpid()}.tmp", cf )
    return out

def fn10( inst, order ):
    """LocAgent's fn@10: min(10, |gold|) gold functions among the first 10 distinct functions"""
    if not inst["ngold"]: return None
    seen, found = [], set()
    for j in order[:50]:
        x = inst["ext"][j]; q = D.fn_key( inst, x ); sp = ( x[1], x[6] ) in inst["gspans"]
        k = "@" + x[1] + ":" + str( x[6] ) if sp else q
        if k in seen: continue
        if len( seen ) == 10: break
        seen.append( k )
        if inst["isg"][j]: found.add( q if q in inst["_g"] else inst["gspans"][( x[1], x[6] )][0] )
    return len( found ) == min( 10, inst["ngold"] )

def draws( repos ):
    rnd = random.Random( SEED ); cnt = np.zeros( ( NB, len( repos ) ) )
    for t in range( NB ):
        for _ in repos: cnt[t, rnd.randrange( len( repos ) )] += 1
    return cnt

def auc_ci( pairs ):
    """[(repo, gold value, competitor value)] -> (pairs, auc, lo, hi), pooled over pairs"""
    if not pairs: return 0, None, None, None
    by = collections.defaultdict( lambda: [ 0, 0.0 ] )
    for r, g, c in pairs: v = by[r]; v[0] += 1; v[1] += 1.0 if g > c else ( 0.5 if g == c else 0.0 )
    repos = sorted( by ); cnt = draws( repos )
    n = np.array( [ by[r][0] for r in repos ], float ); s = np.array( [ by[r][1] for r in repos ] )
    den = cnt @ n; ok = den > 0; vals = np.sort( ( cnt @ s )[ok] / den[ok] )
    return len( pairs ), float( s.sum() / n.sum() ), float( vals[int( 0.025 * len( vals ) )] ), float( vals[int( 0.975 * len( vals ) ) - 1] )

def paired( items ):
    """[(repo, base 0/1, cand 0/1)] -> (n, base %, cand %, delta, lo, hi, won, lost)"""
    by = collections.defaultdict( lambda: [ 0, 0.0, 0.0 ] )
    for r, b, c in items: v = by[r]; v[0] += 1; v[1] += b; v[2] += c
    repos = sorted( by ); cnt = draws( repos )
    nb = np.array( [ by[r][0] for r in repos ], float ); sb = np.array( [ by[r][1] for r in repos ] ); sc = np.array( [ by[r][2] for r in repos ] )
    den = cnt @ nb; ok = den > 0; vals = np.sort( 100.0 * ( cnt @ sc - cnt @ sb )[ok] / den[ok] ); n = len( items )
    return ( n, 100.0 * sb.sum() / n, 100.0 * sc.sum() / n, 100.0 * ( sc.sum() - sb.sum() ) / n, float( vals[int( 0.025 * len( vals ) )] ),
             float( vals[int( 0.975 * len( vals ) ) - 1] ), sum( 1 for _, x, y in items if y > x ), sum( 1 for _, x, y in items if y < x ) )

def pairs_of( inst, sig, wide ):
    """(gold row, competitor) pairs: a fn/method/cls row the final order places above the gold row, in its file or in the first 10"""
    fin = inst["final"][:200]; ext = inst["ext"]; blk = set( j for j in inst["blk"] if j is not None ); out, seen = [], set()
    for p, j in enumerate( fin ):
        if not inst["isg"][j]: continue
        k = D.fn_key( inst, ext[j] )
        if k in seen: continue
        seen.add( k )
        if not wide and j not in blk: continue
        for p2 in range( p ):
            j2 = fin[p2]
            if inst["isg"][j2] or ext[j2][4] not in FMC or ( not wide and j2 not in blk ): continue
            if p2 < 10 or ext[j2][1] == ext[j][1]: out.append( ( inst["repo"], float( sig[j] ), float( sig[j2] ) ) )
    return out

NAMES = list( S.SIGS )
def get( split, sets, src ):
    I = load( split, sets )
    if src:
        import ifm_body as B
        I = add_body( I, split, src ); NAMES[:] = list( S.SIGS ) + list( B.SIGS )
    return I

def groups( I ):
    return { "all": I, "python": [ i for i in I if i["lang"] == "python" ], "non-python": [ i for i in I if i["lang"] != "python" ] }

def cmd_auc( split, outp, sets, src=None ):
    I = get( split, sets, src ); res = dict( split=split, n=len( I ), sets=collections.Counter( i["set"] for i in I ), auc={} )
    for g, G in groups( I ).items():
        for s in NAMES:
            for wide in ( False, True ):
                P = [ p for i in G for p in pairs_of( i, i["sig"][s], wide ) ]
                Pf = [ p for p in P if p[1] != p[2] ]
                res["auc"][f"{g}|{s}|{'wide' if wide else 'block'}"] = dict( all=auc_ci( P ), untied=auc_ci( Pf ), untied_share=len( Pf ) / max( 1, len( P ) ) )
    json.dump( res, open( outp, "w" ), indent=1 )
    print( f"# {split}: {len( I )} instances {dict( res['sets'] )}" )
    for g in ( "all", "python", "non-python" ):
        print( f"\n| {g}: signal | block AUC [CI] (pairs) | untied pairs % : AUC [CI] | first-200 AUC [CI] (pairs) | untied % : AUC [CI] |\n|---|---|---|---|---|" )
        for s in NAMES:
            c = []
            for w in ( "block", "wide" ):
                r = res["auc"][f"{g}|{s}|{w}"]; n, a, lo, hi = r["all"]; _, a2, lo2, hi2 = r["untied"]
                if not n: c += [ "-", "-" ]; continue
                c.append( f"{a:.3f} [{lo:.3f}, {hi:.3f}] ({n})" )
                c.append( f"{100 * r['untied_share']:.0f} : " + ( f"{a2:.3f} [{lo2:.3f}, {hi2:.3f}]" if a2 is not None else "-" ) )
            print( f"| {s} | " + " | ".join( c ) + " |" )

def lin_order( inst, s, w ):
    fin = inst["final"][:200]; v = inst["sig"][s]
    return [ fin[p] for p in sorted( range( len( fin ) ), key=lambda p: ( math.log( 1 + p ) - w * float( v[fin[p]] ), p ) ) ]

def lin_items( I, s, w ):
    out = []
    for i in I:
        b = fn10( i, i["final"] )
        if b is not None: out.append( ( i["repo"], float( b ), float( fn10( i, lin_order( i, s, w ) ) ) ) )
    return out

def cmd_linfit( outp, sets, src=None ):
    I = get( "tune", sets, src ); W = {}
    for s in NAMES:
        best = ( 0.0, 0.0 )
        for w in GRID:
            n, b, c, d, lo, hi, won, lost = paired( lin_items( I, s, w ) )
            print( f"# tune {s} w={w}: fn@10 {b:.2f} -> {c:.2f} ({d:+.2f}) [{lo:+.2f}, {hi:+.2f}] {won}/{lost}", flush=True )
            if d > best[0] + 1e-9: best = ( d, w )
        W[s] = best[1]
    json.dump( dict( n=len( I ), w=W ), open( outp, "w" ), indent=1 ); print( "# chosen", W )

def report( label, items_by_group ):
    for g, it in items_by_group.items():
        if not it: continue
        n, b, c, d, lo, hi, won, lost = paired( it )
        print( f"| {label} | {g} | {n} | {b:.2f} | {c:.2f} | {d:+.2f} | [{lo:+.2f}, {hi:+.2f}] | {won}/{lost} |" )
    return { g: paired( it ) for g, it in items_by_group.items() if it }

def cmd_lin( wp, outp, sets, src=None ):
    W = json.load( open( wp ) )["w"]; I = get( "devA", sets, src ); res = {}
    print( f"# devA: {len( I )} instances\n| signal (w) | group | n | final fn@10 | with signal | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
    for s in W:
        if W[s] == 0: print( f"| {s} (no tune gain at any w) | | | | | | | |" ); res[s] = None; continue
        res[s] = report( f"{s} ({W[s]})", { g: lin_items( G, s, W[s] ) for g, G in groups( I ).items() } )
    json.dump( dict( n=len( I ), w=W, res=res ), open( outp, "w" ), indent=1 )

def s2_rows( inst, extra ):
    """(X: the 22 shipped columns + the extra signals, y) over the block rows"""
    X = inst["X"][:, :BASE_F]; bl = inst["blk"]
    cols = [ np.array( [ inst["sig"][s][j] if j is not None else 0.0 for j in bl ], dtype=np.float32 ) for s in extra ]
    y = np.array( [ 1 if ( j is not None and inst["isg"][j] ) or ( k[0], k[1] ) in inst["gspans"] else 0 for j, k in zip( bl, inst["key"] ) ] )
    return ( np.column_stack( [ X ] + cols ).astype( np.float32 ) if cols else X.astype( np.float32 ) ), y

def arms(): return [ () ] + [ ( s, ) for s in NAMES ] + [ tuple( NAMES ) ]
def arm_name( a ): return "base22" if not a else ( "all" if len( a ) > 1 else a[0] )

def cmd_s2fit( outd, sets, src=None ):
    sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
    import pool_fit
    I = [ i for i in get( "tune", sets, src ) if i["X"] is not None ]; os.makedirs( outd, exist_ok=True )
    for a in arms():
        f = os.path.join( outd, arm_name( a ) + ".pkl" )
        if os.path.exists( f ): continue
        pickle.dump( fit_arm( I, a ), open( f, "wb" ) ); print( f"# fitted {arm_name( a )} on {len( I )} tune instances", flush=True )

def fit_arm( I, a ):
    import pool_fit
    train = []
    for i in I:
        X, y = s2_rows( i, a )
        if y.sum() and len( y ) > y.sum(): train.append( dict( X=X, y=y, lang=i["lang"] ) )
    return pool_fit.fit( train, (), TREES, pool_fit.FitCfg() )[0]

def cmd_s2oof( outp, sets, src=None ):
    """tune only: each arm fitted on four of the five repo folds (fn073-cv) and replayed on the fifth; fn@10 against base22's out-of-fold order"""
    import hashlib
    sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
    I = [ i for i in get( "tune", sets, src ) if i["ngold"] ]
    fold = lambda i: int( hashlib.sha256( ( "fn073-cv\0" + i["repo"] ).encode() ).hexdigest(), 16 ) % 5
    hit = collections.defaultdict( dict )
    for a in arms():
        for f in range( 5 ):
            m = fit_arm( [ i for i in I if fold( i ) != f and i["X"] is not None ], a )
            for i in I:
                if fold( i ) == f: hit[arm_name( a )][i["iid"]] = float( s2_fn10( i, m, a ) )
        print( f"# out-of-fold {arm_name( a )} done", file=sys.stderr, flush=True )
    res = {}
    print( f"# tune, out of fold: {len( I )} instances\n| table | group | n | base22 fn@10 | with column | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
    for a in arms()[1:]:
        res[arm_name( a )] = report( "base22 + " + arm_name( a ), { g: [ ( i["repo"], hit["base22"][i["iid"]], hit[arm_name( a )][i["iid"]] ) for i in G ] for g, G in groups( I ).items() } )
    json.dump( dict( n=len( I ), res=res ), open( outp, "w" ), indent=1 )

def s2_fn10( inst, m, a ):
    if inst["X"] is None: return fn10( inst, inst["final"] )
    X, _ = s2_rows( inst, a )
    return fn10( inst, D.final_order( inst["ext"], inst["X"], inst["key"], inst["names"], m.predict( X ) ) )

def cmd_s2( outd, outp, sets, split="devA", src=None ):
    sys.path.insert( 0, os.path.join( HERE, "..", "..", "ltr" ) )
    I = [ i for i in get( split, sets, src ) if i["ngold"] ]; M = { arm_name( a ): pickle.load( open( os.path.join( outd, arm_name( a ) + ".pkl" ), "rb" ) ) for a in arms() }
    base = { i["iid"]: float( s2_fn10( i, M["base22"], () ) ) for i in I }; res = {}
    print( f"# {split}: {len( I )} instances\n| table | group | n | base22 fn@10 | with column | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
    res["shipped vs base22"] = report( "shipped table (final)", { g: [ ( i["repo"], base[i["iid"]], float( fn10( i, i["final"] ) ) ) for i in G ] for g, G in groups( I ).items() } )
    for a in arms()[1:]:
        res[arm_name( a )] = report( "base22 + " + arm_name( a ), { g: [ ( i["repo"], base[i["iid"]], float( s2_fn10( i, M[arm_name( a )], a ) ) ) for i in G ] for g, G in groups( I ).items() } )
    json.dump( dict( n=len( I ), res=res ), open( outp, "w" ), indent=1 )

if __name__ == "__main__":
    A = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]; O = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) )
    sets = O["sets"].split( "," ) if "sets" in O else None
    src = O.get( "body" )
    if A[0] == "auc": cmd_auc( A[1], A[2], sets, src )
    elif A[0] == "linfit": cmd_linfit( A[1], sets, src )
    elif A[0] == "lin": cmd_lin( A[1], A[2], sets, src )
    elif A[0] == "s2fit": cmd_s2fit( A[1], sets, src )
    elif A[0] == "s2oof": cmd_s2oof( A[1], sets, src )
    elif A[0] == "s2": cmd_s2( A[1], A[2], sets, O.get( "split", "devA" ), src )
