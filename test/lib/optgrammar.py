#!/usr/bin/env python3
"""optgrammar.py — read src/ the way the BINARY UNDER TEST was compiled, for gates that derive a table from source.

WHY. An optional grammar (CMake -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON) defines RIPWIRE_HAVE_SYSTEMVERILOG for every target,
and every per-language row it adds (the Lang enumerator, kLangTable's extensions, langTag's tag, LangFacts, the lint
tables ...) sits inside `#ifdef RIPWIRE_HAVE_SYSTEMVERILOG`. A gate that harvests such a table with a regex over the raw
text sees BOTH branches, so against a default binary it expects rows the binary was never compiled with (and against an
ON binary it can take the wrong `#else` twin first). This module is the one place that answers "which RIPWIRE_HAVE_*
macros does this binary define" and "what does this source text look like under them".

Only `RIPWIRE_HAVE_*` conditionals are evaluated; every other preprocessor line is left exactly as written, so a gate
reading an `#if defined( _WIN32 )` block sees what it always saw.

The binary names its optional grammars on its `--version` line (`grammars+=systemverilog`, lang.h
kOptionalGrammarsVersionToken); grammar `x` is macro RIPWIRE_HAVE_X. A default binary prints no such token.

usage as a module:   sys.path.insert( 0, "<repo>/test/lib" ); import optgrammar
                     defs = optgrammar.build_defines( bin )          # {"RIPWIRE_HAVE_SYSTEMVERILOG"} or set()
                     text = optgrammar.active_source( raw, defs )
usage as a script:   optgrammar.py defines BIN                       # one macro per line
                     optgrammar.py svoffset QUALITY_H                # kSvIdentityOffset (base + rev * stride)
                     optgrammar.py grammars BIN                      # one optional grammar name per line
                     optgrammar.py source BIN FILE                   # FILE as BIN was compiled (stdout)
"""
import re
import subprocess
import sys

_COND = re.compile( r'^\s*#\s*(ifdef|ifndef|else|endif|if|elif)\b\s*(\w*)' )


def optional_grammars( binary ):
    """The optional grammars BIN compiled in, from its --version line (empty for a default build)."""
    out = subprocess.run( [ binary, "--version" ], capture_output=True, text=True, check=False ).stdout
    m = re.search( r"grammars\+=([a-z0-9_,]+)", out )
    return [ g for g in m.group( 1 ).split( "," ) if g ] if m else []


def build_defines( binary ):
    return { "RIPWIRE_HAVE_" + g.upper() for g in optional_grammars( binary ) }


def active_source( text, defines ):
    """TEXT with every RIPWIRE_HAVE_* #ifdef/#ifndef/#else/#endif evaluated against DEFINES: the inactive branch's lines
    and the directive lines themselves are dropped. Nested and unrelated conditionals keep their lines; an unrelated
    #if/#ifdef only pushes a pass-through frame so its #else/#endif are matched to it, not to ours."""
    out = []
    stack = []   # frames: ( ours: bool, active_before: bool, branch_active: bool )
    active = True
    for line in text.splitlines( keepends=True ):
        m = _COND.match( line )
        if m:
            kind, name = m.group( 1 ), m.group( 2 )
            if kind in ( "ifdef", "ifndef" ) and name.startswith( "RIPWIRE_HAVE_" ):
                taken = ( name in defines ) == ( kind == "ifdef" )
                stack.append( ( True, active, taken ) )
                active = active and taken
                continue
            if kind in ( "if", "ifdef", "ifndef" ):
                stack.append( ( False, active, True ) )
            elif kind in ( "else", "elif" ) and stack and stack[ -1 ][ 0 ]:
                if kind == "elif":
                    raise ValueError( "optgrammar: #elif after a RIPWIRE_HAVE_* #ifdef is not supported" )
                ours, before, taken = stack[ -1 ]
                stack[ -1 ] = ( ours, before, not taken )
                active = before and not taken
                continue
            elif kind == "endif" and stack:
                ours, before, _ = stack.pop()
                if ours:
                    active = before
                    continue
        if active:
            out.append( line )
    if stack and any( f[ 0 ] for f in stack ):
        raise ValueError( "optgrammar: unterminated RIPWIRE_HAVE_* conditional" )
    return "".join( out )


_SVCONST = re.compile( r'^inline constexpr std::uint32_t (kSvIdentityBase|kSvIdentityStride|kSvExtractionRev)\s*=\s*(\d+);', re.M )


def sv_identity_offset( quality_text ):
    """quality.h's kSvIdentityOffset = kSvIdentityBase + kSvExtractionRev * kSvIdentityStride (the ON build's identity is
    kParserVer plus it). None when any of the three is missing."""
    c = { k: int( v ) for k, v in _SVCONST.findall( quality_text ) }
    if len( c ) != 3:
        return None
    return c[ "kSvIdentityBase" ] + c[ "kSvExtractionRev" ] * c[ "kSvIdentityStride" ]


def _main( argv ):
    if len( argv ) >= 3 and argv[ 1 ] == "defines":
        print( "\n".join( sorted( build_defines( argv[ 2 ] ) ) ) )
        return 0
    if len( argv ) >= 3 and argv[ 1 ] == "grammars":
        print( "\n".join( optional_grammars( argv[ 2 ] ) ) )
        return 0
    if len( argv ) >= 3 and argv[ 1 ] == "svoffset":
        with open( argv[ 2 ], encoding="utf-8" ) as f:
            off = sv_identity_offset( f.read() )
        if off is None:
            return 1
        print( off )
        return 0
    if len( argv ) >= 4 and argv[ 1 ] == "source":
        with open( argv[ 3 ], encoding="utf-8" ) as f:
            sys.stdout.write( active_source( f.read(), build_defines( argv[ 2 ] ) ) )
        return 0
    sys.stderr.write( __doc__ )
    return 2


if __name__ == "__main__":
    sys.exit( _main( sys.argv ) )
