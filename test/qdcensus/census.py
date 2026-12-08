#!/usr/bin/env python3
"""census.py -- the quality-delta census ratchet (test/qdcensuscheck.sh runs it).

quality-delta judges one diff. It never tightened the tree as a whole, so slow creep passed every per-PR gate
(2026-11-04 -> 2026-11-30: functions with >= 10 params 31 -> 45, src duplicated lines 3103 -> 3283). This counts six
whole-tree figures over src/ and holds each at or under its ceiling in test/qdcensus/ratchet.tsv.

    census.py --bin BIN --root DIR --tsv FILE [--git DIR] [--worklist N]   measure + judge (+ top-N worklist)
    census.py --bin BIN --selftest                                           the gate's own premise and mutation arms

Exit 0 = every count is at or under its ceiling; 1 = a count rose, the file is malformed, or the premise failed
(zero functions read); 2 = usage.
"""
import argparse, os, re, subprocess, sys, tempfile, shutil

RULE = 1   # the measurement rule: bump it with the tsv's "rule" row and add a "repin" row when ANY definition below moves
METRICS = [   # (key, what it counts)
    ('fns_over_1000_lines', 'functions and methods over 1000 lines'),
    ('tangle_s_ge_6',       'functions with tangle score S >= 6 (--metrics tangle=)'),
    ('ccx_ge_90',           'functions with cognitive complexity >= 90'),
    ('ccx_ge_60',           'functions with cognitive complexity >= 60'),
    ('params_ge_10',        'functions with >= 10 parameters'),
    ('dup_loc',             'lines inside --clones groups (dup_loc=)'),
]
KEYS = [k for k, _ in METRICS]


def run(binary, args, tmp):
    env = dict(os.environ, TMPDIR=tmp, HOME=os.path.join(tmp, 'home'))
    os.makedirs(env['HOME'], exist_ok=True)
    p = subprocess.run([binary] + args, capture_output=True, text=True, env=env, errors='replace')
    return p.returncode, p.stdout, p.stderr


def measure(binary, root, tmp):
    """-> (counts, rows) ; rows = [(path, name, loc, tangle, ccx, params)] for every function/method read."""
    rc, out, err = run(binary, [root, '--metrics', '--top-k=1000000', '--no-cache'], tmp)
    if rc != 0:
        raise SystemExit('census: --metrics exited %d: %s' % (rc, err.strip()[:300]))
    rows = []
    for fm in re.finditer(r'<f p="([^"]*)"[^>]*>(.*?)</f>', out, re.S):
        for sm in re.finditer(r'<s ([^>]*)>', fm.group(2)):
            a = dict(re.findall(r'(\w+)="([^"]*)"', sm.group(1)))
            if a.get('t') not in ('fn', 'method'):
                continue
            g = lambda k: float(a.get(k, 0))
            rows.append((fm.group(1), a.get('n', '?'), g('loc'), g('tangle'), g('ccx'), g('params')))
    rc, out, err = run(binary, [root, '--clones', '--limit=1', '--no-cache'], tmp)
    m = re.search(r'dup_loc="(\d+)"', out)
    if rc != 0 or m is None:
        raise SystemExit('census: --clones gave no dup_loc= (rc=%d): %s' % (rc, err.strip()[:300]))
    counts = {
        'fns_over_1000_lines': sum(r[2] > 1000 for r in rows),
        'tangle_s_ge_6':       sum(r[3] >= 6 for r in rows),
        'ccx_ge_90':           sum(r[4] >= 90 for r in rows),
        'ccx_ge_60':           sum(r[4] >= 60 for r in rows),
        'params_ge_10':        sum(r[5] >= 10 for r in rows),
        'dup_loc':             int(m.group(1)),
    }
    return counts, rows


def parse_row(c, n, line, ceil, raises, repins, bad):
    """Classify one tab-split row of the tsv into ceil / raises / repins, or into bad; -> the rule number or None."""
    if c[0] in KEYS and len(c) == 2 and c[1].isdigit():
        if c[0] in ceil:
            bad.append('line %d: %s twice' % (n, c[0]))
        ceil[c[0]] = int(c[1])
    elif c[0] == 'raise' and len(c) >= 5 and c[1] in KEYS and c[2].isdigit() \
            and re.match(r'owner-approved \d{4}-\d{2}-\d{2}$', c[3]) and c[4].strip():
        raises[c[1]] = max(raises.get(c[1], 0), int(c[2]))
    elif c[0] == 'rule' and len(c) == 2 and c[1].isdigit():
        return int(c[1])
    elif c[0] == 'repin' and len(c) >= 4 and c[1].isdigit() and c[3].strip():
        repins.append(int(c[1]))
    else:
        bad.append('line %d: not a ceiling, raise (needs "owner-approved YYYY-MM-DD" and a reason), rule or repin row: %r' % (n, line[:80]))
    return None


def read_tsv(path):
    """-> (ceilings, raises, rule, repins, problems)"""
    ceil, raises, rule, repins, bad = {}, {}, None, [], []
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line.strip() or line.startswith('#'):
            continue
        r = parse_row(line.split('\t'), n, line, ceil, raises, repins, bad)
        rule = r if r is not None else rule
    for k in KEYS:
        if k not in ceil:
            bad.append('no "%s<TAB>N" row' % k)
    return ceil, raises, rule, repins, bad


def judge(counts, tsvpath):
    """Print one line per metric; -> True when the ratchet FAILS."""
    ceil, raises, rule, repins, bad = read_tsv(tsvpath)
    fail = False
    for b in bad:
        print('  FAIL  ratchet file %s: %s' % (os.path.basename(tsvpath), b)); fail = True
    if rule != RULE:
        print('  FAIL  measurement rule: census.py is rule %d, the tsv pins rule %s -- a rule change re-pins: bump the "rule" row, '
              'recount every ceiling under the new rule, and add a "repin<TAB>%d<TAB>DATE<TAB>why" row' % (RULE, rule, RULE)); fail = True
    elif sorted(repins) != list(range(2, RULE + 1)):
        print('  FAIL  RE-PIN LOG: rule %d needs one "repin" row for each of rules 2..%d, the tsv has %s' % (RULE, RULE, sorted(repins))); fail = True
    for k, what in METRICS:
        if k not in ceil:
            continue
        top = max(ceil[k], raises.get(k, 0))
        n = counts[k]
        if n > top:
            print('  FAIL  %-20s %5d > ceiling %d (%s) -- a count may fall and never rise; an owner-approved "raise" row is the only way up' % (k, n, top, what)); fail = True
        else:
            note = ''
            if raises.get(k, 0) > ceil[k]:
                note = ' -- under its raise row (%d); the base ceiling is %d' % (raises[k], ceil[k])
            elif n < ceil[k]:
                note = ' -- lower the ceiling in ratchet.tsv to %d' % n
            print('  PASS  %-20s %5d <= ceiling %d (%s)%s' % (k, n, top, what, note))
    return fail


def worklist(rows, gitroot, n):
    """Top-n by lines x tangle S x (1 + commits touching the file in the last 30 days)."""
    touch = {}
    r = subprocess.run(['git', '-C', gitroot, 'log', '--since=30 days ago', '--no-merges', '--name-only', '--format=%x00'],
                       capture_output=True, text=True, errors='replace')   # one pass; a commit counts once per file
    for block in r.stdout.split('\0'):
        for f in set(l for l in block.split('\n') if l.startswith('src/')):
            touch[f[4:]] = touch.get(f[4:], 0) + 1
    touches = lambda p: touch.get(p, 0)
    cand = sorted((r for r in rows if r[3] > 0), key=lambda r: -r[2] * r[3])[:200]   # only the 200 largest lines x S can reach the top 10
    scored = sorted(((r[2] * r[3] * (1 + touches(r[0])), r) for r in cand), key=lambda x: (-x[0], x[1][0], x[1][1]))[:n]
    print('worklist: top %d by lines x tangle S x (1 + non-merge commits touching the file in 30 days; a FILE fact, not the function\'s) -- a GE lane picks from here' % n)
    print('  %-4s %10s %6s %5s %5s %4s  %s' % ('rank', 'score', 'lines', 'S', 'ccx', 'touch', 'function (file)'))
    for i, (s, r) in enumerate(scored, 1):
        print('  %-4d %10.0f %6d %5.1f %5d %4d  %s (%s)' % (i, s, r[2], r[3], r[4], touches(r[0]), r[1], r[0]))


def write_tsv(path, counts, extra=()):
    with open(path, 'w') as f:
        f.write('rule\t%d\n' % RULE)
        for k in KEYS:
            f.write('%s\t%d\n' % (k, counts[k]))
        for e in extra:
            f.write(e + '\n')


def selftest(binary):
    """Premise + mutation arms on a synthetic fixture; -> True on FAILURE."""
    bad = False
    def no(m):
        nonlocal bad; print('  FAIL  selftest: ' + m); bad = True
    def ok(m): print('  PASS  selftest: ' + m)
    tmp = tempfile.mkdtemp()
    try:
        fx = os.path.join(tmp, 'fx'); os.makedirs(fx)
        clean = 'int add( int a, int b ) { return a + b; }\nint twice( int a ) { return add( a, a ); }\nint thrice( int a ) { return add( twice( a ), a ); }\n'
        open(os.path.join(fx, 'a.cpp'), 'w').write(clean)
        counts, rows = measure(binary, fx, tmp)
        if len(rows) < 3:
            no('premise: the clean fixture read %d functions, expected 3' % len(rows)); return True
        ok('premise: the clean fixture read %d functions' % len(rows))
        tsv = os.path.join(tmp, 'r.tsv'); write_tsv(tsv, counts)
        def verdict(c, t=tsv):
            import io, contextlib
            b = io.StringIO()
            with contextlib.redirect_stdout(b):
                f = judge(c, t)
            return f, b.getvalue()
        f, _ = verdict(counts)
        ok('clean fixture at its own ceilings is green') if not f else no('the clean fixture is red at its own ceilings')
        mut = clean + 'int wide( int a, int b, int c, int d, int e, int f, int g, int h, int i, int j ) { return a + b + c + d + e + f + g + h + i + j; }\n'
        open(os.path.join(fx, 'a.cpp'), 'w').write(mut)
        c2, rows2 = measure(binary, fx, tmp)
        f, out = verdict(c2)
        if f and 'params_ge_10' in out and 'FAIL  params_ge_10' in out:
            ok('mutation: a 10-parameter function turns params_ge_10 red (%d -> %d)' % (counts['params_ge_10'], c2['params_ge_10']))
        else:
            no('mutation: a 10-parameter function did not turn params_ge_10 red (%d -> %d)' % (counts['params_ge_10'], c2['params_ge_10']))
        write_tsv(os.path.join(tmp, 'r2.tsv'), counts, ['raise\tparams_ge_10\t%d\towner-approved 2026-11-30\tselftest' % c2['params_ge_10']])
        f, _ = verdict(c2, os.path.join(tmp, 'r2.tsv'))
        ok('an owner-approved raise row lets the same count through') if not f else no('a valid raise row did not lift the ceiling')
        write_tsv(os.path.join(tmp, 'r3.tsv'), counts, ['raise\tparams_ge_10\t%d\tme\tselftest' % c2['params_ge_10']])
        f, _ = verdict(c2, os.path.join(tmp, 'r3.tsv'))
        ok('a raise row without "owner-approved DATE" is refused') if f else no('an unapproved raise row lifted the ceiling')
        t4 = os.path.join(tmp, 'r4.tsv'); open(t4, 'w').write(open(tsv).read().replace('rule\t%d' % RULE, 'rule\t%d' % (RULE + 1)))
        f, _ = verdict(counts, t4)
        ok('a tsv pinned to another measurement rule is red until re-pinned') if f else no('a stale rule pin passed')
        t5 = os.path.join(tmp, 'r5.tsv'); open(t5, 'w').write(open(tsv).read().replace('dup_loc\t', 'dup_loc_x\t'))
        f, _ = verdict(counts, t5)
        ok('a tsv missing a metric row is red') if f else no('a tsv without dup_loc passed')
        empty = os.path.join(tmp, 'empty'); os.makedirs(empty)
        p = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--bin', binary, '--root', empty, '--tsv', tsv],
                           capture_output=True, text=True, env=dict(os.environ, TMPDIR=tmp))
        if p.returncode != 0:
            ok('premise: a root that reads no functions exits %d, never green' % p.returncode)
        else:
            no('premise: a root that reads no functions exited %d' % p.returncode)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return bad


def negative_twin(counts, tsv, tmp):
    """The same counts against a tsv one lower on every ceiling must be red on the REAL tree. -> True on FAILURE."""
    import io, contextlib
    ceil = read_tsv(tsv)[0]
    low = os.path.join(tmp, 'twin.tsv')
    write_tsv(low, {k: max(ceil.get(k, 0) - 1, 0) for k in KEYS})
    with contextlib.redirect_stdout(io.StringIO()) as sink:
        tf = judge(counts, low)
    reds = sink.getvalue().count('FAIL  ' )
    want = sum(1 for k in KEYS if counts[k] > max(ceil.get(k, 0) - 1, 0))
    if tf and reds >= want > 0:
        print('  PASS  negative twin: ceilings one lower turn %d of %d counts red' % (reds, len(KEYS))); return False
    print('  FAIL  negative twin: ceilings one lower read red on %d counts, expected %d' % (reds, want)); return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--bin', required=True); ap.add_argument('--root'); ap.add_argument('--tsv')
    ap.add_argument('--git'); ap.add_argument('--worklist', type=int, default=10)
    ap.add_argument('--selftest', action='store_true'); ap.add_argument('--twin', action='store_true'); ap.add_argument('--print-counts', action='store_true')
    a = ap.parse_args()
    if not os.access(a.bin, os.X_OK):
        print('census: no ripwire binary at %s' % a.bin); return 2
    if a.selftest:
        return 1 if selftest(a.bin) else 0
    if not (a.root and a.tsv):
        print('census: --root and --tsv are required'); return 2
    tmp = tempfile.mkdtemp()
    try:
        counts, rows = measure(a.bin, a.root, tmp)
        if not rows:
            print('  FAIL  premise: zero functions read under %s -- a gate that read nothing counted nothing' % a.root); return 1
        print('  PASS  premise: %d functions and methods read under %s' % (len(rows), a.root))
        if a.print_counts:
            for k in KEYS: print('%s\t%d' % (k, counts[k]))
            return 0
        fail = judge(counts, a.tsv)
        if a.twin:
            fail = negative_twin(counts, a.tsv, tmp) or fail
        if a.git:
            worklist(rows, a.git, a.worklist)
        return 1 if fail else 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
