#!/usr/bin/env python3
# score_nonpy.py — Task 1 scoring. LocAgent-exact (eval/compare.py la_hit): a hit@k when min(k, |gold|) gold items lie in the first k
# of the arm's de-duplicated prediction list — files: distinct paths in candidate order; functions: distinct (path, canonical id) over
# ALL candidate rows in order (as compare.py's `top` list: every row kind takes a slot). Gold files = the fix patch's non-added files of
# the language family that ripwire indexed; gold functions = the outermost fn/method spans (run_nonpy.py gold_functions).
# --given (D, E): multi-function issues (>= 2 gold functions) with a ranked gold function in arm C; anchor = that best-ranked one;
# rows = the answer's fn/method rows in order with the anchor left out; complete@10 strict = every remaining gold function in the first
# 10 such rows; rec@10 = the fraction of them there.
# Paired deltas C-A, C-B, E-D with a repo-clustered percentile bootstrap (2,000 draws, seed 20261216): each draw resamples repos with
# replacement (within the language for a per-language row; over all repos for "all") and takes the mean of the per-issue differences.
#   score_nonpy.py [out-dir] > NONPY_TABLES.md
import json, glob, os, sys, collections, random
OUT = sys.argv[1] if len( sys.argv ) > 1 else os.path.join( os.path.join( os.environ.get( "LEARNED_MULTISWE" ) or os.path.join( os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) ), "multiswe" ), "" ), "out" )
R = [ json.load( open( f ) ) for f in sorted( glob.glob( OUT + "/*.json" ) ) ]
LANGS = [ "c", "cpp", "go", "java", "js", "ts", "rust" ]

def la( ranks, k ):
    if not ranks: return None
    return float( sum( 1 for r in ranks if r is not None and r < k ) == min( k, len( ranks ) ) )

M = {}   # iid -> metric -> value
for r in R:
    if "skip" in r: continue
    m = {}
    for a in "ABC":
        fr, gr = r[a]["file_ranks"], r[a]["fn_ranks"]
        m[f"{a}.file@1"] = la( fr, 1 ); m[f"{a}.file@10"] = la( fr, 10 )
        for k in ( 1, 5, 10 ): m[f"{a}.fn@{k}"] = la( gr, k ) if gr else None
    g = r.get( "given" )
    if g and "rem_ranks" in g.get( "D", {} ) and "rem_ranks" in g.get( "E", {} ):
        for a in "DE":
            rr = g[a]["rem_ranks"]
            m[f"{a}.complete@10"] = float( all( x is not None and x < 10 for x in rr ) )
            m[f"{a}.rec@10"] = sum( 1 for x in rr if x is not None and x < 10 ) / len( rr )
            m[f"{a}.led"] = float( g[a]["led"] )
    M[r["instance_id"]] = m
info = { r["instance_id"]: r for r in R }

def boot( ids, f, nb=2000, seed=20261216 ):
    # f(iid) -> value or None; returns (mean, lo, hi, n, nrepos)
    ids = [ i for i in ids if f( i ) is not None ]
    if not ids: return None
    by = collections.defaultdict( list )
    for i in ids: by[info[i]["repo"]].append( f( i ) )
    repos = sorted( by ); rnd = random.Random( seed ); vals = []
    for _ in range( nb ):
        s = n = 0
        for _ in repos:
            v = by[repos[rnd.randrange( len( repos ) )]]; s += sum( v ); n += len( v )
        vals.append( s / n )
    vals.sort()
    mean = sum( f( i ) for i in ids ) / len( ids )
    return 100 * mean, 100 * vals[int( 0.025 * nb )], 100 * vals[int( 0.975 * nb ) - 1], len( ids ), len( repos )

def verdict( lo, hi ):
    if hi < 0: return "HARM"
    if lo > 0: return "helps"
    return "neutral"

groups = [ ( l, [ i for i in M if info[i]["lang"] == l ] ) for l in LANGS ] + [ ( "all", list( M ) ) ]
print( "## Data" )
tot = collections.Counter(); sk = collections.Counter()
for r in R:
    tot[r["lang"]] += 1
    if "skip" in r: sk[( r["lang"], r["skip"][:40] )] += 1
print( f"instances run: {len( R )}; scored: {len( M )}; skipped: {dict( sk )}" )
print()
print( "| lang | scored | repos | with gold fn | multi-fn (D/E) | task >= 200 chars | LTR moved top-50 (A!=B) | stage 2 moved top-50 (B!=C) |" )
print( "|---|---|---|---|---|---|---|---|" )
for l, ids in groups:
    if not ids: continue
    n = len( ids ); rep = len( { info[i]["repo"] for i in ids } )
    gf = sum( 1 for i in ids if M[i].get( "A.fn@1" ) is not None ); de = sum( 1 for i in ids if "D.complete@10" in M[i] )
    q200 = sum( 1 for i in ids if info[i]["qlen"] >= 200 ); ab = sum( 1 for i in ids if info[i]["fire"]["diff_AB"] ); bc = sum( 1 for i in ids if info[i]["fire"]["diff_BC"] )
    print( f"| {l} | {n} | {rep} | {gf} | {de} | {100*q200/n:.0f}% ({q200}) | {100*ab/n:.0f}% ({ab}) | {100*bc/n:.0f}% ({bc}) |" )
print()
print( "## Absolute rates (LocAgent-exact, %)" )
print( "| lang | metric | A off | B LTR | C LTR+s2 | n |" )
print( "|---|---|---|---|---|---|" )
for l, ids in groups:
    for met in ( "file@1", "file@10", "fn@1", "fn@5", "fn@10" ):
        v = [ M[i][f"{a}.{met}"] for a in "ABC" for i in ids if M[i].get( f"{a}.{met}" ) is not None ]
        n = sum( 1 for i in ids if M[i].get( f"A.{met}" ) is not None )
        if not n: continue
        rates = [ 100 * sum( M[i][f"{a}.{met}"] for i in ids if M[i].get( f"{a}.{met}" ) is not None ) / n for a in "ABC" ]
        print( f"| {l} | {met} | {rates[0]:.1f} | {rates[1]:.1f} | {rates[2]:.1f} | {n} |" )
print()
print( "## Paired deltas (points) with repo-clustered 95% bootstrap CI and verdict" )
print( "| lang | metric | C-A | verdict | C-B | verdict | n issues / repos |" )
print( "|---|---|---|---|---|---|---|" )
for l, ids in groups:
    for met in ( "file@1", "file@10", "fn@1", "fn@5", "fn@10" ):
        ca = boot( ids, lambda i: None if M[i].get( f"C.{met}" ) is None else M[i][f"C.{met}"] - M[i][f"A.{met}"] )
        cb = boot( ids, lambda i: None if M[i].get( f"C.{met}" ) is None else M[i][f"C.{met}"] - M[i][f"B.{met}"] )
        if not ca: continue
        print( f"| {l} | {met} | {ca[0]:+.1f} [{ca[1]:+.1f}, {ca[2]:+.1f}] | {verdict( ca[1], ca[2] )} | {cb[0]:+.1f} [{cb[1]:+.1f}, {cb[2]:+.1f}] | {verdict( cb[1], cb[2] )} | {ca[3]} / {ca[4]} |" )
print()
print( "## --given: learned (E) vs hand (D), anchor = best-ranked gold function of arm C" )
print( "| lang | n issues / repos | D complete@10 | E complete@10 | E-D complete@10 | verdict | D rec@10 | E rec@10 | E-D rec@10 | verdict | anchor led D/E |" )
print( "|---|---|---|---|---|---|---|---|---|---|---|" )
for l, ids in groups:
    d = [ i for i in ids if "D.complete@10" in M[i] ]
    if not d: continue
    c = boot( d, lambda i: M[i]["E.complete@10"] - M[i]["D.complete@10"] ); rr = boot( d, lambda i: M[i]["E.rec@10"] - M[i]["D.rec@10"] )
    dc = 100 * sum( M[i]["D.complete@10"] for i in d ) / len( d ); ec = 100 * sum( M[i]["E.complete@10"] for i in d ) / len( d )
    drr = 100 * sum( M[i]["D.rec@10"] for i in d ) / len( d ); err = 100 * sum( M[i]["E.rec@10"] for i in d ) / len( d )
    led = ( sum( M[i]["D.led"] for i in d ), sum( M[i]["E.led"] for i in d ) )
    print( f"| {l} | {c[3]} / {c[4]} | {dc:.1f} | {ec:.1f} | {c[0]:+.1f} [{c[1]:+.1f}, {c[2]:+.1f}] | {verdict( c[1], c[2] )} | {drr:.1f} | {err:.1f} | "
           f"{rr[0]:+.1f} [{rr[1]:+.1f}, {rr[2]:+.1f}] | {verdict( rr[1], rr[2] )} | {led[0]:.0f}/{led[1]:.0f} of {len( d )} |" )
print()
print( "## Gold-function mapping (ripwire's own spans)" )
print( "| lang | changed-line groups in a known fn span | unmapped: after an unknown (extent_suspect) span | outside any fn | issues with 0 gold fns | gold fns / issue (mean) |" )
print( "|---|---|---|---|---|---|" )
for l, ids in groups:
    st = collections.Counter()
    for i in ids:
        for k, v in info[i].get( "gold_stat", {} ).items(): st[k] += v
    infn = st["removed_in_fn"] + st["insert_in_fn"]; unk = st["removed_unmapped_after_unknown_span"] + st["insert_unmapped_after_unknown_span"]
    out = st["removed_outside_fn"] + st["insert_outside_fn"]; t = infn + unk + out or 1
    z = sum( 1 for i in ids if not info[i].get( "gold_fns" ) )
    mg = sum( len( info[i].get( "gold_fns", [] ) ) for i in ids ) / max( 1, len( ids ) )
    print( f"| {l} | {100*infn/t:.0f}% | {100*unk/t:.0f}% | {100*out/t:.0f}% | {z} of {len( ids )} | {mg:.1f} |" )
