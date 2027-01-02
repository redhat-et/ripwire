#!/usr/bin/env bash
# exportmacrocheck.sh — THE CLASS-HEAD MACRO BLANK (src/classheadmacro.h, wired in ingest_sidecap.h
# adoptClassHeadMacroReparse): `class LIB_API Name { … };` — an export/visibility macro between the class key and the
# name — is extracted as the class `Name`, with its members scoped to it.
#
# The defect. Without the macro's definition tree-sitter-cpp (and tree-sitter-c for `struct`) reads the MACRO as the
# class name and `Name { … }` as a function definition whose body is the class body: the class gets no row, a nested
# one is named after the macro, and every member declared inside is a free `fn` scoped to the enclosing namespace. The
# first parse is usually error-free, so the member-macro re-parse (test/macroreparsecheck.sh) never saw it.
#
# Arms:
#   (A) every export-macro class of test/exportmacrofix/pos has a row under its OWN name (cls/struct), and no row is
#       named after a macro (NET_API, NET_EXPORT, NET_DEPRECATED, GEO_EXPORT, REG_API).
#   (B) every member declared inside such a class is a `method` row in the header scoped to that class (sc=), never `fn`.
#   (C) TWIN: the map rows and --metrics rows of pos equal those of a copy whose head macros were replaced by spaces
#       (the preprocessor's reading where the macro is empty) — the fix is exactly "as if the macro were blank".
#   (D) navigation: --callers=sendRequest lists runClient; --for finds the class row Http in Http.hpp; --expand of a
#       header member resolves under the class.
#   (E) NEGATIVES (test/exportmacrofix/neg): forward declarations with a macro, base clauses, templates, `final`, a
#       specialization, nested and friend classes, bitfields, `struct stat st;`, brace-initialised and value-initialised
#       elaborated variables, a function returning an elaborated type, macro text in a comment and a string: the rows a
#       legit reading gives are all present and no phantom class appears; with RIPWIRE_BASE_BIN the map, --metrics and
#       --uses answers are byte-identical to the base binary's.
#   (F) --uses=NET_API lists every head site (role=type), as it lists every blanked member-macro invocation.
#   (G) the member-macro re-parse still runs on top (both.hpp: its gauge macro_blanked= rows that file, and only for
#       its member invocations); the class-head blank itself adds no macro_blanked_files= to a file without them.
#   (H) determinism: two cold runs byte-identical; a cache-writing run and the warm read agree (lean map, rich --uses).
#   (I) xmllint on every XML capture.
#   (R) with RIPWIRE_BASE_BIN: the base binary still REPRODUCES the defect on pos (else (A)-(C) test nothing).
#
#   bash test/exportmacrocheck.sh                         # build/ripwire
#   RIPWIRE_BIN=/path/ripwire bash test/exportmacrocheck.sh
#   RIPWIRE_BASE_BIN=/path/to/pre/ripwire bash test/exportmacrocheck.sh   # adds (E) byte-identity and (R)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" exportmacrocheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "exportmacrocheck: BIN=$BIN"
BASE="${RIPWIRE_BASE_BIN:-}"
if [ -n "$BASE" ] && [ ! -x "$BASE" ]; then
    echo "RIPWIRE_BASE_BIN=$BASE is not executable"; exit 2
fi

FIX="$ROOT/test/exportmacrofix"
for f in pos/Http.hpp pos/Http.cpp pos/point.c pos/both.hpp neg/legit.cpp; do
    [ -f "$FIX/$f" ] || { echo "missing fixture $FIX/$f"; exit 2; }
done
mkdir -p "$TMP/a" "$TMP/b" "$TMP/n"
cp -R "$FIX/pos" "$TMP/a/pos"
cp -R "$FIX/pos" "$TMP/b/pos"
cp -R "$FIX/neg" "$TMP/n/neg"

# The twin: every head macro (with its argument list, when it has one) replaced by spaces of the same length, so every
# offset and line is the original's. Written out by hand per fixture line, not by the scanner under test.
python3 - "$TMP/b/pos" <<'PY'
import re, sys, pathlib
root = pathlib.Path(sys.argv[1])
heads = re.compile(r'\b(NET_API|NET_EXPORT|GEO_EXPORT|REG_API|NET_DEPRECATED\( "use Http" \))')
for p in sorted(root.iterdir()):
    text = p.read_text()
    p.write_text(heads.sub(lambda m: ' ' * len(m.group(0)), text))
PY

run(){ local dir="$1"; shift; ( cd "$dir" && "$BIN" "$@" ) 2>/dev/null; }
runb(){ local dir="$1"; shift; ( cd "$dir" && "$BASE" "$@" ) 2>/dev/null; }
# The <f> row groups of an answer, its comments (header, legend) dropped: those carry counts and gauges, not rows.
rows(){ python3 -c 'import re,sys; t=re.sub(r"<!--.*?-->", "", sys.stdin.read(), flags=re.S); print("\n".join(re.findall(r"<f [^>]*>.*?</f>", t, re.S)))'; }

run "$TMP/a" pos --no-cache --order=stable --legend=compact >"$TMP/a_map.xml"
run "$TMP/b" pos --no-cache --order=stable --legend=compact >"$TMP/b_map.xml"

# ── (A) a row per class, under its own name ─────────────────────────────────────────────────────────────────────────
python3 - "$TMP/a_map.xml" >"$TMP/a.out" <<'PY'
import re, sys
t = re.sub(r'<!--.*?-->', '', open(sys.argv[1]).read(), flags=re.S)
files = dict(re.findall(r'<f p="([^"]+)"[^>]*>(.*?)</f>', t, re.S))
def rows(path):
    return [dict(re.findall(r'(\w+)="([^"]*)"', s)) for s in re.findall(r'<s ([^>]*)>', files.get(path, ''))]
bad = []
want = {'Http.hpp': ['Http', 'Request', 'Endpoint', 'Socket', 'TcpSocket', 'Buffer', 'LegacyHttp', 'AttrFirst', 'AttrAfter', 'URL'],
        'both.hpp': ['Registry', 'Catalog'], 'point.c': ['GeoPoint', 'GeoBox']}
for path, names in want.items():
    have = {r.get('n') for r in rows(path) if r.get('t') in ('cls', 'struct')}
    for n in names:
        if n not in have:
            bad.append(f'A {path}: no class row named {n} (class rows: {sorted(x for x in have if x)})')
macros = {'NET_API', 'NET_EXPORT', 'NET_DEPRECATED', 'GEO_EXPORT', 'REG_API'}
for path in files:
    for r in rows(path):
        if r.get('n') in macros or r.get('sc') in macros:
            bad.append(f'A {path}: a row is named or scoped after a macro: {r}')
# ── (B) members scoped to their class ──
members = {'setHost': 'Http', 'sendRequest': 'Http', 'setField': 'Request', 'fieldCount': 'Request', 'port': 'Endpoint',
           'connectTo': 'Socket', 'listenOn': 'TcpSocket', 'takeFront': 'Buffer', 'legacySend': 'LegacyHttp',
           'attrFirstRun': 'AttrFirst', 'attrAfterRun': 'AttrAfter', 'toText': 'URL'}
hdr = rows('Http.hpp')
for n, cls in members.items():
    got = [r for r in hdr if r.get('n') == n]
    if not got:
        bad.append(f'B Http.hpp: no row for member {n}')
    for r in got:
        if r.get('t') != 'method' or r.get('sc', '').split('::')[-1] != cls:
            bad.append(f'B Http.hpp: member {n} is t={r.get("t")} sc={r.get("sc")}, want a method under {cls}')
for n, cls in {'addEntry': 'Registry', 'entryCount': 'Catalog'}.items():
    got = [r for r in rows('both.hpp') if r.get('n') == n]
    if not got or any(r.get('t') != 'method' or r.get('sc', '').split('::')[-1] != cls for r in got):
        bad.append(f'B both.hpp: member {n} rows {got}, want a method under {cls}')
print('\n'.join(bad) if bad else 'OK')
PY
if [ "$( cat "$TMP/a.out" )" = "OK" ]; then
    ok "(A) every export-macro class has a row under its own name; no row is named or scoped after a macro"
    ok "(B) every member declared inside such a class is a method scoped to it"
else
    while IFS= read -r line; do no "$line"; done <"$TMP/a.out"
fi

# ── (C) the twin ────────────────────────────────────────────────────────────────────────────────────────────────────
rows <"$TMP/a_map.xml" >"$TMP/a_rows"; rows <"$TMP/b_map.xml" >"$TMP/b_rows"
if [ -s "$TMP/a_rows" ] && cmp -s "$TMP/a_rows" "$TMP/b_rows"; then ok "(C) map rows equal the macro-blanked twin's"
else no "(C) map rows differ from the macro-blanked twin's"; diff "$TMP/a_rows" "$TMP/b_rows" | head -20; fi
run "$TMP/a" pos --no-cache --metrics --legend=compact | rows >"$TMP/a_met"
run "$TMP/b" pos --no-cache --metrics --legend=compact | rows >"$TMP/b_met"
if [ -s "$TMP/a_met" ] && cmp -s "$TMP/a_met" "$TMP/b_met"; then ok "(C) --metrics rows equal the macro-blanked twin's"
else no "(C) --metrics rows differ from the macro-blanked twin's"; diff "$TMP/a_met" "$TMP/b_met" | head -20; fi

# ── (D) navigation ──────────────────────────────────────────────────────────────────────────────────────────────────
run "$TMP/a" pos --no-cache --legend=compact --callers=sendRequest >"$TMP/d_callers.xml"
if grep -q 'runClient' "$TMP/d_callers.xml"; then ok "(D) --callers=sendRequest lists runClient"
else no "(D) --callers=sendRequest does not list runClient"; head -c 1500 "$TMP/d_callers.xml"; echo; fi
run "$TMP/a" pos --no-cache --legend=compact --for="Http class send request host" >"$TMP/d_for.xml"
python3 - "$TMP/d_for.xml" >/dev/null <<'PY'

import re, sys
t = re.sub(r'<!--.*?-->', '', open(sys.argv[1]).read(), flags=re.S)
# --for's signature lines: `Http.hpp:8-27 Http sc=Http | class NET_API Http` (a bare `Http`, scoped to itself — the
# misread names a namespace-scoped function `net::Http` instead).
sys.exit(0 if re.search(r'^Http\.hpp[: ]\d+-\d+ Http sc=Http\b', t, re.M) else 1)
PY
forRc=$?
if [ "$forRc" = 0 ]; then ok "(D) --for lists the class row Http in Http.hpp"; else no "(D) --for has no class row Http in Http.hpp"; fi
run "$TMP/a" pos --no-cache --legend=compact --expand=Http::setHost >"$TMP/d_expand.xml"
if grep -q 'setHost' "$TMP/d_expand.xml" && ! grep -q 'defs="0"' "$TMP/d_expand.xml"; then ok "(D) --expand=Http::setHost resolves"
else no "(D) --expand=Http::setHost does not resolve"; head -c 1500 "$TMP/d_expand.xml"; echo; fi

# ── (E) negatives ───────────────────────────────────────────────────────────────────────────────────────────────────
run "$TMP/n" neg --no-cache --order=stable --legend=compact >"$TMP/e_map.xml"
python3 - "$TMP/e_map.xml" >"$TMP/e.out" <<'PY'
import re, sys
t = re.sub(r'<!--.*?-->', '', open(sys.argv[1]).read(), flags=re.S)
rows = [dict(re.findall(r'(\w+)="([^"]*)"', s)) for s in re.findall(r'<s ([^>]*)>', t)]
names = {r.get('n') for r in rows}
bad = [f'E missing legit row {n}' for n in ['Base', 'Derived', 'Holder', 'Outer', 'Inner', 'Flags', 'POINT', 'makePoint', 'useAll', 'specialized', 'get'] if n not in names]
bad += [f'E phantom row {n}' for n in ['p', 'q', 'st', 'raw', 'Forward', 'ForwardStruct', 'InComment', 'InString'] if n in names]
print('\n'.join(bad) if bad else 'OK')
PY
if [ "$( cat "$TMP/e.out" )" = "OK" ]; then ok "(E) negatives: every legit row present, no phantom class"
else while IFS= read -r line; do no "$line"; done <"$TMP/e.out"; fi
if [ -n "$BASE" ]; then
    for flag in "" --metrics --uses=LIB_API --uses=POINT; do
        tag="${flag:-map}"; tag="${tag//[^a-zA-Z_]/}"
        run  "$TMP/n" neg --no-cache --order=stable --legend=compact $flag >"$TMP/en_$tag"
        runb "$TMP/n" neg --no-cache --order=stable --legend=compact $flag >"$TMP/eb_$tag"
        if [ -s "$TMP/en_$tag" ] && cmp -s "$TMP/en_$tag" "$TMP/eb_$tag"; then ok "(E) negatives ${flag:-map}: byte-identical to the base binary"
        else no "(E) negatives ${flag:-map}: differs from the base binary"; diff "$TMP/en_$tag" "$TMP/eb_$tag" | head -10; fi
    done
else
    echo "  SKIP  (E) byte-identity to the base binary (set RIPWIRE_BASE_BIN)"
fi

# ── (F) uses ────────────────────────────────────────────────────────────────────────────────────────────────────────
run "$TMP/a" pos --no-cache --legend=compact --uses=NET_API >"$TMP/f_uses.xml"
want="$( grep -n 'NET_API' "$FIX/pos/Http.hpp" | grep -E '^[0-9]+: *(class|struct)' | cut -d: -f1 | sort -n | tr '\n' ' ' )"
got="$( grep -oE '<u [^>]*p="Http.hpp:[0-9]+"' "$TMP/f_uses.xml" | grep -oE 'Http.hpp:[0-9]+' | cut -d: -f2 | sort -nu | tr '\n' ' ' )"
if [ -n "$want" ] && [ "$want" = "$got" ]; then ok "(F) --uses=NET_API lists every head site (lines $want)"
else no "(F) --uses=NET_API sites: want [$want] got [$got]"; fi
if grep -q 'role="type"' "$TMP/f_uses.xml"; then ok "(F) the head sites are role=type"; else no "(F) no role=type site in --uses=NET_API"; fi

# ── (G) the member-macro re-parse still runs on top ─────────────────────────────────────────────────────────────────
run "$TMP/a" pos --no-cache --legend=compact --skipped >"$TMP/g_skipped.xml"
if grep -qE '<h [^>]*p="both.hpp"[^>]*macro_blanked="2"' "$TMP/g_skipped.xml"; then ok "(G) both.hpp: the member-macro re-parse ran on top (macro_blanked=2)"
else no "(G) both.hpp: no macro_blanked=2 row — the member-macro pass did not run on top of the class-head blank"; grep -o '<h [^>]*>' "$TMP/g_skipped.xml"; fi
if grep -qE '<h [^>]*p="(Http.hpp|Http.cpp|point.c)"[^>]*macro_blanked=' "$TMP/g_skipped.xml"; then
    no "(G) a file with only class-head macros carries macro_blanked= (that gauge is the member-macro repair's)"
else ok "(G) the class-head blank alone adds no macro_blanked= row"; fi

# ── (H) determinism ─────────────────────────────────────────────────────────────────────────────────────────────────
run "$TMP/a" pos --no-cache --order=stable --legend=compact >"$TMP/h1.xml"
if cmp -s "$TMP/a_map.xml" "$TMP/h1.xml"; then ok "(H) two cold runs are byte-identical"; else no "(H) two cold runs differ"; fi
run "$TMP/a" pos --cache="$TMP/lean.cache" --order=stable --legend=compact >"$TMP/h_cold.xml"
run "$TMP/a" pos --cache="$TMP/lean.cache" --order=stable --legend=compact >"$TMP/h_warm.xml"
rows <"$TMP/h_cold.xml" >"$TMP/h_cold_rows"; rows <"$TMP/h_warm.xml" >"$TMP/h_warm_rows"
if cmp -s "$TMP/h_cold_rows" "$TMP/h_warm_rows" && cmp -s "$TMP/h_cold_rows" "$TMP/a_rows"; then ok "(H) lean: cache-writing, warm and --no-cache rows agree"
else no "(H) lean: cache-writing, warm and --no-cache rows differ"; fi
run "$TMP/a" pos --cache="$TMP/rich.cache" --legend=compact --uses=NET_API >"$TMP/h_rcold.xml"
run "$TMP/a" pos --cache="$TMP/rich.cache" --legend=compact --uses=NET_API >"$TMP/h_rwarm.xml"
if cmp -s "$TMP/h_rcold.xml" "$TMP/h_rwarm.xml" && cmp -s "$TMP/h_rcold.xml" "$TMP/f_uses.xml"; then ok "(H) rich: --uses cold-cache, warm-cache and --no-cache agree"
else no "(H) rich: --uses differs across cold/warm/no-cache"; fi

# ── (I) well-formed ─────────────────────────────────────────────────────────────────────────────────────────────────
if command -v xmllint >/dev/null 2>&1; then
    bad=0
    for x in "$TMP"/a_map.xml "$TMP"/d_*.xml "$TMP"/e_map.xml "$TMP"/f_uses.xml "$TMP"/g_skipped.xml; do
        xmllint --noout - <"$x" 2>/dev/null || { bad=1; no "(I) not well-formed: $( basename "$x" )"; }
    done
    if [ "$bad" = 0 ]; then ok "(I) every XML capture is well-formed"; fi
else
    echo "  SKIP  (I) xmllint not installed"
fi

# ── (R) the base binary reproduces the defect ───────────────────────────────────────────────────────────────────────
if [ -n "$BASE" ]; then
    runb "$TMP/a" pos --no-cache --order=stable --legend=compact | rows >"$TMP/r_base_rows"
    runb "$TMP/b" pos --no-cache --order=stable --legend=compact | rows >"$TMP/r_twin_rows"
    if ! cmp -s "$TMP/r_base_rows" "$TMP/r_twin_rows"; then ok "(R) the base binary still reproduces the defect (its pos rows differ from its own twin's)"
    else no "(R) the base binary does NOT reproduce the defect — (A)-(C) would test nothing"; fi
else
    echo "  SKIP  (R) defect reproduction on the base binary (set RIPWIRE_BASE_BIN)"
fi

[ "$fail" = 0 ] && { echo "exportmacrocheck: PASS"; exit 0; }
echo "exportmacrocheck: FAIL"; exit 1
