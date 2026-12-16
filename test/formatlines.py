#!/usr/bin/env python3
"""formatlines.py BIN — test/formatlinescheck.sh's arms for --format=lines (src/lineform.h), run on this repo's src/.

Every arm counts what it saw and fails on zero.
  (F1) parity across verbs: each of the ten verbs answers with --format=lines; line 1 is '#VERB' (VERB from the page's schema=),
       every line is one of the grammar's kinds, the exit code is the page's, and the records are as many as the rows the page
       prints (counted here from the page XML, not by lineform.h)
  (F2) locations: record i's path, L and (where the page prints one) E are page row i's; every path:L-E lies inside its file
  (F3) refused in the house shape (exit 1, empty stdout): beside --json, --format=columnar, an asked --legend=, --rows=elements,
       and on a verb outside the ten (--hotspots)
  (F4) paging: a --for answer paged at 3000 B, followed by its '#next' lines to the end (each keeps --format=lines), serves the
       records one --page-bytes=0 run serves, none twice on a page
  (F5) deterministic: two runs byte-identical
  (F6) continuations keep the form: a cut --grep / --regex page's '#next' (which spells --legend=compact) answers in lines
  (F7) a --for file page (`<f n=COUNT sym=NAMES>`): SYM is the names, the count is the fact n=
  (F3) also refuses a served flag that does not answer: --for beside --batch, --callers beside --hotspots (which wins dispatch)
"""
import html
import os
import re
import shlex
import subprocess
import sys
import tempfile

BIN = os.path.abspath(sys.argv[1])
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TREE = 'src'
FAILS = []


def ok(msg):
    print('  PASS ', msg)


def no(msg):
    FAILS.append(msg)
    print('  FAIL ', msg)


def run(args):
    p = subprocess.run([BIN, TREE, '--no-cache'] + args, cwd=ROOT, capture_output=True, timeout=600)
    return p.returncode, p.stdout.decode('utf-8', 'replace')


VERBS = {
    'for': ['--for=rank symbols by pagerank and serialize the map'],
    'callers': ['--callers=topLevelBlocks'],
    'defs': ['--defs=topLevelBlocks'],
    'impact': ['--impact=topLevelBlocks'],
    'uses': ['--uses=topLevelBlocks'],
    'grep': ['--grep=rows=lines'],
    'exemplar': ['--exemplar=a function that escapes a string for JSON'],
    'quality-delta': ['--quality-delta'],
    'test-gate': ['--test-gate=src/forrowlines.h'],
    'expand': ['--expand=topLevelBlocks'],
}

# ── the rows a page prints, counted from its XML in document order
COMMENT = re.compile(r'<!--.*?-->', re.S)
TOKEN = re.compile(r'<!\[CDATA\[(.*?)\]\]>|<([A-Za-z_][\w.:-]*)((?:\s+[\w.:-]+="[^"]*")*)\s*/?>', re.S)
ATTR = re.compile(r'([\w.:-]+)="([^"]*)"')


def cdata_rows(text):
    rows = []
    for ln in text.split('\n'):
        if not ln:
            continue
        if ln.startswith('<'):
            a = dict(ATTR.findall(ln[:ln.index('>') + 1]))
            rows.append((html.unescape(a['p']), a.get('l'), a.get('e')))
            continue
        m = re.match(r'(.+?):(\d+)(?:-(\d+))? \S', ln)
        rows.append((m.group(1), m.group(2), m.group(3)) if m else (ln.split('\t')[0].split(' ')[0], None, None))
    return rows


def page_rows(xml, verb):
    body = COMMENT.sub('', xml)
    rows, last, enclosing = [], None, None
    for m in TOKEN.finditer(body):
        if m.group(1) is not None:
            if verb == 'for' and last in ('sigs', 'tail'):
                rows += cdata_rows(m.group(1))
            continue
        name, a = m.group(2), {k: html.unescape(v) for k, v in ATTR.findall(m.group(3))}
        last = name
        if verb == 'grep' and name == 'f':
            enclosing = a.get('p')
        elif name == 'hit':
            rows.append((enclosing, a.get('l'), None))
        elif verb == 'impact' and name == 't':
            rows += [(a['p'], item.rpartition(':')[2], None) for item in a.get('sym', '').split(',')]
        elif verb == 'quality-delta' and name in ('r', 'i', 'sa') and 'p' not in a:   # a file-scope row (its sym= is the file), a stale ack
            rows.append((a.get('sym') if a.get('at') == 'file' else None, None, None))
        elif name == 'c' and 'p' not in a and verb in ('expand', 'exemplar', 'for'):
            rows.append((None, a.get('l'), None))
        elif 'p' in a:
            p, l = a['p'], a.get('l')
            mm = re.match(r'(.*):(\d+)$', p)
            if l is None and mm:
                p, l = mm.group(1), mm.group(2)
            rows.append((p, None if l and ',' in l else l, a.get('e')))   # l="66,112,118": several candidates, a lines= fact
    return rows


# ── the line grammar
REC = re.compile(r'^("(?:[^"\\]|\\.)*"|\S+) ("(?:[^"\\]|\\.)*"|\S+) ([a-z]+(?::[\w-]+)*)((?: [\w.-]+=(?:"(?:[^"\\]|\\.)*"|\S*))*)(?: \| .*)?$')
META = re.compile(r'^#[\w-]+(?: .*)?$')


def parse_lines(text):
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    recs, bad = [], []
    for ln in lines:
        if ln.startswith('\t'):
            if not recs:
                bad.append(ln)
            continue
        if ln.startswith('#'):
            if not META.match(ln):
                bad.append(ln)
            continue
        m = REC.match(ln)
        if not m:
            bad.append(ln)
            continue
        lm = re.match(r'^(.*?):(\d+)(?:-(\d+))?$', m.group(1).strip('"'))
        recs.append({'path': lm.group(1) if lm else m.group(1).strip('"'), 'l': lm.group(2) if lm else None,
                     'e': lm.group(3) if lm else None, 'sym': m.group(2), 'role': m.group(3), 'line': ln})
    return lines, recs, bad


def file_lines(path):
    try:
        with open(path, 'rb') as fh:
            data = fh.read()
    except OSError:
        return None
    return data.count(b'\n') + (0 if data.endswith(b'\n') or not data else 1)


def check_locations(verb, recs, rows):
    """(F2) for one verb: record i at page row i's location, every span inside its file. Returns (checked, spans)."""
    checked = inside = 0
    for rec, (path, line, end) in zip(recs, rows):
        checked += 1
        if (path is not None and rec['path'] != path) or (line is not None and rec['l'] != line) or (end is not None and rec['e'] != end):
            no(f'(F2) {verb}: record {rec["line"][:90]!r} is not page row {path}:{line}-{end}')
        if rec['e'] is None:
            continue
        inside += 1
        n = file_lines(os.path.join(ROOT, TREE, rec['path']))
        if n is None or not 1 <= int(rec['l']) <= int(rec['e']) <= n:
            no(f'(F2) {verb}: {rec["path"]}:{rec["l"]}-{rec["e"]} lies outside its file ({n} lines)')
    return checked, inside


def check_verb(verb, args):
    """(F1) for one verb; returns its records and the page's rows, or None when it failed."""
    prc, page = run(args)
    rc, text = run(args + ['--format=lines'])
    lines, recs, bad = parse_lines(text)
    rows = page_rows(page, verb)
    schema = re.search(r'schema="ripwire\.([\w-]+)/', page)
    want = '#' + (schema.group(1) if schema else verb)
    if not lines or lines[0].split(' ')[0] != want:
        no(f'(F1) {verb}: line 1 is {lines[:1]!r}, want {want}')
        return None
    if rc != prc or bad or len(recs) != len(rows):
        no(f'(F1) {verb}: rc {rc} vs page {prc}, {len(bad)} lines off the grammar {bad[:1]!r}, {len(recs)} records vs {len(rows)} page rows')
        return None
    return recs, rows


def arm_verbs():
    seen = checked = inside = 0
    for verb, args in VERBS.items():
        got = check_verb(verb, args)
        if got is None:
            continue
        seen += 1
        c, i = check_locations(verb, *got)
        checked, inside = checked + c, inside + i
    if seen == len(VERBS):
        ok(f'(F1) {seen}/{len(VERBS)} verbs: header, grammar, exit code and one record per page row')
    else:
        no(f'(F1) only {seen}/{len(VERBS)} verbs passed')
    if checked and inside:
        ok(f'(F2) {checked} records at their page row\'s location, {inside} path:L-E spans inside their files')
    else:
        no(f'(F2) saw {checked} records, {inside} spans: nothing to check')


def arm_refusals(batch):
    arms = (['--callers=topLevelBlocks', '--json'], ['--callers=topLevelBlocks', '--format=columnar'],
            ['--callers=topLevelBlocks', '--legend=full'], ['--for=x', '--rows=elements'], ['--hotspots'],
            ['--for=x', '--batch=' + batch], ['--callers=topLevelBlocks', '--hotspots'])
    refused = 0
    for args in arms:
        rc, out = run(args + ['--format=lines'])
        if rc == 1 and not out:
            refused += 1
        else:
            no(f'(F3) {" ".join(args)} --format=lines: rc={rc}, {len(out)} B on stdout')
    if refused == len(arms):
        ok(f'(F3) {refused} conflicting or unsupported asks refused (exit 1, empty stdout)')


def keys_of(text):
    return [(r['path'], r['l'], r['sym'], r['role']) for r in parse_lines(text)[1]]


def arm_paging():
    task = VERBS['for'][0]
    argv, union, pages = [task, '--page-bytes=3000', '--format=lines'], [], 0
    while argv and pages < 30:
        _, text = run(argv)
        pages += 1
        keys = keys_of(text)
        if len(keys) != len(set(keys)):
            no(f'(F4) page {pages} serves a record twice')
        union += keys
        nxt = [ln for ln in text.split('\n') if ln.startswith('#next ')]
        argv = shlex.split(nxt[0][6:]) if nxt else None
        if argv and '--format=lines' not in argv:
            no(f'(F4) #next dropped --format=lines: {nxt[0]}')
            return
    if argv:
        no(f'(F4) the #next chain did not end within {pages} pages: {" ".join(argv)}')
        return
    _, whole = run([task, '--page-bytes=0', '--format=lines'])
    if pages < 2:
        no(f'(F4) the answer did not page at 3000 B ({pages} page): nothing to follow')
    elif set(union) == set(keys_of(whole)):
        ok(f'(F4) {pages} pages followed by #next serve the {len(set(union))} records of the whole answer')
    else:
        no(f'(F4) {pages} pages: only paged {sorted(set(union) - set(keys_of(whole)))[:2]}, only whole {sorted(set(keys_of(whole)) - set(union))[:2]}')


def arm_determinism():
    a, b = run(VERBS['callers'] + ['--format=lines']), run(VERBS['callers'] + ['--format=lines'])
    if a == b and a[1]:
        ok('(F5) two runs byte-identical')
    else:
        no('(F5) two runs differ (or are empty)')


def arm_continuations():
    followed = 0
    for first in (['--grep=topLevelBlocks', '--limit=2'], ['--regex=topLevel[B]locks', '--limit=2']):
        _, text = run(first + ['--format=lines'])
        nxt = [ln for ln in text.split('\n') if ln.startswith('#next ')]
        if not nxt or '--offset=' not in nxt[0]:
            no(f'(F6) premise: {" ".join(first)} printed no paging #next: {nxt[:1]}')
            continue
        rc, out = run(shlex.split(nxt[0][6:]))
        if rc == 0 and out.startswith('#grep') and parse_lines(out)[1]:
            followed += 1
        else:
            no(f'(F6) {nxt[0]} answered rc={rc}, not lines: {out[:80]!r}')
    if followed == 2:
        ok('(F6) a cut --grep and a cut --regex page: each #next answers in lines')


def arm_file_page():
    rc, text = run(['--for=line form encoder', '--limit=3', '--format=lines'])
    recs = parse_lines(text)[1]
    good = [r for r in recs if not r['sym'].isdigit() and re.search(r' n=\d+', r['line'])]
    if recs and len(good) == len(recs):
        ok(f'(F7) {len(recs)} --for file-page records: SYM the names, n= the count')
    else:
        no(f'(F7) rc={rc}: {len(good)}/{len(recs)} file-page records name their symbols and keep n=: {recs[:1]}')


def main():
    arm_verbs()
    with tempfile.TemporaryDirectory() as tmp:
        batch = os.path.join(tmp, 'batch.txt')
        with open(batch, 'w') as fh:
            fh.write('callers:topLevelBlocks\n')
        arm_refusals(batch)
    arm_paging()
    arm_determinism()
    arm_continuations()
    arm_file_page()
    sys.exit(1 if FAILS else 0)


if __name__ == '__main__':
    main()
