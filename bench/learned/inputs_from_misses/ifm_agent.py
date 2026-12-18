#!/usr/bin/env python3
# ifm_agent.py — the one-line --for case of title_cover (bench/learned/INPUTS_FROM_MISSES.md §11), offline on dev-A. The binary reads
# the task's first line as the title; a harness sends `title\nbody`, an agent's one-line task has no newline, so the whole task is the
# title. Stage 2 is fitted on tune with the 30 columns of the re-dump (22 shipped + 8 structure) and title_cover as the harness gives it
# (the issue's first line); on dev-A the same table is then fed:
#   T  title_cover from the first line (the harness case)
#   W  title_cover from the whole task, whitespace-collapsed (what the binary computes for a one-line task)
#   Z  title_cover 0 on every row (a candidate fallback for a task with no newline)
# each against the 30-column refit (same recipe, no title_cover), fn@10 per language. Recipe: ifm_screen.fit_arm (100 trees, depth 3,
# equal language weights). Block rows the cache could not match keep 0 in every arm, as in §6-§10.
#   ifm_agent.py OUT.json
import os, sys, json, pickle, collections
import ifm_screen as SC, ifm_title as T
sys.path.insert( 0, os.path.join( SC.HERE, "..", "..", "stage2", "pooled" ) )
sys.path.insert( 0, os.path.join( SC.HERE, "..", "..", "ltr" ) )
W = SC.WORK; SC.BASE_F = 30
ld = lambda f: pickle.load( open( f, "rb" ) )

def prep( I ):
    out = []
    for i in I:
        if i["X"] is None: continue
        bags = [ T.bag( x[1], T.scope_of( x[1], x[2], x[3] ), x[2] ) for x in i["ext"] ]
        rows = list( range( len( bags ) ) )
        i["tcT"] = T.column( i["task"], bags, rows ); i["tcW"] = T.column( " ".join( i["task"].split() ), bags, rows )
        i["sig"] = { "title_cover": i["tcT"] }; out.append( i )
    return out

def group_of( i ):
    if i["set"].startswith( "lb_" ): return "python (Loc-Bench)"
    if i["set"].startswith( "py2_" ): return "python (round 2)"
    return i["lang"]

if __name__ == "__main__":
    tune = prep( [ i for s in SC.TUNE if s != "lb_tune" for i in ld( os.path.join( W, "cache", f"tune_{s}.pkl" ) ) ] + ld( os.path.join( W, "lbtune", "cache", "tune_lb_tune.pkl" ) ) )
    dev = prep( [ i for s in SC.DEVA if os.path.exists( os.path.join( W, "cache", f"devA_{s}.pkl" ) ) for i in ld( os.path.join( W, "cache", f"devA_{s}.pkl" ) ) ] )
    dev = [ i for i in dev if i["ngold"] ]
    base = SC.fit_arm( tune, () ); tab = SC.fit_arm( tune, ( "title_cover", ) )
    print( f"# fitted on {len( tune )} tune answers; dev-A {len( dev )} with a block and a gold function", flush=True )
    hit = { "base30": { i["iid"]: float( SC.s2_fn10( i, base, () ) ) for i in dev } }
    for arm, key in ( ( "T", "tcT" ), ( "W", "tcW" ), ( "Z", None ) ):
        for i in dev: i["sig"]["title_cover"] = i[key] if key else [ 0.0 ] * len( i["ext"] )
        hit[arm] = { i["iid"]: float( SC.s2_fn10( i, tab, ( "title_cover", ) ) ) for i in dev }
    G = collections.defaultdict( list )
    for i in dev:
        G["all"].append( i ); G[group_of( i )].append( i )
        if i["lang"] == "python": G["python (both)"].append( i )
        else: G["nine mined languages"].append( i )
    order = [ "all", "python (both)", "python (Loc-Bench)", "python (round 2)", "nine mined languages", *sorted( g for g in G if g in SC.D.LANGS ) ]
    res = {}
    print( "| arm | group | n | base30 fn@10 | arm fn@10 | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
    for arm, label in ( ( "T", "T: title (harness)" ), ( "W", "W: whole task (one-line agent)" ), ( "Z", "Z: 0 when no newline" ) ):
        res[arm] = SC.report( label, { g: [ ( i["repo"], hit["base30"][i["iid"]], hit[arm][i["iid"]] ) for i in G[g] ] for g in order } )
    json.dump( res, open( sys.argv[1], "w" ), indent=1 )
