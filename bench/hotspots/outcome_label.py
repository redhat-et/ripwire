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
leaves them out, by the same predicate (src/gitmine.h isBotAuthor: a name, or an email's local part, that ENDS in
[bot], or one of the named automation accounts), so the label and the ranking read the same commit population.

SYMBOL IDENTITY. A symbol is (path, the function-context line git prints on each hunk header), with git's own
language drivers switched on per extension (cpp, python, java, golang, rust, ruby, csharp, php, objc, kotlin and
a JS/TS pattern defined here). A hunk outside any function maps to "<file-scope>". This is git's view of the
enclosing definition, not ripwire's parse: it is cheap and language-wide, and it can misname a hunk that edits a
signature line (git reports the PREVIOUS definition) or spans two functions (git names the first). Those errors
move a hunk between two symbols of the SAME file, so a file-level reading of the label is unaffected by them.

What is NOT a label: SZZ blame. SZZ is near a trivial baseline on controlled histories (161 vs 160 of SZZBench's
279 scenarios, arXiv 2611.17669) and keyword fix-labelling recovers fewer than half of fixes (2609.21616). This
label asks a narrower question with a checkable answer: did the code need touching again, soon, or undoing.

    outcome_label.py --repo R --start SHA --until EPOCH [--tip REF] [--root SUBDIR] [--retouch-days 14]

The answer is JSON on stdout (there is no other format).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

# The bot predicate is test/lib/history_oracle.py's is_bot: the churn oracle's copy of src/gitmine.h isBotAuthor (a name,
# or an email's local part, ENDING in [bot], or a named automation account), which churnjoincheck holds to the
# binary's own walk. One copy, so the label and the ranking cannot drift apart on whose commits count.
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "test", "lib" ) )
from history_oracle import is_bot as is_bot_author  # noqa: E402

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
HUNK = re.compile( r"^@@ -\d+(?:,\d+)? \+\d+(?:,\d+)? @@ ?(.*)$" )


_C_ESCAPES = { "a": 7, "b": 8, "t": 9, "n": 10, "v": 11, "f": 12, "r": 13, '"': 34, "\\": 92 }


def unquote_path( text ):
    """A path as git prints it in a patch header: verbatim, or C-quoted (\"...\" with \\t \\n \\\" \\\\ and \\ooo octal
    bytes), which git does for a tab, newline, quote or backslash even under core.quotepath=false."""
    if len( text ) < 2 or not ( text.startswith( '"' ) and text.endswith( '"' ) ):
        return text
    body, out, i = text[1:-1], bytearray(), 0
    while i < len( body ):
        c = body[i]
        if c != "\\" or i + 1 >= len( body ):
            out += c.encode( "utf-8", "surrogateescape" )
            i += 1
        elif body[i + 1] in "01234567":
            out.append( int( body[i + 1:i + 4], 8 ) & 0xFF )
            i += 4
        else:
            out.append( _C_ESCAPES.get( body[i + 1], ord( body[i + 1] ) ) )
            i += 2
    return out.decode( "utf-8", "replace" )


def header_path( line, prefix ):
    """The path on a '--- a/X' or '+++ b/X' line: the rest of the line, unambiguous (unlike 'diff --git a/X b/X',
    which cannot be split when X holds ' b/'). git appends a tab when X holds a space; None for /dev/null."""
    rest = line[4:]
    if rest.endswith( "\t" ):
        rest = rest[:-1]
    if rest == "/dev/null":
        return None
    rest = unquote_path( rest )   # git quotes the prefix with the path: "a/x\ty.py"
    return rest[len( prefix ):] if rest.startswith( prefix ) else None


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
                "--src-prefix=a/", "--dst-prefix=b/",   # a user's diff.noprefix / diff.mnemonicPrefix cannot move them
                "--until=@%d" % until_epoch,
                "--format=%x01%H %ct%x1f%an%x1f%ae%x1f%B%x02", "%s..%s" % ( start, tip ) ]
        if root:
            cmd += [ "--", root ]
        r = subprocess.run( cmd, capture_output=True, env=no_lazy_fetch_env() )
        if r.returncode != 0:
            raise RuntimeError( "git log failed: " + r.stderr.decode( "utf-8", "replace" ) )
        return r.stdout.decode( "utf-8", "replace" )


def header_line_path( line, path ):
    """Inside a file's patch header: the path a '--- a/X' (old side, kept only for a deletion) or '+++ b/X' line names;
    --no-renames makes the two the same path, so the b side wins unless it is /dev/null. Any other line: path unchanged."""
    if line.startswith( "--- " ):
        return header_path( line, "a/" )
    if line.startswith( "+++ " ):
        return header_path( line, "b/" ) or path
    return path


def patch_symbols( patch ):
    """{(path, function-context)} for every hunk of one commit's -U0 patch."""
    symbols = set()
    path = None
    in_header = False   # between 'diff --git' and the first hunk: a '--- ' there is a header, in a hunk a removed line
    for line in patch.split( "\n" ):
        if line.startswith( "diff --git " ):
            path, in_header = None, True
            continue
        m = HUNK.match( line )
        if m:
            in_header = False
            if path is not None:
                symbols.add( ( path, m.group( 1 ).strip() or FILE_SCOPE ) )
        elif in_header:
            path = header_line_path( line, path )
    return symbols


def parse_commits( text, until_epoch ):
    """[(sha, epoch, (author name, author email), message, {(path, context), ...})], oldest first. --until is re-checked here because git
    reads it as a FILTER only for commits it walks; the range already bounds the walk at T."""
    commits = []
    for chunk in text.split( "\x01" )[1:]:
        head, _, patch = chunk.partition( "\x02" )
        meta, name, email, message = ( head.split( "\x1f", 3 ) + [ "", "", "" ] )[:4]
        sha, epoch = meta.split()
        if int( epoch ) <= until_epoch:
            commits.append( ( sha, int( epoch ), ( name, email ), message, patch_symbols( patch ) ) )
    commits.sort( key=lambda c: ( c[1], c[0] ) )
    return commits


def label_symbols( commits, retouch_days=RETOUCH_DAYS ):
    """{(path, symbol): {"retouch": bool, "revert": bool, "commits": n}} over the given commits."""
    horizon = retouch_days * 86400
    times = {}
    labels = {}
    for sha, epoch, author, message, symbols in commits:
        if is_bot_author( *author ):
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
