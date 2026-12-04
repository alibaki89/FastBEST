# FastBEST — final assessment

## Bottom line
FastBEST is a sound, verified piece of algorithm engineering:
* It computes BEST's greedy n-gram selection exactly, with the same keys, order and ties.
* It is 1,400–51,000 times faster than the released implementation where that finishes.

Its scientific originality is **modest**: a careful combination of established techniques, proved exact. Its
practical value is **real but narrow**: recurring queries, answered one at a time, under a space budget. The work
supports a credible **experimental / algorithm-engineering paper**. It does not support a claim of a new or
generally superior regex index.

## Scientific originality
| Category | Items | Confidence |
|---|---|---|
| Established prior art (cite) | BEST objective, candidate rule, greedy, guarantees (Hore et al. 2004; IBM patent); lazy greedy (Minoux 1978; CELF 2007); Aho–Corasick and failure-tree counting; prefix-free postings bound (FREE); bit-vector gram indexes (REI; BEST patent); budgeted coverage (Khuller et al.) | certain |
| Potentially original | factored coverage state for BEST; single-automaton exact computation of BEST's candidates over a suffix-closed trie; an accelerated selector proved identical to the reference including ties and floating point; the evaluation this enables (exact greedy vs. REI's rule at equal storage; scale and scan baselines) | "to our knowledge" — searched the BEST paper/patent, 2025 evaluation and REI papers and code, LPMS, lazy-greedy and index-selection literature, web/arXiv; not ACM DL full text, theses or industrial code |
| Engineering | lazy heap, bit kernels, galloping intersection, CSR trie, index format, sound RE2-tree literal extractor, harness, tests | n/a |
| New empirical findings | benchmark implements a cardinality BEST variant; duplicate postings in the benchmark's trigram index; unsound literal extractor in the framework (171/1,500 random regexes); the released parallel BEST disagrees with the greedy in 143/1,000 instances; REI's splitter aborts on regexes without an unescaped group | verified against code and data |

**Main novelty risk.** A reviewer may call lazy greedy on a coverage function obvious. The defence is the
exactness argument, the factored state that makes each evaluation cheap, and the evaluation the speed-up enables.

## Practical value (measured)
**Where it helps:**
* **Saved searches over retained logs (LogHub rules).** Trigram's precision and latency with an index of 30% of
  the data instead of 350%. Exact-greedy bit vectors do the same at 12%.
* **REI-style indexes.** Exact selection instead of frequency ranking at equal storage:
  * known queries: 0.070 → 0.465 (CPython) and 0.349 → 0.506 (ACL) at 128 bits per record;
  * at 1 GiB on Linux source: 0.352 for FastBEST against 0.058 and 0.008 for the bit-vector variants at equal
    storage.
* **Against scanning, for one-at-a-time queries.** About 49 times faster than ripgrep per query at 1 GiB; the build
  pays back after about 450 queries.

**Where it does not help:**
* **New literals.** Trigram or sparse n-grams are 2.6–15 times more precise; pseudo-query augmentation made this
  worse, not better.
* **Bulk rule evaluation.** One automaton pass beats building any index on the CPython and ACL batch streams; at
  1 GiB trigram build plus search is even cheaper than the pass.
* **Scale.** At 1 GiB a compact trigram index builds 8.5 times faster, is more precise (0.555 against 0.352) and
  about twice as fast per query, at 8.9 times the space.
* **Build memory.** Peak memory is 5–55 times the final index.

## Publication readiness
**Ready now:**
* manuscript with proofs, generated tables and a reproducibility statement;
* 97 prose claims checked against raw data;
* standalone code with automated tests;
* raw data and scripts.

**Gaps a programme committee will raise:**
1. Scale: 1 GiB on one 8 GB VM.
2. Datasets: originals unavailable; LogHub samples only.
3. Missing baselines at scale: Hyperscan, a production trigram engine, sparse n-grams.
4. Variance: from one shared VM.

**Recommended venues, in order of fit:**
1. **ACM Journal of Experimental Algorithmics (JEA)**: exact algorithm engineering with reproducible experiments
   is its core scope. No deadline pressure, and it allows the full proofs and negative results. *Best fit now.*
2. **SEA (Symposium on Experimental Algorithms)** or **ALENEX**: same profile, conference format. A
   page-limited version must keep the exactness proofs and the REI result.
3. **SPIRE (String Processing and Information Retrieval)**: a natural audience for gram indexes and literal
   extraction. A shorter paper centred on FastBEST plus the REI comparison.
4. **PVLDB Experiments, Analysis & Benchmark track**: plausible *only after* the scale and dataset gaps are
   closed. Needs runs on ≥ 10 GB, the original DBLP/PROSITE/Enron data, Hyperscan and a production trigram engine.
   Not recommended in the current state.

Not recommended: venues expecting a new index structure or a general speed-up claim (SIGMOD/VLDB research tracks,
ICDE research track), because the evidence does not support such a claim.

**Before any submission:**
* complete the author list and the licence copyright line;
* run the headline experiments on a dedicated machine;
* if possible, add Hyperscan and one ≥ 10 GB corpus.
