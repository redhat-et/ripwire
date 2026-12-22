#!/usr/bin/env python3
# ml_repos.py — stage 1: candidate repos for one language from GitHub repository search (the Python miner's PyPI seed has no GitHub-only
# equivalent per ecosystem, and the network rule allows GitHub only). Query: primary language L, stars >= MIN_STARS, pushed since PUSHED,
# not archived, not a fork; sorted by stars, up to PAGES pages of 100. Kept: not held out (ml_common.excluded, forks/renames by name),
# not a template or mirror, issues enabled, size <= MAX_KB (the full-history pack size: a proxy that bounds the shallow checkout),
# no tutorial/list/course words in the name or description. The kept repos are ordered by sha256("ripwire-ml-repos\0" + repo), so stage 2
# walks a sample that is not just the most-starred few.
#   ml_repos.py LANG [--pages=5] [--min-stars=300] [--max-kb=250000] [--pushed=2026-09-01]
# Writes <root>/<LANG>/repos.json. Rerun = the same search again (results move with GitHub; the file records the query and the date).
import os, sys, json, re, time, hashlib
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M
C = M.C

SALT = "ripwire-ml-repos"
NOT_CODE_NAME = re.compile( r"awesome|tutorial|interview|leetcode|course|cheat.?sheet|roadmap|exercises|^the-?algorithms$|books?$|^learn|-examples?$|homework|demos?$|samples?$", re.I )
NOT_CODE_DESC = re.compile( r"awesome list|curated list|tutorial|interview|online course|roadmap|cheat.?sheet|homework|sample (app|code)", re.I )

def main():
    o, a = C.opts( sys.argv[1:] )
    lang = a[0]; L = M.LANGS[lang]
    pages = int( o.get( "pages", "5" ) ); min_stars = int( o.get( "min-stars", "300" ) ); max_kb = int( o.get( "max-kb", "250000" ) )
    pushed = o.get( "pushed", "2026-09-01" )
    full, names = M.load_exclude()
    q = f'language:"{L["gh"]}" stars:>={min_stars} pushed:>={pushed} archived:false fork:false'
    seen, kept, drop = set(), [], {}
    for page in range( 1, pages + 1 ):
        txt = C.rest( [ "-X", "GET", "search/repositories", "-f", f"q={q}", "-f", "sort=stars", "-f", "order=desc", "-f", "per_page=100", "-f", f"page={page}" ] )
        time.sleep( 2.5 )                                   # search API: 30 requests / minute
        if txt is None:                                     # never commit a failed or partial search: the previous snapshot stays
            C.log( f"# {lang}: search page {page} failed; repos.json not written" ); sys.exit( 2 )
        items = json.loads( txt ).get( "items" ) or []
        for it in items:
            repo = it["full_name"]
            if repo.lower() in seen: continue
            seen.add( repo.lower() )
            why = M.excluded( repo, full, names )
            if not why and ( it.get( "is_template" ) or it.get( "mirror_url" ) ): why = "template or mirror"
            if not why and not it.get( "has_issues" ): why = "issues disabled"
            if not why and ( it.get( "language" ) or "" ) != L["gh"]: why = "primary language differs"
            if not why and int( it.get( "size" ) or 0 ) > max_kb: why = f"size > {max_kb} KB"
            if not why and ( NOT_CODE_NAME.search( it.get( "name" ) or "" ) or NOT_CODE_DESC.search( it.get( "description" ) or "" ) ): why = "list/tutorial/course words"
            if why:
                drop[why] = drop.get( why, 0 ) + 1; continue
            kept.append( dict( repo=repo, stars=it.get( "stargazers_count" ), size_kb=it.get( "size" ), pushed=it.get( "pushed_at" ),
                               default_branch=it.get( "default_branch" ) ) )
        if len( items ) < 100: break
    kept.sort( key=lambda r: hashlib.sha256( f"{SALT}\0{r['repo'].lower()}".encode() ).hexdigest() )
    out = dict( lang=lang, query=q, sort="stars desc", pages=pages, max_kb=max_kb, date=time.strftime( "%Y-%m-%d" ), order_salt=SALT,
                seen=len( seen ), kept=len( kept ), dropped=drop, repos=kept )
    C.write_json_atomic( os.path.join( M.lang_dir( lang ), "repos.json" ), out )
    C.log( f"# {lang}: seen {len( seen )}, kept {len( kept )}, dropped {drop}" )

if __name__ == "__main__":
    main()
