> Historical documentation for the complete research archive. Some paths and reproduction steps refer to files retained privately, not to this release preview. See [release scope](../../RELEASE_SCOPE.md).

# Reproducing the paper's results

Hardware used: one cloud VM configuration, Intel Xeon (reported 2.30 GHz, later 2.10 GHz: the host may change between sessions), 2 vCPUs, 8 GB RAM, Linux 6.18, g++ 13.3.0, RE2 2023-03-01,
ripgrep 14.1.0, Python 3.13. Run one benchmark process at a time.

Paths below are relative to the root of the final research package (`fastbest/` = this repository,
`research/` = experiment drivers, harness and raw results, `paper/` = manuscript). Most Python drivers now resolve paths relative to `research/`. External inputs can be configured through `FASTBEST_FRAMEWORK`, `FASTBEST_DATASETS`, `FASTBEST_LINUX` and `FASTBEST_LOGHUB`. Historical shell drivers and the framework patch still require local setup; they are retained for transparency. Earlier runs are archived; use a separate output directory for fresh measurements. Full reproduction has not been validated on a new machine.

## Standalone (this repository)
    cd fastbest && ./scripts/get_re2.sh && make && make test && cd ..
    # scale experiment (Linux kernel source lines; needs ~30 GB disk, 8 GB RAM, ripgrep on PATH)
    git clone --filter=blob:none --no-checkout https://github.com/torvalds/linux.git corpora/linux
    git -C corpora/linux checkout d06ce6f1eb5eeffd4ebcfde345dc34a98131d106
    python3 research/make_linux_workload.py
    python3 research/exp_scale.py scale_rerun.csv
    python3 research/exp_variance.py variance_rerun.csv     # part C uses bin/fbbench

## Research harness (rounds 1-3 and variance parts A-B)
These experiments link the benchmark framework of Zhang et al. (github.com/mush-zhang/RegexIndexComparison, commit
074be4b), which has no license file and is therefore not redistributed. To rebuild:
1. clone the framework at that commit and apply `research/harness/benchmark_patch.diff` (build fixes, a Gurobi stub, timing output);
2. copy `research/harness/fastbest.hpp`, `gramsel.hpp`, `fast_best_index.hpp` into `src/FASTBEST/Index/`;
3. build `research/harness/qeval.cpp` with `research/harness/build_qeval.sh`;
4. regenerate workloads with `research/make_gen_workloads.py`, `make_round3_workloads.py`, `make_pseudo.py`;
5. run `research/exp_gen.py`, `exp_r3.py`, `exp_variance.py` (each resumable; one CSV row per run).

The data sources are CPython source lines, ACL Anthology author lists (github.com/acl-org/acl-anthology), Enron-Spam
(github.com/MWiechmann/enron_spam_data), LogHub-2.0 2k samples (github.com/logpai/loghub-2.0) and the Linux kernel.

## Tables and figures
    python3 paper/gen_tables.py     # every results table, from the raw CSVs
    python3 paper/plot_scale.py; python3 research/plot_r3.py
    cp research/results/r3/rei_precision.png paper/figures/rei_precision.png
    python3 paper/claims_check.py   # recomputes every number quoted in the prose
    cd paper && latexmk -pdf fastbest.tex

## Cross-check of the two codebases
    bash research/crosscheck_codebases.sh   # harness and standalone select identical keys in identical order
