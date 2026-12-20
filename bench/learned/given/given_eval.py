#!/usr/bin/env python3
# given_eval.py — the learned --given on the binary's own dumps (given_dump_run.py), scored on the pgiven.py / Lgiven.py protocol.
#   given_eval.py check DUMPDIR                 C_for replay of the dump vs the binary's own C_for head (cfor_top), row for row
#   given_eval.py cv '<config json>' [DUMPDIR]  repo-grouped 5-fold CV on dev-A (folds sha256("fn073-cv\0"+repo) % 5)
#   given_eval.py look <frozen config file>     ONE dev-B look: train on all of dev-A, score dev-B (the config file must exist first)
# Protocol (P queries): a = the best-ranked gold fn row in the top-10 files, on issues whose top-10 files hold >= 2 gold functions; T = G - a;
#   the arm's pool order, a removed, first 10 distinct keys: pair recall@10 = |T ∩ top| / |T|; strict complete@10 = every t in T is in top and
#   in the top-10 files. Arms: for_order (the plain function rows), cfor (the binary's blend: the dump's cfor column), learned (the table,
#   fixed point, on C_for's best 80).
# LocBench (L queries): the answer the binary gives — a, then the arm's first 20 pool rows, then the plain rows in order — first 50 rows,
#   distinct keys, LocAgent la_hit fn@5 / fn@10 (lbscore.py); issues of the dump with no L anchor keep the plain answer.
# CIs: hist_common.paired (repo-clustered bootstrap, 2000 draws, seed 20261210).
import json, os, sys, time, datetime, collections
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import hist_common as HC                                   # sets COMPARE_ROWS to the dev rows
sys.path.insert( 0, os.environ.get( "GIVEN_BENCH", os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "given" ) ) )   # bench/given/train.py
import train as TR
import numpy as np
H = os.environ.get( "GIVEN_WORK" ) or os.path.join( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ), "given" )   # dumpA/, dumpB/, cv/, looks
lb = TR.lbscore

def keyrow( r ):            # a plain row [pos, path, canon, kind, name, line]
    return r[1] + ":" + lb.qual( r[1], r[4], r[2] )

def pool_keys( q, idx ):
    out = []
    for n in idx:
        k = q.keys[n]
        if k != q.a and k not in out: out.append( k )
    return out

def pscore( q, ks ):
    T = q.G - { q.a }; top = ks[:10]
    return dict( rec=len( T & set( top ) ) / len( T ), comp=float( all( t in top and t.split( ":", 1 )[0] in q.U for t in T ) ) )

def for_keys( q ):
    out = []
    for r in q.plain:
        if r[3] in ( "fn", "method" ):
            k = keyrow( r )
            if k != q.a and k not in out: out.append( k )
    return out

def answer_score( iid, d, q, head_idx ):
    """LocBench: the binary's answer rows (site, head, then the plain rows) → fn@5 / fn@10 over the first 50 rows' distinct keys"""
    _, _, gfn = lb.gold_of( iid )
    plain = sorted( d["plain"], key=lambda r: r[0] )
    if q is None:
        keys = [ keyrow( r ) for r in plain ]
    else:
        S = q.X3.shape[0]; sites = q.cfor_top[:S]                     # every site leads, in the order given
        moved = { ( q.path[n], q.line[n] ) for n in head_idx } | { ( r[0], r[4] ) for r in sites }
        skeys = [ r[0] + ":" + lb.qual( r[0], r[3], r[1] ) for r in sites ]
        keys = skeys + [ q.keys[n] for n in head_idx ] + [ keyrow( r ) for r in plain if ( r[1], r[5] ) not in moved ]
    pf = []
    for k in keys[:50]:
        if k not in pf: pf.append( k )
    return { "fn@5": lb.la_hit( pf, gfn, 5 ), "fn@10": lb.la_hit( pf, gfn, 10 ), "fn@1": lb.la_hit( pf, gfn, 1 ) }

def report( Q, I, names, orders, title ):
    """orders: {arm: f(q) -> pool row indices in placement order}"""
    L = [ f"## {title}", "" ]
    P = [ q for q in Q if "P" in q.kinds ]
    ids = [ q.iid for q in P ]
    S = { a: { q.iid: pscore( q, pool_keys( q, f( q ) ) ) for q in P } for a, f in orders.items() }
    S["for_order"] = { q.iid: pscore( q, for_keys( q ) ) for q in P }
    L += [ f"Protocol: n = {len( P )} P queries, {len( set( q.repo for q in P ) )} repos", "",
           "| arm | pair recall@10 | complete@10 | Δ complete@10 vs cfor [95% CI] | won/lost |", "|---|---|---|---|---|" ]
    if not ids: L.append( "| (no P query in this dump: no P rows) | | | | |" )
    for a in ( [ "for_order" ] + list( orders ) ) if ids else []:
        rec = 100.0 * sum( S[a][i]["rec"] for i in ids ) / len( ids )
        b, c, dd, lo, hi, w, l = TR_delta( S["cfor"], S[a], ids, "comp" )
        L.append( f"| {a} | {rec:.1f} | {c:.1f} | {dd:+.1f} [{lo:+.1f}, {hi:+.1f}] | {w}/{l} |" )
    def gb( q ): n = len( q.G ); return "2" if n == 2 else "3" if n == 3 else "4+"
    L += [ "", "| bucket | n | " + " | ".join( f"{a} c@10" for a in orders ) + " |", "|---|---|" + "---|" * len( orders ) ]
    for nm, fn in [ ( f"gold={g}", lambda q, g=g: gb( q ) == g ) for g in ( "2", "3", "4+" ) ] + \
                  [ ( b, lambda q, b=b: HC.bucket( q.iid ) == b ) for b in ( "all named", "some named", "none named" ) ]:
        s = [ q.iid for q in P if fn( q ) ]
        if s: L.append( f"| {nm} | {len( s )} | " + " | ".join( f"{100.0 * sum( S[a][i]['comp'] for i in s ) / len( s ):.1f}" for a in orders ) + " |" )
    # LocBench
    QL = { q.iid: q for q in Q if "L" in q.kinds }
    lids = sorted( I )
    LB = { "plain": { i: answer_score( i, I[i], None, [] ) for i in lids } }
    LB["pin"] = { i: answer_score( i, I[i], QL.get( i ), [] ) if i in QL else LB["plain"][i] for i in lids }
    for a, f in orders.items():
        LB[a] = { i: answer_score( i, I[i], QL[i], f( QL[i] )[:20] ) if i in QL else LB["plain"][i] for i in lids }
    L += [ "", f"LocBench-style: n = {len( lids )} dumped issues (>= 2 gold functions), {len( QL )} with an L anchor to pin", "",
           "| arm | fn@1 | fn@5 | fn@10 | Δ fn@10 vs cfor [95% CI] | won/lost | Δ fn@5 vs cfor [95% CI] |", "|---|---|---|---|---|---|---|" ]
    for a in LB:
        p = lambda m: 100.0 * sum( LB[a][i][m] for i in lids ) / len( lids )
        _, _, d10, lo, hi, w, l = TR_delta( LB["cfor"], LB[a], lids, "fn@10" )
        _, _, d5, lo5, hi5, _, _ = TR_delta( LB["cfor"], LB[a], lids, "fn@5" )
        L.append( f"| {a} | {p( 'fn@1' ):.2f} | {p( 'fn@5' ):.2f} | {p( 'fn@10' ):.2f} | {d10:+.2f} [{lo:+.2f}, {hi:+.2f}] | {w}/{l} | {d5:+.2f} [{lo5:+.2f}, {hi5:+.2f}] |" )
    return "\n".join( L ) + "\n", S, LB

def TR_delta( B, C, ids, m ):
    lo, hi = ( 0.0, 0.0 ) if B is C else HC.paired( { i: { m: float( B[i][m] ) } for i in ids }, { i: { m: float( C[i][m] ) } for i in ids }, ids, m )
    b = 100.0 * sum( float( B[i][m] ) for i in ids ) / len( ids ); c = 100.0 * sum( float( C[i][m] ) for i in ids ) / len( ids )
    won = sum( 1 for i in ids if float( C[i][m] ) > float( B[i][m] ) ); lost = sum( 1 for i in ids if float( C[i][m] ) < float( B[i][m] ) )
    return b, c, c - b, lo, hi, won, lost

def check( Q, names, fl=None ):
    ok = bad = 0; ex = []
    for q in Q:
        o = ( TR.learned_order( q, fl, names ) if fl else TR.cfor_order( q, names ) )[:20]
        want = [ ( q.path[n], q.line[n] ) for n in o ]
        S = q.X3.shape[0]
        got = [ ( r[0], r[4] ) for r in q.cfor_top[S:S + len( want )] ]
        site_ok = q.cfor_top and q.a == q.cfor_top[0][0] + ":" + lb.qual( q.cfor_top[0][0], q.cfor_top[0][3], q.cfor_top[0][1] )
        if got == want and site_ok: ok += 1
        else:
            bad += 1
            if len( ex ) < 5: ex.append( ( q.iid, q.a, site_ok, got[:3], want[:3] ) )
    return ok, bad, ex, sum( 1 for q in Q if q.X3.shape[0] > 1 )

def splits_of( models, names ):
    c = collections.Counter()
    for fl in models:
        for f in fl[0]: c[names[f]] += 1
    t = sum( c.values() ) or 1
    return ", ".join( f"{n} {100 * v / t:.1f}%" for n, v in c.most_common() )

def main():
    mode = sys.argv[1]
    if mode == "check":
        Q, I, names = TR.load( sys.argv[2] ); fl = TR.read( sys.argv[3] ) if len( sys.argv ) > 3 else None
        ok, bad, ex, multi = check( Q, names, fl )
        print( f"{'table ' + sys.argv[3] if fl else 'C_for'} replay vs the binary's head: {ok} of {ok + bad} queries agree row for row (first 20) with the site at row 1; disagree {bad}; {multi} queries have 2+ sites" )
        for e in ex: print( "  ", e )
        if bad: sys.exit( 1 )
        return
    if mode == "cv":
        cfg = json.loads( sys.argv[2] ); dd = sys.argv[3] if len( sys.argv ) > 3 else H + "/dumpA"
        Q, I, names = TR.load( dd ); t0 = time.time(); fls = {}
        for k in range( 5 ):
            fls[k] = TR.flat( TR.fit( [ q for q in Q if q.fold != k ], cfg, names ) )
        orders = { "cfor": lambda q: TR.cfor_order( q, names ), "learned": lambda q: TR.learned_order( q, fls[q.fold], names, cfg.get( "prune", 80 ) ) }
        txt, _, _ = report( Q, I, names, orders, f"dev-A repo-grouped CV {json.dumps( cfg )} ({time.time() - t0:.0f}s)" )
        print( txt ); print( "split share: " + splits_of( fls.values(), names ) )
        return
    if mode == "look":
        cfgf = sys.argv[2]; cfg = json.load( open( cfgf ) )
        QA, _, names = TR.load( H + "/dumpA" ); QB, IB, namesB = TR.load( H + "/dumpB" ); assert names == namesB
        m = TR.fit( QA, cfg, names ); TR.write( m, cfgf + ".model.txt", len( names ) ); fl = TR.flat( m )
        orders = { "cfor": lambda q: TR.cfor_order( q, names ), "learned": lambda q: TR.learned_order( q, fl, names, cfg.get( "prune", 80 ) ) }
        txt, S, LB = report( QB, IB, names, orders, f"dev-B LOOK {datetime.date.today()} config file {cfgf}: {json.dumps( cfg )}" )
        print( txt ); print( "split share: " + splits_of( [ fl ], names ) )

if __name__ == "__main__":
    main()
