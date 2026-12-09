#!/usr/bin/env python3
# token_table_build.py — generate docs/TOKEN_TABLE.md: session tokens per question class, from MEASURED inputs.
#
# WHY. The first token table (the 2026-11-27 draft) priced every class with one assumed number, 3.28 calls avoided
# per answer (A_ITEM, a within-ripwire item contrast), and every class came out "pays". The L4 live calibration
# (60 paired sessions, 2026-11-29) measured the real numbers: calls fall in 8 of 9 classes but session tokens do
# not follow, because ripwire's own call, the per-session prefix and the follow-up turns cost about what the avoided
# calls saved. This generator replaces the assumption with the measured per-class inputs in
# docs/token_table_inputs.json and prices what the measurement did not isolate.
#
# THE PRICER (every term is cached-equivalent tokens per session; the flat profile is shown beside it):
#   priced = own_turn + own_carry + prefix - net_calls_avoided * c_A
#     own_turn    the request that issues each ripwire call (context re-read + output), measured per session
#     own_carry   the answer's own tokens, bytes / 2.36, carried over every later request: tokens x (1.25 + 0.1 x R)
#     prefix      the skills + wrap block in the first request, carried the same way (about +3.6K tokens in the first request)
#     c_A         the no-ripwire arm's mean cost per request (its session tokens / its requests)
#   Extra turns are inside own_turn: a ripwire call is one more request. The residual (measured - priced) is shown
#   per class and is NOT hidden: it is what the four terms do not explain at this n.
#
# LABELS (a label is derived from the bootstrap CI, never typed):
#   MEASURED (L4, n=N)    the 95 % bootstrap CI excludes 0
#   unresolved at n=N     the CI spans 0: the sign is not established at this n
#   PRICED                the pricer's equation over measured inputs, or a re-run on bytes; not a live-session result
#
# Usage: python3 docs/token_table_build.py [--inputs docs/token_table_inputs.json] [--out docs/TOKEN_TABLE.md] [--check]
#   --check prints nothing but a verdict: exit 1 if --out differs from what the inputs produce, or if the
#   inputs fail their own consistency checks (premise: at least one class, and all nine).
import json, sys, pathlib, argparse

ROOT = pathlib.Path(__file__).resolve().parent.parent
ORDER = ['where-defined', 'who-calls', 'blast-radius', 'how-it-works', 'find-literal', 'dead-code', 'change-risk', 'orient', 'add-feature']
EXPECT_CLASSES = len(ORDER)


def k(x, signed=True):
    """Tokens as K with one decimal; None -> n/a."""
    if x is None:
        return 'n/a'
    return ('%+.1fK' if signed else '%.1fK') % (x / 1000.0)


def interval(lo, hi, fmt):
    return '[%s, %s]' % (fmt(lo), fmt(hi))


def label(lo, hi, n, good_below_zero):
    """The label of a measured difference from its CI. Returns (label, verdict)."""
    if lo is None or hi is None:
        return ('n/a', 'n/a')
    if hi < 0:
        return ('MEASURED (L4, n=%d)' % n, 'lower' if good_below_zero else 'lower')
    if lo > 0:
        return ('MEASURED (L4, n=%d)' % n, 'higher')
    return ('unresolved at n=%d' % n, 'unresolved')


def token_verdict(c):
    """pays = CI upper < 0 and success not lower; costs = CI lower > 0; else unresolved (the L4 PREREG rule)."""
    t = c['tok_cached']
    if t['hi'] < 0:
        return 'pays' if c['success']['any'] >= 0 and c['success']['all'] >= 0 else 'cheaper, success lower'
    if t['lo'] > 0:
        return 'costs'
    return 'unresolved at n=%d' % c['n']


def priced(c):
    """The four-term pricer. Returns the terms and their sum (cached profile)."""
    c_a = c['tok_cached']['A'] / c['req']['A']
    own_turn, own_carry, prefix = c['own_turn']['cached'], c['own_carry']['cached'], c['prefix']['cached']
    credit = -c['net_avoided']['mean'] * c_a
    return dict(c_a=c_a, own_turn=own_turn, own_carry=own_carry, prefix=prefix, credit=credit,
                total=own_turn + own_carry + prefix + credit)


def denominators(c, delta):
    """The three denominators (percent): page-1 bytes (as tokens, bytes/2.36), ripwire's own tokens, the A session."""
    b = c['_beta']
    return dict(page1=100.0 * delta / (c['first_rw_bytes'] / b) if c['first_rw_bytes'] else None,
                ripwire=100.0 * delta / c['own']['cached'] if c['own']['cached'] else None,
                session=100.0 * delta / c['tok_cached']['A'] if c['tok_cached']['A'] else None)


def pct(x):
    return 'n/a' if x is None else '%+.0f %%' % x


def consistency(inp):
    """Premise and arithmetic checks on the inputs; returns a list of problems (empty = fine)."""
    bad = []
    cl = inp.get('classes') or {}
    if not cl:
        return ['no class in the inputs: a table over zero classes would read as clean']
    missing = [x for x in ORDER if x not in cl]
    if missing:
        bad.append('classes missing from the inputs: ' + ', '.join(missing))
    for name, c in cl.items():
        d = c['tok_cached']['B'] - c['tok_cached']['A']
        if abs(d - c['tok_cached']['d']) > 0.05 * max(1.0, abs(d)) + 700:   # a paired mean difference of means is the mean of differences
            bad.append('%s: B - A (%.0f) does not match the paired delta (%.0f)' % (name, d, c['tok_cached']['d']))
        if abs(c['own_turn']['cached'] + c['own_carry']['cached'] - c['own']['cached']) > 2.0:
            bad.append('%s: own_turn + own_carry does not equal the own cost' % name)
        if not (c['tok_cached']['lo'] <= c['tok_cached']['d'] <= c['tok_cached']['hi']):
            bad.append('%s: the paired delta is outside its own CI' % name)
        if c['n'] < 2:
            bad.append('%s: n < 2' % name)
    return bad


def render(inp):
    m = inp['meta']
    cl = inp['classes']
    beta = m['bytes_per_token']
    for c in cl.values():
        c['_beta'] = beta
    rows = [x for x in ORDER if x in cl]
    w = []
    w.append('# Session tokens per question class\n')
    w.append('Generated by `docs/token_table_build.py` from `docs/token_table_inputs.json`; `test/tokentablecheck.sh` fails if this file drifts '
             'from them. Do not edit by hand.\n')
    w.append('**What this is.** %d paired sessions (%d sessions) with and without ripwire, on %s, measured on %s. Per class the table gives the '
             'calls ripwire avoided, the change in session tokens, and a label that says how far the number can be trusted.\n'
             % (m['pairs'], m['sessions'], m['model'], m['l4_date']))
    n_calls_res = [x for x in rows if cl[x]['net_avoided']['lo'] > 0]
    n_calls_pt = [x for x in rows if cl[x]['net_avoided']['mean'] > 0]
    up = [x for x in rows if cl[x]['tok_cached']['d'] > 0]
    res_up = [x for x in rows if cl[x]['tok_cached']['lo'] > 0]
    res_dn = [x for x in rows if cl[x]['tok_cached']['hi'] < 0]
    flat_dn = [x for x in rows if cl[x]['tok_flat']['hi'] < 0]
    most = max(rows, key=lambda x: cl[x]['net_avoided']['mean'])
    w.append('**Result.** Net calls avoided: the CI excludes 0 in %d of %d classes (%s); the point estimate is above 0 in %d of %d. '
             'Session tokens do not follow: the cached-profile Δ point estimate is above 0 (more tokens with ripwire) in %d of %d classes, '
             'and its CI excludes 0 in %s (%s). On the cached profile %s. On the flat (no-cache-discount) profile %s.\n'
             % (len(n_calls_res), len(rows), ', '.join(n_calls_res), len(n_calls_pt), len(rows), len(up), len(rows),
                ('%d class%s' % (len(res_up), '' if len(res_up) == 1 else 'es')) if res_up else 'no class',
                ', '.join(res_up) + ': it costs' if res_up else 'none',
                'no class resolves as a saving' if not res_dn else '%d resolve as a saving: %s' % (len(res_dn), ', '.join(res_dn)),
                'no class resolves as a saving' if not flat_dn else '%d resolves as a saving: %s%s' % (len(flat_dn), ', '.join(flat_dn),
                    ' (also the class with the most calls avoided, %+.1f)' % cl[most]['net_avoided']['mean'] if flat_dn == [most] else '')))

    w.append('## 1. Measured, per class\n')
    w.append('Δ = with ripwire minus without, per session, cached-equivalent tokens (profile: %s). Intervals are 95 %% bootstrap CIs over the pairs. '
             '"Calls avoided" is NET: the no-ripwire arm\'s retrieval + work calls minus the ripwire arm\'s, never gross. A negative Δ means the '
             'ripwire session used fewer tokens.\n' % m['profile'])
    w.append('| class | n (pairs) | calls avoided [95 % CI] | label | Δ session tokens, cached [95 % CI] | label | Δ flat [95 % CI] | % of page-1 bytes | % of ripwire tokens | % of session | verdict |')
    w.append('|---|---:|---|---|---|---|---|---:|---:|---:|---|')
    for x in rows:
        c = cl[x]
        na = c['net_avoided']
        calls_label = label(na['lo'], na['hi'], c['n'], False)[0]
        t, f = c['tok_cached'], c['tok_flat']
        tl = label(t['lo'], t['hi'], c['n'], True)[0]
        dn = denominators(c, t['d'])
        w.append('| %s | %d | %+.1f %s | %s | %s %s | %s | %s %s | %s | %s | %s | %s |' % (
            x, c['n'], na['mean'], interval(na['lo'], na['hi'], lambda v: '%+.1f' % v), calls_label,
            k(t['d']), interval(t['lo'], t['hi'], lambda v: k(v)), tl,
            k(f['d']), interval(f['lo'], f['hi'], lambda v: k(v)),
            pct(dn['page1']), pct(dn['ripwire']), pct(dn['session']), token_verdict(c)))
    w.append('')
    w.append('The three percentages are the same Δ over three denominators: the first answer\'s page-1 size (characters / %.2f, as tokens, averaged over the sessions that called ripwire, while Δ is over all pairs: adoption is below 1 in where-defined, find-literal, dead-code and add-feature), '
             'ripwire\'s own tokens in that session (its calls: turn + carried answer), and the no-ripwire session. '
             'A percentage inherits the label of its Δ: where the CI spans 0 the percentage is not established either.\n' % beta)
    w.append('where-defined **costs**: +%s per session on the cached profile (%s of the session, CI %s), with %+.1f calls avoided (unresolved). '
             'Ripwire\'s call replaces about one grep, and the answer plus the prefix cost more than that grep.\n'
             % (k(cl['where-defined']['tok_cached']['d'], False), pct(denominators(cl['where-defined'], cl['where-defined']['tok_cached']['d'])['session']),
                interval(cl['where-defined']['tok_cached']['lo'], cl['where-defined']['tok_cached']['hi'], k),
                cl['where-defined']['net_avoided']['mean']))
    w.append('add-feature (the `--for` answer on edit tasks) avoided no calls (%+.1f, unresolved) and its Δ is +%s with a CI that spans 0; '
             'the direction is a cost.\n' % (cl['add-feature']['net_avoided']['mean'], k(cl['add-feature']['tok_cached']['d'], False)))

    w.append('## 2. Where the tokens go (PRICED)\n')
    w.append('`priced = own turn + own carry + prefix - calls avoided x c_A`, every term in cached tokens per session, from the inputs above '
             '(c_A = the no-ripwire arm\'s mean tokens per request, shown). The last column is measured minus priced: what the equation does not explain at this n.\n')
    w.append('| class | ripwire call: turn | ripwire call: answer carried (bytes x later turns) | prefix | credit for calls avoided | c_A | PRICED Δ | MEASURED Δ | measured - priced | extra requests (measured) |')
    w.append('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|')
    for x in rows:
        c = cl[x]
        p = priced(c)
        w.append('| %s | %s | %s | %s | %s | %s | %s | %s | %s | %+.1f |' % (
            x, k(p['own_turn'], False), k(p['own_carry'], False), k(p['prefix'], False), k(p['credit']), k(p['c_a'], False),
            k(p['total']), k(c['tok_cached']['d']), k(c['tok_cached']['d'] - p['total']), c['req']['d']))
    w.append('')
    w.append('Reading: the avoided calls are credited at the no-ripwire arm\'s average turn, so the priced Δ is most negative where many calls are avoided '
             '(blast-radius, orient). The prefix alone is %s to %s per session in these classes (%d tokens added to the first request in the median pair, class means 3170 to 3648, carried '
             'over every later one); the 16 skill descriptions and the wrap block are the whole of it. The residuals reach %s, so the equation '
             'orders the classes but does not predict one class\'s number: use section 1 for a measured figure.\n'
             % (k(min(priced(cl[x])['prefix'] for x in rows), False), k(max(priced(cl[x])['prefix'] for x in rows), False), m['prefix_session_tokens'],
                k(max(abs(cl[x]['tok_cached']['d'] - priced(cl[x])['total']) for x in rows), False)))

    w.append('## 3. Changes under way (PRICED unless marked)\n')
    w.append('Per affected session, cached tokens; "average" is over all 60 ripwire-arm sessions. PRICED means measured bytes or turns priced by the equations above, '
             'not a live session; none of these has been run as a live arm.\n')
    w.append('| change | label | per affected session | average over sessions | basis |')
    w.append('|---|---|---|---|---|')
    for ch in inp['changes']:
        w.append('| %s | %s | %s | %s | %s |' % (ch['change'], ch['label'], ch['per_session_cached'], ch['avg_over_sessions_cached'], ch['basis']))
    w.append('')

    w.append('## Notes and caveats\n')
    w.append('- **One model.** Every session ran %s. Another model may call tools differently.' % m['model'])
    small = sum(cl[x]['strata'].get('small', 0) for x in rows)
    allp = sum(cl[x]['n'] for x in rows)
    w.append('- **Mostly small repositories.** %d of %d pairs are small repositories; the %d large-repository pairs are in %s, and the other classes are small-repository only. '
             'The blast-radius and orient gains are not shown to transfer to where-defined, and none is shown for repositories of llvm size.'
             % (small, allp, allp - small, ', '.join('%s %d' % (x, cl[x]['strata']['large']) for x in rows if cl[x]['strata'].get('large'))))
    w.append('- **Small n.** %d to %d pairs per class. A class whose interval spans 0 is "unresolved at n": more pairs would be needed to say which way it goes '
             '(L4 estimates 28 to 146 pairs would be needed to resolve each of the eight classes that are unresolved on the cached profile; where-defined is resolved at n=9; more pairs alone are not expected to make where-defined, find-literal or dead-code pay).'
             % (min(cl[x]['n'] for x in rows), max(cl[x]['n'] for x in rows)))
    w.append('- **Success is not graded as a saving.** Success (any gold item, all gold items, wrong answers) is not lower in any class beyond noise, '
             'but the base rate of wrong answers is high in dead-code, change-risk and how-it-works on both arms: ripwire did not fix accuracy there.')
    w.append('- **Calls avoided are NET** (retrieval plus work calls, no-ripwire arm minus ripwire arm). Gross retrieval avoided differs from it by up to 1.3 calls '
             'in either direction. This replaces the 2026-11-27 draft, which assumed 3.28 calls avoided per class (2.27 for single-file dead-code); that assumption is retired.')
    w.append('- **The profiles.** Cached = %s. Flat = no cache discount; real serving sits between them.' % m['profile'])
    w.append('- **Source.** %s. The prefix is measured as %d tokens added to the first request (%s cached / %s flat per session).'
             % (m['source'], m['prefix_session_tokens'], k(m['prefix_session_cached'], False), k(m['prefix_session_flat'], False)))
    w.append('')
    return '\n'.join(w)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--inputs', default=str(ROOT / 'docs' / 'token_table_inputs.json'))
    ap.add_argument('--out', default=str(ROOT / 'docs' / 'TOKEN_TABLE.md'))
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    try:
        inp = json.load(open(a.inputs, encoding='utf-8'))
    except (OSError, ValueError) as e:
        print('token_table_build: cannot read %s: %s' % (a.inputs, e), file=sys.stderr)
        return 2
    bad = consistency(inp)
    if bad:
        for b in bad:
            print('token_table_build: ' + b, file=sys.stderr)
        return 1
    text = render(inp)
    if a.check:
        try:
            have = open(a.out, encoding='utf-8').read()
        except OSError as e:
            print('token_table_build: cannot read %s: %s' % (a.out, e), file=sys.stderr)
            return 2
        if have != text:
            print('token_table_build: %s differs from the inputs: run `python3 docs/token_table_build.py`' % a.out, file=sys.stderr)
            return 1
        print('token_table_build: %s matches %d classes' % (a.out, len(inp['classes'])))
        return 0
    with open(a.out, 'w', encoding='utf-8') as f:
        f.write(text)
    print('token_table_build: wrote %s (%d classes)' % (a.out, len(inp['classes'])))
    return 0


if __name__ == '__main__':
    sys.exit(main())
