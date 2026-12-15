#!/usr/bin/env python3
# precision_ledger.py — docs/precision_ledger.tsv is the one record of how well each --quality-delta cell
# (kind, facet, language) earns its place: labelled rows from a blind label pass, a fixture audit or the acted-on
# replay over merged pull requests, each kept apart by its `source` column. This script reads it.
#
#     python3 docs/precision_ledger.py            # print the gate table (markdown) generated from the ledger
#     python3 docs/precision_ledger.py --check    # the drift gate: exit 1 on any finding below
#
# THE BAR (owner 12-15, decision 5). A cell may gate only on a BLIND row with labelled >= 20, the 95 % Wilson lower
# bound of (valuable + minor) / labelled >= 0.8, and wrong / labelled <= 1/6. Replay and fixture rows never meet the
# bar by themselves: a replay row counts what the review loop did (FIXED -> valuable, SURVIVED -> minor; it cannot
# tell minor from wrong), a fixture row counts seeded cases. They rank where to look; blind labels decide.
#
# --check FAILS when:
#   (1) a row is malformed: wrong column count, unknown source/status, a count that is not a whole number, or
#       valuable + minor + wrong > labelled;
#   (2) a cell's status is `gate` and no blind row of it meets the bar (a promotion needs the evidence), or its status
#       is `gate` / `gate-unproven` and a blind row with labelled >= 20 MISSES the bar (a cell under its bar must
#       demote). `gate-unproven` is a cell that gated before the ledger existed and has no blind row yet: allowed,
#       counted as unproven= in the --check line, and listed in the table so the disclosure is automatic;
#   (3) a row's status disagrees with the status the source tree ships for that cell (BINDINGS below): the ledger
#       says what the tool does, so a table flip without a ledger edit, or the reverse, is drift;
#   (4) a file carries a generated block (<!-- precision-ledger:begin --> ... <!-- precision-ledger:end -->) whose
#       text differs from what this script prints now.
import math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEDGER = os.path.join(ROOT, 'docs', 'precision_ledger.tsv')
COLS = ['kind', 'facet', 'lang', 'corpus', 'sha', 'source', 'date', 'status', 'labelled', 'valuable', 'minor', 'wrong',
        'caught', 'missed', 'note']
SOURCES = {'blind', 'fixture', 'replay'}
STATUSES = {'gate', 'gate-unproven', 'minor', 'report-only', 'off'}
BAR_N, BAR_LB, BAR_WRONG = 20, 0.8, 1 / 6
BLOCK = re.compile(r'(<!-- precision-ledger:begin -->\n)(.*?)(<!-- precision-ledger:end -->)', re.S)
BLOCK_FILES = ['README.md', 'docs/QUALITY_DELTA_KINDS.md']

# Cells whose shipped status the source tree states in one place: (kind, lang) -> (file, regex, {token: status}).
LOOP_STATUS = {'Off': 'off', 'ReportOnly': 'report-only', 'On': 'gate'}
BINDINGS = {('super-linear', lang): ('src/looplang_%s.h' % f, r'\.status\s*=\s*Status::(\w+)', LOOP_STATUS)
            for lang, f in (('py', 'py'), ('ts', 'ts'), ('js', 'ts'), ('rs', 'rs'), ('cpp', 'cpp'), ('c', 'cpp'))}


def wilson(k, n, z=1.96):
    if n <= 0:
        return (0.0, 0.0)
    ph = min(max(k / n, 0.0), 1.0)
    d = 1 + z * z / n
    c = (ph + z * z / (2 * n)) / d
    w = z * math.sqrt(ph * (1 - ph) / n + z * z / (4 * n * n)) / d
    return (max(0.0, c - w), min(1.0, c + w))


def read_ledger(path=LEDGER):
    rows, bad = [], []
    for no, line in enumerate(open(path, encoding='utf-8').read().split('\n'), 1):
        if not line or line.startswith('#'):
            continue
        f = line.split('\t')
        if f == COLS:
            continue
        if len(f) != len(COLS):
            bad.append('line %d: %d columns, want %d' % (no, len(f), len(COLS)))
            continue
        r = dict(zip(COLS, f))
        r['line'] = no
        problems = row_problems(r)
        bad += problems
        if not problems:
            rows.append(r)
    return rows, bad


def row_problems(r):
    out, at = [], 'line %d (%s/%s/%s)' % (r['line'], r['kind'], r['facet'] or '-', r['lang'])
    if r['source'] not in SOURCES:
        out.append('%s: source %r is not one of %s' % (at, r['source'], sorted(SOURCES)))
    if r['status'] not in STATUSES:
        out.append('%s: status %r is not one of %s' % (at, r['status'], sorted(STATUSES)))
    for c in ('labelled', 'valuable', 'minor', 'wrong', 'caught', 'missed'):
        if r[c] != '' and not r[c].isdigit():
            out.append('%s: %s=%r is not a whole number' % (at, c, r[c]))
    if not out and int(r['valuable'] or 0) + int(r['minor'] or 0) + int(r['wrong'] or 0) > int(r['labelled'] or 0):
        out.append('%s: valuable + minor + wrong exceed labelled' % at)
    return out


def num(r, c):
    return int(r[c]) if r[c].isdigit() else 0


def meets_bar(r):
    n = num(r, 'labelled')
    return (r['source'] == 'blind' and n >= BAR_N and wilson(num(r, 'valuable') + num(r, 'minor'), n)[0] >= BAR_LB
            and num(r, 'wrong') <= n * BAR_WRONG)


def share_column(r, n):
    """The bound column: the acted-on share for a replay row (it cannot tell minor from wrong), else the (V+M) bound."""
    if not n:
        return '-'
    if r['source'] == 'replay':
        return 'acted-on %.2f (low %.2f)' % (num(r, 'valuable') / n, wilson(num(r, 'valuable'), n)[0])
    return '%.2f' % wilson(num(r, 'valuable') + num(r, 'minor'), n)[0]


def table_line(r):
    n = num(r, 'labelled')
    wrong_share = ('%.2f' % (num(r, 'wrong') / n)) if n and r['source'] != 'replay' else '-'
    return '| `%s` | %s | %s | %s | %s@%s | %d | %s / %s / %s | %s | %s | %s / %s | %s | %s |' % (
        r['kind'], r['facet'] or '-', r['lang'], r['source'], r['corpus'], r['sha'][:9], n, r['valuable'] or '-',
        r['minor'] or '-', r['wrong'] or '-', share_column(r, n), wrong_share, r['caught'] or '-', r['missed'] or '-',
        'yes' if meets_bar(r) else 'no', r['status'])


def table(rows):
    out = ['| kind | facet | lang | source | corpus | labelled | valuable / minor / wrong | (V+M) 95 % low, or the replay acted-on share | wrong share '
           '| recall caught / missed | meets bar | ships as |',
           '| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |']
    out += [table_line(r) for r in sorted(rows, key=lambda r: (r['kind'], r['facet'], r['lang'], r['source'], r['corpus']))]
    return '\n'.join(out) + '\n'


def shipped_status(kind, lang, root=ROOT):
    b = BINDINGS.get((kind, lang))
    if b is None:
        return None
    path, rx, names = b
    try:
        m = re.search(rx, open(os.path.join(root, path), encoding='utf-8').read())
    except OSError:
        return 'missing:%s' % path
    return names.get(m.group(1), 'unknown:%s' % m.group(1)) if m else 'unread:%s' % path


def bar_problems(name, rs):
    """A cell's rows against the bar: a `gate` needs a blind row that meets it; a gating cell with a blind row
    (n >= BAR_N) under it must demote."""
    out = []
    if any(r['status'] == 'gate' for r in rs) and not any(meets_bar(r) for r in rs):
        out.append('%s: status gate, but no blind row meets the bar (n >= %d, (V+M) low >= %.1f, wrong <= 1/6): '
                   'promote only on a blind label pass' % (name, BAR_N, BAR_LB))
    if any(r['status'] in ('gate', 'gate-unproven') for r in rs):
        out += ['line %d %s: gates, but its blind row misses the bar: demote it' % (r['line'], name)
                for r in rs if r['source'] == 'blind' and num(r, 'labelled') >= BAR_N and not meets_bar(r)]
    return out


def binding_problems(kind, lang, rs, root):
    ship = shipped_status(kind, lang, root)
    if ship is None:
        return []
    return ['line %d %s/%s/%s: ledger status %s, the tree ships %s (%s)' % (
        r['line'], kind, r['facet'] or '-', lang, r['status'], ship, BINDINGS[(kind, lang)][0]) for r in rs if r['status'] != ship]


def block_problems(want, root):
    """(findings, blocks seen) for the generated blocks in BLOCK_FILES."""
    out, blocks = [], 0
    for rel in BLOCK_FILES:
        p = os.path.join(root, rel)
        if not os.path.exists(p):
            continue
        for m in BLOCK.finditer(open(p, encoding='utf-8').read()):
            blocks += 1
            if m.group(2) != want:
                out.append('%s: the generated precision-ledger block differs from `python3 docs/precision_ledger.py`' % rel)
    return out, blocks


def check(root=ROOT):
    rows, bad = read_ledger(os.path.join(root, 'docs', 'precision_ledger.tsv'))
    cells = {}
    for r in rows:
        cells.setdefault((r['kind'], r['facet'], r['lang']), []).append(r)
    for (kind, facet, lang), rs in sorted(cells.items()):
        bad += bar_problems('%s/%s/%s' % (kind, facet or '-', lang), rs)
        bad += binding_problems(kind, lang, rs, root)
    found, blocks = block_problems(table(rows), root)
    bad += found
    return rows, bad, blocks


def main(argv):
    if argv[1:] == ['--check']:
        rows, bad, blocks = check()
        for b in bad:
            print('FAIL ' + b)
        print('precision_ledger: rows=%d cells=%d unproven=%d bound=%d blocks=%d findings=%d' % (
            len(rows), len({(r['kind'], r['facet'], r['lang']) for r in rows}),
            len({(r['kind'], r['facet'], r['lang']) for r in rows if r['status'] == 'gate-unproven'}),
            sum(1 for r in rows if (r['kind'], r['lang']) in BINDINGS), blocks, len(bad)))
        return 1 if bad or not rows else 0
    if argv[1:]:
        print('usage: precision_ledger.py [--check]', file=sys.stderr)
        return 2
    rows, bad = read_ledger()
    if bad:
        for b in bad:
            print('FAIL ' + b, file=sys.stderr)
        return 1
    sys.stdout.write(table(rows))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
