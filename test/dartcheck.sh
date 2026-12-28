#!/usr/bin/env bash
# Dart grammar, definition shapes, call heads, cascades, and deterministic cache round trips.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${RIPWIRE_BIN:-$ROOT/build/ripwire}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"   # absolute: the several-roots arms run the binary from another directory
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/cache"
export XDG_CACHE_HOME="$TMP/cache"
cp -R "$ROOT/test/dartfix" "$TMP/fix"
"$BIN" "$TMP/fix" --no-cache > "$TMP/map.xml"
python3 - "$TMP/map.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
rows = list(root.iter('s'))
syms = {s.get('n'): s for s in rows}
def calls(name): return {c.get('n') for c in syms[name].iter('c')}

expected = {
    # math.dart
    'square', 'twice', 'secret', 'answer', 'branchy',
    'Calculator', 'total', 'accumulate', 'untouched',
    # widgets.dart
    'IntTransform', 'Mode', 'Loggable', 'log', 'emit', 'Doubling', 'doubled',
    'Builder', 'add', 'reset', 'build', 'transform',
}
assert set(syms) == expected, ('missing', expected - set(syms), 'extra', set(syms) - expected)

# Kinds: a class/mixin/extension/enum is not a fn.
assert syms['Calculator'].get('t') in ('cls', 'class'), syms['Calculator'].attrib
assert syms['Mode'].get('t') in ('enum', 'cls'), syms['Mode'].attrib
assert syms['square'].get('t') == 'fn', syms['square'].attrib
assert syms['accumulate'].get('t') == 'method', syms['accumulate'].attrib

# Call edges.
assert 'square' in calls('twice')
assert 'secret' in calls('answer')
assert 'square' in calls('branchy')
assert 'square' in calls('accumulate')
assert 'emit' in calls('log')
assert 'doubled' in calls('transform')
# THE CASCADE FLOOR (queries/dart/tags.scm). `this..add(1)..add(2)..reset()` invokes add and reset;
# the cascade receiver is NOT a call. The upstream grammar's shipped tags.scm over-captures here.
assert {'add', 'reset'} <= calls('build'), calls('build')
assert 'this' not in calls('build'), 'cascade receiver became a call edge'
assert 'items' not in calls('build'), 'cascade target field became a call edge'

# Negatives: a definition head is not a recursive call to itself.
assert 'untouched' not in calls('untouched'), 'method head became a recursive call'
assert not list(syms['Calculator'].iter('c')), 'method bodies leaked into the class row'
print('  PASS Dart definitions, members, call heads, cascades and negatives')
PY
for n in a b c; do "$BIN" "$TMP/fix" > "$TMP/$n.xml"; done
cmp "$TMP/map.xml" "$TMP/a.xml"
cmp "$TMP/a.xml" "$TMP/b.xml"
cmp "$TMP/b.xml" "$TMP/c.xml"
echo '  PASS cold/warm determinism and XML'
python3 - "$TMP/fix/math.dart" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1]); s = p.read_text()
assert 'return secret();' in s
p.write_text(s.replace('return secret();', 'return missing_secret();'))
PY
"$BIN" "$TMP/fix" --no-cache > "$TMP/mut.xml"
python3 - "$TMP/mut.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
syms = {s.get('n'): s for s in ET.parse(sys.argv[1]).iter('s')}
assert 'secret' in syms
assert 'secret' not in {c.get('n') for c in syms['answer'].iter('c')}
print('  PASS call-site mutation removes the edge')
PY

"$BIN" "$TMP/fix" --metrics --no-cache > "$TMP/metrics.xml"
python3 - "$TMP/metrics.xml" <<'PYMET'
import sys, xml.etree.ElementTree as ET
syms = {s.get('n'): s for s in ET.parse(sys.argv[1]).iter('s')}
assert syms['square'].get('params') == '1', syms['square'].attrib
assert syms['secret'].get('params') == '0', syms['secret'].attrib
assert syms['branchy'].get('cx') == '2', syms['branchy'].attrib
print('  PASS Dart parameter counts and branch metrics')
PYMET

mkdir "$TMP/broken"
printf 'class {\n  int broken() => 1;\n}\n' > "$TMP/broken/broken.dart"
"$BIN" "$TMP/broken" --no-cache > "$TMP/broken.xml"
xmllint --noout "$TMP/broken.xml"
echo '  PASS malformed unnamed class does not crash'

# ── constructors: the documented floor (queries/dart/tags.scm) ────────────────────────
# A constructor_signature carries the CLASS identifier first, then the constructor name for the
# named form. Only the first is captured, so C(), C.seeded() and factory C.fromA() are OVERLOADS
# of C rather than three distinct names — asserted here so a regression says which rule broke,
# and so the floor cannot quietly become a silent drop.
mkdir "$TMP/ctors"
cat > "$TMP/ctors/ctors.dart" <<'DART'
int answer() => 42;

class C {
  int _t = 0;
  C();
  C.seeded(int s) : _t = s;
  factory C.fromA() => C.seeded(answer());
  int plain() => 1;
}
DART
"$BIN" "$TMP/ctors" --no-cache > "$TMP/ctors.xml"
python3 - "$TMP/ctors.xml" <<'PYC'
import sys, xml.etree.ElementTree as ET
rows = list(ET.parse(sys.argv[1]).iter('s'))
syms = {s.get('n'): s for s in rows}
assert {'answer', 'C', 'plain'} == set(syms), set(syms)
assert 'C.seeded' not in syms and 'fromA' not in syms, 'named constructor escaped the documented floor'
# The class and its three constructors share the name C, so the row discloses the merge.
assert syms['C'].get('overloads') is not None, ('C did not disclose overloads', syms['C'].attrib)
# `C.seeded(answer())` resolves to the MEMBER name `seeded`, which has no definition here, so the
# call is unresolved — never silently bound to the class that swallowed the constructor's name.
cCalls = {c.get('n') for c in syms['C'].iter('c')}
assert 'seeded' not in cCalls, ('a named-constructor call bound to the class', cCalls)
assert 'C' not in cCalls, ('the class became its own callee', cCalls)
print('  PASS constructors index under the class name and disclose the merge')
PYC

# ── the language-registration surface: an indexed language a lens cannot analyse is DISCLOSED ──
# Appending a Lang is not one table: --nonlocal-state names the indexed languages it does NOT
# analyse (nonlocalstate.h kUnanalyzedLangs, keyed through lintrules.h langOfPath), and a language
# missing from either reads as "measured, found nothing" instead of "not measured". Lua is the
# CONTRAST arm, not decoration: it proves the attribute is emitted at all on this corpus shape, so
# a silent Dart cannot pass by the whole feature having gone away.
mkdir "$TMP/mixed_dart" "$TMP/mixed_lua"
cp "$ROOT/test/dartfix/math.dart" "$TMP/mixed_dart/"
cp "$ROOT/test/luafix/util.lua"   "$TMP/mixed_lua/"
for d in mixed_dart mixed_lua; do
    cp "$ROOT/test/fixture/geometry.cpp" "$ROOT/test/fixture/geometry.h" "$TMP/$d/"
    "$BIN" "$TMP/$d" --nonlocal-state --no-cache > "$TMP/$d.xml"
done
python3 - "$TMP/mixed_dart.xml" "$TMP/mixed_lua.xml" <<'PYNL'
import sys, xml.etree.ElementTree as ET
def langs(path):
    root = ET.parse(path).getroot()
    node = root if root.tag == 'nonlocal_state' else root.find('.//nonlocal_state')
    assert node is not None, ('no <nonlocal_state> element in ' + path)
    return node.get('unanalyzed_langs')
lua = langs(sys.argv[2])
assert lua is not None and 'lua' in lua, ('the contrast arm did not fire — unanalyzed_langs is not emitted at all', lua)
dart = langs(sys.argv[1])
assert dart is not None and 'dart' in dart, ('a Dart corpus is not disclosed as unanalyzed: unanalyzed_langs=%r' % (dart,))
print('  PASS an indexed Dart corpus is disclosed as unanalyzed (lua is the live contrast)')
PYNL

# ── and the SECOND half of that surface: applicable= must not contradict count= ────────────────
# A rule row's applicable="0" means "NONE of this rule's registered languages are present in this
# corpus". The naming family is language-agnostic and DOES fire on Dart names, so a Dart-only corpus
# that is not in the catalog's language vocabulary (lintcatalog.h kCatalogLangs, resolved through
# lintrules.h langFromToken) prints applicable="0" on a rule that simultaneously reports count="1".
mkdir "$TMP/lintdart"
cat > "$TMP/lintdart/n.dart" <<'DART'
int q(int value) => value;

class Widget {
  int mixed_caseName() => 1;
}
DART
"$BIN" "$TMP/lintdart" --lint --no-cache > "$TMP/lintdart.xml"
python3 - "$TMP/lintdart.xml" <<'PYLINT'
import sys, xml.etree.ElementTree as ET
rules = {r.get('name'): r for r in ET.parse(sys.argv[1]).iter('rule')}
fired = [n for n, r in rules.items() if n.startswith('naming-') and int(r.get('count', '0')) > 0]
assert fired, ('no naming rule fired on the Dart fixture — the arm cannot reach a verdict', sorted(rules))
for n in fired:
    assert rules[n].get('applicable') != '0', (
        'rule %s reports count=%s yet applicable="0" — the catalog does not know this corpus is Dart'
        % (n, rules[n].get('count')))
print('  PASS the lint catalog knows a Dart corpus (applicable= agrees with count=)')
PYLINT

PATH="$(cd "$(dirname "$BIN")" && pwd):$PATH" "$BIN" "$TMP/fix" --doctor > "$TMP/doctor.xml"
python3 - "$TMP/doctor.xml" <<'PYDOC'
import sys, xml.etree.ElementTree as ET
rows = [c for c in ET.parse(sys.argv[1]).iter('c') if c.get('n') == 'grammars']
assert len(rows) == 1
assert rows[0].get('loaded') == rows[0].get('expected') == '29', rows[0].attrib
print('  PASS doctor loads all 29 grammars and queries')
PYDOC

# #551: Dart `import` / `export` URIs are file edges (test/dartimportfix). A relative URI is joined to the importing file's
# directory; `package:NAME/PATH` is NAME's pubspec.yaml directory + lib/PATH, whichever package the importer sits in; `dart:` and
# a pub package outside the tree name nothing. An export is a dependency; a conditional import records its first URI; `part`, a
# commented import and a string that reads like one are not imports. Red on main (8b38ad7c): every positive arm, since main read no
# Dart import at all (importers="0" and no_file_edges="dart").
cp -R "$ROOT/test/dartimportfix" "$TMP/dimp"
importersOf(){ "$BIN" "$TMP/dimp" --no-cache --impact="$1" > "$TMP/dimp_impact.xml" || return
    python3 - "$TMP/dimp_impact.xml" <<'PYIMP'
import sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
imp = root if root.tag == 'impact' else root.find('.//impact')
assert imp is not None and imp.get('selector') == 'file', ('not a file --impact answer', root.tag)
print(' '.join(sorted(f.get('p') for f in imp.iter('f'))) + '|' + imp.get('importers', '?') + '|' + imp.get('no_file_edges', ''))
PYIMP
}
want(){ local label="$1" file="$2" expect="$3" got; got="$( importersOf "$file" )" || { echo "  FAIL $label: --impact=$file failed (exit $?)"; exit 1; }
    if [ "$got" = "$expect" ]; then echo "  PASS $label"; else echo "  FAIL $label: --impact=$file gave [$got], want [$expect]"; exit 1; fi; }
want "Dart import: lib/a/b.dart is imported relatively, by package:demo, through show/hide and by an export; the commented file is no importer" \
    lib/a/b.dart "lib/barrel.dart lib/use_package.dart lib/use_relative.dart lib/use_show.dart|4|"
want "Dart import: lib/d/b.dart (same file name, same function) has no importer" lib/d/b.dart "|0|"
want "Dart import: package:one/a/b.dart reaches package one's file from package one and from package two" \
    packages/one/lib/a/b.dart "packages/one/lib/self_one.dart packages/two/lib/uses_one.dart|2|"
want "Dart import: package two's own lib/a/b.dart is no target of package:one/a/b.dart" packages/two/lib/a/b.dart "|0|"
want "Dart import: package:one/z.dart (absent from package one) does not fall through to package two's z.dart" packages/two/lib/z.dart "|0|"
want "Dart import: ... nor to the root's lib/z.dart" lib/z.dart "|0|"
want "Dart import: a relative 'b.dart' in lib/x/c.dart reaches lib/x/b.dart" lib/x/b.dart "lib/x/c.dart|1|"
want "Dart import: a relative 'nob.dart' in lib/y/c2.dart does not walk up to lib/nob.dart" lib/nob.dart "|0|"
want "Dart import: package:flutter/material.dart names no in-tree lib/material.dart" lib/material.dart "|0|"
want "Dart import: dart:io names no in-tree lib/io.dart" lib/io.dart "|0|"
want "Dart import: a conditional import records its first URI" lib/cfg_a.dart "lib/use_cfg.dart|1|"
want "Dart import: ... and not its configuration URI" lib/cfg_b.dart "|0|"
want "Dart import: a part directive is no import" lib/p.dart "|0|"
# The binary's exit status reaches the arm: a binary that prints a well-formed answer and exits 23 fails it (CodeRabbit on #1120). Red
# before importersOf returned that status (the substitution kept only python's).
cp "$TMP/dimp_impact.xml" "$TMP/stub_answer.xml"
printf '#!/bin/sh\ncat "%s"\nexit 23\n' "$TMP/stub_answer.xml" > "$TMP/stubbin"; chmod +x "$TMP/stubbin"
if ( BIN="$TMP/stubbin"; importersOf lib/p.dart > /dev/null ); then
    echo "  FAIL Dart import: an --impact run that exits 23 still passed importersOf"; exit 1
fi
echo "  PASS Dart import: an --impact run that exits non-zero fails importersOf, whatever it printed"
# Written here, not in the fixture: a deferred import, the other literal spellings, and a quoted pubspec key.
mkdir -p "$TMP/dimp/packages/quoted/lib"
printf "import 'spelt.dart' deferred as s;\n" > "$TMP/dimp/lib/sp_deferred.dart"
printf "import '''spelt.dart''';\n" > "$TMP/dimp/lib/sp_triple.dart"
printf "import r'spelt.dart';\n" > "$TMP/dimp/lib/sp_raw.dart"
printf 'import "spelt.dart";\n' > "$TMP/dimp/lib/sp_double.dart"
printf 'int spelt() => 30;\n' > "$TMP/dimp/lib/spelt.dart"
printf '"name": quoted\n' > "$TMP/dimp/packages/quoted/pubspec.yaml"
printf 'int q() => 31;\n' > "$TMP/dimp/packages/quoted/lib/q.dart"
printf "import 'package:quoted/q.dart';\n" > "$TMP/dimp/lib/use_quoted.dart"
want "Dart import: deferred, triple-quoted, raw and double-quoted URIs are all read" lib/spelt.dart \
    "lib/sp_deferred.dart lib/sp_double.dart lib/sp_raw.dart lib/sp_triple.dart|4|"
want "Dart import: a pubspec.yaml that quotes its name: key still names its package" packages/quoted/lib/q.dart "lib/use_quoted.dart|1|"
# A pubspec.yaml with no Dart file under its lib/ (a template copy reusing package one's name) is no `package:` target, so it does not make
# `one` ambiguous: package two still reaches package one's file. Red before the lib/ filter (the importer from two lost its edge: |1|).
mkdir -p "$TMP/dimp/templates/one_copy"; printf 'name: one\n' > "$TMP/dimp/templates/one_copy/pubspec.yaml"
want "Dart import: a pubspec.yaml whose lib/ holds no Dart file does not make its name ambiguous" \
    packages/one/lib/a/b.dart "packages/one/lib/self_one.dart packages/two/lib/uses_one.dart|2|"
# Several roots: the pubspec.yaml above them is outside the tree, so package:outer names nothing.
mkdir -p "$TMP/mroot/lib" "$TMP/mroot/other"; printf 'name: outer\n' > "$TMP/mroot/pubspec.yaml"
printf 'int a() => 1;\n' > "$TMP/mroot/lib/a.dart"; printf 'int o() => 2;\n' > "$TMP/mroot/other/o.dart"
printf "import 'package:outer/a.dart';\n" > "$TMP/mroot/lib/b.dart"
if ( cd "$TMP/mroot" && "$BIN" lib other --no-cache --impact=lib/a.dart ) | grep -q '<impact [^>]*importers="0"'; then
    echo "  PASS Dart import: with several roots, a pubspec.yaml above them is not read"
else
    echo "  FAIL Dart import: with several roots, a pubspec.yaml above them was read"; exit 1
fi
# Several roots: `package:foo` declared only by root dep is refused from root app, even when app holds its own dep/lib/a.dart (the disk
# probe joined the package directory to the importer's root). Root app's own package still resolves. Red before the root check:
# app/lib/main.dart imported app/dep/lib/a.dart (CodeRabbit on #1120).
mkdir -p "$TMP/xroot/app/lib" "$TMP/xroot/app/dep/lib" "$TMP/xroot/dep/lib"
printf 'name: foo\n' > "$TMP/xroot/dep/pubspec.yaml"; printf 'name: bar\n' > "$TMP/xroot/app/pubspec.yaml"
printf 'int a() => 1;\n' > "$TMP/xroot/dep/lib/a.dart"; printf 'int stray() => 2;\n' > "$TMP/xroot/app/dep/lib/a.dart"
printf 'int y() => 3;\n' > "$TMP/xroot/app/lib/y.dart"
printf "import 'package:foo/a.dart';\nimport 'package:bar/y.dart';\nint m() => a() + y();\n" > "$TMP/xroot/app/lib/main.dart"
xrootImpact(){ ( cd "$TMP/xroot" && "$BIN" app dep --no-cache --impact="$1" ) > "$TMP/xroot_impact.xml" || return
    { grep -oE '<impact [^>]*>|<f p="[^"]*"/>' "$TMP/xroot_impact.xml" || true; } | tr '\n' ' '; }   # no row: the FAIL below
got="$( xrootImpact app/dep/lib/a.dart )" || { echo "  FAIL Dart import: --impact over roots app and dep failed (exit $?)"; exit 1; }
case "$got" in
    *'<impact '*'importers="0"'*) echo "  PASS Dart import: with several roots, package:foo of root dep does not land on root app's own dep/lib/a.dart" ;;
    *) echo "  FAIL Dart import: package:foo of root dep landed on root app's dep/lib/a.dart: [$got]"; exit 1 ;;
esac
got="$( xrootImpact app/lib/y.dart )" || { echo "  FAIL Dart import: --impact over roots app and dep failed (exit $?)"; exit 1; }
case "$got" in
    *'<impact '*'importers="1"'*'<f p="app/lib/main.dart"/>'*) echo "  PASS Dart import: with several roots, package:bar of the importer's own root still resolves" ;;
    *) echo "  FAIL Dart import: package:bar of root app did not resolve from app/lib/main.dart: [$got]"; exit 1 ;;
esac
# A `package:` PATH with a `..` segment is refused: `package:foo/../secret/s.dart` would climb out of foo's lib/ to foo/secret/s.dart. The
# plain `package:foo/a.dart` beside it still resolves. Red before the refusal: importers="1" (app/lib/main.dart) (CodeRabbit on #1120).
mkdir -p "$TMP/climb/foo/lib" "$TMP/climb/foo/secret" "$TMP/climb/app/lib"
printf 'name: foo\n' > "$TMP/climb/foo/pubspec.yaml"; printf 'name: app\n' > "$TMP/climb/app/pubspec.yaml"
printf 'int a() => 1;\n' > "$TMP/climb/foo/lib/a.dart"; printf 'int s() => 2;\n' > "$TMP/climb/foo/secret/s.dart"
printf "import 'package:foo/../secret/s.dart';\nimport 'package:foo/a.dart';\nint m() => s() + a();\n" > "$TMP/climb/app/lib/main.dart"
climbImpact(){ "$BIN" "$TMP/climb" --no-cache --impact="$1" > "$TMP/climb_impact.xml" || return
    { grep -oE '<impact [^>]*>|<f p="[^"]*"/>' "$TMP/climb_impact.xml" || true; } | tr '\n' ' '; }   # no row: the FAIL below
got="$( climbImpact foo/secret/s.dart )" || { echo "  FAIL Dart import: --impact over the climb fixture failed (exit $?)"; exit 1; }
case "$got" in
    *'<impact '*'importers="0"'*) echo "  PASS Dart import: package:foo/../secret/s.dart does not climb out of foo's lib/" ;;
    *) echo "  FAIL Dart import: package:foo/../secret/s.dart reached foo/secret/s.dart: [$got]"; exit 1 ;;
esac
got="$( climbImpact foo/lib/a.dart )" || { echo "  FAIL Dart import: --impact over the climb fixture failed (exit $?)"; exit 1; }
case "$got" in
    *'<impact '*'importers="1"'*'<f p="app/lib/main.dart"/>'*) echo "  PASS Dart import: package:foo/a.dart beside it still resolves" ;;
    *) echo "  FAIL Dart import: package:foo/a.dart did not resolve from app/lib/main.dart: [$got]"; exit 1 ;;
esac
"$BIN" "$TMP/dimp" --no-cache --deps > "$TMP/dimp_deps.xml"
if grep -q 'no_file_edges="[^"]*dart' "$TMP/dimp_deps.xml" || ! grep -q 'dep_langs="[^"]*dart' "$TMP/dimp_deps.xml"; then
    echo "  FAIL Dart import: --deps still discloses no_file_edges=dart, or dep_langs= does not name dart"; exit 1
fi
echo "  PASS Dart import: --deps counts Dart as dependency-capable (dep_langs= names dart, no no_file_edges=dart)"
# File edges only: a Dart import is no call-narrow evidence yet (the binds PR). `build()` stays declined between lib/a/b.dart and
# lib/d/b.dart from all three importers, as on main; `ab.build()` through `as ab` is not bound either.
"$BIN" "$TMP/dimp" --no-cache --callers=build > "$TMP/dimp_callers.xml"
python3 - "$TMP/dimp_callers.xml" <<'PYCALL'
import sys, re
s = re.sub(r'<!--.*?-->', '', open(sys.argv[1]).read(), flags=re.S)
root = re.search(r'<callers [^>]*>', s)
assert root, 'no <callers> root'
dc = sorted(re.findall(r'<dc in="([^"]+)"', s))
rows = re.findall(r'<s t="[^"]*" n="([^"]+)"', s)
assert dc == ['viaPackage', 'viaRelative', 'viaShow'] and not rows, ('Dart calls moved: declined %r, rows %r' % (dc, rows))
print('  PASS Dart import: build() stays declined from viaPackage, viaRelative and viaShow (file edges only, no call narrow)')
PYCALL
