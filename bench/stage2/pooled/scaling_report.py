#!/usr/bin/env python3
# scaling_report.py OUTDIR WALKBENCH DUMP.tsv... — the tables of scaling.sh's fits (every number is dev-A, a gain over stage 2 OFF in points,
# read at the fit's dev-A early stop):
#   data curve      per language, fn@1 and fn@10 at each training share (mean over the repo draws, their min..max), the training issues,
#                   and the gain per doubling between 50 % and 100 %
#   capacity sweep  per depth and tree budget N: the dev-A objective and fn@10 at the best tree count <= N; the N-tree prefix table's size
#                   (the table file, and the generated header gen_header.py writes from it) and its walk time per query (walkbench.cpp over
#                   the binary's own v2 feature dumps; the prefix is the largest table early stopping can pick at that budget)
# Writes OUTDIR/scaling.md, OUTDIR/scaling.json and OUTDIR/data_curve.svg.
import sys, os, json, glob, math, subprocess, tempfile, statistics as st
from collections import defaultdict

OUT, WB, DUMPS = sys.argv[1], sys.argv[2], sys.argv[3:]
GEN = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "gen_header.py" )
LANG_ORDER = ( "python", "c", "cpp", "csharp", "go", "java", "js", "ruby", "rust", "ts" )
J = { os.path.basename( p )[:-5]: json.load( open( p ) ) for p in glob.glob( os.path.join( OUT, "*.json" ) ) if not p.endswith( "scaling.json" ) }
md, res = [], {}

def mean_over( per, m, langs ): return st.mean( per[l][m] for l in langs if l in per )
MINED = LANG_ORDER[1:]

# ── data curve ──
fr = defaultdict( list )
for n, j in J.items():
    if n.startswith( "data_" ): fr[float( j["opts"]["frac"] )].append( j )
curve = {}
for f in sorted( fr ):
    runs = fr[f]
    row = dict( issues=st.mean( sum( r["train_queries"].values() ) for r in runs ), draws=len( runs ), trees=[ r["chosen"] for r in runs ] )
    for l in LANG_ORDER + ( "mined",):
        for m in ( "fn@1", "fn@10" ):
            v = [ ( mean_over( r["best"]["per"], m, MINED ) if l == "mined" else r["best"]["per"][l][m] ) for r in runs ]
            row[f"{l} {m}"] = ( st.mean( v ), min( v ), max( v ) )
    row["obj"] = ( st.mean( r["best"]["obj"] for r in runs ), min( r["best"]["obj"] for r in runs ), max( r["best"]["obj"] for r in runs ) )
    curve[f] = row
res["data_curve"] = { str( k ): v for k, v in curve.items() }
if curve:
    md.append( "### Data curve (dev-A, gain over stage 2 off; mean of the repo draws, [min, max])\n" )
    md.append( "| tune share | training issues | objective | " + " | ".join( f"{l} fn@1 / fn@10" for l in ( "python", "mined" ) + MINED ) + " |" )
    md.append( "|---|---|---|" + "---|" * ( 2 + len( MINED ) ) )
    for f, r in curve.items():
        cells = [ f"{r[f'{l} fn@1'][0]:+.1f} / {r[f'{l} fn@10'][0]:+.1f}" for l in ( "python", "mined" ) + MINED ]
        md.append( f"| {100 * f:g}% ({r['draws']} draw{'s' if r['draws'] > 1 else ''}) | {r['issues']:.0f} | {r['obj'][0]:+.2f} [{r['obj'][1]:+.2f}, {r['obj'][2]:+.2f}] | "
                   + " | ".join( cells ) + " |" )
    if 0.5 in curve and 1.0 in curve:
        a, b = curve[0.5], curve[1.0]
        md.append( "\n**Gain per doubling, 50 % → 100 %** (points): objective " + f"{b['obj'][0] - a['obj'][0]:+.2f}; "
                   + "; ".join( f"{l} fn@1 {b[f'{l} fn@1'][0] - a[f'{l} fn@1'][0]:+.2f}, fn@10 {b[f'{l} fn@10'][0] - a[f'{l} fn@10'][0]:+.2f}"
                                for l in ( "python", "mined" ) ) )
        res["per_doubling_50_100"] = { l: { m: b[f"{l} {m}"][0] - a[f"{l} {m}"][0] for m in ( "fn@1", "fn@10" ) } for l in ( "python", "mined" ) + MINED }
        res["per_doubling_50_100"]["obj"] = b["obj"][0] - a["obj"][0]
    # data_curve.svg: dev-A fn@1 and fn@10 gain against training issues (log2 x), one line per language; no plotting library needed
    W, H, P = 420, 300, 48
    xs = [ curve[f]["issues"] for f in curve ]
    lx = lambda v: P + ( W - 2 * P ) * ( ( math.log2( v ) - math.log2( min( xs ) ) )
                                        / max( 1e-9, math.log2( max( xs ) ) - math.log2( min( xs ) ) ) )
    COL = ( "#1f77b4", "#d62728", "#2ca02c", "#9467bd", "#8c564b", "#e377c2", "#7f7f7f", "#bcbd22", "#17becf", "#ff7f0e" )
    parts = [ f'<svg xmlns="http://www.w3.org/2000/svg" width="{2 * W + 120}" height="{H}" font-family="sans-serif" font-size="11">' ]
    for k, m in enumerate( ( "fn@1", "fn@10" ) ):
        vals = [ curve[f][f"{l} {m}"][0] for f in curve for l in LANG_ORDER ]
        lo, hi = min( 0.0, min( vals ) ), max( vals )
        ly = lambda v: H - P - ( H - 2 * P ) * ( v - lo ) / max( 1e-9, hi - lo )
        ox = k * W
        parts.append( f'<g transform="translate({ox},0)"><text x="{W / 2}" y="18" text-anchor="middle" font-size="13">dev-A {m}: gain over stage 2 off (pp)</text>' )
        parts.append( f'<line x1="{P}" y1="{ly( 0 ):.1f}" x2="{W - P}" y2="{ly( 0 ):.1f}" stroke="#bbb"/>' )
        for v in sorted( { round( lo ), round( ( lo + hi ) / 2 ), round( hi ) } ):
            parts.append( f'<text x="{P - 6}" y="{ly( v ) + 4:.1f}" text-anchor="end">{v:+d}</text>' )
        for f in curve:
            parts.append( f'<text x="{lx( curve[f]["issues"] ):.1f}" y="{H - P + 16}" text-anchor="middle">{curve[f]["issues"]:.0f}</text>' )
        parts.append( f'<text x="{W / 2}" y="{H - 8}" text-anchor="middle">training issues (log2 scale)</text>' )
        for c, l in zip( COL, LANG_ORDER ):
            pts = " ".join( f'{lx( curve[f]["issues"] ):.1f},{ly( curve[f][f"{l} {m}"][0] ):.1f}' for f in curve )
            parts.append( f'<polyline points="{pts}" fill="none" stroke="{c}" stroke-width="{2.6 if l == "python" else 1.3}"/>' )
        parts.append( "</g>" )
    for i, ( c, l ) in enumerate( zip( COL, LANG_ORDER ) ):
        parts.append( f'<rect x="{2 * W + 10}" y="{40 + 16 * i}" width="12" height="3" fill="{c}"/><text x="{2 * W + 28}" y="{45 + 16 * i}">{l}</text>' )
    parts.append( "</svg>" )
    open( os.path.join( OUT, "data_curve.svg" ), "w" ).write( "\n".join( parts ) + "\n" )

# ── capacity sweep ──
def gen_kb( table ):
    with tempfile.TemporaryDirectory() as td:
        h = os.path.join( td, "h.h" )
        subprocess.run( [ sys.executable, GEN, table, h ], check=True, capture_output=True )
        return os.path.getsize( h ) / 1024

def walk( table ):
    r = subprocess.run( [ WB, table, "200" ] + DUMPS, capture_output=True, text=True, check=True ).stdout
    return dict( kv.split( "=" ) for kv in r.split() )

cap = []
for n, j in sorted( J.items() ):
    if not n.startswith( "cap_" ): continue
    fitted = j["opts"].get( "fitted", j["opts"]["trees"] )
    row = dict( run=n, depth=j["opts"]["depth"], ff=j["opts"].get( "ff", 1.0 ), fitted=fitted, chosen=j["chosen"], obj=j["best"]["obj"],
                python_fn10=j["best"]["per"]["python"]["fn@10"], mined_fn10=mean_over( j["best"]["per"], "fn@10", MINED ),
                mined_fn1=mean_over( j["best"]["per"], "fn@1", MINED ), budgets={} )
    for N in ( 100, 300, 1000, 3000 ):
        pts = [ c for c in j["curve"] if c["trees"] <= N ]
        if pts: row["budgets"][N] = max( c["obj"] for c in pts )
    t = os.path.join( OUT, f"{n}.txt" )   # the early-stopped table (cut at the chosen tree count)
    w = walk( t )
    row.update( table_kb=os.path.getsize( t ) / 1024, header_kb=gen_kb( t ), us_per_query=float( w["median_us_per_query"] ), rows_per_query=int( w["median_rows"] ) )
    big = max( [ N for N in ( 100, 300, 1000, 3000 ) if os.path.exists( os.path.join( OUT, f"{n}_t{N}.txt" ) ) ], default=None )
    if big:
        wb = walk( os.path.join( OUT, f"{n}_t{big}.txt" ) )
        row.update( prefix=big, prefix_header_kb=gen_kb( os.path.join( OUT, f"{n}_t{big}.txt" ) ), prefix_us=float( wb["median_us_per_query"] ) )
    cap.append( row )
res["capacity"] = cap
if cap:
    md.append( "\n### Capacity sweep (100 % of tune; dev-A objective, gain over stage 2 off; stopped after 300 trees without a dev-A gain)\n" )
    md.append( "| depth | feature share | fitted | best within 100 / 300 / 1,000 / 3,000 trees | chosen | Python fn@10 | mined fn@10 | mined fn@1 "
               "| chosen table: header KB, walk µs/query | largest prefix: trees, header KB, walk µs/query |" )
    md.append( "|---|---|---|---|---|---|---|---|---|---|" )
    for c in cap:
        bud = " / ".join( f"{c['budgets'][N]:+.2f}" if N in c["budgets"] and N <= c["fitted"] else ( f"= {c['obj']:+.2f}" if N > c["fitted"] else "–" )
                          for N in ( 100, 300, 1000, 3000 ) )
        pre = f"{c['prefix']}, {c['prefix_header_kb']:.0f}, {c['prefix_us']:.0f}" if "prefix" in c else "–"
        md.append( f"| {c['depth']} | {c['ff']:g} | {c['fitted']} | {bud} | {c['chosen']} ({c['obj']:+.2f}) | {c['python_fn10']:+.2f} | {c['mined_fn10']:+.2f} | "
                   f"{c['mined_fn1']:+.2f} | {c['header_kb']:.0f}, {c['us_per_query']:.0f} | {pre} |" )
    md.append( f"\n`= x` under a budget: the fit stopped before it (no dev-A gain for 300 trees), so that budget's early stop is the same table. Walk time:"
               f" walkbench.cpp (the binary's stage2Predict walk), minimum of 200 repeats per query, median over {len( DUMPS )} queries of the"
               f" binary's own v2 dumps (median {cap[0]['rows_per_query']} rows per query)." )

open( os.path.join( OUT, "scaling.md" ), "w" ).write( "\n".join( md ) + "\n" )
json.dump( res, open( os.path.join( OUT, "scaling.json" ), "w" ), indent=1, sort_keys=True )
print( "\n".join( md ) )
