#!/usr/bin/env bash
# outsideimportcheck.sh — a call through an ES import of a package OUTSIDE the tree never binds by name to an in-repo namesake.
#
#   test/outsideimportcheck.sh                          # uses build/ripwire on test/outsideimportfix
#   RIPWIRE_BIN=asan/ripwire test/outsideimportcheck.sh
#   test/outsideimportcheck.sh build_base/ripwire       # the RED run (a pre-change binary)
#
# THE DEFECT (RESOLVE-GAPS-STUDY BRIEF-6, openclaw: 8,887 split sites, 87,020 false edges). FE-A's rule (3) OUTSIDE PACKAGES
# (graph.h FalseEdgeRules) reads a member call's receiver through the file's MODULE ALIASES: `require( 'pkg' )` and
# `import * as ns from 'pkg'`. An ES DEFAULT import (`import path from "node:path"`) and a named import used as a receiver
# (`import { promises } from "node:fs"`) are JsImport bindings, which never joined that set: `path.resolve( x )` went to the
# name ladder and bound to every in-repo `resolve` (via=name, a split), or was declined beside them.
#
# THE CONTRACT. A member call whose receiver root is a value ES import the import binder itself proved outside the tree
# (graph.h pinJsImport: JsImportOutcome::External — a `node:` specifier, a bare one no tsconfig path, workspace package or
# module-vocabulary segment places in the tree, or one a package.json above the importer declares from outside the tree) is EXTERNAL: one `C external` census row with no target, never a caller row
# on an in-repo namesake. Everything else keeps its ladder: a receiver some declaration in the call's scope shadows, an
# in-repo default import, a workspace package's default import, and a parameter of an in-repo type.
#
# ARMS (one fixture root per language; each root is indexed on its own).
#   (D) default import of an outside module as a receiver: node:path, node:fs/promises, a bare package (upath); also in
#       root tsonly/, whose files hold no require or namespace import (the module vocabulary is built for the import alone).
#   (N) a NAMED import of an outside module as a receiver (`import { promises } from "node:fs"`).
#   (K) controls the old rule already decided (namespace import, require) stay external.
#   (S) near misses keep their edges: a local `const path = new PathBuilder()` shadowing the import, a parameter `path:
#       PathBuilder`, an in-repo default import (object and function), a workspace package's default import, a tsconfig `paths` alias
#       (`@core`: no segment of it names a directory, yet the project config places it in the tree), and an
#       in-repo named import `it` beside a vitest `it` in another file.
#   (P) Python twin (already decided before this change, pinned here): `os.path.join`, `osp.join` and `path.join` never
#       reach the in-repo `join`; `paths.join` through `from pkg import paths` does.
#   (V) a NAMED import from a declared dependency whose name a directory of the tree also spells (`import { it, describe }
#       from "vitest"` beside test/vitest/): the module vocabulary alone cannot prove it outside, but the root package.json
#       declares vitest from the registry and no project config places it, so `it( … )` is external — never the in-repo
#       helper `it` (on openclaw, ~121 k declined sites); `vi.fn()` through `import { vi } from "vitest"` likewise never reaches
#       the in-repo `fn`. A `link:` dependency (libs/mylib) is the near miss: its default and named imports keep their edges.
#   (M) a MEMBER call whose method merely shares its spelling with a name the file imports from outside (`import { render }
#       from "@solidjs/web"` beside `Panel.render()`) is not that import's call: it keeps its edge to the static method.
# STATED FLOOR. A bare specifier that no package.json above the importer declares, and whose spelling a directory or file
# stem of the tree shares, stays undecided (the escape hatch that keeps an unconfigured workspace package in).

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
FIX="$ROOT/test/outsideimportfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" outsideimportcheck   # a binary that cannot run fails every arm: stop before them
echo "outsideimportcheck: BIN=$BIN  FIX=$FIX"
export RIPWIRE_HOME="$TMP/home" TMPDIR="$TMP"
mkdir -p "$RIPWIRE_HOME"

for r in ts tsonly py; do
    if ! "$BIN" "$FIX/$r" --no-cache --pin-census="$TMP/$r.tsv" >"$TMP/$r.map.xml" 2>"$TMP/$r.err"; then no "($r) the census run exited non-zero"; fi
    n="$( grep -c '^C	' "$TMP/$r.tsv" 2>/dev/null )"
    if [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "($r) census written ($n call rows)"; else no "($r) the census holds no call row — every arm below would be vacuous"; fi
done

# site ROOT FILE CALLER CALLEE — the census dispositions of that call ("external", "bound:<target file>", ...), sorted, ","-joined
site(){
    python3 - "$TMP/$1.tsv" "$2" "$3" "$4" <<'PY'
import sys
census, path, caller, callee = sys.argv[ 1: ]
seen = []
for line in open( census, encoding="utf-8", errors="replace" ):
    f = line.rstrip( "\n" ).split( "\t" )
    if len( f ) < 9 or f[ 0 ] != "C":
        continue
    head, _, tail = f[ 5 ].partition( "::" )
    if head.lstrip( "./" ) == path and tail.rsplit( "#", 1 )[ 0 ].split( "::" )[ -1 ] == caller and f[ 6 ] == callee:
        seen.append( f[ 1 ] + ( ":" + f[ 7 ].partition( "::" )[ 0 ].lstrip( "./" ) if f[ 7 ] else "" ) )
print( ",".join( sorted( set( seen ) ) ) or "none" )
PY
}
# external ROOT FILE CALLER CALLEE — the call is one `C external` row and nothing else
external(){
    local got; got="$( site "$1" "$2" "$3" "$4" )"
    if [ "$got" = "external" ]; then ok "($1) $2 $3 → $4 is external (no in-repo target)"
    else no "($1) $2 $3 → $4 is [$got], want [external]"; fi
}
# reaches ROOT FILE CALLER CALLEE TARGETFILE — some census row binds the call to a definition in TARGETFILE
reaches(){
    local got; got="$( site "$1" "$2" "$3" "$4" )"
    if printf '%s' "$got" | tr ',' '\n' | grep -q ":$5\$"; then ok "($1) $2 $3 → $4 keeps its edge into $5 [$got]"
    else no "($1) $2 $3 → $4 is [$got], want an edge into $5"; fi
}
# callers_lack ROOT SYM CALLER — --callers=SYM has no row for CALLER
callers_lack(){
    local out; out="$( "$BIN" "$FIX/$1" --no-cache --callers="$2" 2>&1 )"
    if ! grep -q '<callers' <<<"$out"; then no "($1) --callers=$2 produced no <callers> answer"; return; fi
    if grep -q "<s [^>]*n=\"$3\"" <<<"$out"; then no "($1) --callers=$2 still lists $3: $( grep -o "<s [^>]*n=\"$3\"[^>]*>" <<<"$out" | head -1 )"
    else ok "($1) --callers=$2 does not list $3 ($( grep -o 'count="[0-9]*"' <<<"$out" | head -1 ))"; fi
}

echo "=== (D) default import of an outside module as a receiver ==="
external ts app.ts go resolve
external ts fsread.ts load readFile
external ts pkgdefault.ts viaPackage resolve
external ts shadow.ts outer resolve
callers_lack ts util/path.ts:resolve go
callers_lack ts util/path.ts:resolve viaPackage
callers_lack ts util/path.ts:readFile load
callers_lack ts packages/pathlib/index.ts:resolve go
external tsonly app.ts go resolve
callers_lack tsonly util/path.ts:resolve go

echo "=== (N) a named import of an outside module as a receiver ==="
external ts fsnamed.ts loadNamed readFile
callers_lack ts util/path.ts:readFile loadNamed

echo "=== (V) a named import of a declared outside dependency, spelled like an in-tree directory ==="
external ts test/a.test.ts suite it
external ts test/a.test.ts suite describe
callers_lack ts test/helpers/it.ts:it suite
callers_lack ts test/helpers/it.ts:describe suite
external ts test/c.test.ts mocks fn
callers_lack ts test/helpers/it.ts:fn mocks

echo "=== (K) the shapes the old rule decided stay external ==="
external ts nsimport.ts viaNamespace resolve
external ts cjs.js viaRequire resolve

echo "=== (S) near misses keep their edges ==="
reaches ts shadow.ts build resolve util/builder.ts
reaches ts param.ts viaParam resolve util/builder.ts
reaches ts inrepo.ts useHelpers normalize util/helpers.ts
reaches ts inrepo.ts useRunner runAll util/runner.ts
reaches ts workspace.ts viaWorkspace resolve packages/pathlib/index.ts
reaches ts aliased.ts viaPathAlias normalize util/helpers.ts
reaches ts test/b.test.ts ownHelper it test/helpers/it.ts
reaches ts linked.ts viaLink vendorJoin libs/mylib/index.ts
reaches ts staticrender.ts mountPanel render staticrender.ts
reaches ts linked.ts viaLinkNamed vendorJoin libs/mylib/index.ts

echo "=== (P) Python: an outside module's attribute never reaches the in-repo namesake ==="
for c in via_os via_alias via_from; do callers_lack py pkg/paths.py:join "$c"; done
reaches py own.py via_own join pkg/paths.py

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
