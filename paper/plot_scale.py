# Figure: Linux-kernel scale experiment (known queries): build time, index size and time per query against data size.
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_PKG = _os.path.join(_HERE, '..', 'research', 'results')
RESULTS = _os.environ.get('FASTBEST_RESULTS') or _PKG
GEN = _os.environ.get('FASTBEST_GEN') or _os.path.join(RESULTS, '..', 'gen')

import csv, os, pathlib, statistics as st, glob as _glob
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
# Local plotting defaults; no external style plugin required.
def apply_figure_style(sizes=(9, 8, 7)):
    plt.rcParams.update({"font.size": sizes[0], "axes.labelsize": sizes[1],
                         "xtick.labelsize": sizes[2], "ytick.labelsize": sizes[2],
                         "legend.fontsize": sizes[2], "savefig.dpi": 200})

def panel_letter(ax, letter, dx=-0.2, dy=1.08):
    ax.text(dx, dy, f"({letter})", transform=ax.transAxes, fontweight="bold", va="top")

def render_check(*args, **kwargs):
    # The original optional visual audit is not bundled. Inspect regenerated figures manually.
    return {}


R = _os.path.join(RESULTS, 'r4')
S = {(x['scale'], x['eval'], x['label']): x for x in csv.DictReader(open(f'{R}/scale_raw.csv')) if x['status'] == 'ok'}
scales = [s for s in ('128M', '256M', '512M', '1024M') if (s, 'train', 'fastbest_B4N') in S]
gib = {s: int(S[(s, 'train', 'fastbest_B4N')]['data_bytes']) / 2**30 for s in scales}
X = [gib[s] for s in scales]
def series(lab, key):
    return [(gib[s], float(S[(s, 'train', lab)][key])) for s in scales if (s, 'train', lab) in S]
def perq(lab):
    return [(gib[s], float(S[(s, 'train', lab)]['search_total_s_median']) / int(S[(s, 'train', lab)]['queries']) * 1e3) for s in scales if (s, 'train', lab) in S]
rg = []
for s in scales:
    p = f'{R}/truth/rg_times_{s}_train.txt'
    if os.path.exists(p): rg.append((gib[s], st.mean(float(l) for l in open(p) if l.strip()) * 1e3))
FOC = '#C8102E'
IDX = [('fastbest_B4N', 'FastBEST (4 postings/record)', FOC, 'o', '-'), ('trigram', 'Trigram (all trigrams)', '#222222', 'D', '-'),
       ('bits_freq_k128', 'Bit vectors, REI rule', '#4C72B0', 's', '-'), ('bits_incr_k128_sample1M', 'Bit vectors, greedy (sampled)', '#8DA0CB', 'v', '--')]
apply_figure_style(sizes=(9, 8, 7))
fig, ax = plt.subplots(1, 3, figsize=(7.2, 2.7))
for lab, nm, col, mk, ls in IDX:
    p = series(lab, 't_build_s'); ax[0].plot([a for a, b in p], [b for a, b in p], color=col, marker=mk, ls=ls, ms=3.5, lw=1.4 if col == FOC else 1.0, label=nm)
    p = series(lab, 'compact_bytes'); ax[1].plot([a for a, b in p], [b / 2**20 for a, b in p], color=col, marker=mk, ls=ls, ms=3.5, lw=1.4 if col == FOC else 1.0)
    p = perq(lab); ax[2].plot([a for a, b in p], [b for a, b in p], color=col, marker=mk, ls=ls, ms=3.5, lw=1.4 if col == FOC else 1.0)
ax[1].plot(X, [x * 1024 for x in X], color='0.6', ls=':', lw=1.0, label='Data size')
for lab, nm, col, mk in [('none_sub200', 'RE2 on every record', '#999999', 'x'), ('litscan_sub200', 'Literal scan', '#BBBBBB', '+'), ('multiscan', 'One-pass scan (per query)', '#6A9F58', '^')]:
    p = perq(lab); ax[2].plot([a for a, b in p], [b for a, b in p], color=col, marker=mk, ls='-', ms=4, lw=0.9, label=nm)
if rg: ax[2].plot([a for a, b in rg], [b for a, b in rg], color='#E39C39', marker='*', ls='-', ms=5, lw=0.9, label='ripgrep (per process)')
for a, t, yl in zip(ax, ['Build time', 'Index size', 'Time per query'], ['Seconds', 'MiB', 'Milliseconds']):
    a.set_xscale('log', base=2); a.set_yscale('log'); a.set_xlabel('Data (GiB)'); a.set_ylabel(yl); a.set_title(t, fontsize=8)
    a.set_xticks(X); a.set_xticklabels([f'{x:.3g}' for x in X]); a.minorticks_off()
    from matplotlib.ticker import FuncFormatter
    a.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f'{v:g}'))
for a, l in zip(ax, 'abc'): panel_letter(a, l, dx=-0.32, dy=1.06)
h1, l1 = ax[0].get_legend_handles_labels(); h2, l2 = ax[1].get_legend_handles_labels(); h3, l3 = ax[2].get_legend_handles_labels()
fig.tight_layout(rect=(0, 0.2, 1, 1))
fig.legend(h1 + h2 + h3, l1 + l2 + l3, loc='lower center', ncol=3, frameon=False, bbox_to_anchor=(0.5, 0.0))
out = _os.path.join(_HERE, 'figures', 'scale.png')
fig.savefig(out)
print(out, {k: v for k, v in render_check(fig, final_width_in=7.2, min_pt=7).items() if v})
plt.close(fig)
