#!/usr/bin/env python3
"""helpsplit.py -- split the --help / --help=all catalog into ENTRIES and pin each one on its own manifest line.

WHY: test/printffmtparitycheck.sh used to pin `help` and `help_all` as ONE stdout hash each, so every PR that
added or edited any flag's help moved the same two manifest lines, and every pair of such PRs conflicted on
them (about 12 open PRs at once on 2026-11-30, each rebase forcing a re-pin). Pinned per entry, a PR that edits
--foo moves the --foo line, a PR that adds --bar adds the --bar line (plus the successor's order pointer), and
git merges the two cleanly. The fence is not weakened: the entries concatenated in order ARE the output, byte
for byte (asserted on every run), and each entry's predecessor is pinned, so a moved byte, a reordered entry, an
added or a dropped entry each FAIL and name the entry.

THE SPLIT RULE is the catalog's own line contract (src/cli.h, the HelpTier / line-role comment, which
docs/docs_commands_build.py parse_help() also reads): a line indented EXACTLY FOUR spaces starts a row (a flag,
an attribute, or a row of prose); EXACTLY TWO starts a section header; a non-blank line at column 0 that
follows a blank line (or opens the text) starts a top-level prose paragraph. Every other line -- deeper
continuation, blank -- belongs to the chunk above it. A chunk is the line that starts it through the byte
before the next start, so the chunks tile the output with no gap and no overlap.

KEYS: a row whose first token is a flag (-x, --x...), a placeholder (<dir>) or an attribute (name="...") is
keyed by that token cut at its first `=` or `[` (`--top-k=N` -> `--top-k`, `-h, --help` -> `-h`). A section is
`section:<slug>` and prose is `~<slug of its first four words>`. A key seen again gets `#2`, `#3`, ...

MANIFEST LINE (one per chunk):  LABEL@KEY PREV SHA256     PREV is the previous chunk's key, `^` for the first.

Subcommands
    split LABEL FILE              print the manifest lines for FILE, in output order
    compare LABEL FILE MANIFEST   compare FILE against MANIFEST's LABEL@ lines; one FAIL line per moved entry
    chunks FILE DIR               write each chunk to DIR/NNNNN and its key to DIR/keys (the reconstruction arm)
    diffmanifest OLD NEW          name every line that moved between two manifests (the UPDATE_GOLDEN report);
                                  then `moved=<space-separated first fields>` and `unchanged=N`

Exit: 0 ok, 1 a FAIL was printed, 2 usage/IO error, 3 the chunks did not reconstruct the input (a splitter bug).
"""
import hashlib
import re
import sys

# A catalog that splits into fewer chunks than this has lost its row structure (an indentation change, an
# empty capture); the per-entry pin would then degrade to one whole-output line and the merge conflict this
# file exists to remove would come back silently. The live catalog has ~200 rows in each tier.
MIN_ENTRIES = 150

_KEY_UNSAFE = re.compile( r'[^A-Za-z0-9_.<>:~#+-]' )


def _lines( data ):
    """Split bytes into lines that KEEP their trailing b'\\n' (the last one may have none)."""
    out = []
    start = 0
    while start < len( data ):
        nl = data.find( b'\n', start )
        end = len( data ) if nl < 0 else nl + 1
        out.append( data[ start:end ] )
        start = end
    return out


def _indent( line ):
    return len( line ) - len( line.lstrip( b' ' ) )


def _isBlank( line ):
    return line.strip( b' \t\r\n' ) == b''


def _slug( text, words ):
    lowered = text.decode( 'utf-8', 'replace' ).lower()
    parts = [ p for p in re.split( r'[^a-z0-9]+', lowered ) if p ][ :words ]
    return ( '-'.join( parts ) or 'x' )[ :48 ]


def _rowKey( body ):
    token = body.split()[ 0 ].decode( 'utf-8', 'replace' )
    if token.startswith( ( '-', '<' ) ) or '=' in token:
        cut = re.split( r'[=\[]', token, maxsplit = 1 )[ 0 ].rstrip( ',' )
        return _KEY_UNSAFE.sub( '_', cut ) or 'x'
    return '~' + _slug( body, 4 )


def _startKey( line, prevLine ):
    """The key a line opens a chunk with, or None when it continues the chunk above."""
    if _isBlank( line ):
        return None
    ind = _indent( line )
    body = line[ ind: ]
    if ind == 4:
        return _rowKey( body )
    if ind == 2:
        head = body.decode( 'utf-8', 'replace' ).split( ' — ' )[ 0 ]
        return 'section:' + _slug( head.encode( 'utf-8' ), 8 )
    if ind == 0 and ( prevLine is None or _isBlank( prevLine ) ):
        return '~' + _slug( body, 4 )
    return None


def split( data ):
    """[ (key, chunkBytes) ] in output order; the chunks concatenate to exactly `data`."""
    chunks = []
    seen = {}
    prevLine = None
    for line in _lines( data ):
        key = _startKey( line, prevLine )
        if key is None and not chunks:
            key = '~head'                    # text that opens on a continuation line still gets a chunk
        if key is not None:
            seen[ key ] = seen.get( key, 0 ) + 1
            if seen[ key ] > 1:
                key = '%s#%d' % ( key, seen[ key ] )
            chunks.append( [ key, line ] )
        else:
            chunks[ -1 ][ 1 ] += line
        prevLine = line
    if b''.join( c[ 1 ] for c in chunks ) != data:
        sys.stdout.write( 'FAIL  helpsplit: the chunks do not reconstruct the input byte-for-byte (splitter bug)\n' )
        sys.exit( 3 )
    return [ ( k, b ) for k, b in chunks ]


def manifestLines( label, data ):
    out = []
    prev = '^'
    for key, chunk in split( data ):
        out.append( '%s@%s %s %s' % ( label, key, prev, hashlib.sha256( chunk ).hexdigest() ) )
        prev = key
    return out


def _read( path ):
    try:
        with open( path, 'rb' ) as f:
            return f.read()
    except OSError as e:
        sys.stderr.write( 'helpsplit: cannot read %s: %s\n' % ( path, e ) )
        sys.exit( 2 )


def _parse( lines, prefix ):
    pinned = {}
    for line in lines:
        fields = line.split()
        if len( fields ) == 3 and fields[ 0 ].startswith( prefix ):
            pinned[ fields[ 0 ] ] = ( fields[ 1 ], fields[ 2 ] )
    return pinned


def compare( label, path, manifestPath ):
    prefix = label + '@'
    want = _parse( _read( manifestPath ).decode( 'utf-8', 'replace' ).splitlines(), prefix )
    got = _parse( manifestLines( label, _read( path ) ), prefix )
    fail = False

    def no( msg ):
        nonlocal fail
        fail = True
        sys.stdout.write( '  FAIL  %s\n' % msg )

    if len( got ) < MIN_ENTRIES:
        no( '%s: the output split into %d entries, fewer than %d -- the catalog lost its row structure (premise)'
            % ( label, len( got ), MIN_ENTRIES ) )
    if len( want ) < MIN_ENTRIES:
        no( '%s: the manifest pins %d %s entries, fewer than %d (premise) -- re-pin with UPDATE_GOLDEN=1'
            % ( label, len( want ), prefix, MIN_ENTRIES ) )
    for key, ( prev, sha ) in got.items():
        if key not in want:
            no( '%s: new entry, not in the manifest (after %s)' % ( key, prev ) )
            continue
        wantPrev, wantSha = want[ key ]
        if sha != wantSha:
            no( '%s: entry bytes changed (sha256 %.12s -> %.12s) -- a printf-family conversion altered this help entry'
                % ( key, wantSha, sha ) )
        if prev != wantPrev:
            no( '%s: entry order changed (was after %s, now after %s)' % ( key, wantPrev, prev ) )
    for key in want:
        if key not in got:
            no( '%s: entry gone from the output (pinned after %s)' % ( key, want[ key ][ 0 ] ) )
    if not fail:
        sys.stdout.write( '  PASS  %s stdout: %d entries byte-identical, order intact, reconstruction exact\n'
                          % ( label, len( got ) ) )
    return 1 if fail else 0


def chunks( path, outDir ):
    keys = []
    for i, ( key, chunk ) in enumerate( split( _read( path ) ) ):
        with open( '%s/%05d' % ( outDir, i ), 'wb' ) as f:
            f.write( chunk )
        keys.append( key )
    with open( outDir + '/keys', 'w' ) as f:
        f.write( ''.join( k + '\n' for k in keys ) )
    return 0


def _loadRows( path ):
    """{ first field: the remaining fields } for every non-blank manifest line; a missing file is empty."""
    try:
        text = _read( path ).decode( 'utf-8', 'replace' )
    except SystemExit:
        text = ''
    return { f[ 0 ]: f[ 1: ] for f in ( line.split() for line in text.splitlines() ) if f }


# What each field of a manifest line means, per line kind: ( index after the name, label, shown hash width ).
# An order field shows the whole predecessor key; a hash field shows its first 8 hex digits.
_ENTRY_FIELDS = ( ( 1, 'bytes ', 8 ), ( 0, 'order  after', None ) )      # LABEL@KEY PREV SHA
_VERB_FIELDS = ( ( 1, 'STDOUT', 8 ), ( 2, 'STDERR', 8 ), ( 0, 'exit  ', None ) )   # LABEL RC OUT ERR


def _describeMove( name, was, now ):
    for index, what, width in ( _ENTRY_FIELDS if '@' in name else _VERB_FIELDS ):
        before = was[ index ] if index < len( was ) else '-'
        after = now[ index ] if index < len( now ) else '-'
        if before != after:
            sys.stdout.write( '  MOVED   %-28s %s %s -> %s\n' % ( name, what, before[ :width ], after[ :width ] ) )


def diffmanifest( oldPath, newPath ):
    old, new = _loadRows( oldPath ), _loadRows( newPath )
    for name in old:
        if name not in new:
            sys.stdout.write( '  DROPPED %s (was in the previous manifest)\n' % name )
    for name, now in new.items():
        if name not in old:
            sys.stdout.write( '  ADDED   %s\n' % name )
        elif old[ name ] != now:
            _describeMove( name, old[ name ], now )
    moved = { n for n in old if n not in new } | { n for n in new if old.get( n ) != new[ n ] }
    sys.stdout.write( 'moved=%s\n' % ' '.join( sorted( moved ) ) )
    sys.stdout.write( 'unchanged=%d\n' % len( set( new ) - moved ) )
    return 0


def main( argv ):
    if len( argv ) == 4 and argv[ 1 ] == 'split':
        sys.stdout.write( ''.join( l + '\n' for l in manifestLines( argv[ 2 ], _read( argv[ 3 ] ) ) ) )
        return 0
    if len( argv ) == 5 and argv[ 1 ] == 'compare':
        return compare( argv[ 2 ], argv[ 3 ], argv[ 4 ] )
    if len( argv ) == 4 and argv[ 1 ] == 'chunks':
        return chunks( argv[ 2 ], argv[ 3 ] )
    if len( argv ) == 4 and argv[ 1 ] == 'diffmanifest':
        return diffmanifest( argv[ 2 ], argv[ 3 ] )
    sys.stderr.write( __doc__ )
    return 2


if __name__ == '__main__':
    sys.exit( main( sys.argv ) )
