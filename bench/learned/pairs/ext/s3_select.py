#!/usr/bin/env python3
# s3_select.py — stage 3: at most PER_REPO PRs per repo from cands.jsonl, in salted sha256 order (salt "fn074-ext-pairs") -> sel_ext.json.
#   python3 s3_select.py OUT_DIR [--per-repo=40]
# Pure local, deterministic, idempotent (rerun rewrites sel_ext.json from the same inputs). Pair fields match fetch_pairs.py's sel.json
# (+ head, changed_files) so the stage-4 records carry the same keys as the first fetch's pairs.jsonl.
import sys, os, json, hashlib
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import common as C

SALT = "fn074-ext-pairs"

def key( c ): return hashlib.sha256( f"{SALT}\0{c['repo']}#{c['pr']}".encode() ).hexdigest()

def main():
    o, a = C.opts( sys.argv[1:] )
    out_dir = a[0]; per_repo = int( o.get( "per-repo", "40" ) )
    cands, seen = [], set()
    for line in open( os.path.join( out_dir, "cands.jsonl" ) ):
        try:
            c = json.loads( line )
        except Exception:
            continue
        k = ( c["repo"], str( c["pr"] ) )
        if k in seen: continue
        seen.add( k ); cands.append( c )
    cands.sort( key=lambda c: ( c["repo"], key( c ) ) )
    per, sel = {}, []
    for c in cands:
        if per.get( c["repo"], 0 ) >= per_repo: continue
        per[c["repo"]] = per.get( c["repo"], 0 ) + 1
        i = c["issues"][0]
        sel.append( dict( repo=c["repo"], pr=str( c["pr"] ), base=c["base"], head=c.get( "head" ), merged=c["merged"], issue_number=i.get( "number" ),
                          issue_created=i.get( "created" ), title=i.get( "title" ) or "", body=i.get( "body" ) or "",
                          changed_files=c.get( "changed_files" ) ) )
    hist = {}
    for v in per.values(): hist[v] = hist.get( v, 0 ) + 1
    proj = dict( rest_calls=len( sel ), graphql_calls_min=len( sel ), graphql_calls_est=round( len( sel ) * 1.15 ),
                 hours_at_rest_5000_per_h=round( len( sel ) / 5000, 2 ), ok_pairs_at_54pct=round( len( sel ) * 0.54 ) )
    C.write_json_atomic( os.path.join( out_dir, "sel_ext.json" ), dict( salt=SALT, per_repo=per_repo, eligible=len( cands ), selected=len( sel ),
                                                                       repos=len( per ), repos_per_count=dict( sorted( hist.items() ) ),
                                                                       projected=proj, pairs=sel ) )
    C.log( f"# eligible {len( cands )} PRs in {len( { c['repo'] for c in cands } )} repos; selected {len( sel )} from {len( per )} repos "
           f"(<= {per_repo}/repo; {hist.get( per_repo, 0 )} repos at the cap)" )
    C.log( "# projected " + json.dumps( proj ) )

if __name__ == "__main__":
    main()
