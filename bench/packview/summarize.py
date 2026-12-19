#!/usr/bin/env python3
# summarize.py — the lane5 tables from run_packview.py's jsonl: R11 (file view off/on per budget) and R12 (session dedup off/on).
#   summarize.py OUT.jsonl
# Paired, per task; the CI is a 2,000-resample bootstrap over tasks (seed 0), so a difference whose interval spans 0 is noise.
import json, random, sys

def boot( xs, n=2000 ):
    rnd = random.Random( 0 )
    if not xs:
        return ( 0.0, 0.0 )
    ms = sorted( sum( rnd.choice( xs ) for _ in xs ) / len( xs ) for _ in range( n ) )
    return ( ms[int( 0.025 * n )], ms[int( 0.975 * n )] )

def main():
    recs = [ json.loads( l ) for l in open( sys.argv[1] ) ]
    ok = [ r for r in recs if "error" not in r and r.get( "gold_located", 0 ) > 0 ]
    print( f"tasks: {len( recs )} run, {len( recs ) - len( [ r for r in recs if 'error' not in r ] )} errored, {len( ok )} with >= 1 gold located" )
    budgets = sorted( { int( k[3:] ) for r in ok for k in r if k.startswith( "off" ) and k[3:].isdigit() } )
    print( "\n## R11 file view (offline terminality proxy: gold body served whole)\n" )
    print( "| budget | arm | strict (all gold) | any gold | gold fns complete | mean est_tokens | complete per 1K tokens | view fired | gold file whole |" )
    print( "|---|---|---|---|---|---|---|---|---|" )
    for b in budgets:
        for arm in ( "off", "on", "default" ):
            k = f"{arm}{b}"
            if k not in ok[0]:
                continue   # a run before the default arm existed (r1/r2)
            n = len( ok )
            strict = sum( r[k]["complete"] == r["gold_located"] for r in ok )
            anyg = sum( r[k]["complete"] > 0 for r in ok )
            fns = sum( r[k]["complete"] for r in ok ); tot = sum( r["gold_located"] for r in ok )
            est = sum( ( r[k]["est"] or 0 ) for r in ok ) / n
            fired = sum( r[k]["fv"] is not None for r in ok )
            gfw = sum( r[k]["gold_file_whole"] for r in ok )
            print( f"| {b} | {arm} | {strict}/{n} ({100 * strict / n:.1f}%) | {anyg}/{n} ({100 * anyg / n:.1f}%) | {fns}/{tot} | {est:.0f} | {1000 * fns / ( est * n ):.3f} | {fired} | {gfw} |" )
        d = [ ( r[f"on{b}"]["complete"] == r["gold_located"] ) - ( r[f"off{b}"]["complete"] == r["gold_located"] ) for r in ok ]
        lo, hi = boot( d )
        fired = [ r for r in ok if r[f"on{b}"]["fv"] is not None ]
        won  = sum( r[f"on{b}"]["complete"] > r[f"off{b}"]["complete"] for r in fired )
        lost = sum( r[f"on{b}"]["complete"] < r[f"off{b}"]["complete"] for r in fired )
        if f"default{b}" in ok[0]:
            same = sum( r[f"default{b}"].get( "identical_to_on", False ) for r in ok )
            print( f"| {b} | default = on | {same}/{len( ok )} answers byte-identical to RIPWIRE_PACK_FILE_VIEW=1 | | | | | | |" )
        print( f"| {b} | on-off strict | {100 * sum( d ) / len( d ):+.2f} pts [{100 * lo:+.2f}, {100 * hi:+.2f}] | | where fired ({len( fired )}): gold fns gained on {won}, lost on {lost} | | | | |" )
    print( "\n## R12 session de-duplication (3 different pack_task calls per session)\n" )
    print( f"| arm | sessions | bytes off | bytes on | cut (all 3 calls) | cut (calls 2-3) | per-session mean cut [95% CI] | notes | sessions with a note | gold delivered whole: same in both arms |" )
    print( "|---|---|---|---|---|---|---|---|---|---|" )
    for label, koff, kon in ( ( "file view off", "dedup_off", "dedup_on" ), ( "file view on", "dedup_off_fv", "dedup_on_fv" ) ):
        s = [ r for r in recs if "error" not in r and kon in r ]
        if not s:
            continue
        off = sum( sum( r[koff]["bytes"] ) for r in s ); on = sum( sum( r[kon]["bytes"] ) for r in s )
        later_off = sum( sum( r[koff]["bytes"][1:] ) for r in s ); later_on = sum( sum( r[kon]["bytes"][1:] ) for r in s )
        notes = sum( r[kon]["notes"] for r in s ); with_notes = sum( r[kon]["notes"] > 0 for r in s )
        same = sum( r[kon]["delivered"] == r[koff]["delivered"] for r in s )
        per = [ 1 - sum( r[kon]["bytes"] ) / sum( r[koff]["bytes"] ) for r in s if sum( r[koff]["bytes"] ) ]
        lo, hi = boot( per )
        print( f"| {label} | {len( s )} | {off:,} | {on:,} | {100 * ( 1 - on / off ):.2f}% | {100 * ( 1 - later_on / later_off ):.2f}% | {100 * sum( per ) / len( per ):.2f}% [{100 * lo:.2f}, {100 * hi:.2f}] | {notes} | {with_notes} | {same}/{len( s )} |" )

if __name__ == "__main__":
    main()
