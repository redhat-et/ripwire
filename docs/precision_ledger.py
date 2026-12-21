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
# bar: a replay row counts what the review loop did (FIXED -> valuable, SURVIVED -> minor; it cannot tell minor from
# wrong, so `wrong` stays blank), a fixture row counts seeded cases. They rank where to look; blind labels decide.
# The table also prints the valuable share, the bar several lanes used before 12-15 (at least half real).
#
# WHAT THE TREE GATES. expected_status() derives every cell's shipped status from the tree: the kind list from the
# kinds table in docs/QUALITY_DELTA_KINDS.md, the languages from `enum class Lang` in src/lang.h, the api-surface gate
# from `.rowsGate = true` in src/langfacts.h, a per-language tangle gate from `.tangleGate` there when the field
# exists, and super-linear from each src/looplang_*.h `.status` (comments stripped). POLICY below holds the rest of
# the exit rule, as QUALITY_DELTA_KINDS.md states it; a kind in that table with no POLICY entry, or the reverse, fails.
# A gating cell with no ledger row is `gate-unproven` and is listed under the table, never dropped.
#
# --check FAILS when:
#   (1) a row is malformed: wrong column count, an unknown kind, facet, language, source or status, a count that is
#       not a whole number, a blank count where the source needs one (blind and fixture rows carry all four; a
#       replay row leaves `wrong` blank and has labelled = valuable + minor), a blind row with no `labels` reference,
#       counts over labelled, or the same (kind, facet, lang, corpus, sha, source) twice;
#   (2) one cell carries two statuses, or a row's status disagrees with expected_status();
#   (3) a cell is `gate` with no blind row meeting the bar, or a gating cell has a blind row that shows it under the
#       bar (n >= 20 and the bar missed, or the Wilson UPPER bound of valuable + minor below 0.8 at any n);
#   (4) a file carries a generated block whose text differs from this script's table, or whose begin and end
#       markers do not pair up as exact lines.
# A blind row that meets the bar in a cell that is not `gate` is printed as PROMOTE (a candidate, not a failure).
import math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COLS = ['kind', 'facet', 'lang', 'corpus', 'sha', 'source', 'date', 'status', 'labelled', 'valuable', 'minor', 'wrong',
        'caught', 'missed', 'labels', 'note']
COUNTS = ('labelled', 'valuable', 'minor', 'wrong', 'caught', 'missed')
SOURCES = {'blind', 'fixture', 'replay'}
STATUSES = {'gate', 'gate-unproven', 'minor', 'report-only', 'off'}
GATING = {'gate', 'gate-unproven'}
BAR_N, BAR_LB, BAR_WRONG = 20, 0.8, 1 / 6
BEGIN, END = '<!-- precision-ledger:begin -->', '<!-- precision-ledger:end -->'
BLOCK_FILES = ['README.md', 'docs/QUALITY_DELTA_KINDS.md']

# src/lang.h enumerator -> the ledger's language code. A new enumerator with no code fails --check.
LANG_CODES = {'Cpp': 'cpp', 'Python': 'py', 'TypeScript': 'ts', 'Go': 'go', 'Rust': 'rs', 'Swift': 'swift',
              'ObjC': 'objc', 'Markdown': 'md', 'JavaScript': 'js', 'Bash': 'sh', 'Java': 'java', 'Ruby': 'rb',
              'Unknown': None, 'Json': 'json', 'CSharp': 'cs', 'C': 'c', 'Toml': 'toml', 'Yaml': 'yml', 'Php': 'php',
              'Lua': 'lua', 'Elixir': 'ex', 'Dart': 'dart', 'Kotlin': 'kt', 'GDScript': 'gd', 'Clojure': 'clj',
              'Proto': 'proto', 'Smali': 'smali', 'Zig': 'zig', 'SystemVerilog': 'sv'}
DATA_LANGS = {'md', 'json', 'toml', 'proto'}
ANY_LANG = {'any', 'none'}          # a lang-free row: a churn row, or a class / directory coupling row

# The exit rule per kind (docs/QUALITY_DELTA_KINDS.md): facet -> status, or a callable (lang, facts) -> status.
STRUCTURAL = lambda lang, facts: 'gate-unproven'
POLICY = {
    'complexity': {'': STRUCTURAL}, 'verbosity': {'': STRUCTURAL}, 'nesting': {'': STRUCTURAL},
    'params': {'': STRUCTURAL}, 'duplication': {'': STRUCTURAL}, 'dead-code': {'': STRUCTURAL},
    'new-clone-of-reused-helper': {'': STRUCTURAL}, 'short-horizon-churn': {'': STRUCTURAL},
    'api-surface': {'': lambda lang, facts: 'gate-unproven' if lang in facts['rowsGate'] else 'minor'},
    'error-masking': {'': lambda lang, facts: 'gate-unproven' if lang == 'py' else 'minor', 'failure-default': 'minor'},
    'tangle': {'': lambda lang, facts: facts['tangle'].get(lang, 'gate-unproven')},
    'coupling': {'coupling-change': 'minor', 'new-cycle': 'minor'},   # qdkind_coupling.h gates(): no coupling row gates
    'placeholder': {'': 'report-only', 'debug-leftover': 'report-only'},
    'perf-shape': {'deprecated-call': 'report-only'},
    'super-linear': {'': lambda lang, facts: facts['loop'].get(lang, 'off'),
                     'after': lambda lang, facts: facts['loop'].get(lang, 'off')},
    'defect-shape': dict({f: 'minor' for f in ('utf8-cut', 'dedup-first', 'vacuous-assert', 'unchecked-status',
                                                'unhandled-arm', 'zero-evidence', 'count-drift', 'borrowed-verdict',
                                                'silent-cap', 'npos-stored', 'status-unread')},
                         **{'format-arity': lambda lang, facts: 'gate-unproven' if lang in ('cpp', 'c', 'py') else 'minor',
                            'npos-wrap': lambda lang, facts: 'gate-unproven' if lang in ('cpp', 'c') else 'minor',
                            'unsigned-wrap': lambda lang, facts: 'gate-unproven' if lang in ('cpp', 'c') else 'minor'}),
}
LANG_FREE = {'short-horizon-churn', 'coupling'}


def read(path):
    with open(path, encoding='utf-8') as fh:
        return fh.read()


def strip_comments(text):
    return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', text, flags=re.S))


def wilson(k, n, z=1.96):
    if n <= 0:
        return (0.0, 0.0)
    ph = min(max(k / n, 0.0), 1.0)
    d = 1 + z * z / n
    c = (ph + z * z / (2 * n)) / d
    w = z * math.sqrt(ph * (1 - ph) / n + z * z / (4 * n * n)) / d
    return (max(0.0, c - w), min(1.0, c + w))


# ── tree facts ──

def lang_codes(root):
    m = re.search(r'enum class Lang\b[^{]*\{([^}]*)\}', strip_comments(read(os.path.join(root, 'src', 'lang.h'))))
    names = re.findall(r'\b([A-Za-z]\w*)\b', m.group(1)) if m else []
    unknown = [n for n in names if n not in LANG_CODES]
    return [LANG_CODES[n] for n in names if LANG_CODES.get(n)], unknown


def langfacts_entries(root):
    """{lang code: that language's langfacts.h entry text}, comments stripped."""
    text = strip_comments(read(os.path.join(root, 'src', 'langfacts.h')))
    parts = re.split(r'(?=\{\s*\.lang\s*=\s*Lang::)', text)
    out = {}
    for p in parts:
        m = re.match(r'\{\s*\.lang\s*=\s*Lang::(\w+)', p)
        if m and LANG_CODES.get(m.group(1)):
            out.setdefault(LANG_CODES[m.group(1)], p[:4000])
    return out


def loop_statuses(root):
    """{lang code: status} from every src/looplang_*.h table (`.lang`, `.alsoLang`, `.status`; comments stripped)."""
    names = {'Off': 'off', 'ReportOnly': 'report-only', 'On': 'gate'}
    out = {}
    for f in sorted(os.listdir(os.path.join(root, 'src'))):
        if not re.fullmatch(r'looplang_\w+\.h', f):
            continue
        for m in re.finditer(r'\.lang\s*=\s*Lang::(\w+)\s*,\s*\.alsoLang\s*=\s*Lang::(\w+)\s*,\s*\.status\s*=\s*Status::(\w+)',
                             strip_comments(read(os.path.join(root, 'src', f)))):
            for name in m.group(1, 2):
                if LANG_CODES.get(name):
                    out[LANG_CODES[name]] = names.get(m.group(3), 'unknown:' + m.group(3))
    return out


def doc_kinds(root):
    text = read(os.path.join(root, 'docs', 'QUALITY_DELTA_KINDS.md'))
    return re.findall(r'^\| `([a-z-]+)` \|', text, re.M)


def tree_facts(root):
    langs, unknown = lang_codes(root)
    entries = langfacts_entries(root)
    tangle = {}
    for code, e in entries.items():
        m = re.search(r'\.tangleGate\s*=\s*\w+::(\w+)', e)
        if m:
            tangle[code] = 'minor' if m.group(1) == 'Minor' else 'gate-unproven'
    return {'langs': langs, 'unknown_langs': unknown, 'kinds': doc_kinds(root), 'loop': loop_statuses(root),
            'rowsGate': {c for c, e in entries.items() if re.search(r'\.rowsGate\s*=\s*true', e)}, 'tangle': tangle}


def expected_status(kind, facet, lang, facts):
    rule = POLICY.get(kind, {}).get(facet)
    return rule(lang, facts) if callable(rule) else rule


def gating_cells(facts):
    """Every (kind, facet, lang) the tree gates: lang-free kinds once under `any`, the rest per code language."""
    out = []
    for kind, facets in POLICY.items():
        langs = ['any'] if kind in LANG_FREE else [l for l in facts['langs'] if l not in DATA_LANGS]
        out += [(kind, facet, lang) for facet in facets for lang in langs
                if expected_status(kind, facet, lang, facts) in GATING]
    return out


# ── rows ──

def is_count(v):
    return re.fullmatch(r'[0-9]+', v) is not None


def num(r, c):
    return int(r[c]) if is_count(r[c]) else 0


def vocabulary_problems(r, at, facts):
    out = []
    if r['kind'] not in POLICY:
        out.append('%s: unknown kind %r' % (at, r['kind']))
    elif r['facet'] not in POLICY[r['kind']]:
        out.append('%s: unknown facet %r for %s' % (at, r['facet'], r['kind']))
    langs = set(facts['langs']) | (ANY_LANG if r['kind'] in LANG_FREE else set())
    if r['lang'] not in langs:
        out.append('%s: unknown language %r' % (at, r['lang']))
    if r['source'] not in SOURCES:
        out.append('%s: source %r is not one of %s' % (at, r['source'], sorted(SOURCES)))
    if r['status'] not in STATUSES:
        out.append('%s: status %r is not one of %s' % (at, r['status'], sorted(STATUSES)))
    return out


def count_problems(r, at):
    bad = [c for c in COUNTS if r[c] != '' and not is_count(r[c])]
    if bad:
        return ['%s: %s not a whole number' % (at, ', '.join('%s=%r' % (c, r[c]) for c in bad))]
    need = ('labelled', 'valuable', 'minor') + (('wrong',) if r['source'] != 'replay' else ())
    out = ['%s: %s is blank; a %s row needs it' % (at, c, r['source']) for c in need if r[c] == '']
    if r['source'] == 'replay' and r['wrong'] != '':
        out.append('%s: a replay row leaves wrong blank (it cannot tell minor from wrong)' % at)
    if (r['caught'] == '') != (r['missed'] == ''):
        out.append('%s: caught and missed are measured together or not at all' % at)
    if r['source'] == 'blind' and not r['labels'].strip():
        out.append('%s: a blind row names its label file or pass in `labels`' % at)
    if out:
        return out
    total, n = num(r, 'valuable') + num(r, 'minor') + num(r, 'wrong'), num(r, 'labelled')
    if total > n or (r['source'] in ('blind', 'replay') and total != n):
        out.append('%s: valuable + minor + wrong = %d, labelled = %d' % (at, total, n))
    return out


def read_ledger(path, facts):
    rows, bad, seen = [], [], set()
    for no, line in enumerate(read(path).split('\n'), 1):
        if not line or line.startswith('#'):
            continue
        f = line.split('\t')
        if f == COLS:
            continue
        if len(f) != len(COLS):
            bad.append('line %d: %d columns, want %d' % (no, len(f), len(COLS)))
            continue
        r = dict(zip(COLS, f), line=no)
        at = 'line %d (%s/%s/%s)' % (no, r['kind'], r['facet'] or '-', r['lang'])
        problems = vocabulary_problems(r, at, facts) + count_problems(r, at)
        key = tuple(r[c] for c in ('kind', 'facet', 'lang', 'corpus', 'sha', 'source'))
        if key in seen:
            problems.append('%s: duplicate of an earlier row (same kind, facet, lang, corpus, sha, source)' % at)
        seen.add(key)
        bad += problems
        if not problems:
            rows.append(r)
    return rows, bad


def meets_bar(r):
    n = num(r, 'labelled')
    return (r['source'] == 'blind' and n >= BAR_N and wilson(num(r, 'valuable') + num(r, 'minor'), n)[0] >= BAR_LB
            and num(r, 'wrong') <= n * BAR_WRONG)


def under_bar(r):
    """A blind row that shows its cell under the bar: a full sample that misses it, or any sample whose upper bound does."""
    n = num(r, 'labelled')
    return r['source'] == 'blind' and n > 0 and (
        (n >= BAR_N and not meets_bar(r)) or wilson(num(r, 'valuable') + num(r, 'minor'), n)[1] < BAR_LB)


# ── the table ──

def share_column(r, n):
    if not n:
        return '-'
    if r['source'] == 'replay':
        return 'acted-on %.2f (low %.2f)' % (num(r, 'valuable') / n, wilson(num(r, 'valuable'), n)[0])
    return '%.2f' % wilson(num(r, 'valuable') + num(r, 'minor'), n)[0]


def table_line(r):
    n = num(r, 'labelled')
    blind_like = n and r['source'] != 'replay'
    return '| `%s` | %s | %s | %s | %s@%s | %d | %s / %s / %s | %s | %s | %s | %s / %s | %s | %s |' % (
        r['kind'], r['facet'] or '-', r['lang'], r['source'], r['corpus'], r['sha'][:9], n, r['valuable'] or '-',
        r['minor'] or '-', r['wrong'] or '-', share_column(r, n), ('%.2f' % (num(r, 'wrong') / n)) if blind_like else '-',
        ('%.2f' % (num(r, 'valuable') / n)) if blind_like else '-', r['caught'] or '-', r['missed'] or '-',
        'yes' if meets_bar(r) else 'no', r['status'])


def unrowed_lines(rows, facts):
    have = {(r['kind'], r['facet'], r['lang']) for r in rows}
    groups = {}
    for kind, facet, lang in gating_cells(facts):
        if (kind, facet, lang) not in have:
            groups.setdefault((kind, facet), []).append(lang)
    return ['- `%s`%s: %s' % (k, ' ' + f if f else '', ', '.join(ls)) for (k, f), ls in sorted(groups.items())]


def table(rows, facts):
    out = ['| kind | facet | lang | source | corpus | labelled | valuable / minor / wrong '
           '| (V+M) 95 % low, or the replay acted-on share | wrong share | valuable share '
           '| recall caught / missed | meets bar | ships as |',
           '| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |']
    out += [table_line(r) for r in sorted(rows, key=lambda r: (r['kind'], r['facet'], r['lang'], r['source'], r['corpus']))]
    out += ['', 'Gating cells with no ledger row (gate-unproven):', ''] + unrowed_lines(rows, facts)
    return '\n'.join(out) + '\n'


# ── --check ──

def cell_problems(name, cell, rs, facts):
    out = []
    statuses = sorted({r['status'] for r in rs})
    if len(statuses) > 1:
        out.append('%s: one cell, two statuses (%s)' % (name, ', '.join(statuses)))
    want = expected_status(*cell, facts)
    out += ['line %d %s: ledger status %s, the tree ships %s' % (r['line'], name, r['status'], want)
            for r in rs if want is not None and r['status'] != want and not (r['status'] == 'gate' and want == 'gate-unproven')]
    if any(r['status'] == 'gate' for r in rs) and not any(meets_bar(r) for r in rs):
        out.append('%s: status gate, but no blind row meets the bar (n >= %d, (V+M) low >= %.1f, wrong <= 1/6): '
                   'promote only on a blind label pass' % (name, BAR_N, BAR_LB))
    if any(r['status'] in GATING for r in rs):
        out += ['line %d %s: gates, but its blind row shows it under the bar: demote it' % (r['line'], name)
                for r in rs if under_bar(r)]
    return out


def block_problems(want, root):
    """(findings, blocks seen): every begin marker pairs with an end marker, both exact lines, body = the table."""
    out, blocks = [], 0
    for rel in BLOCK_FILES:
        p = os.path.join(root, rel)
        if not os.path.exists(p):
            continue
        text = read(p)
        n_begin, n_end = text.count('precision-ledger:begin'), text.count('precision-ledger:end')
        found = re.findall(r'^' + re.escape(BEGIN) + r'\n(.*?)^' + re.escape(END) + r'$', text, re.S | re.M)
        blocks += len(found)
        if not (n_begin == n_end == len(found)):
            out.append('%s: %d begin and %d end markers, %d well-formed blocks (markers are exact lines, paired)'
                       % (rel, n_begin, n_end, len(found)))
        out += ['%s: the generated precision-ledger block differs from `python3 docs/precision_ledger.py`' % rel
                for body in found if body != want]
    return out, blocks


def check(root=ROOT):
    facts = tree_facts(root)
    bad = ['src/lang.h: enumerator %s has no ledger language code (LANG_CODES)' % n for n in facts['unknown_langs']]
    kinds = set(facts['kinds'])
    bad += ['docs/QUALITY_DELTA_KINDS.md: kind %s has no POLICY entry' % k for k in sorted(kinds - set(POLICY))]
    bad += ['POLICY: kind %s is not in docs/QUALITY_DELTA_KINDS.md' % k for k in sorted(set(POLICY) - kinds)]
    rows, problems = read_ledger(os.path.join(root, 'docs', 'precision_ledger.tsv'), facts)
    bad += problems
    cells = {}
    for r in rows:
        cells.setdefault((r['kind'], r['facet'], r['lang']), []).append(r)
    for cell, rs in sorted(cells.items()):
        bad += cell_problems('%s/%s/%s' % (cell[0], cell[1] or '-', cell[2]), cell, rs, facts)
    promote = ['PROMOTE %s/%s/%s: blind row on line %d meets the bar; the cell ships %s'
               % (r['kind'], r['facet'] or '-', r['lang'], r['line'], r['status'])
               for r in rows if meets_bar(r) and r['status'] != 'gate']
    found, blocks = block_problems(table(rows, facts), root)
    unrowed = len([c for c in gating_cells(facts) if c not in cells])
    return rows, bad + found, blocks, promote, unrowed, cells


def main(argv):
    if argv[1:] == ['--check']:
        rows, bad, blocks, promote, unrowed, cells = check()
        for b in bad:
            print('FAIL ' + b)
        for p in promote:
            print(p)
        print('precision_ledger: rows=%d cells=%d unproven=%d unrowed=%d promote=%d blocks=%d findings=%d' % (
            len(rows), len(cells), len({c for c, rs in cells.items() if rs[0]['status'] == 'gate-unproven'}) + unrowed,
            unrowed, len(promote), blocks, len(bad)))
        return 1 if bad or not rows else 0
    if argv[1:]:
        print('usage: precision_ledger.py [--check]', file=sys.stderr)
        return 2
    facts = tree_facts(ROOT)
    rows, bad = read_ledger(os.path.join(ROOT, 'docs', 'precision_ledger.tsv'), facts)
    if bad:
        for b in bad:
            print('FAIL ' + b, file=sys.stderr)
        return 1
    sys.stdout.write(table(rows, facts))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
