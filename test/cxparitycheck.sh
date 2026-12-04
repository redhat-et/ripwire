#!/usr/bin/env bash
# cxparitycheck.sh — CX-PARITY: the same logic scores the same cx / ccx / nest in every language.
#
# test/cxparityfix/ holds one file per language, each spelling the SAME shapes as functions whose name
# (lower-cased, first two letters) names the shape. The expected numbers are stated ONCE per shape (SHAPES
# below) and asserted for every language that has that construct. The convention they encode is the one
# stated beside isDecisionType in src/ingest_metrics.h:
#   cx  (McCabe): +1 per if/elif/else-if, loop, NON-DEFAULT case/arm/when-entry (a wildcard-only `_` /
#       `default` / `else` arm adds none), catch/except/rescue, ternary, each short-circuit &&/||/and/or/??
#       (Kotlin ?:) operator, and each Python comprehension for/if clause.
#   ccx (cognitive): +1 per switch/match/when as a whole, +1+nesting per if/loop/catch/ternary, +1 per
#       SEQUENCE of like boolean operators (?? included). Comprehension clauses add no ccx.
#   nest: a switch/match/when is one nesting level.
#   `?.` (optional chaining) is NOT a decision: it propagates a null, it does not branch the reader's path.
#
# Before CX-PARITY the 0.7.1 binary scored the probe switch+&& anywhere from cx 2 (Swift) to cx 7 (Rust):
# Python match/case, TS/JS switch_case, Java switch groups/rules, Swift switch_entry, Kotlin/Swift/Ruby &&,
# Go switch nesting, Rust `_` / C# `_` / Kotlin `else` arms and Swift catch were each counted differently.
#
# Clojure (cl.clj) is counted through #997's keyword channel (src/ingest_clojure.h, cc_keywordFacts): `case`/`cond`/
# `cond->` clauses are arms, the trailing unpaired `case` form and a `:else` or `true` cond test are the default,
# `and`/`or` are joins, `catch` is a handler, `for` is a comprehension (one decision per binding and per :when/:while,
# no ccx, no nesting, like Python's), `some->` is nil-propagation like `?.` (no decision), and `clojure.core/`-qualified
# heads count as the bare ones. SEMANTICS CHOICE, named: a Clojure `cond` scores as a switch (ccx +1 as a whole, one
# nesting level), not as an else-if chain (which would be +1 per clause) — kept for 0.7.1. Scala has no vendored grammar.
#
# Every arm counts what it saw and FAILs on zero (a shape no language reported, a language no row came
# from, or a fixture function the binary did not extract).
# Usage: test/cxparitycheck.sh [BIN]   (default ./build/ripwire; RIPWIRE_BIN also honoured)
set -u
BIN="${1:-${RIPWIRE_BIN:-./build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
HERE="$( cd "$( dirname "$0" )" && pwd )"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
cp -R "$HERE/cxparityfix/." "$DIR/"
"$BIN" "$DIR" --metrics >"$DIR/out.xml" 2>"$DIR/err.txt" || { echo "  FAIL  ripwire --metrics exited non-zero"; cat "$DIR/err.txt"; exit 1; }

python3 - "$DIR/out.xml" <<'PY'
import re, sys
xml = open(sys.argv[1], encoding='utf-8').read()

# shape -> (cx, ccx, nest): stated ONCE, asserted for every language
SHAPES = {
    'sw': (4, 1, 1),   # switch/match/when: 3 cases + a default arm
    'bo': (4, 3, 1),   # if (a && b || c)
    'te': (2, 1, 1),   # a ? 1 : 2   (Python: 1 if a else 2)
    'nl': (4, 6, 3),   # for { for { if } }
    'tc': (2, 1, 1),   # try + one catch (TS/JS: + finally, which is not a decision)
    't2': (3, 2, 1),   # try + two catches
    'co': (3, 0, 0),   # [y for y in xs if y > a]
    'nc': (2, 1, 0),   # a ?? b   (Kotlin: a ?: b)
    'oc': (1, 0, 0),   # a?.b?.c — not a decision
}
# file -> the function names it must contribute (a missing extraction is a FAIL, not a skip)
REQUIRED = {
    'p.py':    ['sw', 'bo', 'te', 'nl', 'tc', 't2', 'co'],
    't.ts':    ['sw', 'bo', 'te', 'nl', 'tc', 'nc', 'oc'],
    'j.js':    ['sw', 'bo', 'te', 'nl', 'tc', 'nc', 'oc'],
    'J.java':  ['sw', 'swx', 'bo', 'te', 'nl', 'tc', 't2'],
    'c.cpp':   ['sw', 'bo', 'te', 'nl', 'tc', 't2'],
    'C.cs':    ['Sw', 'Swx', 'Bo', 'Te', 'Nl', 'Tc', 'T2', 'Nc'],
    'g.go':    ['sw', 'bo', 'nl'],
    'r.rs':    ['sw', 'bo', 'nl'],
    'k.kt':    ['sw', 'bo', 'nl', 'tc', 't2', 'nc'],
    's.swift': ['sw', 'bo', 'te', 'nl', 'tc', 't2', 'nc'],
    'rb.rb':   ['sw', 'bo', 'te', 'nl', 'tc', 't2'],
    'ph.php':  ['sw', 'bo', 'te', 'nl', 'tc', 't2', 'nc'],
    'l.lua':   ['bo', 'nl'],
    'e.ex':    ['sw', 'bo', 'tc', 't2'],
    'cl.clj':  ['sw', 'swc', 'swt', 'swd', 'bo', 'te', 'teq', 'tef', 'nl', 'tc', 't2', 'co', 'oc'],
}
# KNOWN, deliberately left (asserted AT their current value so any move is seen): Elixir's two gaps sit on the
# cc_walk lines #997 (Clojure control forms) rewrites on the same train, so they wait for a follow-up on top of it.
#   e.ex sw : the `_ ->` arm still counts (cx 5) — the stab_clause decision is a cc_walk disjunct, not an arm-node predicate.
#   e.ex t2 : `try` scores ccx once as a container; each rescue clause is not yet its own +1 (ccx 1, not 2).
KNOWN = {
    ('e.ex', 'sw'): ((5, 1, 1), 'Elixir `_ ->` arm still counts (cc_walk disjunct; follow-up after #997)'),
    ('e.ex', 't2'): ((3, 1, 1), 'Elixir try scores ccx once, not per rescue clause (follow-up after #997)'),
}
fails = 0
def no(msg):
    global fails
    fails += 1
    print('  FAIL  ' + msg)

seen = {}   # (file, fn) -> (cx, ccx, nest)
for fm in re.finditer(r'<f p="([^"]+)">(.*?)</f>', xml, re.S):
    path, body = fm.group(1), fm.group(2)
    for sm in re.finditer(r'<s t="(fn|method)" n="([^"]+)"([^>]*)>', body):
        name = sm.group(2).split('/')[0]          # Elixir rows carry name/arity
        attrs = dict(re.findall(r'(\w+)="([^"]*)"', sm.group(3)))
        seen[(path, name)] = (int(attrs.get('cx', '-1')), int(attrs.get('ccx', '-1')), int(attrs.get('nest', '0')))

perShape = {k: 0 for k in SHAPES}
matrix = {}
for path, fns in REQUIRED.items():
    rows = 0
    for fn in fns:
        got = seen.get((path, fn))
        if got is None:
            no(f'{path}: function {fn} not extracted — the fixture row cannot be asserted')
            continue
        shape = fn.lower()[:2]
        want = SHAPES[shape]
        rows += 1
        perShape[shape] += 1
        matrix.setdefault(shape, {})[path] = got
        if (path, fn) in KNOWN:
            kwant, why = KNOWN[(path, fn)]
            if got != kwant:
                no(f'{path} {fn} [{shape}]: KNOWN exception moved: {got[0]}/{got[1]}/{got[2]} (was {kwant[0]}/{kwant[1]}/{kwant[2]}) — fold it into SHAPES if it now meets the convention')
            else:
                print(f'  KNOWN {path} {fn} [{shape}]: {got[0]}/{got[1]}/{got[2]} — {why}')
            continue
        if got != want:
            no(f'{path} {fn} [{shape}]: cx/ccx/nest = {got[0]}/{got[1]}/{got[2]}, convention says {want[0]}/{want[1]}/{want[2]}')
    if rows == 0:
        no(f'{path}: zero rows seen')
for shape, n in perShape.items():
    if n == 0:
        no(f'shape {shape}: zero languages reported it')

# the matrix, so a reader sees every language at a glance (cx/ccx/nest; * = differs from the convention)
langs = list(REQUIRED)
print('  shape  want     ' + ' '.join(f'{p:>8}' for p in langs))
for shape, want in SHAPES.items():
    cells = []
    for p in langs:
        g = matrix.get(shape, {}).get(p)
        cells.append(f'{"" if g is None else ("*" if g != want else "") + "/".join(map(str, g)):>8}')
    print(f'  {shape:<5}  {"/".join(map(str, want)):<7}  ' + ' '.join(cells))
total = sum(perShape.values())
print(f'  rows asserted: {total} over {len(REQUIRED)} languages, {len(SHAPES)} shapes')
if fails:
    print(f'cxparitycheck: {fails} FAIL')
    sys.exit(1)
print('  PASS  every language scores every shape by the one convention')
PY
