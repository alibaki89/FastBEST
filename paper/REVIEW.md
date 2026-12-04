# Critical review of the manuscript

*FastBEST: Making Exact Benefit-Based N-Gram Selection Practical for Regular Expression Indexing*

The reviewer was the same agent that wrote the paper, working adversarially against it. Automated checks are
listed with their output files. The manuscript was revised after this review; "Status" says what changed.

## 1. Summary of the submission
The paper accelerates BEST's greedy n-gram selection without changing its output:
* one Aho–Corasick pass over a suffix trie of the workload's literals;
* a factored coverage state;
* lazy evaluation.

It proves the output identical to the reference greedy, including ties. It then uses the speed-up to evaluate:
* when benefit-based selection pays off against REI's frequency rule at REI's granularity;
* against full trigram and sparse n-gram indexes;
* against optimised scans, up to 1 GiB.

## 2. Verification performed

| Check | How | Result |
|---|---|---|
| Every number in the prose | `claims_check.py` recomputes each from the raw CSV/text files | 76/76 match after the fixes in §4; extended checks in `claims_check_output.txt` |
| Every table | `gen_tables.py` builds each table from raw files; no number typed by hand | n/a (generated) |
| Exactness theorem vs. code | 4,400 selection orders against an independent naive reference (`tests/`); 1,000 random instances and 4 real configurations against the released BEST | all identical |
| Same algorithm in both codebases | standalone implementation vs. research harness, CPython and ACL, K=1000 and B=2N | identical keys in identical order in all 4 runs (`results/r4/codebase_crosscheck.txt`) |
| Literal soundness theorem | 1,500 random regexes × all texts ≤ 6 over a 6-letter alphabet | 0 violations (framework extractor: 171) |
| Result sets | every indexed run compared with brute force (RE2; ripgrep at scale, cross-checked with RE2) | 0 false negatives, 0 spurious results |
| References | every DOI resolved on Crossref; titles, first authors and years compared | 2 wrong DOIs found and corrected (FREE, Choenni et al.); 1 author misspelt and corrected |

## 3. Theorems against their assumptions
* **Theorem 1 (preparation)** needs the trie to be suffix-closed. It is, because all suffixes of every literal are
  inserted. Candidates are defined by *occurrence* counts with `T = floor(c·N)`, matching the released code; the
  paper states this. No gap.
* **Theorem 2 (lazy = eager)** needs diminishing benefits (proved, Lemma 2) and a per-candidate fixed cost (true:
  `|P_g|`). It needs utilities to be monotone in benefit *as computed in floating point*. The paper argues this
  for 80-bit `long double` with exact integer benefits. That holds on x86-64 g++. On a platform where
  `long double` is 64-bit, benefits above 2^53 would round, so monotonicity still holds but ties could differ from
  a reference using another precision. **Status:** the paper now restricts the claim to implementations that compare
  utilities identically. Adequate.
* **Exactness is relative to the literal sets.** This is stated explicitly (§5, "What exactness does and does not
  cover"). Different extractors give different, still sound, selections.
* **Theorem 4 (soundness)** is proved by induction over RE2's operators. Case-folded letters, alternation and
  optional parts contribute nothing, which is sound but weak. The extractor drops literals that are substrings of
  others, which does not change filtering. No gap found; fuzzing agrees.
* **Complexity.** The bound `E ≤ G + K·G` is correct but loose. The "attained by adversarial instances" remark is
  not demonstrated with a construction. **Status:** acceptable as a remark; a construction would strengthen it.
  The measured `E/G` range of 1.0–7.7 matches the raw data.

## 4. Errors found and fixed during review

| Location | Original | Corrected | Source |
|---|---|---|---|
| Intro | trigram "3–15×" more precise on unseen literals | 2.6–15× | gen_raw.csv |
| REI validation | "95–100% of keys", "equal or slightly higher precision" | 94–100%, −0.002 to +0.025 | rei_validation.txt |
| Scenario B | "pays back within 100–900 queries, 13–57× lower latency" | about 100–860 queries; 13–60× for trigram/FastBEST, 3.6–14× for bit vectors | r3_raw.csv |
| Scale | "10–26× faster" was "15–26×"; trigram 2.9 ms | 10–26×; 2.8 ms | scale_raw.csv |
| Ablation | eval reduction "127–262×" unscoped (other runs reach 310×) | scoped to the four runs of the table | ablation_summary.csv |
| Memory | ranges unscoped (per-batch indexes reach 4.6× heap, 9% serialized overhead) | scoped to the main workloads; small-index overhead stated | r3_raw.csv |
| Abstract and intro | "trigram builds an order of magnitude faster" | 8.5× faster, 8.9× larger, more precise | scale_raw.csv |
| Conclusion | "three to four orders of magnitude" | 1,400–51,000× | identity_real.csv, gen_raw.csv |
| Bibliography | 2 wrong DOIs, 1 author misspelt | corrected | Crossref |

## 5. Measured results versus theoretical guarantees
The paper keeps these apart:
* **Theorems 1–4** are guarantees about the algorithm.
* **Speed-ups, precision and memory** are measurements on one 2-vCPU VM with the stated workloads.
* **No approximation guarantee beyond BEST's own is claimed.**

One sentence needed attention. In the original wording, "laziness never does more work than eager" mixed a
guarantee (on the number of evaluations) with a measurement (time). The text now speaks of evaluations only.

## 6. Novelty against the literature
* Searched: the BEST paper and IBM patent; the 2025 evaluation and REI papers and code; LPMS; the
  submodular/lazy-greedy and physical-design literature; and web/arXiv searches for accelerated or exact BEST.
* Not searched: ACM DL full text, theses, industrial code.
* Finding: no published accelerated exact BEST; the individual techniques are all prior art.
* The paper's claims are worded "to our knowledge" and separate established, potentially original and
  engineering contributions.
* **Risk:** a reviewer may regard lazy greedy on a coverage function as obvious. The paper's defence is
  exactness (ties, floating point, candidate rule), the factored state that makes each evaluation cheap, and the
  evaluation it enables. That defence is reasonable but modest.

## 7. Remaining weaknesses (not fixable here)
1. **Scale.** 1 GiB on an 8 GB machine; production log indexes are larger by orders of magnitude.
2. **Datasets.** Original datasets unavailable (substitutes labelled); LogHub only as 28k-line samples with
   template-derived rules; no production alerting workload.
3. **Competitors.**
   * Hyperscan not run (it could not be installed).
   * The trigram baseline at scale is the authors' own compact implementation.
   * Sparse n-grams, FREE and LPMS appear only at ≤ 200k records.
   * REI was validated by running its selection code, but its full system (storage format, BLARE matcher) was
     not run.
4. **Hardware.** One shared VM. Repeated runs (138, fresh processes) give 2–15% coefficient of variation for searches ≥ 0.2 s and up to 30% below 0.1 s; single-run speed-ups over the released BEST move by up to a factor of 1.3, so they are reliable in order of magnitude only. The processor reported 2.30 GHz in earlier sessions and 2.10 GHz during the repeated runs, so the physical host changed at least once; comparisons within a table are more reliable than across sections. Absolute times will differ elsewhere.
5. **Metric.** Precision is micro-averaged; per-query distributions are not reported except as latency
   percentiles.
6. **Two codebases.** Rounds 1–3 used a research harness inside the benchmark framework; round 4 used the
   standalone library. A cross-check on CPython and ACL, both variants, shows identical keys in identical order (§2).

## 8. Recommendation
Accept as an experimental / algorithm-engineering paper, with the claims as now worded. Not acceptable as a
"new index structure" paper.
* **Most valuable results:** the exactness proof plus verification, the REI comparison at equal storage, and the
  honest negative results (unseen queries, bulk rule evaluation, build time against a compact trigram index).
* **Most likely objection:** novelty and scale.
