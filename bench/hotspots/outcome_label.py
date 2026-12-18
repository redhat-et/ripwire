#!/usr/bin/env python3
"""Symbol-level outcome label: "touched again soon" and "reverted" (Q2, research survey 2026-12-18).

A reusable eval component. Given a repository, a start commit T and an end time U, it reads every non-merge commit
that is reachable from the tip, NOT reachable from T, and committed at or before U, and labels the symbols those
commits touched:

  retouch  the symbol was changed by two distinct commits whose committer times are at most RETOUCH_DAYS apart.
           RETOUCH_DAYS defaults to 14, quality.h's kShortHorizonDays: the same "rewritten again within two weeks
           of landing" reading --quality-delta's short-horizon-churn kind uses, applied forward in time.
  revert   the symbol was changed by a commit that reverts another one: its message carries git's own
           "This reverts commit <sha>" line, or its subject starts with Revert " (the hosted-merge spelling).

The label is about the CODE, never about who wrote it: bot commits are left out only because ripwire's churn
leaves them out (a [bot] name or email), so the label and the ranking read the same commit population.

SYMBOL IDENTITY. A symbol is (path, the function-context line git prints on each hunk header), with git's own
language drivers switched on per extension (cpp, python, java, golang, rust, ruby, csharp, php, objc, kotlin and
a JS/TS pattern defined here). A hunk outside any function maps to "<file-scope>". This is git's view of the
enclosing definition, not ripwire's parse: it is cheap and language-wide, and it can misname a hunk that edits a
signature line (git reports the PREVIOUS definition) or spans two functions (git names the first). Those errors
move a hunk between two symbols of the SAME file, so a file-level reading of the label is unaffected by them.

What is NOT a label: SZZ blame. SZZ is near a trivial baseline on controlled histories (161 vs 160 of SZZBench's
279 scenarios, arXiv 2611.17669) and keyword fix-labelling recovers fewer than half of fixes (2609.21616). This
label asks a narrower question with a checkable answer: did the code need touching again, soon, or undoing.

    outcome_label.py --repo R --start SHA --until EPOCH [--tip REF] [--root SUBDIR] [--retouch-days 14] --json
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

RETOUCH_DAYS = 14   # quality.h kShortHorizonDays
FILE_SCOPE = "<file-scope>"

# git's built-in userdiff drivers, by extension. Extensions with no built-in driver fall to the JS/TS pattern below
# or to git's default heuristic (a line starting with a letter, '_' or '$').
DRIVERS = {
    "cpp": ( "c", "h", "cc", "cpp", "cxx", "hh", "hpp", "hxx", "inl", "ipp", "cu", "cuh", "metal" ),
    "objc": ( "m", "mm" ),
    "python": ( "py", "pyi" ),
    "java": ( "java", ),
    "golang": ( "go", ),
    "rust": ( "rs", ),
    "ruby": ( "rb", ),
    "csharp": ( "cs", ),
    "php": ( "php", ),
    "kotlin": ( "kt", "kts" ),
    "bash": ( "sh", "bash" ),
    "rwjs": ( "js", "jsx", "mjs", "cjs", "ts", "tsx", "mts", "cts" ),
}
# git has no JS/TS driver. A function, a method with a body, an arrow bound to a name, or a class.
JS_XFUNCNAME = ( r"^[ \t]*((export[ \t]+)?(default[ \t]+)?(async[ \t]+)?function[ \t*]*[A-Za-z_$][A-Za-z0-9_$]*.*"
                 r"|(export[ \t]+)?(default[ \t]+)?(abstract[ \t]+)?class[ \t]+[A-Za-z_$].*"
                 r"|((public|private|protected|static|async|get|set|readonly)[ \t]+)*[A-Za-z_$][A-Za-z0-9_$]*[ \t]*\([^;]*\)[ \t]*(:[^;{]*)?\{.*"
                 r"|(export[ \t]+)?(const|let|var)[ \t]+[A-Za-z_$][A-Za-z0-9_$]*[ \t]*=[ \t]*(async[ \t]*)?(\([^)]*\)|[A-Za-z_$][A-Za-z0-9_$]*)[ \t]*=>.*)$" )

REVERT_BODY = re.compile( r"This reverts commit ([0-9a-f]{7,40})" )
REVERT_SUBJECT = re.compile( r"^Revert [\"']" )
BOT = re.compile( r"\[bot\]", re.IGNORECASE )
HUNK = re.compile( r"^@@ -\d+(?:,\d+)? \+\d+(?:,\d+)? @@ ?(.*)$" )


def attributes_file( work_dir ):
    """A gitattributes file that switches the drivers above on, outside the repository (nothing in it is written)."""
    path = os.path.join( work_dir, "outcome_label.gitattributes" )
    with open( path, "w" ) as fh:
        for driver, exts in sorted( DRIVERS.items() ):
            for ext in exts:
                fh.write( "*.%s diff=%s\n" % ( ext, driver ) )
    return path


def no_lazy_fetch_env():
    """The environment every git call here runs in. A blob-less partial clone fetches a missing blob from its remote
    on demand, which would turn a read-only measurement into network traffic and writes to someone's repository;
    GIT_NO_LAZY_FETCH makes that a plain error instead (git 2.45+)."""
    env = dict( os.environ )
    env["GIT_NO_LAZY_FETCH"] = "1"
    return env


def refuse_partial_clone( repo ):
    """A partial clone has no blobs for most of its history, so a label mined from it is silently short. Refuse."""
    r = subprocess.run( [ "git", "-C", repo, "config", "--get-regexp", r"^(extensions\.partialclone|remote\..*\.partialclonefilter)$" ],
                        capture_output=True, text=True )
    if r.returncode not in ( 0, 1 ):   # git config --get-regexp exits 1 for "no such key", which is the full-clone answer
        raise RuntimeError( "git config failed in %s: %s" % ( repo, r.stderr.strip() ) )
    if r.stdout.strip():
        raise RuntimeError( "%s is a partial clone (%s): its history has no blobs to diff; use a full clone" % ( repo, r.stdout.strip() ) )


def git_log_patches( repo, start, tip, until_epoch, root ):
    with tempfile.TemporaryDirectory( prefix="outcome_label." ) as work:
        attrs = attributes_file( work )
        cmd = [ "git", "-C", repo, "-c", "core.quotepath=false", "-c", "core.attributesFile=" + attrs,
                "-c", "diff.rwjs.xfuncname=" + JS_XFUNCNAME,
                "log", "--no-merges", "--no-renames", "--no-ext-diff", "--no-textconv", "--no-color", "-U0", "-p",
                "--until=@%d" % until_epoch,
                "--format=%x01%H %ct%x1f%an <%ae>%x1f%B%x02", "%s..%s" % ( start, tip ) ]
        if root:
            cmd += [ "--", root ]
        r = subprocess.run( cmd, capture_output=True, env=no_lazy_fetch_env() )
        if r.returncode != 0:
            raise RuntimeError( "git log failed: " + r.stderr.decode( "utf-8", "replace" ) )
        return r.stdout.decode( "utf-8", "replace" )


def patch_symbols( patch ):
    """{(path, function-context)} for every hunk of one commit's -U0 patch."""
    symbols = set()
    path = None
    for line in patch.split( "\n" ):
        if line.startswith( "diff --git " ):
            # --no-renames: a/X and b/X name the same path; take the b side
            m = re.match( r'^diff --git "?a/(.*?)"? "?b/(.*?)"?$', line )
            path = m.group( 2 ) if m else None
            continue
        m = HUNK.match( line )
        if m and path is not None:
            symbols.add( ( path, m.group( 1 ).strip() or FILE_SCOPE ) )
    return symbols


def parse_commits( text, until_epoch ):
    """[(sha, epoch, author, message, {(path, context), ...})], oldest first. --until is re-checked here because git
    reads it as a FILTER only for commits it walks; the range already bounds the walk at T."""
    commits = []
    for chunk in text.split( "\x01" )[1:]:
        head, _, patch = chunk.partition( "\x02" )
        meta, author, message = ( head.split( "\x1f", 2 ) + [ "", "" ] )[:3]
        sha, epoch = meta.split()
        if int( epoch ) <= until_epoch:
            commits.append( ( sha, int( epoch ), author, message, patch_symbols( patch ) ) )
    commits.sort( key=lambda c: ( c[1], c[0] ) )
    return commits


def label_symbols( commits, retouch_days=RETOUCH_DAYS ):
    """{(path, symbol): {"retouch": bool, "revert": bool, "commits": n}} over the given commits."""
    horizon = retouch_days * 86400
    times = {}
    labels = {}
    for sha, epoch, author, message, symbols in commits:
        if BOT.search( author ):
            continue
        subject = message.split( "\n", 1 )[0]
        is_revert = bool( REVERT_BODY.search( message ) or REVERT_SUBJECT.match( subject ) )
        for key in symbols:
            rec = labels.setdefault( key, { "retouch": False, "revert": False, "commits": 0 } )
            rec["commits"] += 1
            rec["revert"] = rec["revert"] or is_revert
            seen = times.setdefault( key, [] )
            if seen and epoch - seen[-1] <= horizon:
                rec["retouch"] = True
            seen.append( epoch )
    return labels


def file_labels( symbol_labels ):
    """{path: {"positive": bool, "retouch_syms": n, "revert_syms": n, "touched_syms": n}}"""
    out = {}
    for ( path, _sym ), rec in symbol_labels.items():
        f = out.setdefault( path, { "positive": False, "retouch_syms": 0, "revert_syms": 0, "touched_syms": 0 } )
        f["touched_syms"] += 1
        f["retouch_syms"] += int( rec["retouch"] )
        f["revert_syms"] += int( rec["revert"] )
        f["positive"] = f["positive"] or rec["retouch"] or rec["revert"]
    return out


def mine( repo, start, tip, until_epoch, root="", retouch_days=RETOUCH_DAYS ):
    refuse_partial_clone( repo )
    commits = parse_commits( git_log_patches( repo, start, tip, until_epoch, root ), until_epoch )
    syms = label_symbols( commits, retouch_days )
    return { "commits": len( commits ),
             "reverts": sum( 1 for c in commits if REVERT_BODY.search( c[3] ) or REVERT_SUBJECT.match( c[3].split( "\n", 1 )[0] ) ),
             "symbols": syms, "files": file_labels( syms ) }


def main():
    ap = argparse.ArgumentParser( description=__doc__.split( "\n" )[0] )
    ap.add_argument( "--repo", required=True )
    ap.add_argument( "--start", required=True, help="T: label commits after this one (not reachable from it)" )
    ap.add_argument( "--tip", default="HEAD" )
    ap.add_argument( "--until", type=int, required=True, help="U: committer epoch bound, inclusive" )
    ap.add_argument( "--root", default="" )
    ap.add_argument( "--retouch-days", type=int, default=RETOUCH_DAYS )
    args = ap.parse_args()
    res = mine( args.repo, args.start, args.tip, args.until, args.root, args.retouch_days )
    syms = { "%s\t%s" % k: v for k, v in sorted( res["symbols"].items() ) }
    json.dump( { "commits": res["commits"], "reverts": res["reverts"], "files": res["files"], "symbols": syms }, sys.stdout,
               indent=1, sort_keys=True )
    sys.stdout.write( "\n" )


if __name__ == "__main__":
    main()
