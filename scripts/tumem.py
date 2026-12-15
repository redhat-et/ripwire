#!/usr/bin/env python3
"""scripts/tumem.py — per-translation-unit compile memory, and which project functions the compiler inlines.

Issue #1040: src/main.cpp grew to need 8+ GiB to compile with GCC 13 (v0.6.10 peaked at 3.7 GiB), because
the headers it includes are almost all inline code. Two numbers are needed to fix and then hold that:

  measure   compile every C++ TU of one CMake target, ONE AT A TIME, under /usr/bin/time, and record each
            TU's maximum resident set size. Prints a table, writes a TSV, and compares every TU with the
            budget in .github/compile-memory-budget.txt. REPORT-ONLY by default: a TU over budget prints
            OVER BUDGET and the exit status stays 0. --enforce (or RIPWIRE_TU_MEM_ENFORCE=1) makes it exit 1.
  inline    compile ONE TU with the target's own flags plus the compiler's inlining record, and list the
            project functions (defined in a src/ header) that were inlined at least once:
            function, header, compiler, count, line. That list is the keep-list for the #1040 split: a
            function a Release compiler inlines stays in its header; long bodies no compiler inlines may move
            to a .cpp.

Both read the command lines from the build tree's compile_commands.json (configure with
-DCMAKE_EXPORT_COMPILE_COMMANDS=ON, then build the ripwire_version_stamp and ripwire_source_identity targets so
the generated headers and source_identity.cpp exist). A TU belongs to the target when its object is written under
CMakeFiles/<target>.dir/. Needs python3, /usr/bin/time, and for inline also c++filt and llvm-dwarfdump.

Locating a callee: an inline remark (GCC -fopt-info-inline-optimized, clang -Rpass=inline) names the callee but
gives only the call site, and "is this one of ours" needs the callee's DEFINITION. The inline compile adds -g
(which does not change code generation) and the callee is located through the object's DWARF: by name for GCC, and
for clang through its -fsave-optimization-record YAML, whose Callee argument carries the definition, falling back to
the DWARF when LLVM deleted the callee before writing the remark. Names are normalized (no return type, parameters
or template arguments) so the GCC and clang lists union on (function, header). Lambdas are not listed, and a callee
neither source locates is counted in the summary: each list is a floor.

Usage:
    python3 scripts/tumem.py measure --build build --target ripwire --tsv out/tumem.tsv [--summary FILE] [--enforce]
    python3 scripts/tumem.py inline  --build build --target ripwire --tu src/main.cpp --outdir out [--summary FILE]
"""

import argparse
import glob
import gzip
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time

ROOT = os.path.realpath( os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )
DEFAULT_BUDGET_FILE = os.path.join( ROOT, ".github", "compile-memory-budget.txt" )
TIME_BIN = "/usr/bin/time"


def die( msg ):
    print( "tumem: " + msg, file = sys.stderr )
    sys.exit( 1 )


def read_budget_mib( path ):
    """The first line that is not blank and not a # comment is the budget, in MiB (an integer)."""
    with open( path ) as fh:
        for raw in fh:
            text = raw.split( "#", 1 )[ 0 ].strip()
            if text:
                if not text.isdigit() or int( text ) <= 0:
                    die( "%s: budget must be a positive integer number of MiB, got %r" % ( path, text ) )
                return int( text )
    die( "%s: no budget number found" % path )


def target_entries( build, target ):
    """The compile_commands.json entries whose object lands under CMakeFiles/<target>.dir/, C++ only, in file order."""
    path = os.path.join( build, "compile_commands.json" )
    if not os.path.isfile( path ):
        die( "%s missing: configure with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON" % path )
    with open( path ) as fh:
        entries = json.load( fh )
    marker = "CMakeFiles/%s.dir/" % target
    out = []
    for e in entries:
        args = e[ "arguments" ] if "arguments" in e else shlex.split( e[ "command" ] )
        obj = e.get( "output" )
        if obj is None and "-o" in args:
            obj = args[ args.index( "-o" ) + 1 ]
        if not obj or marker not in obj.replace( "\\", "/" ):
            continue
        if not e[ "file" ].endswith( ( ".cpp", ".cc", ".cxx" ) ):
            continue
        out.append( { "dir": e[ "directory" ], "file": e[ "file" ], "args": args, "obj": obj } )
    # Premise check: a target with no TUs means the compile database or the target name is wrong, never a pass.
    if not out:
        die( "no C++ translation units of target %r in %s" % ( target, path ) )
    return out


def tu_label( path ):
    """A TU's name relative to the source root, or build-tree-relative (generated/...) when it is generated."""
    real = os.path.realpath( path )
    if real.startswith( ROOT + os.sep ):
        rel = os.path.relpath( real, ROOT )
        # A build tree inside the checkout (build/generated/source_identity.cpp) names itself from its own root.
        m = re.search( r"(^|/)(generated/.*)$", rel )
        return m.group( 2 ) if m and not rel.startswith( "src/" ) else rel
    m = re.search( r"(generated/.*)$", real )
    return m.group( 1 ) if m else real


def parse_max_rss_kib( text ):
    """GNU time -v: 'Maximum resident set size (kbytes): N'. BSD/macOS time -l: 'N  maximum resident set size' (bytes)."""
    m = re.search( r"Maximum resident set size \(kbytes\):\s*(\d+)", text )
    if m:
        return int( m.group( 1 ) )
    m = re.search( r"^\s*(\d+)\s+maximum resident set size", text, re.M )
    if m:
        return int( m.group( 1 ) ) // 1024
    return None


def compile_measured( entry, extra, workdir, tag ):
    """Run one compile under /usr/bin/time. Returns (rc, max_rss_kib, wall_s, stderr_path)."""
    workdir = os.path.abspath( workdir )   # the compile runs in entry["dir"], so a relative path would resolve there
    os.makedirs( workdir, exist_ok = True )
    timefile = os.path.join( workdir, tag + ".time" )
    errfile = os.path.join( workdir, tag + ".stderr" )
    flag = "-v" if sys.platform.startswith( "linux" ) else "-l"
    cmd = [ TIME_BIN, flag, "-o", timefile ] + entry[ "args" ] + extra
    t0 = time.monotonic()
    with open( errfile, "wb" ) as err:
        rc = subprocess.call( cmd, cwd = entry[ "dir" ], stdout = subprocess.DEVNULL, stderr = err )
    wall = time.monotonic() - t0
    rss = None
    if os.path.isfile( timefile ):
        with open( timefile, errors = "replace" ) as fh:
            rss = parse_max_rss_kib( fh.read() )
    return rc, rss, wall, errfile


def compiler_family( args ):
    exe = os.path.basename( args[ 0 ] )
    if "clang" in exe:
        return "clang"
    if re.search( r"(^|-)(g\+\+|gcc|c\+\+)(-\d+)?$", exe ):
        return "clang" if "clang" in compiler_version( args ).lower() else "gcc"
    die( "cannot tell the compiler family of %r" % args[ 0 ] )


def compiler_version( args ):
    """The first line of `<compiler> --version`; a compiler that cannot say is a broken build tree."""
    res = subprocess.run( [ args[ 0 ], "--version" ], capture_output = True, text = True )
    if res.returncode != 0 or not res.stdout.strip():
        die( "%s --version failed (rc=%d)" % ( args[ 0 ], res.returncode ) )
    return res.stdout.splitlines()[ 0 ].strip()


def mem_total_mib():
    """The machine's RAM from /proc/meminfo, or None off Linux (the summary then omits the RAM note)."""
    if not os.path.isfile( "/proc/meminfo" ):
        return None
    with open( "/proc/meminfo" ) as fh:
        for line in fh:
            if line.startswith( "MemTotal:" ):
                return int( line.split()[ 1 ] ) // 1024
    return None


def append_summary( path, text ):
    if path:
        with open( path, "a" ) as fh:
            fh.write( text )


# ---------------------------------------------------------------- measure
def tu_status( rc, mib, budget, ram ):
    if rc != 0 or mib is None:
        status = "FAILED rc=%d" % rc
    elif mib > budget:
        status = "OVER BUDGET"
    else:
        status = "ok"
    # A compile that filled the machine's RAM was capped by it (the rest went to swap): the number is a floor.
    if mib is not None and ram and mib >= ram * 0.9:
        status += " (at RAM limit: a lower bound)"
    return status


def measure_all( entries, extra, workdir, budget, ram ):
    """Compile each TU in turn. Returns (rows, failed): rows = (label, rss_kib, mib, wall, status), largest first."""
    rows, failed = [], []
    for e in entries:
        label = tu_label( e[ "file" ] )
        print( "tumem: compiling %s ..." % label, flush = True )
        rc, rss, wall, errfile = compile_measured( e, extra, workdir, re.sub( r"[^A-Za-z0-9_.-]", "_", label ) )
        mib = rss // 1024 if rss is not None else None
        status = tu_status( rc, mib, budget, ram )
        if status.startswith( "FAILED" ):
            failed.append( ( label, rc, errfile ) )
        rows.append( ( label, rss, mib, wall, status ) )
        print( "tumem: %s max_rss=%s MiB wall=%.0f s %s" % ( label, mib, wall, status ), flush = True )
    rows.sort( key = lambda r: -( r[ 1 ] or 0 ) )
    return rows, failed


def write_measure_tsv( path, rows, budget, cxx ):
    os.makedirs( os.path.dirname( os.path.abspath( path ) ), exist_ok = True )
    with open( path, "w" ) as fh:
        fh.write( "tu\tmax_rss_kib\tmax_rss_mib\twall_s\tbudget_mib\tstatus\tcompiler\n" )
        for label, rss, mib, wall, status in rows:
            fh.write( "%s\t%s\t%s\t%.1f\t%d\t%s\t%s\n" % ( label, "" if rss is None else rss, "" if mib is None else mib,
                                                       wall, budget, status, cxx ) )


def measure_markdown( rows, over, cxx, target, budget, budget_label, enforce, ram ):
    md = [ "### Compile memory per translation unit (%s)\n\n" % cxx,
           "Target `%s`, one TU at a time. Budget: %d MiB per TU (`%s`). " % ( target, budget, budget_label ),
           "Mode: %s.%s\n\n" % ( "enforcing" if enforce else "report-only (a TU over budget does not fail this job)",
                                 " Runner RAM: %d MiB." % ram if ram else "" ),
           "| TU | peak RSS (MiB) | wall (s) | status |\n|---|---:|---:|---|\n" ]
    for label, _, mib, wall, status in rows:
        md.append( "| `%s` | %s | %.0f | %s |\n" % ( label, "-" if mib is None else mib, wall, status ) )
    md.append( "\n" )
    if over:
        md.append( "**OVER BUDGET:** %s\n\n" % ", ".join( "`%s` (%d MiB)" % ( r[ 0 ], r[ 2 ] ) for r in over ) )
    return "".join( md )


def measure_entries( a ):
    entries = target_entries( a.build, a.target )
    if a.only:
        entries = [ e for e in entries if re.search( a.only, tu_label( e[ "file" ] ) ) ]
        if not entries:
            die( "--only %r matches no TU of target %r" % ( a.only, a.target ) )
    return entries


def cmd_measure( a ):
    budget = read_budget_mib( a.budget_file )
    realBudget = os.path.realpath( a.budget_file )
    budget_label = os.path.relpath( realBudget, ROOT ) if realBudget.startswith( ROOT + os.sep ) else a.budget_file
    enforce = a.enforce or os.environ.get( "RIPWIRE_TU_MEM_ENFORCE", "0" ) == "1"
    entries = measure_entries( a )
    cxx = compiler_version( entries[ 0 ][ "args" ] )
    ram = mem_total_mib()
    extra = shlex.split( a.extra_flags ) if a.extra_flags else []
    rows, failed = measure_all( entries, extra, os.path.join( a.build, "tumem" ), budget, ram )
    write_measure_tsv( a.tsv, rows, budget, cxx )
    over = [ r for r in rows if r[ 4 ].startswith( "OVER BUDGET" ) ]
    text = measure_markdown( rows, over, cxx, a.target, budget, budget_label, enforce, ram )
    print( text )
    append_summary( a.summary, text )

    for label, rc, errfile in failed:
        print( "tumem: FAILED to compile %s (rc=%d); last lines of %s:" % ( label, rc, errfile ), file = sys.stderr )
        with open( errfile, errors = "replace" ) as fh:
            sys.stderr.write( "".join( fh.readlines()[ -20: ] ) )
    if failed:
        return 1   # a missing measurement is never a pass, report-only or not
    if over:
        print( "tumem: OVER BUDGET (%d MiB): %s" % ( budget, ", ".join( r[ 0 ] for r in over ) ) )
        if enforce:
            return 1
    return 0


# ---------------------------------------------------------------- inline
def is_project_header( path ):
    """The callee's definition file, as a src/-relative header path, or None when it is not one of ours.

    Clang may write a DebugLoc File relative to a directory that is neither the build nor the source root
    (seen: 'wt/src/x.h' for a checkout named wt), so a relative path that does not exist as joined is matched by
    its last 'src/' tail against the source root.
    """
    if not path:
        return None
    real = os.path.realpath( path )
    if not os.path.exists( real ):
        tail = path.replace( os.sep, "/" ).rpartition( "src/" )
        if not tail[ 1 ]:
            return None
        real = os.path.realpath( os.path.join( ROOT, "src", tail[ 2 ] ) )
    if not real.startswith( ROOT + os.sep ):
        return None
    rel = os.path.relpath( real, ROOT ).replace( os.sep, "/" )
    if rel.startswith( "src/" ) and rel.endswith( ( ".h", ".hpp", ".hh", ".inc" ) ):
        return rel
    return None


YAML_START = re.compile( r"^--- !(\w+)" )
YAML_FILE = re.compile( r"File:\s*(?:'((?:[^']|'')*)'|([^,}]+))" )
YAML_LINE = re.compile( r"Line:\s*(\d+)" )


class ClangYamlReader:
    """Line reader for clang's .opt.yaml: collects the callees of !Passed inline remarks and every argument DebugLoc.

    Shape (machine-written; a flow mapping may wrap onto continuation lines when the path is long):
        --- !Passed
        Pass:            inline
        Name:            Inlined
        ...
        Args:
          - String:          ''''
          - Callee:          _ZN2rw3fooEv
            DebugLoc:        { File: 'src/x.h', Line: 12, Column: 0 }
          - String:          ''' inlined into '''
          - Caller:          _ZN2rw3barEv
            DebugLoc:        { File: 'src/y.h', Line: 40, Column: 0 }
    """

    def __init__( self ):
        self.inlines = []      # mangled callee names of !Passed inline remarks, one per inline
        self.locs = {}         # mangled name -> (file, line), from any Callee/Caller argument that carries one
        self.kind = self.passName = None
        self.argName = None    # the Callee/Caller argument a following DebugLoc belongs to
        self.pending = ""      # a DebugLoc flow mapping whose closing brace has not been read yet

    def take_loc( self, text ):
        fm = YAML_FILE.search( text )
        lm = YAML_LINE.search( text )
        if fm and self.argName and self.argName not in self.locs:
            f = fm.group( 1 ).replace( "''", "'" ) if fm.group( 1 ) is not None else fm.group( 2 ).strip()
            self.locs[ self.argName ] = ( f, int( lm.group( 1 ) ) if lm else 0 )
        self.argName = None

    def feed( self, line ):
        if self.pending:
            self.pending += " " + line.strip()
            if "}" in line:
                self.take_loc( self.pending )
                self.pending = ""
            return
        m = YAML_START.match( line )
        if m:
            self.kind, self.passName, self.argName = m.group( 1 ), None, None
        elif line.startswith( "Pass:" ):
            self.passName = line.split( ":", 1 )[ 1 ].strip()
        else:
            self.feed_arg( line )

    def feed_arg( self, line ):
        s = line.strip()
        if s.startswith( ( "- Callee:", "- Caller:" ) ):
            self.argName = s.split( ":", 1 )[ 1 ].strip().strip( "'" )
            if s.startswith( "- Callee:" ) and self.kind == "Passed" and self.passName == "inline":
                self.inlines.append( self.argName )
        elif self.argName and s.startswith( "DebugLoc:" ) and line.startswith( " " ):
            value = s.split( ":", 1 )[ 1 ]
            if "}" in value:
                self.take_loc( value )
            else:
                self.pending = value
        elif s.startswith( "- " ) or not line.startswith( " " ):
            self.argName = None


def clang_inline_records( path, resolve_dir, objpath ):
    """Yield (callee_name, callee_file, callee_line) for every !Passed inline remark in a clang .opt.yaml.

    A Callee's DebugLoc is its definition (its DISubprogram). LLVM drops it when the inline deletes the callee
    (the last call of a linkonce function: its body and !dbg go before the remark is written), so a callee
    without one is looked up in every other Callee/Caller DebugLoc of the file, then in the object's DWARF
    (the compile adds -g: the abstract DW_TAG_subprogram of an inlined function survives its deletion). What is
    still unresolved is yielded with an empty file and counted by the caller, never silently dropped.
    """
    reader = ClangYamlReader()
    with open( path, errors = "replace" ) as fh:
        for raw in fh:
            reader.feed( raw.rstrip( "\n" ) )
    locs = reader.locs
    if any( c not in locs for c in reader.inlines ):
        for name, loc in dwarf_scan( objpath ).items():
            locs.setdefault( name, loc )
    demangled = demangle_no_params( reader.inlines )
    for c in reader.inlines:
        f, ln = locs.get( c, ( "", 0 ) )
        if f and not os.path.isabs( f ):
            f = os.path.join( resolve_dir, f )
        yield normalize_name( demangled.get( c, c ) ), f, ln


DIE_START = re.compile( r"^0x[0-9a-f]+:\s+(DW_TAG_\w+|NULL)" )
DIE_ATTR = re.compile( r"^\s+(DW_AT_linkage_name|DW_AT_decl_file|DW_AT_decl_line)\s+\((.*)\)\s*$" )


def find_dwarfdump():
    for name in ( "llvm-dwarfdump", "dwarfdump" ):
        if shutil.which( name ):
            return shutil.which( name )
    versioned = sorted( glob.glob( "/usr/bin/llvm-dwarfdump-*" ) + glob.glob( "/usr/lib/llvm-*/bin/llvm-dwarfdump" ) )
    return versioned[ -1 ] if versioned else None


def dwarf_scan( objpath ):
    """mangled name -> (decl_file, decl_line) for every DIE of an object that carries a linkage name and a decl_file
    (for a member function that is its declaration inside the class). Needs the object compiled with -g.

    llvm-dwarfdump --debug-info prints one DIE per block: '0x...:  DW_TAG_subprogram' then indented attributes such
    as DW_AT_linkage_name ("_ZN2rw3fooEv") and DW_AT_decl_file ("/abs/src/x.h"). Streamed: main.cpp's dump is large.
    """
    tool = find_dwarfdump()
    if not tool:
        die( "no llvm-dwarfdump on PATH (apt install llvm)" )
    locs = {}
    cur = {}

    def close():
        name = cur.get( "DW_AT_linkage_name" )
        if name and "DW_AT_decl_file" in cur and name not in locs:
            line = cur.get( "DW_AT_decl_line", "0" )
            locs[ name ] = ( cur[ "DW_AT_decl_file" ], int( line ) if line.isdigit() else 0 )

    proc = subprocess.Popen( [ tool, "--debug-info", objpath ], stdout = subprocess.PIPE, text = True, errors = "replace" )
    for line in proc.stdout:
        if DIE_START.match( line ):
            close()
            cur = {}
            continue
        m = DIE_ATTR.match( line )
        if m:
            cur[ m.group( 1 ) ] = m.group( 2 ).strip( '"' )
    close()
    if proc.wait() != 0:
        die( "%s --debug-info %s failed" % ( tool, objpath ) )
    return locs


def demangle_no_params( names ):
    """mangled -> demangled without parameter lists (c++filt -p), in one batch."""
    names = sorted( set( names ) )
    filt = shutil.which( "c++filt" )
    if not filt or not names:
        return {}
    res = subprocess.run( [ filt, "-p" ], input = "\n".join( names ) + "\n", capture_output = True, text = True )
    lines = res.stdout.splitlines()
    if res.returncode != 0 or len( lines ) != len( names ):
        die( "c++filt -p failed (rc=%d, %d of %d names)" % ( res.returncode, len( lines ), len( names ) ) )
    return dict( zip( names, lines ) )


OPERATOR = re.compile( r"operator\s*(\(\)|\[\]|<=>|<<=|>>=|<<|>>|<=|>=|->\*|->|<|>|[^\s(<]+)" )
CLONE_SUFFIX = re.compile( r"\.(isra|constprop|part|cold|lto_priv)(\.\d+)?" )


def normalize_name( text ):
    """One spelling of a function for both compilers: qualified name, no return type, no parameters, no template
    arguments. GCC 'const uint32_t* sparseCsr<T>::rowOffsets() const [with T = float]' and clang's demangled
    'sparseCsr<float>::rowOffsets' both become 'sparseCsr::rowOffsets'. Returns None for a lambda: a lambda's body
    lives inside its enclosing function and has no placement of its own.
    """
    if "<lambda" in text or "{lambda" in text:
        return None
    text = re.sub( r" \[with .*\]$", "", text )
    text = CLONE_SUFFIX.sub( "", text )
    ops = []

    def protect( m ):
        ops.append( "operator" + m.group( 1 ) )
        return "@OP%d@" % ( len( ops ) - 1 )

    text = OPERATOR.sub( protect, text )
    prev = None
    while prev != text:
        prev, text = text, re.sub( r"<[^<>]*>", "", text )
    text = text.split( "(", 1 )[ 0 ].strip()
    text = text.split()[ -1 ] if text.split() else text
    text = text.lstrip( "*&" )
    return re.sub( r"@OP(\d+)@", lambda m: ops[ int( m.group( 1 ) ) ], text )


GCC_REMARK = re.compile( r"optimized:\s+Inlin(?:ing|ed) (.+?)/\d+ into " )


def dwarf_names_by_key( objpath ):
    """normalized name -> { decl_file: min decl_line } over every linkage name in the object's DWARF."""
    byName = {}
    locs = dwarf_scan( objpath )
    names = demangle_no_params( locs )
    for mangled, ( f, ln ) in locs.items():
        key = normalize_name( names.get( mangled, mangled ) )
        if key:
            files = byName.setdefault( key, {} )
            files[ f ] = min( ln, files.get( f, ln ) )
    return byName


def gcc_inline_records( textfile, objpath, resolve_dir ):
    """GCC: yield (callee_name, callee_file, callee_line) per inline remark in -fopt-info-inline-optimized output.

    A remark names the callee ('Inlining const T* sparseCsr<T>::values() const [with T = float]/6321 into ...') but
    locates only the call site. GCC's -fsave-optimization-record JSON does locate the callee, but GCC builds it in
    memory for the whole TU (4.6x the compile's peak RSS on src/infra/diagnostics.cpp), which main.cpp cannot afford.
    So the callee is located by name in the object's DWARF (the compile adds -g): every linkage name with a
    decl_file, demangled and normalized the same way. A name defined in several files yields one row per file
    (conservative for a keep-list; overloads in one file count once); a name with none is yielded with an empty file.
    """
    byName = dwarf_names_by_key( objpath )
    with open( textfile, errors = "replace" ) as fh:
        for line in fh:
            m = GCC_REMARK.search( line )
            if not m:
                continue
            key = normalize_name( m.group( 1 ) )
            files = byName.get( key ) if key else None
            if not files:
                yield key, "", 0   # key None = a lambda; otherwise unresolved
                continue
            for f, ln in sorted( files.items() ):
                yield key, f if os.path.isabs( f ) else os.path.join( resolve_dir, f ), ln


def inline_flags( family, outdir, base ):
    """The flags the inline compile adds, and the file the remarks land in. -g lets the object's DWARF locate a
    callee (see gcc_inline_records / clang_inline_records); -g does not change code generation."""
    if family == "gcc":
        out = os.path.join( outdir, "%s.gcc.opt-info-inline.txt" % base )
        return [ "-g", "-fopt-info-inline-optimized=" + out ], out
    out = os.path.join( outdir, "%s.clang.opt.yaml" % base )
    return [ "-g", "-Rpass=inline", "-fsave-optimization-record",
             "-foptimization-record-file=" + out, "-foptimization-record-passes=inline" ], out


def tally_inlines( it ):
    """One row per source function (normalized name, defining header): every instantiation and every call site it was
    inlined into counted together. The normalized name is the same for both compilers, so two TSVs union on it.
    Returns (counts, total, unresolved, lambdas); counts = { (name, header): (count, first line) }."""
    counts = {}
    total = unresolved = lambdas = 0
    for name, f, ln in it:
        total += 1
        if name is None:
            lambdas += 1
            continue
        if not f:
            unresolved += 1
            continue
        hdr = is_project_header( f )
        if hdr is not None:
            c, firstLine = counts.get( ( name, hdr ), ( 0, ln ) )
            counts[ ( name, hdr ) ] = ( c + 1, min( firstLine, ln ) )
    return counts, total, unresolved, lambdas


def write_inline_tsv( path, counts, family ):
    rows = sorted( ( name, hdr, c, ln ) for ( name, hdr ), ( c, ln ) in counts.items() )
    with open( path, "w" ) as fh:
        fh.write( "function\theader\tcompiler\tcount\tline\n" )
        for name, hdr, c, ln in rows:
            fh.write( "%s\t%s\t%s\t%d\t%d\n" % ( name, hdr, family, c, ln ) )


def cmd_inline( a ):
    entries = target_entries( a.build, a.target )
    want = os.path.realpath( os.path.join( ROOT, a.tu ) )
    entry = next( ( e for e in entries if os.path.realpath( e[ "file" ] ) == want ), None )
    if entry is None:
        die( "%s is not a TU of target %r" % ( a.tu, a.target ) )
    family = compiler_family( entry[ "args" ] )
    cxx = compiler_version( entry[ "args" ] )
    outdir = os.path.abspath( a.outdir )
    os.makedirs( outdir, exist_ok = True )
    base = os.path.basename( a.tu )
    flags, remarks = inline_flags( family, outdir, base )
    extra = ( shlex.split( a.extra_flags ) if a.extra_flags else [] ) + flags
    objpath = os.path.join( entry[ "dir" ], entry[ "obj" ] )
    print( "tumem: compiling %s with the %s inlining record ..." % ( a.tu, family ), flush = True )
    rc, rss, wall, errfile = compile_measured( entry, extra, outdir, base + "." + family + ".inline" )
    if rc != 0:
        with open( errfile, errors = "replace" ) as fh:
            sys.stderr.write( "".join( fh.readlines()[ -20: ] ) )
        die( "compile of %s failed (rc=%d)" % ( a.tu, rc ) )
    if not os.path.isfile( remarks ):
        die( "%s wrote no inline remarks at %s" % ( family, remarks ) )
    if family == "gcc":
        it = gcc_inline_records( remarks, objpath, entry[ "dir" ] )
        source = "inline remarks (-fopt-info-inline-optimized)"
    else:
        it = clang_inline_records( remarks, entry[ "dir" ], objpath )
        source = "inline remarks (-Rpass=inline, from its optimization record)"

    counts, total, unresolved, lambdas = tally_inlines( it )
    # Premise check: a compile that inlined nothing at all means the record was not read, never "nothing to keep".
    if total == 0:
        die( "%s: zero %s; the flags or the parser are wrong" % ( family, source ) )
    tsv = os.path.join( outdir, "inline-%s-%s.tsv" % ( family, base ) )
    write_inline_tsv( tsv, counts, family )
    headers = { hdr for ( _, hdr ) in counts }
    text = ( "### Inlined project functions: `%s` (%s)\n\n" % ( a.tu, cxx ) +
             "%d %s; %d distinct functions defined in %d `src/` headers were inlined at least once "
             "(`%s`; count = %s per function). Peak RSS of this compile (with -g and the inline report on): %s MiB, %.0f s.\n\n"
             % ( total, source, len( counts ), len( headers ), os.path.basename( tsv ), source, rss // 1024 if rss else "-", wall ) )
    if lambdas:
        text += "%d inlines of lambdas are not listed: a lambda lives inside its enclosing function.\n\n" % lambdas
    if unresolved:
        text += ( "%d inlines name a callee that neither the record nor the object's debug info locates; they are not "
                  "in the list, so the list is a floor for this compiler.\n\n" % unresolved )
    print( text )
    append_summary( a.summary, text )
    return 0


def main():
    p = argparse.ArgumentParser( description = __doc__.split( "\n" )[ 0 ] )
    sub = p.add_subparsers( dest = "cmd", required = True )
    m = sub.add_parser( "measure", help = "peak RSS of every TU of a target, against the budget" )
    m.add_argument( "--build", required = True )
    m.add_argument( "--target", default = "ripwire" )
    m.add_argument( "--tsv", required = True )
    m.add_argument( "--budget-file", default = DEFAULT_BUDGET_FILE )
    m.add_argument( "--summary", default = os.environ.get( "GITHUB_STEP_SUMMARY" ) )
    m.add_argument( "--enforce", action = "store_true", help = "exit 1 when a TU is over budget (default: report only)" )
    m.add_argument( "--extra-flags", default = "", help = "appended to every compile (local toolchain workarounds)" )
    m.add_argument( "--only", default = "", help = "regex: measure only the TUs whose name matches (local dry runs)" )
    i = sub.add_parser( "inline", help = "project functions the compiler inlined in one TU" )
    i.add_argument( "--build", required = True )
    i.add_argument( "--target", default = "ripwire" )
    i.add_argument( "--tu", default = "src/main.cpp" )
    i.add_argument( "--outdir", required = True )
    i.add_argument( "--summary", default = os.environ.get( "GITHUB_STEP_SUMMARY" ) )
    i.add_argument( "--extra-flags", default = "" )
    a = p.parse_args()
    if not os.path.exists( TIME_BIN ):
        die( "%s not found (apt install time)" % TIME_BIN )
    return cmd_measure( a ) if a.cmd == "measure" else cmd_inline( a )


if __name__ == "__main__":
    sys.exit( main() )
