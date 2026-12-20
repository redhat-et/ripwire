#!/usr/bin/env python3
# ml_lock.py — stage 5: per language, the repo-disjoint splits, the Loc-Bench-shaped rows file, and a DATA_LOCK-style JSON of counts and
# hashes; then one REPORT.md over every language given.
#   ml_lock.py LANG [LANG...] [--bin=STAGE2_BIN] [--given-bin=GIVEN_BIN] [--commit-dir=DIR]
# Writes under <root>/<LANG>/: rows_<LANG>.json (instance_id, repo, pr, issue_number, base_commit, problem_statement, edit_functions,
# gold_spans, split, ...; the issue text stays here, never in the repository), {tune,devA,devB}_ids.txt, splits.json, DATA_LOCK.json; and
# <root>/REPORT.md. --commit-dir also writes <DIR>/<LANG>.json: the same lock with no issue text, no repo names and no ids (counts and
# hashes only), for the repository.
# Split: ml_common.split_of (sha256(salt NUL lower(repo)) % 10: 0-5 tune, 6-7 dev-A, 8-9 dev-B), salt ml_common.SPLIT_SALT.
import os, sys, json, glob, hashlib, statistics, collections, subprocess, time
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M

def dir_digest( d, pattern="*" ):
    """pipeline.py's dump_files_digest rule: sha256 over the files in sorted name order of: name, NUL, the raw 32-byte sha256 of the file"""
    h, n = hashlib.sha256(), 0
    for f in sorted( glob.glob( os.path.join( d, pattern ) ), key=os.path.basename ):
        if os.path.isfile( f ):
            h.update( os.path.basename( f ).encode() + b"\0" + bytes.fromhex( M.sha_file( f ) ) ); n += 1
    return dict( files=n, digest=h.hexdigest() )

def binfo( p ):
    if not p: return None
    v = subprocess.run( [ p, "--version" ], capture_output=True, text=True ).stdout.strip()
    return dict( path=os.path.basename( p ), version=v, sha256=M.sha_file( p ) )

def pct( a, b ): return round( 100.0 * a / b, 1 ) if b else None

def facts_path( d, repo ):
    return os.path.join( d, "facts", repo.replace( "/", "__" ) + ".tsv.gz" )

def lock_lang( lang, o ):
    d = M.lang_dir( lang )
    repos = json.load( open( os.path.join( d, "repos.json" ) ) )
    done = M.jsonl( os.path.join( d, "repos_done.jsonl" ) )
    cands = M.jsonl( os.path.join( d, "cands.jsonl" ) )
    pairs = M.jsonl( os.path.join( d, "pairs.jsonl" ) )
    dumps = { os.path.basename( f )[:-5]: json.load( open( f ) ) for f in glob.glob( os.path.join( d, "dump", "*.json" ) ) }
    fetched_ok = [ p for p in pairs if p["status"] == "ok" ]
    by_iid = { p["iid"]: p for p in fetched_ok }
    ok = sorted( ( r for r in dumps.values() if r["status"] == "ok" ), key=lambda r: r["iid"] )
    py = { l.strip() for l in open( os.path.join( M.ROOT, "exclude", "python_pair_repos.txt" ) ) if l.strip() }
    rows = []
    for r in ok:
        p = by_iid[r["iid"]]
        rows.append( dict( instance_id=r["iid"], repo=r["repo"], lang=lang, pr=r["pr"], issue_number=r["issue_number"], base_commit=r["base_commit"],
                           base_from=r["base_from"], pr_base=r["pr_base"], merge_commit=r.get( "merge_commit" ), created_at=p.get( "issue_created" ) or "",
                           merged_at=r.get( "merged" ), problem_statement=M.problem_statement( p["title"], p["body"] ), hints_text="",
                           edit_functions=r["edit_functions"], gold_spans=r["gold_spans"], n_gold=r["n_gold"], split=M.split_of( r["repo"] ),
                           gold_defs_window=r.get( "gold_defs_window", "16" ),
                           patch_sha256=hashlib.sha256( p["patch"].encode() ).hexdigest() ) )
    rows_file = os.path.join( d, f"rows_{lang}.json" )
    json.dump( rows, open( rows_file, "w" ), sort_keys=True, ensure_ascii=False, separators=( ",", ":" ) )
    splits = collections.defaultdict( list )
    for r in rows: splits[r["split"]].append( r["instance_id"] )
    for s in ( "tune", "devA", "devB" ):
        open( os.path.join( d, f"{s}_ids.txt" ), "w" ).write( "".join( i + "\n" for i in sorted( splits[s] ) ) )
    split_info = { s: dict( issues=len( splits[s] ), repos=len( { r["repo"] for r in rows if r["split"] == s } ),
                            ids_sha256=hashlib.sha256( "".join( i + "\n" for i in sorted( splits[s] ) ).encode() ).hexdigest() ) for s in ( "tune", "devA", "devB" ) }
    json.dump( dict( salt=M.SPLIT_SALT, rule=M.split_of.__doc__, splits={ s: sorted( v ) for s, v in splits.items() } ),
               open( os.path.join( d, "splits.json" ), "w" ), indent=1, sort_keys=True )
    st_pairs = collections.Counter( p["status"].split( " (" )[0] for p in pairs )
    st_dump = collections.Counter( r["status"].split( " (" )[0] if not r["status"].startswith( "skip:patch does not apply" ) else "skip:patch does not apply"
                                   for r in dumps.values() )
    psl = [ len( r["problem_statement"].strip() ) for r in rows ]
    ng = [ r["n_gold"] for r in rows ]
    nkeys = [ len( r["edit_functions"] ) for r in rows ]
    given = [ dumps[r["instance_id"]].get( "given" ) for r in rows ]
    anch = sum( len( g.get( "anchors", [] ) ) for g in given if g )
    gfiles = sum( 1 for g in given if g for a in g.get( "anchors", [] ) if a.get( "feat" ) )
    dl = sum( r.get( "download_bytes", 0 ) for r in dumps.values() )
    rset = sorted( { r["repo"].lower() for r in rows } )
    lock = dict(
        schema="ripwire.ml_data_lock/v1", lang=lang, date=time.strftime( "%Y-%m-%d" ),
        repo_search=dict( query=repos["query"], seen=repos["seen"], kept=repos["kept"], dropped=repos["dropped"], date=repos["date"] ),
        repos_scanned=len( done ), repos_with_cands=sum( 1 for x in done if x["n"] >= 6 ), candidates=len( cands ),
        fetched=len( pairs ), fetch_status=dict( st_pairs ), dumped=len( dumps ), dump_status=dict( st_dump ),
        usable=dict( issues=len( rows ), repos=len( rset ), repos_sorted_lower_sha256=hashlib.sha256( "".join( x + "\n" for x in rset ).encode() ).hexdigest(),
                     per_repo_max=max( collections.Counter( r["repo"] for r in rows ).values() ) if rows else 0,
                     multi_function_issues=sum( 1 for x in ng if x >= 2 ), multi_function_pct=pct( sum( 1 for x in ng if x >= 2 ), len( ng ) ),
                     multi_key_pct=pct( sum( 1 for x in nkeys if x >= 2 ), len( nkeys ) ),
                     multi_file_pct=pct( sum( 1 for r in rows if len( { g[0] for g in r["gold_spans"] } ) >= 2 ), len( rows ) ),
                     gold_functions=sum( ng ), median_gold=statistics.median( ng ) if ng else None,
                     issue_chars_median=statistics.median( psl ) if psl else None, issue_200plus_pct=pct( sum( 1 for x in psl if x >= 200 ), len( psl ) ),
                     issue_over_1200_pct=pct( sum( 1 for r in rows if not dumps[r["instance_id"]].get( "same_query" ) ), len( rows ) ),
                     base_from=dict( collections.Counter( r["base_from"] for r in rows ) ),
                     python_pair_repo_overlap=sum( 1 for x in rset if x in py ),
                     python_pair_repo_overlap_issues=sum( 1 for r in rows if r["repo"].lower() in py ) ),
        defs_window=dict( note="--defs rows read for gold: 'all' (--limit) or '16' (the default window, before 2bb9f04f9); "
                               "w16_gold_differs counts 'all' issues whose gold the 16-row window would have changed",
                          all=sum( 1 for r in rows if r["gold_defs_window"] == "all" ), w16=sum( 1 for r in rows if r["gold_defs_window"] == "16" ),
                          w16_gold_differs=sum( 1 for r in rows if dumps[r["instance_id"]].get( "gold_stat", {} ).get( "w16_gold_differs" ) ),
                          w16_gold_differs_skipped=sum( 1 for r in dumps.values() if r["status"] != "ok" and r.get( "gold_stat", {} ).get( "w16_gold_differs" ) ) ),
        given=dict( multi_key_issues=sum( 1 for x in nkeys if x >= 2 ), anchored_queries=anch, feature_files=gfiles,
                    errors=sum( 1 for g in given if g and g.get( "error" ) ) ),
        splits=dict( salt=M.SPLIT_SALT, rule=M.split_of.__doc__, **split_info ),
        hashes=dict( rows_file_sha256=M.sha_file( rows_file ), dump_json=dir_digest( os.path.join( d, "dump" ), "*.json" ),
                     s2_q1200=dir_digest( os.path.join( d, "feat", "s2_q1200" ) ), s2_qfull=dir_digest( os.path.join( d, "feat", "s2_qfull" ) ),
                     ltr_q1200=dir_digest( os.path.join( d, "feat", "ltr_q1200" ) ), ltr_qfull=dir_digest( os.path.join( d, "feat", "ltr_qfull" ) ),
                     given=dir_digest( os.path.join( d, "feat", "given" ) ), pairs_jsonl_sha256=M.sha_file( os.path.join( d, "pairs.jsonl" ) ) ),
        file_facts=dict( method="ml_dump.write_facts: " + " ".join( ( __import__( "ml_dump" ).write_facts.__doc__ or "" ).split() ),
                         columns=list( __import__( "ml_dump" ).FACTS_COLS ), dir="facts/<owner>__<name>.tsv.gz",
                         at={ r["repo"]: r["base_commit"] for r in dumps.values() if r.get( "facts_written" ) },
                         repos_without=sorted( r for r in { r["repo"] for r in rows } if not os.path.exists( facts_path( d, r ) ) ),
                         at_unrecorded=sorted( r for r in { r["repo"] for r in rows } if os.path.exists( facts_path( d, r ) )
                                               and not any( x.get( "facts_written" ) and x["repo"] == r for x in dumps.values() ) ),
                         digest=dir_digest( os.path.join( d, "facts" ) ) ),
        exclude_sha256=open( os.path.join( M.ROOT, "exclude", "exclude_repos.sha256" ) ).read().split()[0],
        binaries=dict( stage2_ltr=binfo( o.get( "bin" ) ), given=binfo( o.get( "given-bin" ) ) ),
        download_bytes=dl,
        rules=dict( issue_min_chars=100, max_changed_files=30, max_edited_functions=20, per_repo_cap="ml_fetch --per-repo (12)",
                    gold="spangold.py: changed base lines -> outermost fn/method span of ripwire's own index; tests and added files excluded",
                    queries="q1200 = whitespace-collapsed title+\\n+body cut to 1,200 chars (training canon); qfull = the whole collapsed issue" ) )
    json.dump( lock, open( os.path.join( d, "DATA_LOCK.json" ), "w" ), indent=1, sort_keys=True )
    if o.get( "commit-dir" ):
        os.makedirs( o["commit-dir"], exist_ok=True )
        pub = json.loads( json.dumps( lock ) )
        ff = pub["file_facts"]
        ff["at"] = dict( repos=len( ff["at"] ), sha256=hashlib.sha256( json.dumps( ff["at"], sort_keys=True ).encode() ).hexdigest() )
        ff["at_unrecorded"] = len( ff["at_unrecorded"] )      # a pair wrote the file, then failed; its retry found it there
        ff["repos_without"] = dict( repos=len( ff["repos_without"] ), sorted_lower_sha256=hashlib.sha256(
            "".join( x.lower() + "\n" for x in sorted( ff["repos_without"] ) ).encode() ).hexdigest() )
        json.dump( pub, open( os.path.join( o["commit-dir"], f"{lang}.json" ), "w" ), indent=1, sort_keys=True )
    return lock, [ r for r in dumps.values() if r["status"] != "ok" ]

def main():
    o, langs = M.C.opts( sys.argv[1:] )
    locks = {}
    for l in langs:
        locks[l], _ = lock_lang( l, o )
    peak = [ json.load( open( f ) ) for f in glob.glob( os.path.join( M.ROOT, "work", "disk_w*.json" ) ) ]
    L = [ "| lang | repos | issues | multi-fn % | multi-file % | median issue chars | 200+ chars % | >1200 chars % | tune/dev-A/dev-B issues | given anchors | download GB |",
          "|---|---|---|---|---|---|---|---|---|---|---|" ]
    for l, k in locks.items():
        u, s = k["usable"], k["splits"]
        L.append( f"| {l} | {u['repos']} | {u['issues']} | {u['multi_function_pct']} | {u['multi_file_pct']} | {u['issue_chars_median']} | {u['issue_200plus_pct']} | "
                  f"{u['issue_over_1200_pct']} | {s['tune']['issues']}/{s['devA']['issues']}/{s['devB']['issues']} | {k['given']['anchored_queries']} | "
                  f"{k['download_bytes'] / 1e9:.2f} |" )
    L.append( "" )
    for l, k in locks.items():
        L.append( f"- **{l}**: fetch {json.dumps( k['fetch_status'] )}; dump {json.dumps( k['dump_status'] )}; base_from {json.dumps( k['usable']['base_from'] )}; "
                  f"python-pair repo overlap {k['usable']['python_pair_repo_overlap']} repos / {k['usable']['python_pair_repo_overlap_issues']} issues; "
                  f"--defs window {json.dumps( { x: k['defs_window'][x] for x in ( 'all', 'w16', 'w16_gold_differs', 'w16_gold_differs_skipped' ) } )}" )
    if peak:
        L.append( f"\nDisk: lowest free seen {min( p['min_free_gib'] for p in peak )} GiB; largest worker scratch {max( p['max_work_bytes'] for p in peak ) / 2**30:.2f} GiB." )
    open( os.path.join( M.ROOT, "REPORT.md" ), "w" ).write( "\n".join( L ) + "\n" )
    print( "\n".join( L ) )

if __name__ == "__main__":
    main()
