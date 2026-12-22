#!/usr/bin/env python3
# ltr_e2e_score.py — score ltr_e2e.py's four arms per language, paired against the defaults (ss), with pool_eval's metrics and its
# repo-clustered bootstrap: the same gold (the rows file's edit_functions) and the same fn@k / file@10 the replayed tables were scored on.
#   ltr_e2e_score.py OUT [--langs=c,...,py2b] [--json=FILE] [--arms=ss,ps,sp,pp] [--vs=ps]
# --arms: the arms the run carries (ltr_e2e.py's --arms; ss first); --vs: also pair every later arm against this one (e.g. cf vs ps).
# Also, per language: how many pairs each arm's top 20 differs from the defaults' (an arm that never differs did not run its table), and
# how many of the defaults' top 20 equal the dump's own run C (the binary the data was mined with).
import os, sys, json, glob
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "stage2", "pooled" ) )
import ltr_e2e
from pool_data import gold_of
from pool_eval import metrics, paired, fmt, METRICS

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
OUT = ARGS[0]
LANGS = OPT.get( "langs", "c,cpp,csharp,go,java,js,ruby,rust,ts,py2b" ).split( "," )
MINED = { "c", "cpp", "csharp", "go", "java", "js", "ruby", "rust", "ts" }
ARMS = tuple( OPT.get( "arms", ltr_e2e.DEFAULT_ARMS ).split( "," ) )
assert ARMS[0] == "ss", "--arms: the defaults (ss) come first"
VS = OPT.get( "vs" )

def rows_of( arm ):
    return [ ( p, i, i, l ) for p, i, k, l, n in arm ]   # pool_data's (path, id, canon, line): the dumps' canon is the id

def dump_C( d, iid ):
    r = json.load( open( os.path.join( d, "dump", iid + ".json" ) ) )["runs"]["qfull"]
    if "same_as" in r: r = json.load( open( os.path.join( d, "dump", iid + ".json" ) ) )["runs"][r["same_as"]]
    return [ x[1] for x in r["C"][:20] ]

res = { a: {} for a in ARMS }; repo, lang_of = {}, {}
print( "| language | pairs | " + " | ".join( f"{a} differs" for a in ARMS[1:] ) + " | defaults' top 20 = dump run C |\n|" + "---|" * ( len( ARMS ) + 2 ) )
for lang in LANGS:
    d = ltr_e2e.lang_dir( lang )
    rows_file = os.path.join( d, "rows_python_devB.json" if lang == "py2b" else f"rows_{lang}.json" )
    gold = { r["instance_id"]: gold_of( r["edit_functions"] ) for r in json.load( open( rows_file ) ) }
    n = 0; diff = { a: 0 for a in ARMS[1:] }; same_c = 0
    for f in sorted( glob.glob( os.path.join( OUT, lang, "*.json" ) ) ):
        e = json.load( open( f ) )
        if e.get( "status" ) != "ok": continue
        gfn, gfile = gold[e["iid"]]
        inst = dict( gfn=gfn, gfile=gfile ); k = lang + ":" + e["iid"]
        for a in ARMS: res[a][k] = metrics( inst, rows_of( e["arms"][a] ) )
        repo[k] = lang + "/" + e["repo"]; lang_of[k] = lang; n += 1
        top = { a: [ r[1] for r in e["arms"][a][:20] ] for a in ARMS }
        for a in diff: diff[a] += top[a] != top["ss"]
        same_c += top["ss"] == dump_C( d, e["iid"] )
    print( f"| {lang} | {n} | " + " | ".join( str( diff[a] ) for a in ARMS[1:] ) + f" | {same_c} |" )
print()
print( "| set | metric | n | base | cand | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
out = {}
groups = [ ( l, [ k for k in res["ss"] if lang_of[k] == l ] ) for l in LANGS ] + [ ( "9 langs", [ k for k in res["ss"] if lang_of[k] in MINED ] ) ]
for l, ids in groups:
    if not ids: continue
    for a in ARMS[1:]:
        r = paired( res["ss"], res[a], repo, ids ); out[f"{l}|{a}"] = r
        print( fmt( f"{l} {a} vs ss", r, METRICS ) )
    if VS:
        for a in ARMS[ARMS.index( VS ) + 1:]:
            r = paired( res[VS], res[a], repo, ids ); out[f"{l}|{a}|vs_{VS}"] = r
            print( fmt( f"{l} {a} vs {VS}", r, METRICS ) )
if OPT.get( "json" ): json.dump( out, open( OPT["json"], "w" ), indent=0 )
