> Historical documentation for the complete research archive. Some paths and reproduction steps refer to files retained privately, not to this release preview. See [release scope](../../RELEASE_SCOPE.md).

# Research and development history

This records how FastBEST came about, what was tried, and which earlier claims were later corrected. Raw results of
every round are kept in `research/results/` of the research package.

## Phase 0 — search for an algorithmic idea
* An open-ended search for an original, feasible algorithm. A first candidate (interval indexing) failed its
  feasibility study and was dropped (NO-GO), and the method of selecting candidates was tightened.
* An evidence-driven search then picked **exact acceleration of BEST** (Hore et al. 2004). The evidence was that
  recent work called BEST impractical, and the released implementation spent 90–96% of its time in candidate
  counting.

## Round 1 — the algorithm and its exactness
* **Formulations.** The 2025 benchmark implements a *cardinality* variant of BEST (at most K keys, utility =
  benefit), not the paper's *storage* variant (benefit per posting under a budget). Both were implemented.
* **Preparation.** Replaced by one Aho–Corasick pass over the suffix trie of the literals. On CPython
  200k × 2,000 it fell from 211 s to 0.43 s.
* **Selection.** Factored coverage state (dense, sparse, hybrid) plus lazy evaluation.
* **Ablation.** Eager versus lazy, with each state.
* **Identity checks.**
  * 1,000 random instances against the released single-threaded BEST: candidates, cardinality orders in all 12
    configurations, budget, and Khuller step all identical.
  * Four real configurations: identical, 1,400–19,500 times faster.
  * The released *parallel* BEST differs from the single-threaded greedy in 143 of 1,000 instances.
* **Independent review.** An outside reviewer passed 1,000 randomised candidate/posting checks and 6,000
  selection-order comparisons.

## Round 2 — generalisation, modern baselines, verification
* **Generalisation.** Held-out, unseen-literal, other-family and drifting workloads on CPython, ACL authors (DBLP
  substitute), Enron-Spam (Enron substitute) and the paper's Robust test.
* **Datasets.** The original datasets were unreachable from our environment; the substitutes are labelled
  wherever they are used.
* **Baselines.** Trigram and sparse n-gram indexes, with matched-size curves.
* **Verification.** Every run's result set is compared with brute force. This caught duplicate posting ids in the
  benchmark's trigram index: earlier trigram precision, size and build time were wrong. Those runs were replaced
  and the old ones kept.
* **Complexity.** Posting storage separated from working memory.
* **Robust test.** Released BEST took 21–586 s, FastBEST 11–14 ms, with identical indexes.

## Round 3 — REI, applications, amortised cost, memory
* **REI comparison.** REI's selection and layout reimplemented. At equal storage, exact greedy beats frequency
  ranking on known workloads; the gain shrinks on held-out queries and can reverse at large k.
* **Scan baselines.** Two stronger no-index baselines added (grep-like literal scan, one-pass multi-literal scan).
  **Negative result:** for bulk application of a known rule set, the one-pass scan beats every index.
* **Memory.** Compact estimate, serialized sizes, retained heap and build peak reported separately.
* **Unseen queries.** Pseudo-query augmentation tried and failed everywhere; kept as a negative result.

## Round 4 — validation, implementation, paper
* **Literal extraction.** A sound extractor over RE2's parse tree. The framework's extractor is unsound on 171 of
  1,500 random regexes.
* **Standalone implementation.** Built with an independent naive reference and 5.9 million automated checks.
* **REI validation.** REI's own source code, compiled unmodified, reproduces our mechanism exactly. Our round-3
  reimplementation shares 94–100% of its keys. REI's splitter aborts on regexes without an unescaped group.
* **Scale.** Linux-kernel source lines from 128 MiB to 1 GiB, with ripgrep truth cross-checked against RE2, a
  compact trigram index and ripgrep timings.
* **Variance.** Repeated runs in fresh processes.
* **Paper.** Manuscript, critical review and an automated check of every number in the prose against the raw files.

## Claims that were corrected along the way
| Claimed | Corrected to | When |
|---|---|---|
| FastBEST builds 5–10× faster than trigram | 1.7× faster than a correct framework trigram index (the earlier figure used the duplicate-posting version) | Round 2 |
| Trigram precision 0.933 on ACL | 0.921 (duplicate postings inflated it) | Round 2 |
| FastBEST builds faster than trigram (CPython, framework) | At 1 GiB a compact two-pass trigram builder is 8.5× faster than FastBEST (and 8.9× larger) | Round 4 |
| Index speed-ups measured against RE2 on every record | Overstated 2.7–3× against a grep-like scan; for bulk rule sets an automaton pass beats every index | Round 3 |
| Compact estimate = memory | It is a serialized size; framework heap is 2–3.3× larger; build peak 5–55× the index | Round 3 |
| Earlier results relied on the framework's literal extractor | Unsound in general, but identical (up to redundant literals) on the code and author workloads used; no false negative was observed in any experiment | Round 4 |
| Scenario B latency gains 13–57×; REI precision difference −0.001 to +0.025; trigram 2.9 ms at 1 GiB | 13–60×; −0.002 to +0.025; 2.8 ms (found by the automated claims check) | Round 4 |
