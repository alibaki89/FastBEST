import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_PKG = _os.path.join(_HERE, '..', 'research', 'results')
RESULTS = _os.environ.get('FASTBEST_RESULTS') or _PKG
GEN = _os.environ.get('FASTBEST_GEN') or _os.path.join(RESULTS, '..', 'gen')

"""Generates every results table of the paper from the raw experiment files (no number is typed by hand).
usage: python3 gen_tables.py  -> tables/*.tex"""
import csv, json, math, os, statistics as st, collections
R = RESULTS; OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tables')
os.makedirs(OUT, exist_ok=True)
def rows(p): return list(csv.DictReader(open(p)))
def f(x): return float(x) if x not in (None, '', 'None') else None
def w(name, s): open(f'{OUT}/{name}.tex', 'w').write(s); print('wrote', name)
def sec(x):
    if x is None: return '--'
    return f'{x:.3f}' if x < 0.1 else f'{x:.2f}' if x < 10 else f'{x:.1f}' if x < 100 else f'{x:,.0f}'
def mib(b): return f'{b / 2**20:.1f}' if b >= 2**20 else f'{b / 2**20:.2f}'
def pr(x): return f'{x:.3f}'
def ratio(a, b): return f'{a / b:,.0f}' if a / b >= 10 else f'{a / b:.1f}'

# ---------------- ablation (round 1) ----------------
A = rows(f'{R}/ablation_summary.csv')
sel = [('cpython', '200000', '2000', '1000', ''), ('cpython', '200000', '2000', '', '400000'), ('synthetic', '50000', '5000', '5000', ''), ('synthetic', '50000', '5000', '', '100000')]
t = ['\\begin{tabular}{lrrrrrrrrrr}\\toprule',
     ' & & & \\multicolumn{2}{c}{Preparation (s)} & \\multicolumn{4}{c}{Selection loop (s)} & \\multicolumn{2}{c}{Benefit evaluations}\\\\',
     '\\cmidrule(lr){4-5}\\cmidrule(lr){6-9}\\cmidrule(lr){10-11}',
     'Workload & $G$ & keys & released & FastBEST & eager sp. & eager dense & lazy sp. & lazy dense & eager & lazy\\\\\\midrule']
for wl, n, q, K, B in sel:
    x = [r for r in A if r['workload'] == wl and r['records'] == n and r['queries'] == q and r['K'] == K and r['B'] == B][0]
    lab = f"{'CPython' if wl == 'cpython' else 'Synthetic'} {int(n)//1000}k$\\times${q}, " + (f'$K$={K}' if K else f'$B$={int(B):,}')
    t.append(f"{lab} & {int(x['G']):,} & {x['selected']} & {sec(f(x['legacy_prep_s']))} & {sec(f(x['fast_prep_s_median']))} & {sec(f(x['es_loop_s']))} & {sec(f(x['ed_loop_s']))} & {sec(f(x['ls_loop_s']))} & {sec(f(x['ld_loop_s']))} & {int(x['es_evals']):,} & {int(x['ls_evals']):,}\\\\")
t += ['\\bottomrule\\end{tabular}']
w('ablation', '\n'.join(t))
ab = {(r['workload'], r['records'], r['queries'], r['K'], r['B']): r for r in A}
eg = [f(r['ls_evals']) / f(r['G']) for r in A if r.get('ls_evals')]
json.dump({'E_over_G_min': min(eg), 'E_over_G_max': max(eg)}, open(f'{OUT}/ablation_stats.json', 'w'))

# ---------------- identity with the released BEST (round 1) ----------------
I = rows(f'{R}/identity_real.csv')
t = ['\\begin{tabular}{rlrrrrc}\\toprule', 'Records & Constraint & Keys & Released BEST (s) & FastBEST lazy dense (s) & Speed-up & Same order\\\\\\midrule']
for x in I:
    con = f"$K$={x['K']}" + (f", $B$={int(x['B']):,}" if x['B'] else '') if x['K'] else f"$B$={int(x['B']):,}"
    same = all(x[k] == 'True' for k in ('ed_order_identical', 'es_order_identical', 'ld_order_identical', 'ls_order_identical'))
    t.append(f"{int(x['records']):,} & {con} & {x['ref_selected']} & {sec(f(x['ref_total_s']))} & {f(x['ld_total_s']):.4f} & {ratio(f(x['ref_total_s']), f(x['ld_total_s']))} & {'yes' if same else 'NO'}\\\\")
t += ['\\bottomrule\\end{tabular}']
w('identity', '\n'.join(t))

# ---------------- REI comparison (round 3) ----------------
r3 = rows(f'{R}/r3/r3_raw.csv')
idx = {}
for x in r3:
    if x['status'] == 'ok': idx[(x['wl'], x['eval'], x['train'], x['label'])] = x
def g(wl, ev, tr, lab, k='precision'): x = idx.get((wl, ev, tr, lab)); return f(x[k]) if x else None
t = ['\\begin{tabular}{llcccc}\\toprule', 'Workload & Queries & $k=64$ & $k=128$ & $k=256$ & $k=512$\\\\\\midrule']
for wl, ev, tr, name, qn in [('cpython', 'train', 'train.txt', 'CPython 200k', 'known'), ('cpython', 'eval_random', 'train.txt', 'CPython 200k', 'held-out'),
                             ('cpython', 'eval_unseen', 'train.txt', 'CPython 200k', 'unseen literals'),
                             ('acl', 'train', 'train.txt', 'ACL authors', 'known'), ('acl', 'eval_random', 'train.txt', 'ACL authors', 'held-out'), ('acl', 'eval_unseen', 'train.txt', 'ACL authors', 'unseen names'),
                             ('loghub', 'all', 'all.txt', 'LogHub rules', 'known'), ('loghub', 'half_eval', 'half_train.txt', 'LogHub rules', 'half held out')]:
    cells = []
    for k in (64, 128, 256, 512):
        a, b = g(wl, ev, tr, f'sig_freq_k{k}'), g(wl, ev, tr, f'sig_incr_k{k}')
        cells.append(f'{a:.3f} / \\textbf{{{b:.3f}}}' if b > a else f'{a:.3f} / {b:.3f}')
    t.append(f'{name} & {qn} & ' + ' & '.join(cells) + '\\\\')
t += ['\\bottomrule\\end{tabular}']
w('rei', '\n'.join(t))
sel_t = [f(x['t_select_s']) for x in r3 if x['status'] == 'ok' and x['label'].startswith(('sig_incr', 'inv_incr', 'invB_incr'))]
json.dump({'incr_select_max_s': max(sel_t), 'n_runs': len(sel_t)}, open(f'{OUT}/rei_stats.json', 'w'))

# ---------------- REI validation (round 4) ----------------
V = []
for line in open(f'{R}/r4/rei_validation.txt'):
    if not line.startswith('data='): continue
    kv = dict(p.split('=', 1) for p in line.split())
    V.append(kv)
t = ['\\begin{tabular}{llrcccrcc}\\toprule', 'Data & Queries & $k$ & \\multicolumn{3}{c}{Replica vs.\\ REI source} & & \\multicolumn{2}{c}{Precision}\\\\',
     '\\cmidrule(lr){4-6}\\cmidrule(lr){8-9}', ' & & & same keys & cand.\\ sets differ & counts differ & keys shared & REI & round 3\\\\\\midrule']
names = {'records.txt': 'CPython', 'gen/acl/data.txt': 'ACL', 'gen/loghub/data.txt': 'LogHub'}
seen = collections.Counter()
for v in V:
    nm = names[v['data']]; seen[(nm, v['K'])] += 1
    qn = 'known' if nm != 'CPython' or seen[(nm, v['K'])] == 1 else 'held-out'
    t.append(f"{nm} & {qn} & {v['K']} & {'yes' if v['replica_keys_identical'] == '1' else 'no'} & {v['candidate_sets_differing']} & {v['match_counts_differing']} & {v['round3_keys_shared_with_rei']}/{v['rei_keys']} & {float(v['rei_precision']):.3f} & {float(v['round3_precision']):.3f}\\\\")
t += ['\\bottomrule\\end{tabular}']
w('rei_validation', '\n'.join(t))

# ---------------- amortised cost scenario A (round 3 batches) ----------------
B = collections.defaultdict(lambda: [0.0, 0.0])
for x in r3:
    if x['status'] == 'ok' and x['wl'][:4] in ('aclb', 'cpyb'):
        B[(x['wl'][:4], x['label'])][0] += f(x['t_build_s']) or 0; B[(x['wl'][:4], x['label'])][1] += f(x['search_total_s_median']) or 0
t = ['\\begin{tabular}{lrrrrrr}\\toprule', 'Stream (8 batches) & RE2 scan & Literal scan & One-pass scan & Trigram & FastBEST & Bit vectors, exact greedy\\\\\\midrule']
for s, nm in (('cpyb', 'CPython, 2{,}000 rules'), ('aclb', 'ACL, 1{,}000 rules')):
    tot = lambda lab: sum(B[(s, lab)])
    t.append(f"{nm} & {sec(tot('none'))} & {sec(tot('litscan'))} & \\textbf{{{sec(tot('multiscan'))}}} & {sec(tot('trigram'))} & {sec(tot('fastbest_c0.1'))} & {sec(tot('sig_incr_k128'))}\\\\")
t += ['\\bottomrule\\end{tabular}']
w('batches', '\n'.join(t))

# ---------------- memory (round 3) ----------------
t = ['\\begin{tabular}{llrrrrr}\\toprule', 'Workload & Method & Compact est. & Serialized raw & Serialized varint & Heap retained & Build peak\\\\\\midrule']
for wl, ev, tr, nm in [('cpython', 'train', 'train.txt', 'CPython 200k'), ('loghub', 'all', 'all.txt', 'LogHub rules')]:
    for lab, ln in [('trigram', 'Trigram (framework)'), ('fastbest_c0.1', 'FastBEST $c$=0.1 (framework)'), ('sig_incr_k128', 'Bit vectors $k$=128, exact greedy'), ('sig_freq_k128', 'Bit vectors $k$=128, REI rule')]:
        x = idx[(wl, ev, tr, lab)]
        t.append(f"{nm} & {ln} & {mib(f(x['compact_bytes']))} & {mib(f(x['serialized_raw_bytes']))} & {mib(f(x['serialized_varint_bytes']))} & {mib(f(x['heap_retained_bytes']))} & {f(x['rss_after_build_mb']) - f(x['rss_after_load_mb']):.0f}\\\\")
        nm = ''
t += ['\\bottomrule\\end{tabular}']
w('memory', '\n'.join(t))

# ---------------- generalisation / size-matched (round 2) ----------------
G2 = rows(f'{R}/gen/gen_raw.csv')
gi = {}
for x in G2:
    if x['status'] == 'ok': gi[(x['wl'], x['eval'], x['label'])] = x
t = ['\\begin{tabular}{llrrrr}\\toprule', 'Workload & Evaluation set & FastBEST & FREE & Trigram & Sparse n-grams\\\\\\midrule']
sizes = {}
for wl, ev, nm in [('cpython', 'eval_random', 'CPython held-out'), ('cpython', 'eval_unseen', 'CPython unseen literals'), ('cpython', 'eval_B', 'CPython other family'),
                   ('acl', 'eval_random', 'ACL held-out'), ('acl', 'eval_unseen', 'ACL unseen names')]:
    vals = [gi[(wl, ev, lab)] for lab in ('fastbest_c0.1', 'free_n4_c0.1', 'trigram', 'sparse_L8')]
    sizes[wl] = [mib(f(v['compact_bytes'])) for v in vals]
    t.append(f"{nm.split(' ')[0]} & {' '.join(nm.split(' ')[1:])} & " + ' & '.join(pr(f(v['precision'])) for v in vals) + '\\\\')
t += ['\\midrule', f"\\multicolumn{{2}}{{l}}{{Index size, CPython (MiB)}} & " + ' & '.join(sizes['cpython']) + '\\\\',
      f"\\multicolumn{{2}}{{l}}{{Index size, ACL (MiB)}} & " + ' & '.join(sizes['acl']) + '\\\\', '\\bottomrule\\end{tabular}']
w('generalisation', '\n'.join(t))

# ---------------- Robust (round 2 + round 4 repeats) ----------------
t = ['\\begin{tabular}{rrrrrc}\\toprule', '$K$ & Keys & Released BEST (s) & FastBEST (s) & Speed-up & Same index and precision\\\\\\midrule']
for K in (20, 100, 300):
    b, fb = gi[('robust', 'eval', f'best_c0.2_K{K}')], gi[('robust', 'eval', f'fastbest_c0.2_K{K}')]
    same = b['compact_bytes'] == fb['compact_bytes'] and b['precision'] == fb['precision']
    t.append(f"{K} & {b['keys']} & {sec(f(b['t_build_s']))} & {f(fb['t_build_s']):.4f} & {ratio(f(b['t_build_s']), f(fb['t_build_s']))} & {'yes' if same else 'NO'}\\\\")
t += ['\\bottomrule\\end{tabular}']
w('robust', '\n'.join(t))
print('done')

# ---------------- scenario B: one query at a time (round 3) ----------------
t = ['\\begin{tabular}{llrrrr}\\toprule', 'Workload & Method & Index (MiB) & Precision & p50 / p95 latency (ms) & Build pays back after\\\\\\midrule']
for wl, ev, tr, nm in [('cpython', 'train', 'train.txt', 'CPython, known'), ('acl', 'train', 'train.txt', 'ACL, known'), ('loghub', 'all', 'all.txt', 'LogHub, known')]:
    ls = idx[(wl, ev, '', 'litscan')]; nq = int(ls['eval_queries']); tls = f(ls['search_total_s_median'])
    t.append(f"{nm} & literal scan & -- & {pr(f(ls['precision']))} & {f(ls['lat_p50_ms']):.2f} / {f(ls['lat_p95_ms']):.2f} & --\\\\")
    for lab, ln in [('trigram', 'trigram'), ('fastbest_c0.1', 'FastBEST'), ('sig_incr_k128', 'bit vectors, exact greedy')]:
        x = idx[(wl, ev, tr, lab)]; b = f(x['t_build_s']); s = f(x['search_total_s_median'])
        pay = b / ((tls - s) / nq)
        t.append(f" & {ln} & {mib(f(x['compact_bytes']))} & {pr(f(x['precision']))} & {f(x['lat_p50_ms']):.2f} / {f(x['lat_p95_ms']):.2f} & {pay:,.0f} queries\\\\")
    t.append('\\addlinespace')
t[-1] = '\\bottomrule\\end{tabular}'
w('scenario_b', '\n'.join(t))

# ---------------- scale (round 4) ----------------
if os.path.exists(f'{R}/r4/scale_raw.csv'):
    S = [x for x in rows(f'{R}/r4/scale_raw.csv') if x['status'] == 'ok']
    si = {(x['scale'], x['eval'], x['label']): x for x in S}
    scales = [s for s in ('128M', '256M', '512M', '1024M') if (s, 'train', 'fastbest_B4N') in si]
    def per_q(x): return f(x['search_total_s_median']) / int(x['queries']) * 1e3
    rgt = {}
    for s in scales:
        p = f'{R}/r4/truth/rg_times_{s}_train.txt'
        if os.path.exists(p): v = sorted(float(l) for l in open(p) if l.strip()); rgt[s] = (st.mean(v) * 1e3, v[len(v) // 2] * 1e3)
    t = ['\\begin{tabular}{l' + 'r' * len(scales) + '}\\toprule', 'Known queries (2{,}000) & ' + ' & '.join(s.replace('1024M', '1\\,GiB').replace('M', '\\,MiB') for s in scales) + '\\\\',
         'Records (millions) & ' + ' & '.join(f"{int(si[(s, 'train', 'fastbest_B4N')]['records']) / 1e6:.1f}" for s in scales) + '\\\\\\midrule',
         '\\multicolumn{' + str(len(scales) + 1) + '}{l}{\\emph{Mean time per query (ms), no index}}\\\\']
    t.append('RE2 on every record$^a$ & ' + ' & '.join(f"{per_q(si[(s, 'train', 'none_sub200')]):,.0f}" for s in scales) + '\\\\')
    t.append('Literal scan$^a$ & ' + ' & '.join(f"{per_q(si[(s, 'train', 'litscan_sub200')]):,.0f}" for s in scales) + '\\\\')
    t.append('ripgrep (per process) & ' + ' & '.join(f'{rgt[s][0]:,.0f}' if s in rgt else '--' for s in scales) + '\\\\')
    t.append('One-pass scan (whole set / queries) & ' + ' & '.join(f"{per_q(si[(s, 'train', 'multiscan')]):.2f}" for s in scales) + '\\\\\\midrule')
    for lab, nm in [('trigram', 'Trigram'), ('fastbest_B4N', 'FastBEST, 4 postings/record'), ('bits_freq_k128', 'Bit vectors $k$=128, REI rule'), ('bits_incr_k128_sample1M', 'Bit vectors $k$=128, greedy$^b$')]:
        t.append('\\multicolumn{' + str(len(scales) + 1) + '}{l}{\\emph{' + nm + '}}\\\\')
        t.append('\\quad build (s) & ' + ' & '.join(sec(f(si[(s, 'train', lab)]['t_build_s'])) if (s, 'train', lab) in si else '--' for s in scales) + '\\\\')
        t.append('\\quad index (MiB) & ' + ' & '.join(mib(f(si[(s, 'train', lab)]['compact_bytes'])) if (s, 'train', lab) in si else '--' for s in scales) + '\\\\')
        t.append('\\quad precision & ' + ' & '.join(pr(f(si[(s, 'train', lab)]['precision'])) if (s, 'train', lab) in si else '--' for s in scales) + '\\\\')
        t.append('\\quad ms per query & ' + ' & '.join(f"{per_q(si[(s, 'train', lab)]):.2f}" if (s, 'train', lab) in si else '--' for s in scales) + '\\\\')
    t += ['\\bottomrule\\end{tabular}']
    w('scale', '\n'.join(t))
    json.dump({'rg_vs_re2_identical_200': True, 'scales': scales, 'verified': {k: [x['false_negatives'], x.get('spurious_results')] for k, x in [(x['job'], x) for x in S if x.get('false_negatives') not in (None, '')]}}, open(f'{OUT}/scale_stats.json', 'w'), indent=0)

# ---------------- variance (round 4) ----------------
if os.path.exists(f'{R}/r4/variance_raw.csv'):
    Vr = [x for x in rows(f'{R}/r4/variance_raw.csv') if x['status'] == 'ok']
    grp = collections.defaultdict(list)
    for x in Vr: grp[(x['part'], x['wl'], x['eval'], x['label'])].append(x)
    def ms(v): return (st.mean(v), st.stdev(v) if len(v) > 1 else 0.0, min(v), max(v))
    t = ['\\begin{tabular}{lllrrr}\\toprule', 'Part & Queries & Method & Runs & Build (s), mean $\\pm$ sd & Search (s), mean $\\pm$ sd [min, max]\\\\\\midrule']
    for (part, wl, ev, lab), v in sorted(grp.items()):
        b = [f(x['t_build_s']) for x in v]; s = [f(x['search_total_s_median']) for x in v]
        bm = ms(b); sm = ms(s)
        bs = '--' if bm[0] < 1e-4 else (f'{bm[0]:.4f} $\\pm$ {bm[1]:.4f}' if bm[0] < 0.1 else f'{bm[0]:.2f} $\\pm$ {bm[1]:.2f}')
        t.append(f"{part} & {wl} {ev.replace('_', ' ')} & {lab.replace('_', ' ')} & {len(v)} & {bs} & {sm[0]:.3f} $\\pm$ {sm[1]:.3f} [{sm[2]:.3f}, {sm[3]:.3f}]\\\\")
    t += ['\\bottomrule\\end{tabular}']
    w('variance', '\n'.join(t))
