#!/usr/bin/env python3
# summarize.py — the lane5 tables from run_packview.py's jsonl: R11 (file view off/on per budget) and R12 (session dedup off/on).
#   summarize.py OUT.jsonl
# Paired, per task; the CI is a 2,000-resample bootstrap over tasks (seed 0), so a difference whose interval spans 0 is noise.
# Strict (all gold) is read over the tasks whose EVERY gold function was located: an unlocated gold cannot be shown whole,
# so a partially located task can neither pass nor fail it; those tasks are counted and stay in the other columns.
# A record from an older run whose arm carries a non-zero rc= is a failed measurement and is counted as errored.
import json, random, sys

def boot( xs, n=2000 ):
    rnd = random.Random( 0 )
    if not xs:
        return ( 0.0, 0.0 )
    ms = sorted( sum( rnd.choice( xs ) for _ in xs ) / len( xs ) for _ in range( n ) )
    return ( ms[int( 0.025 * n )], ms[int( 0.975 * n )] )

def cut( on, off ):
    """The byte cut as a percentage, or "-" when the off arm served nothing (no cut is measurable)."""
    return f"{100 * ( 1 - on / off ):.2f}%" if off else "-"

def mark_failed( recs ):
    """A record from an older run whose arm carries a non-zero rc= is a failed measurement: mark it errored."""
    for r in recs:
        bad = sorted( k for k, v in r.items() if isinstance( v, dict ) and v.get( "rc", 0 ) != 0 )
        if bad and "error" not in r:
            r["error"] = "rc != 0 in " + ",".join( bad )

def r11_arm_row( ok, full, b, arm ):
    k = f"{arm}{b}"
    n, nf = len( ok ), len( full )
    strict = sum( r[k]["complete"] == r["gold"] for r in full )
    anyg = sum( r[k]["complete"] > 0 for r in ok )
    fns = sum( r[k]["complete"] for r in ok ); tot = sum( r["gold_located"] for r in ok )
    est = sum( ( r[k]["est"] or 0 ) for r in ok ) / n
    fired = sum( r[k]["fv"] is not None for r in ok )
    gfw = sum( r[k]["gold_file_whole"] for r in ok )
    strict_pct = 100 * strict / nf if nf else 0
    per_1k = 1000 * fns / ( est * n ) if est else 0
    print( f"| {b} | {arm} | {strict}/{nf} ({strict_pct:.1f}%) | {anyg}/{n} ({100 * anyg / n:.1f}%) | {fns}/{tot} | {est:.0f} | {per_1k:.3f} | {fired} | {gfw} |" )

def r11_budget( ok, full, b ):
    for arm in ( "off", "on", "default" ):
        if f"{arm}{b}" in ok[0]:   # a run before the default arm existed (r1/r2) has no default arm
            r11_arm_row( ok, full, b, arm )
    d = [ ( r[f"on{b}"]["complete"] == r["gold"] ) - ( r[f"off{b}"]["complete"] == r["gold"] ) for r in full ]
    lo, hi = boot( d )
    fired = [ r for r in ok if r[f"on{b}"]["fv"] is not None ]
    won  = sum( r[f"on{b}"]["complete"] > r[f"off{b}"]["complete"] for r in fired )
    lost = sum( r[f"on{b}"]["complete"] < r[f"off{b}"]["complete"] for r in fired )
    if f"default{b}" in ok[0]:
        same = sum( r[f"default{b}"].get( "identical_to_on", False ) for r in ok )
        print( f"| {b} | default = on | {same}/{len( ok )} answers byte-identical to RIPWIRE_PACK_FILE_VIEW=1 | | | | | | |" )
    mean_d = 100 * sum( d ) / len( d ) if d else 0
    print( f"| {b} | on-off strict | {mean_d:+.2f} pts [{100 * lo:+.2f}, {100 * hi:+.2f}] | | where fired ({len( fired )}): gold fns gained on {won}, lost on {lost} | | | | |" )

def r12_row( recs, label, koff, kon ):
    s = [ r for r in recs if "error" not in r and kon in r ]
    if not s:
        return
    off = sum( sum( r[koff]["bytes"] ) for r in s ); on = sum( sum( r[kon]["bytes"] ) for r in s )
    later_off = sum( sum( r[koff]["bytes"][1:] ) for r in s ); later_on = sum( sum( r[kon]["bytes"][1:] ) for r in s )
    notes = sum( r[kon]["notes"] for r in s ); with_notes = sum( r[kon]["notes"] > 0 for r in s )
    same = sum( r[kon]["delivered"] == r[koff]["delivered"] for r in s )
    per = [ 1 - sum( r[kon]["bytes"] ) / sum( r[koff]["bytes"] ) for r in s if sum( r[koff]["bytes"] ) ]
    lo, hi = boot( per )
    mean_cut = "%.2f%%" % ( 100 * sum( per ) / len( per ) ) if per else "-"
    print( f"| {label} | {len( s )} | {off:,} | {on:,} | {cut( on, off )} | {cut( later_on, later_off )} | {mean_cut} [{100 * lo:.2f}, {100 * hi:.2f}] | {notes} | {with_notes} | {same}/{len( s )} |" )

def main():
    recs = [ json.loads( l ) for l in open( sys.argv[1] ) ]
    mark_failed( recs )
    ok = [ r for r in recs if "error" not in r and r.get( "gold_located", 0 ) > 0 ]
    full = [ r for r in ok if r["gold_located"] == r["gold"] ]
    print( f"tasks: {len( recs )} run, {len( recs ) - len( [ r for r in recs if 'error' not in r ] )} errored, {len( ok )} with >= 1 gold located, "
           f"{len( full )} with every gold located (the strict columns' tasks; {len( ok ) - len( full )} partially located left out of them)" )
    if not ok:
        return
    budgets = sorted( { int( k[3:] ) for r in ok for k in r if k.startswith( "off" ) and k[3:].isdigit() } )
    print( "\n## R11 file view (offline terminality proxy: gold body served whole)\n" )
    print( "| budget | arm | strict (all gold) | any gold | gold fns complete | mean est_tokens | complete per 1K tokens | view fired | gold file whole |" )
    print( "|---|---|---|---|---|---|---|---|---|" )
    for b in budgets:
        r11_budget( ok, full, b )
    print( "\n## R12 session de-duplication (3 different pack_task calls per session)\n" )
    print( "| arm | sessions | bytes off | bytes on | cut (all 3 calls) | cut (calls 2-3) | per-session mean cut [95% CI] | notes | sessions with a note | gold delivered whole: same in both arms |" )
    print( "|---|---|---|---|---|---|---|---|---|---|" )
    for label, koff, kon in ( ( "file view off", "dedup_off", "dedup_on" ), ( "file view on", "dedup_off_fv", "dedup_on_fv" ) ):
        r12_row( recs, label, koff, kon )

if __name__ == "__main__":
    main()
