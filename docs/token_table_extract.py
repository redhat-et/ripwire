#!/usr/bin/env python3 -B
"""Extract the per-class pricer inputs (the "classes" object of docs/token_table_inputs.json) from the L4 run directory
(analysis.json, l4analyze.py, l4lib.py and the per-session transcripts: they live in the orchestrator's tmp/orch-1129/l4, not in
this repository) and the trace audit's audit.json. Not run by any gate: it documents where each number came from.
Usage: python3 docs/token_table_extract.py L4_DIR AUDIT_JSON > classes.json   (round to 3 decimals before committing)"""
import json, sys, statistics as S, collections as C
L4 = sys.argv[1]
AU = sys.argv[2]
sys.path.insert(0, L4)
import l4analyze as L, l4lib
an = json.load(open(L4 + '/analysis.json'))['classes']
pairs = L.load()
audit = json.load(open(AU))
out = {}
for cls in L.ORDER:
    r = an[cls]
    ps = [p for p in pairs if p['t']['cls'] == cls and not p['excluded']]
    B = [p['f']['B'] for p in ps]; A = [p['f']['A'] for p in ps]
    turn = {}; carry = {}
    for pr in ('cached', 'flat'):
        P = l4lib.PROF[pr]
        turn[pr] = S.mean(sum(c[f'own_{pr}'] - c['res_tok'] * (P['w'] + P['rho'] * max(0, f['win'] - c['j'])) for c in f['rw_calls']) for f in B)
        carry[pr] = S.mean(sum(c['res_tok'] * (P['w'] + P['rho'] * max(0, f['win'] - c['j'])) for c in f['rw_calls']) for f in B)
    au = [s for s in audit if s['cls'] == cls and s['adopted']]
    bxt = [sum(c['bxt'] for c in s['rw'] if not c['probe']) for s in au]
    rwb = [sum(c['bytes'] for c in s['rw'] if not c['probe']) for s in au]
    fol = C.Counter(x['kind'] for s in au for x in s['follow'])
    nr = [s['n_req'] for s in audit if s['cls'] == cls]
    out[cls] = dict(
        n=r['n'], strata=r['strata'], langs=r['langs'],
        net_calls=dict(A=r['net_calls']['A'], B=r['net_calls']['B']),
        net_avoided=dict(mean=r['net_avoided'][0], lo=r['net_avoided'][1], hi=r['net_avoided'][2]),
        req=dict(A=r['req']['A'], B=r['req']['B'], d=r['req']['d']),
        tok_cached=dict(A=r['tok_win_cached']['A'], B=r['tok_win_cached']['B'], d=r['tok_win_cached']['d'], lo=r['tok_win_cached']['lo'], hi=r['tok_win_cached']['hi']),
        tok_flat=dict(A=r['tok_win_flat']['A'], B=r['tok_win_flat']['B'], d=r['tok_win_flat']['d'], lo=r['tok_win_flat']['lo'], hi=r['tok_win_flat']['hi']),
        own=dict(cached=r['rw_own']['cached'], flat=r['rw_own']['flat']),
        own_turn=turn, own_carry=carry,
        prefix=dict(tok=r['prefix_ctx'], cached=r['prefix_cost']['cached'], flat=r['prefix_cost']['flat']),
        first_rw_bytes=r['first_rw_bytes'], rw_bytes=r['rw_bytes'],
        adoption=r['adoption'], stop_rate=r['stop_rate'], follow_mean=r['follow_mean'],
        success=dict(any=r['any_gold']['d'], all=r['all_gold']['d'], wrong=r['wrong']['d']),
        audit=dict(adopted=len(au), sessions=len(nr), b_mean_req=S.mean(nr), rw_bytes=S.mean(rwb) if rwb else None,
                   bytes_x_turns=S.mean(bxt) if bxt else None, follow_ups=dict(fol)),
    )
json.dump(out, sys.stdout, indent=1)
