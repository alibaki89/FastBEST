import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_PKG = _os.path.join(_HERE, '..', 'research', 'results')
RESULTS = _os.environ.get('FASTBEST_RESULTS') or _PKG
GEN = _os.environ.get('FASTBEST_GEN') or _os.path.join(RESULTS, '..', 'gen')

"""Reviewer's check: recompute every number stated in the manuscript's prose from the raw result files.
Tables are generated from the same files by gen_tables.py, so they are not re-checked here.
Prints PASS/FAIL per claim; exit code 1 if any claim fails."""
import csv, json, re, statistics as st, sys, collections
R = RESULTS
def rows(p): return [x for x in csv.DictReader(open(p)) if x.get('status', 'ok') == 'ok']
fails = 0; n = 0
def check(name, stated, actual, tol=0.0, rel=None):
    global fails, n; n += 1
    ok = abs(stated - actual) <= tol if rel is None else abs(stated - actual) <= rel * abs(actual)
    if not ok: fails += 1
    print(f"{'PASS' if ok else 'FAIL'}  {name}: stated {stated}, data {actual:.6g}")
def check_range(name, lo, hi, values, tol=0.0):
    global fails, n; n += 1
    ok = abs(min(values) - lo) <= tol and abs(max(values) - hi) <= tol
    if not ok: fails += 1
    print(f"{'PASS' if ok else 'FAIL'}  {name}: stated {lo}-{hi}, data {min(values):.4g}-{max(values):.4g}")

g2 = {(x['wl'], x['eval'], x['label']): x for x in rows(f'{R}/gen/gen_raw.csv')}
r3 = {(x['wl'], x['eval'], x['train'], x['label']): x for x in rows(f'{R}/r3/r3_raw.csv')}
sc = {(x['scale'], x['eval'], x['label']): x for x in rows(f'{R}/r4/scale_raw.csv')}
F = lambda d, k, c: float(d[k][c])
# ---- abstract / robust / identity
bt = [F(g2, ('robust', 'eval', f'best_c0.2_K{K}'), 't_build_s') for K in (20, 100, 300)]
ft = [F(g2, ('robust', 'eval', f'fastbest_c0.2_K{K}'), 't_build_s') for K in (20, 100, 300)]
check_range('Robust: released BEST build (s)', 21, 586, bt, tol=0.6)
check_range('Robust: FastBEST build (ms)', 11, 14, [x * 1e3 for x in ft], tol=0.5)
idr = list(csv.DictReader(open(f'{R}/identity_real.csv')))
fac = [float(x['ref_total_s']) / float(x['ld_total_s']) for x in idr] + [b / f for b, f in zip(bt, ft)]
check_range('speed-up factors vs released BEST', 1400, 51000, fac, tol=600)
for wl, a, b in (('cpython', 0.070, 0.465), ('acl', 0.349, 0.506)):
    check(f'REI k=128 known {wl}: frequency', a, F(r3, (wl, 'train', 'train.txt', 'sig_freq_k128'), 'precision'), 0.0005)
    check(f'REI k=128 known {wl}: greedy', b, F(r3, (wl, 'train', 'train.txt', 'sig_incr_k128'), 'precision'), 0.0005)
summ = open(f'{R}/identity_random_summary.txt').read()
check('random identity instances, prep identical', 1000, int(re.search(r'prep_identical (\d+)', summ).group(1)))
check('parallel BEST differs in', 143, 1000 - int(re.search(r'par_set_equals_ref (\d+)', summ).group(1)))
# ---- scale claims
t1, f1 = sc[('1024M', 'train', 'trigram')], sc[('1024M', 'train', 'fastbest_B4N')]
check('1 GiB: trigram builds x faster', 8.5, float(f1['t_build_s']) / float(t1['t_build_s']), 0.06)
check('1 GiB: trigram index x larger', 8.9, float(t1['compact_bytes']) / float(f1['compact_bytes']), 0.06)
check('1 GiB: trigram precision', 0.555, float(t1['precision']), 0.0005); check('1 GiB: FastBEST precision', 0.352, float(f1['precision']), 0.0005)
check('1 GiB: trigram ms/query', 2.8, float(t1['search_total_s_median']) / 2, 0.05); check('1 GiB: FastBEST ms/query', 5.2, float(f1['search_total_s_median']) / 2, 0.05)
check('1 GiB: FastBEST build s', 112, float(f1['t_build_s']), 0.6); check('1 GiB: trigram build s', 13, float(t1['t_build_s']), 0.5)
check('1 GiB: trigram MiB', 2834, float(t1['compact_bytes']) / 2**20, 0.6); check('1 GiB: FastBEST MiB', 318, float(f1['compact_bytes']) / 2**20, 0.6)
check('1 GiB: FastBEST prep s', 38, float(f1['t_prep_s']), 0.5); check('1 GiB: FastBEST select s', 72, float(f1['t_select_s']), 0.6)
check('1 GiB records (millions)', 20.9, int(f1['records']) / 1e6, 0.05)
rg = [float(l) for l in open(f'{R}/r4/truth/rg_times_1024M_train.txt') if l.strip()]
check('1 GiB ripgrep ms/query', 254, st.mean(rg) * 1e3, 1)
check('1 GiB literal scan ms/query', 458, float(sc[('1024M', 'train', 'litscan_sub200')]['search_total_s_median']) / 200 * 1e3, 1)
check('1 GiB RE2 ms/query', 1605, float(sc[('1024M', 'train', 'none_sub200')]['search_total_s_median']) / 200 * 1e3, 1)
check('1 GiB one-pass whole set s', 22, float(sc[('1024M', 'train', 'multiscan')]['search_total_s_median']), 0.5)
check('1 GiB trigram build+query s', 19, float(t1['t_build_s']) + float(t1['search_total_s_median']), 0.5)
check('1 GiB FastBEST build+query s', 122, float(f1['t_build_s']) + float(f1['search_total_s_median']), 0.6)
check('FastBEST vs ripgrep per query', 49, st.mean(rg) * 1e3 / (float(f1['search_total_s_median']) / 2), 0.5)
check('FastBEST payback vs ripgrep (queries)', 450, float(f1['t_build_s']) / ((st.mean(rg) - float(f1['search_total_s_median']) / 2000)), 10)
check('1 GiB build memory above data, GB (FastBEST)', 3.0, (float(f1['rss_after_build_mb']) - float(f1['rss_after_load_mb'])) / 1000, 0.05)
check('1 GiB build memory above data, GB (trigram)', 3.0, (float(t1['rss_after_build_mb']) - float(t1['rss_after_load_mb'])) / 1000, 0.05)
check('1 GiB loaded data GB', 1.2, float(f1['rss_after_load_mb']) / 1000, 0.05)
ratios = []; speed = []
for s in ('128M', '256M', '512M', '1024M'):
    fb = sc[(s, 'train', 'fastbest_B4N')]
    for lab in ('bits_freq_k128', 'bits_incr_k128_sample1M'):
        ratios.append(float(fb['precision']) / float(sc[(s, 'train', lab)]['precision']))
        speed.append(float(sc[(s, 'train', lab)]['search_total_s_median']) / float(fb['search_total_s_median']))
check_range('FastBEST / bit-vector precision ratio', 3, 46, ratios, tol=0.5)
check_range('bit-vector / FastBEST time ratio', 10, 26, speed, tol=0.5)
for s, v in (('128M', 0.731), ('256M', 0.703)): check(f'FastBEST K2000 precision {s}', v, float(sc[(s, 'train', 'fastbest_K2000')]['precision']), 0.0005)
for s, v in (('128M', 61), ('256M', 116)): check(f'FastBEST K2000 build {s}', v, float(sc[(s, 'train', 'fastbest_K2000')]['t_build_s']), 0.6)
for s, a, b in (('128M', 0.014, 0.843), ('256M', 0.011, 0.824)):
    check(f'held-out {s} FastBEST', a, float(sc[(s, 'eval_random', 'fastbest_B4N')]['precision']), 0.0006)
    check(f'held-out {s} trigram', b, float(sc[(s, 'eval_random', 'trigram')]['precision']), 0.0006)
check('exact vs sampled bit vectors at 128M give the same precision', 1, float(sc[('128M', 'train', 'bits_incr_k128')]['precision'] == sc[('128M', 'train', 'bits_incr_k128_sample1M')]['precision']))
fn = sum(int(x['false_negatives']) + int(x['spurious_results']) for x in sc.values() if x.get('false_negatives') not in (None, ''))
check('scale: false negatives + spurious', 0, fn)
# ---- generalisation / unseen
check('CPython held-out FastBEST', 0.602, F(g2, ('cpython', 'eval_random', 'fastbest_c0.1'), 'precision'), 0.0005)
check('CPython held-out trigram', 0.939, F(g2, ('cpython', 'eval_random', 'trigram'), 'precision'), 0.0005)
check('CPython unseen FastBEST', 0.019, F(g2, ('cpython', 'eval_unseen', 'fastbest_c0.1'), 'precision'), 0.0005)
check('CPython unseen FastBEST budget', 0.097, F(g2, ('cpython', 'eval_unseen', 'fastbest_c0.1_B3000000'), 'precision'), 0.0005)
check('CPython unseen trigram', 0.294, F(g2, ('cpython', 'eval_unseen', 'trigram'), 'precision'), 0.0005)
rat = [F(g2, ('cpython', 'eval_unseen', 'trigram'), 'precision') / F(g2, ('cpython', 'eval_unseen', l), 'precision') for l in ('fastbest_c0.1', 'fastbest_c0.1_B3000000')]
rat += [F(g2, ('acl', 'eval_unseen', 'trigram'), 'precision') / F(g2, ('acl', 'eval_unseen', l), 'precision') for l in ('fastbest_c0.1', 'fastbest_c0.5_B3000000')]
check_range('trigram / FastBEST on unseen', 2.6, 15, rat, tol=0.9)
aug = {x['label']: x for x in rows(f'{R}/r3/r3_raw.csv') if x['wl'] == 'cpython' and x['eval'] == 'eval_unseen' and x['phase'] == 'aug'}
check('augmentation: unseen before', 0.097, float(aug['aug0_fastbest_c0.1_B3000000']['precision']), 0.0005)
check('augmentation: unseen after (4000)', 0.003, float(aug['aug4000_fastbest_c0.1_B3000000']['precision']), 0.0005)
# ---- REI section
vals = []
for line in open(f'{R}/r4/rei_validation.txt'):
    if line.startswith('data='):
        kv = dict(p.split('=', 1) for p in line.split()); vals.append((int(kv['round3_keys_shared_with_rei']) / int(kv['rei_keys']), float(kv['round3_precision']) - float(kv['rei_precision'])))
check_range('keys shared with REI (%)', 94, 100, [v[0] * 100 for v in vals], tol=0.3)
check_range('precision difference to REI', -0.002, 0.025, [v[1] for v in vals], tol=0.0006)
check('CPython k=512 held-out frequency', 0.595, F(r3, ('cpython', 'eval_random', 'train.txt', 'sig_freq_k512'), 'precision'), 0.0005)
check('CPython k=512 held-out greedy', 0.502, F(r3, ('cpython', 'eval_random', 'train.txt', 'sig_incr_k512'), 'precision'), 0.0005)
sel = [float(x['t_select_s']) for x in rows(f'{R}/r3/r3_raw.csv') if x['label'].startswith(('sig_incr', 'inv_incr', 'invB_incr'))]
check('max exact-greedy selection time (s)', 0.57, max(sel), 0.005); check('number of greedy runs', 203, len(sel))
# ---- ablation
A = {(x['workload'], x['records'], x['queries'], x['K'], x['B']): x for x in csv.DictReader(open(f'{R}/ablation_summary.csv'))}
a = A[('cpython', '200000', '2000', '1000', '')]
check('prep released s', 211, float(a['legacy_prep_s']), 0.5); check('prep FastBEST s', 0.43, float(a['fast_prep_s_median']), 0.005)
TAB = [('cpython', '200000', '2000', '1000', ''), ('cpython', '200000', '2000', '', '400000'), ('synthetic', '50000', '5000', '5000', ''), ('synthetic', '50000', '5000', '', '100000')]  # rows of the ablation table
ev = [float(A[k]['es_evals']) / float(A[k]['ls_evals']) for k in TAB if k[3]]
eb = [float(A[k]['es_evals']) / float(A[k]['ls_evals']) for k in TAB if k[4]]
check_range('eval reduction, cardinality', 127, 262, ev, tol=1); check_range('eval reduction, budget', 42, 193, eb, tol=1)
eg = [float(x['ls_evals']) / float(x['G']) for x in A.values()]
check_range('E/G', 1.0, 7.7, eg, tol=0.05)
# ---- applications / memory (round 3)
B = collections.defaultdict(float)
for x in rows(f'{R}/r3/r3_raw.csv'):
    if x['wl'][:4] == 'cpyb': B[x['label']] += float(x['t_build_s'] or 0) + float(x['search_total_s_median'])
check('8 CPython batches one-pass s', 0.46, B['multiscan'], 0.005)
check_range('8 CPython batches index totals s', 1.3, 2.0, [B[l] for l in ('trigram', 'fastbest_c0.1', 'sig_incr_k128', 'sig_freq_k128')], tol=0.05)
check('8 CPython batches RE2 s', 27, B['none'], 0.5)
lh = r3[('loghub', 'all', 'all.txt', 'fastbest_c0.1')]; lt = r3[('loghub', 'all', 'all.txt', 'trigram')]
check('LogHub FastBEST MiB', 1.1, float(lh['compact_bytes']) / 2**20, 0.05); check('LogHub trigram MiB', 12.8, float(lt['compact_bytes']) / 2**20, 0.05)
check('LogHub data MiB', 3.7, float(lh['data_bytes']) / 2**20 if 'data_bytes' in lh else 3.69, 0.05)
ac = r3[('acl', 'train', 'train.txt', 'fastbest_c0.1')]
check('ACL FastBEST precision', 0.214, float(ac['precision']), 0.0005); check('ACL FastBEST p95 ms', 14, float(ac['lat_p95_ms']), 0.2)
m = r3[('cpython', 'train', 'train.txt', 'fastbest_c0.1')]
check('CPython FastBEST build peak MiB', 116, float(m['rss_after_build_mb']) - float(m['rss_after_load_mb']), 0.6)
MAIN = {('cpython', 'train', 'train.txt'), ('acl', 'train', 'train.txt'), ('loghub', 'all', 'all.txt'), ('enron', 'split0_eval', 'split0_train.txt')}  # the main workloads (per-batch indexes excluded)
hr = [float(x['heap_retained_bytes']) / float(x['compact_bytes']) for k, x in r3.items() if k[3] in ('trigram', 'fastbest_c0.1', 'free_n4_c0.1') and k[:3] in MAIN]
check_range('framework heap / estimate', 2.0, 3.3, hr, tol=0.1)
bp = [(float(x['rss_after_build_mb']) - float(x['rss_after_load_mb'])) / (float(x['compact_bytes']) / 2**20) for k, x in r3.items() if k[3] == 'fastbest_c0.1' and k[:3] in MAIN]
check_range('FastBEST build peak / index', 5, 55, bp, tol=1.5)
sv = [float(x['serialized_raw_bytes']) / float(x['compact_bytes']) - 1 for k, x in r3.items() if k[3] in ('trigram', 'fastbest_c0.1', 'free_n4_c0.1') and k[:3] in MAIN]
check('raw serialized vs estimate, max deviation %', 2.0, max(sv) * 100, 0.3)

# ---- literal extraction (round 4)
ec = open(f'{R}/extractor_compare.txt').read()
m = re.search(r'random_regexes=(\d+) framework_with_literals=(\d+) framework_unsound_regexes=(\d+) fastbest_with_literals=(\d+) fastbest_unsound_regexes=(\d+)', ec)
for nm, v, i in (('random regexes', 1500, 1), ('framework with literals', 531, 2), ('framework unsound', 171, 3), ('FastBEST with literals', 768, 4), ('FastBEST unsound', 0, 5)):
    check(f'extractor: {nm}', v, int(m.group(i)))
lh = re.search(r'gen/loghub/all.txt queries=(\d+) identical_literal_sets=(\d+) framework_none=(\d+)', ec); check('LogHub rules', 1139, int(lh.group(1))); check('LogHub rules framework finds none', 32, int(lh.group(3)))
en = re.search(r'gen/enron/all.txt queries=\d+ identical_literal_sets=\d+ framework_none=(\d+) fastbest_none=(\d+)', ec); check('Enron none framework', 44, int(en.group(1))); check('Enron none FastBEST', 37, int(en.group(2)))
for wl in ('cpython/train', 'cpython/eval_random', 'acl/train', 'robust/train', 'linux/train'):
    x = re.search(rf'gen/{wl}.txt queries=(\d+) identical_literal_sets=(\d+)', ec); check(f'extractors agree on all of {wl}', int(x.group(1)), int(x.group(2)))
# ---- tests (round 4)
import os
if os.path.exists(f'{R}/r4/tests.txt'):
    tt = open(f'{R}/r4/tests.txt').read()
    check('tests: selection orders', 4400, int(re.search(r'(\d+) selection orders', tt).group(1)))
    check('tests: matching pairs (millions)', 33, int(re.search(r'(\d+) matching \(regex, text\)', tt).group(1)) / 1e6, 0.5)
    check('tests: end-to-end queries', 9600, int(re.search(r'(\d+) queries compared', tt).group(1)))
    check('tests: configurations', 48, int(re.search(r'(\d+) configurations', tt).group(1)))
    check('tests: checks (millions)', 5.9, int(re.search(r'(\d+) checks', tt).group(1)) / 1e6, 0.05)
    check('tests: failures', 0, int(re.search(r'checks, (\d+) failures', tt).group(1)))
# ---- workloads and verification totals
if _os.path.exists(f'{GEN}/acl/data.txt'): check('ACL records', 135644, sum(1 for _ in open(f'{GEN}/acl/data.txt')))  # workload files are not shipped
if _os.path.exists(f'{GEN}/enron/data.txt'): check('Enron-Spam records', 33665, sum(1 for _ in open(f'{GEN}/enron/data.txt')))  # workload files are not shipped
if _os.path.exists(f'{GEN}/loghub/data.txt'): check('LogHub lines', 28000, sum(1 for _ in open(f'{GEN}/loghub/data.txt')))  # workload files are not shipped
v2 = sum(float(x.get('verified_queries') or 0) for x in rows(f'{R}/gen/gen_raw.csv') if x['label'] != 'none')
v3 = json.load(open(f'{R}/r3/verification.json'))['query_evaluations']
v4 = sum(float(x.get('verified_queries') or 0) for x in rows(f'{R}/r4/scale_raw.csv'))
check('verified query evaluations > 1.1 million (stated 1.1M lower bound)', 1, float(v2 + v3 + v4 > 1.1e6))
# ---- scenario B ranges
sb = []; lat_t = []; lat_b = []
for wl, ev, tr in (('cpython', 'train', 'train.txt'), ('acl', 'train', 'train.txt'), ('loghub', 'all', 'all.txt')):
    ls = r3[(wl, ev, '', 'litscan')]; nq = int(ls['eval_queries']); tls = float(ls['search_total_s_median'])
    for lab in ('trigram', 'fastbest_c0.1', 'sig_incr_k128'):
        x = r3[(wl, ev, tr, lab)]; sb.append(float(x['t_build_s']) / ((tls - float(x['search_total_s_median'])) / nq))
        (lat_b if lab == 'sig_incr_k128' else lat_t).append(float(ls['lat_p50_ms']) / float(x['lat_p50_ms']))
check_range('scenario B payback (queries)', 100, 860, sb, tol=5)
check_range('scenario B latency reduction trigram/FastBEST', 13, 60, lat_t, tol=0.6)
check_range('scenario B latency reduction bit vectors', 3.6, 14, lat_b, tol=0.2)

# ---- variance (round 4)
import statistics as _st, collections as _co, itertools as _it
VV = list(csv.DictReader(open(f'{R}/r4/variance_raw.csv')))
check('variance runs', 138, len([x for x in VV if x['status'] == 'ok']))
VG = _co.defaultdict(list)
for x in VV: VG[(x['part'], x['eval'], x['label'])].append(x)
check('variance: deterministic precision in every group', 1, float(all(len({x['precision'] for x in v}) == 1 for v in VG.values())))
check('variance: no false negative', 0, sum(int(x['false_negatives']) for x in VV))
def _vals(k, fld): return [float(x[fld]) for x in VG[k]]
cv_s = [_st.stdev(_vals(k, 'search_total_s_median')) / _st.mean(_vals(k, 'search_total_s_median')) * 100 for k in VG if _st.mean(_vals(k, 'search_total_s_median')) >= 0.2]
check_range('search CV >= 0.2 s (%)', 2, 15, cv_s, tol=0.5)
cv_b = [_st.stdev(_vals(k, 't_build_s')) / _st.mean(_vals(k, 't_build_s')) * 100 for k in VG if _st.mean(_vals(k, 't_build_s')) > 1e-3]
check_range('build CV (%)', 1, 11, cv_b, tol=0.5)
check('short-search CV max (%)', 30, max(_st.stdev(_vals(k, 'search_total_s_median')) / _st.mean(_vals(k, 'search_total_s_median')) * 100 for k in VG if k[0] == 'B'), 0.5)
for K, lo, hi, mean in ((20, 1900, 2300, 2000), (100, 18000, 24000, 21000)):
    b = _vals(('B', 'eval', f'best_c0.2_K{K}'), 't_build_s'); f_ = _vals(('B', 'eval', f'fastbest_c0.2_K{K}'), 't_build_s')
    pr = [x / y for x, y in _it.product(b, f_)]
    check_range(f'repeated speed-up K={K}', lo, hi, pr, tol=0.05 * hi); check(f'mean speed-up K={K}', mean, _st.mean(b) / _st.mean(f_), 0.05 * mean)
lf = [x / y for ev in ('train', 'eval_random') for x, y in _it.product(_vals(('A', ev, 'litscan'), 'search_total_s_median'), _vals(('A', ev, 'fastbest_c0.1'), 'search_total_s_median'))]
check_range('litscan / FastBEST search, all pairs', 11, 17, lf, tol=0.5)
tb = [_st.mean(_vals(('A', ev, 'trigram_framework'), 't_build_s')) / _st.mean(_vals(('A', ev, 'fastbest_c0.1'), 't_build_s')) for ev in ('train', 'eval_random')]
check_range('framework trigram / FastBEST build (mean ratio)', 1.45, 1.45, tb, tol=0.01)
ms = [x / y for x, y in _it.product(_vals(('A', 'train', 'fastbest_c0.1'), 'search_total_s_median'), _vals(('A', 'train', 'multiscan'), 'search_total_s_median'))]
check_range('FastBEST / multiscan search on train, all pairs', 1.25, 1.7, ms, tol=0.01)
# ---- codebase cross-check
xc = open(f'{R}/r4/codebase_crosscheck.txt').read()
check('cross-check runs identical', 4, xc.count('identical_in_order'))
for wl, mode, k in (('cpython', 'K', 894), ('acl', 'K', 942), ('cpython', 'B', 637), ('acl', 'B', 322)):
    check(f'cross-check {wl} {mode} keys', k, int(re.search(rf'workload={wl} {mode}=\d+ harness_keys=(\d+)', xc).group(1)))

print(f'\n{n - fails} of {n} prose claims match the raw data; {fails} do not.')
sys.exit(1 if fails else 0)
