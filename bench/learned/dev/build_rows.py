#!/usr/bin/env python3
# build_rows.py — fn074 dev set: mined issue->edited-function pairs (mine_pairs/pairs.jsonl, status ok) as LocBench-shaped rows.
# Row fields mirror fresh/mine/mine.py (the tune set's builder): problem_statement = title + "\n" + body, instance_id = repo__name-pr.
# Filters: problem_statement (stripped) >= 50 chars; >= 1 edit_function. Split: sha256("fn074-dev\0" + instance_id) % 2 -> A (0) / B (1).
# Evaluable = base commit present in the frozen clones the harness checks out from (fresh/repos, via the tune_frozen layout); checked
# read-only with `git cat-file --batch-check`. Nothing is fetched.
import json, os, sys, hashlib, subprocess, collections
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP

HERE = os.path.dirname( os.path.abspath( __file__ ) )
PAIRS = os.path.join( LP.PAIRS, "pairs.jsonl" )
FROZEN = os.path.join( LP.DEV, "frozen" )
REPOS_SRC = LP.REPOS          # the clones tune/frozen/repos points at
TUNE_ROWS = LP.TUNE_ROWS

pairs = [ json.loads( l ) for l in open( PAIRS ) ]
ok = [ p for p in pairs if p.get( "status" ) == "ok" ]
drop = collections.Counter()
rows = []
for p in ok:
    ps = f"{p['title']}\n{p['body']}"
    if len( ps.strip() ) < 50: drop["problem_statement < 50 chars"] += 1; continue
    ef = p.get( "edit_functions" ) or []
    if not ef: drop["no edit_functions"] += 1; continue
    rows.append( dict( repo=p["repo"], instance_id=f"{p['repo'].replace( '/', '__' )}-{p['pr']}", base_commit=p["base"], patch=p.get( "patch", "" ),
                       test_patch="", problem_statement=ps, hints_text="", created_at=p.get( "issue_created" ) or "", issue_number=int( p["issue_number"] ),
                       pr_number=int( p["pr"] ), pr_merged_at=p.get( "merged" ) or "", base_source="pr-base", edit_functions=ef,
                       added_functions=p.get( "added_functions" ) or [], edit_functions_length=len( ef ) ) )
rows.sort( key=lambda r: ( r["repo"], r["pr_number"] ) )
for i, r in enumerate( rows ): r["__index_level_0__"] = i
ids = [ r["instance_id"] for r in rows ]
assert len( set( ids ) ) == len( ids ), "duplicate instance ids"
tune_ids = { r["instance_id"] for r in json.load( open( TUNE_ROWS ) ) }
assert not ( set( ids ) & tune_ids ), "overlap with tune ids"

# evaluable: base commit present locally (read-only check)
by = collections.defaultdict( list )
for r in rows: by[r["repo"]].append( r )
present = set()
for repo, lst in by.items():
    d = os.path.join( REPOS_SRC, repo.replace( "/", "__" ) )
    if not os.path.isdir( os.path.join( d, ".git" ) ): continue
    out = subprocess.run( [ "git", "-C", d, "cat-file", "--batch-check" ], input="".join( r["base_commit"] + "^{commit}\n" for r in lst ),
                          capture_output=True, text=True ).stdout.splitlines()
    assert len( out ) == len( lst )
    for r, line in zip( lst, out ):
        if "missing" not in line: present.add( r["instance_id"] )

def half( iid ): return "A" if int( hashlib.sha256( ( "fn074-dev\0" + iid ).encode() ).hexdigest(), 16 ) % 2 == 0 else "B"
os.makedirs( os.path.join( FROZEN, "ds" ), exist_ok=True )
N = len( rows )
json.dump( rows, open( os.path.join( FROZEN, "ds", "rows_dev_mined.json" ), "w" ) )
# the harness's fetch_rows() reads its offline cache as rows_czlll__Loc-Bench_V1_test_<EVAL_N>.json: alias the same file under that name
alias = os.path.join( FROZEN, "ds", f"rows_czlll__Loc-Bench_V1_test_{N}.json" )
def link( target, pth ):
    """make pth a symlink to target: a stale generated link (e.g. LEARNED_REPOS changed since the last build) is replaced; anything
    that is not a symlink is refused rather than trusted"""
    if os.path.islink( pth ):
        if os.readlink( pth ) == target: return
        os.unlink( pth )
    elif os.path.lexists( pth ):
        raise SystemExit( f"build_rows.py: {pth} exists and is not a symlink to {target}; move it away and rerun" )
    os.symlink( target, pth )
link( "rows_dev_mined.json", alias )
for name, target in ( ( "datasets", "ds" ), ( "repos", REPOS_SRC ) ):
    link( target, os.path.join( FROZEN, name ) )
out = {}
for h in "AB":
    allh = [ i for i in ids if half( i ) == h ]
    evh = [ i for i in allh if i in present ]
    open( os.path.join( LP.DEV, f"dev{h}_ids.txt" ), "w" ).write( "\n".join( allh ) + "\n" )
    open( os.path.join( LP.DEV, f"dev{h}_eval_ids.txt" ), "w" ).write( "\n".join( evh ) + "\n" )
    out[h] = ( len( allh ), len( evh ) )
open( os.path.join( LP.DEV, "dev_eval_ids.txt" ), "w" ).write( "\n".join( i for i in ids if i in present ) + "\n" )
stats = dict( pairs_total=len( pairs ), pairs_ok=len( ok ), dropped=dict( drop ), rows=N, repos=len( by ),
              A=out["A"][0], B=out["B"][0], A_evaluable=out["A"][1], B_evaluable=out["B"][1], evaluable=len( present ),
              evaluable_repos=len( { r["repo"] for r in rows if r["instance_id"] in present } ),
              repos_without_clone=sorted( r for r in by if not os.path.isdir( os.path.join( REPOS_SRC, r.replace( "/", "__" ), ".git" ) ) ),
              rows_sha256=hashlib.sha256( open( os.path.join( FROZEN, "ds", "rows_dev_mined.json" ), "rb" ).read() ).hexdigest() )
json.dump( stats, open( os.path.join( LP.DEV, "build_stats.json" ), "w" ), indent=1 )
print( json.dumps( stats, indent=1 ) )
