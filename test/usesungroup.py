#!/usr/bin/env python3
"""usesungroup.py — the inverse of the --uses file-grouped rows (src/usesgroup.h). stdin -> stdout.

    <f p="FILE"><u role="R" l="L1,L2" in="scope::name" .../></f>
becomes one flat row per listed line, in order:
    <u role="R" p="FILE:L1" in_id="FILE::scope::name" .../><u role="R" p="FILE:L2" in_id="FILE::scope::name" .../>
Everything outside an <f>...</f> container passes through byte for byte, so a gate written against the flat
rows pipes the answer through this and reads what it always read. An <f .../> that closes itself (an --impact
importer row) is not a container and is left alone.
"""
import re
import sys

TOKEN = re.compile( r'<!--.*?-->|<[^>]*>|[^<]+', re.S )
ATTR = re.compile( r'([\w:.-]+)="([^"]*)"' )


def ungroup( text ):
    out, file = [], None
    for tok in TOKEN.findall( text ):
        opened = re.fullmatch( r'<f p="([^"]*)">', tok )
        if opened and file is None:
            file = opened.group( 1 )
        elif tok == '</f>' and file is not None:
            file = None
        elif file is not None and tok.startswith( '<u ' ):
            attrs = ATTR.findall( tok )
            for line in dict( attrs )[ 'l' ].split( ',' ):
                flat = [ ( 'p', f'{file}:{line}' ) if k == 'l' else ( 'in_id', f'{file}::{v}' ) if k == 'in' else ( k, v ) for k, v in attrs ]
                out.append( '<u' + ''.join( f' {k}="{v}"' for k, v in flat ) + '/>' )
        else:
            out.append( tok )
    return ''.join( out )


if __name__ == '__main__':
    sys.stdout.write( ungroup( sys.stdin.read() ) )
