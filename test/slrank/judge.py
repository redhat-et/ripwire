#!/usr/bin/env python3
# judge.py — slrankcheck.sh's arms over one discovery answer (super-linear rows of the whole 66e3d5fe7 tree, in the order
# the binary lists them). Prints one PASS/FAIL line per arm; exits 1 when any arm fails.
# usage: python3 -I judge.py ANSWER.xml labels.tsv seeds.tsv
import csv
import hashlib
import html
import re
import sys

answer, labels_tsv, seeds_tsv = sys.argv[1], sys.argv[2], sys.argv[3]

# G4's pins: the base answer (S1 at 247e709ba) lists 374 rows; the multiset of their why= texts hashes to WHY_PIN.
ROWS_PIN = 374
WHY_PIN = 'aa44b0981326b4380ec9de8a37e191f17938fda96e51281f66f21124164844b8'

# The product key, re-stated from the row's own text (src/order.h rankLess, src/loopfacts.h bandOf / namesSmallSet /
# isByteOp, src/qdkind_superlinear.h superlinear_kind::sitesOf for the test/bench band). G0 proves the binary lists by exactly this key, which
# is what lets G3 place the seed rows (rows from other trees) by it.
SMALL = ('words', 'names', 'labels', 'kinds', 'langs', 'grammars', 'exts', 'args', 'params', 'prefixes', 'suffixes', 'sufs',
         'levels', 'parts', 'segs', 'flags', 'modes', 'tags', 'cues', 'terms', 'toks', 'tokens', 'patterns', 'pats', 'keywords',
         'needles', 'separators', 'alphabets', 'arms', 'rules', 'thresholds', 'weights', 'roots', 'dirs', 'cwds', 'shown')
WHOLE_ROOTS = ('ing', 'm_ing', 'g', 'graph')
ORDER = {'N^2': 0, 'N^2 log N': 1, 'N^3': 2, 'N^3 log N': 3, 'N^4+': 4}
BYTE_OPS = r'counts over .* from its start|erases at the front of|inserts at the front of|copies the whole string|copies .* each trip'


def names_small_set(label):
    tail = label.rsplit('.', 1)[-1]
    return any(tail == n or (len(tail) > len(n) and tail.endswith(n[0].upper() + n[1:])) for n in SMALL)


def is_member(root):
    return (len(root) > 2 and root.startswith('m_')) or (len(root) > 1 and root.endswith('_'))


def test_or_bench(path):
    if re.search(r'(^|/)(test|tests|__tests__|bench|benches|fixture|fixtures|testdata)/', path):
        return True
    return path.rsplit('/', 1)[-1].startswith('test_')


def key(why, p):
    order, rest = why.split(': ', 1)
    drivers_text, what = rest.split('; ', 1)
    drivers = [d.replace(' (grows in the loop)', '') for d in drivers_text.split(' x ')]
    tier = re.search(r'\((T\d)\)', what).group(1)
    path, line = p.rsplit(':', 1)
    inner = drivers[-1]
    if test_or_bench(path) or names_small_set(drivers[0]) or names_small_set(inner):
        band = 0
    elif (len(drivers) >= 2 and drivers[-2] == inner) or is_member(inner.split('.')[0]) or inner.split('.')[0] in WHOLE_ROOTS:
        band = 2
    else:
        band = 1
    byte_op = 1 if re.search(BYTE_OPS, what) else 0
    return (-byte_op, 0 if tier == 'T1' else 1, -band, -ORDER[order], path, int(line))


doc = open(answer, encoding='utf-8', errors='replace').read()
rows = []
for r in re.findall(r'<r kind="super-linear"[^>]*>', doc):
    rows.append({a: html.unescape(m.group(1)) for a in ('p', 'why') for m in [re.search(' ' + a + r'="([^"]*)"', r)] if m})
labels = {r['p']: r['label'] for r in csv.DictReader(open(labels_tsv), delimiter='\t')}
seeds = list(csv.DictReader(open(seeds_tsv), delimiter='\t'))
fails = 0


def verdict(good, text):
    global fails
    print(('PASS ' if good else 'FAIL ') + text)
    fails += 0 if good else 1


pos = {r['p']: i + 1 for i, r in enumerate(rows)}
real = sorted(pos[p] for p, lab in labels.items() if lab == 'real' and p in pos)
other = sum(1 for p, lab in labels.items() if lab != 'real' and p in pos)
verdict(len(real) >= 13 and other >= 60, 'premise: %d labelled real and %d labelled small/false rows present (want >= 13 and >= 60)' % (len(real), other))

whys = sorted(r.get('why', '') for r in rows)
digest = hashlib.sha256('\n'.join(whys).encode()).hexdigest()
verdict(len(rows) == ROWS_PIN and digest == WHY_PIN, 'G4 order only: %d rows (pin %d), why= multiset %s (pin %s)' % (len(rows), ROWS_PIN, digest[:12], WHY_PIN[:12]))

keyed = sorted(range(len(rows)), key=lambda i: key(rows[i]['why'], rows[i]['p']))
first_off = next((n for n, i in enumerate(keyed) if i != n), None)
verdict(first_off is None, 'G0 the binary lists by the key' + ('' if first_off is None else ': first disagreement at rank %d (%s listed, key wants %s)'
        % (first_off + 1, rows[first_off]['p'], rows[keyed[first_off]]['p'])))

top10, top30 = sum(r <= 10 for r in real), sum(r <= 30 for r in real)
verdict(top10 >= 5 and top30 >= 9, 'G1 labelled real in the top 10: %d (want >= 5), top 30: %d (want >= 9); ranks %s' % (top10, top30, real))
worst = max(real) if real else 0
verdict(bool(real) and worst <= 100, 'G2 every labelled real row ranks <= 100: worst %d' % worst)

keys = [key(r['why'], r['p']) for r in rows]
placed = sorted(1 + sum(1 for k in keys if k < key(s['why'], s['p'])) for s in seeds)
median = placed[len(placed) // 2] if placed else 0
verdict(len(placed) >= 19 and median <= 160, 'G3 seed placement median %d over %d seed rows (want <= 160): %s' % (median, len(placed), placed))
sys.exit(1 if fails else 0)
