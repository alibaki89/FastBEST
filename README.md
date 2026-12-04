# FastBEST

[![FastBEST Tests](https://github.com/alibaki89/FastBEST/actions/workflows/tests.yml/badge.svg)](https://github.com/alibaki89/FastBEST/actions/workflows/tests.yml)

**Release preview:** standalone software, research draft and selected archived numerical results. The complete historical experiment archive remains private pending redistribution review. See [release scope](RELEASE_SCOPE.md).

Exact acceleration of BEST (Hore et al., CIKM 2004) for workload-aware regular-expression indexing.

FastBEST combines Aho–Corasick substring counting, factored coverage state and lazy greedy evaluation. Given the same mandatory literals, budget, candidate rule and comparison semantics, it selects the same keys in the same order as the reference greedy. Search verifies candidates with RE2.

**Research prototype — unpublished, not peer reviewed.** Best suited to recurring searches arriving individually under an index-storage budget; not a universal replacement for trigram indexes or scans.

## Reported experimental results

| Comparison | Result in the manuscript |
|---|---|
| Released single-threaded BEST (2025 implementation) | ~1,400–51,000× acceleration on completed benchmark configurations, identical selections |
| LogHub recurring rules | 1.1 MiB vs 12.8 MiB compact index estimate for trigrams, similar filtering and latency |
| REI-style bigram vectors, known code queries | 7.0% → 46.5% filtering precision at equal storage |
| Linux source, 1 GiB, known queries | 5.18 ms/query vs 254 ms/query for ripgrep after index construction; build ~112 s |

These are workload-specific measurements from the original study, not general speed guarantees. At 1 GiB the compact trigram baseline builds faster and has higher filtering precision, but uses substantially more storage. On unfamiliar literals, full-gram indexing usually filters better. Bulk rule evaluation can favor a one-pass scan.

## Build and test (Linux / WSL2)

Requires Git, GNU Make, a C++17 compiler and RE2 source (pinned to release 2023-03-01). The benchmark also uses Linux/glibc facilities. Native Windows compilation has not been validated.

```bash
cd fastbest
bash scripts/get_re2.sh
make -j2
make test
```

To run only preparation and selection tests without RE2, use `make test-core` from `fastbest/`.

Run a tiny example from `fastbest/`:

```bash
bin/fastbest build --data ../examples/records.txt --train ../examples/queries.txt -o ../examples/demo.fbi --c 0.5 --keys 20
bin/fastbest search --data ../examples/records.txt --index ../examples/demo.fbi --regex 'connection.*failed' --print
bin/fastbest verify --data ../examples/records.txt --index ../examples/demo.fbi --queries ../examples/queries.txt
```

## Repository layout

| Path | Contents |
|---|---|
| [fastbest/](fastbest/) | C++ library, CLI, benchmarks and tests; [implementation guide](fastbest/README.md) |
| [paper/fastbest.pdf](paper/fastbest.pdf) | 21-page research manuscript; LaTeX, bibliography, tables and figures in `paper/` |
| [research/](research/) | Selected archived measurements for the manuscript checks |
| [fastbest/docs/ALGORITHM.md](fastbest/docs/ALGORITHM.md) | Algorithm, proofs and complexity |
| [fastbest/docs/REPRODUCE.md](fastbest/docs/REPRODUCE.md) | Reproduction instructions and caveats |
| [paper/REVIEW.md](paper/REVIEW.md) | Internal critical review (not independent peer review) |
| [fastbest/docs/HISTORY.md](fastbest/docs/HISTORY.md) | Development history and corrected claims |

## Check the archived measurements

```bash
python3 paper/claims_check.py
```

The archive omits multi-gigabyte corpora and truth files. The check therefore skips claims requiring those files. This is a consistency check against archived measurements, not a fresh benchmark run. Use `paper/gen_tables.py` to reconstruct the tables. The paper includes the original figures; the full historical figure-generation workflow is retained in the private archive.

## Research status and provenance

FastBEST was developed through an AI-assisted research workflow, including algorithm exploration, implementation, experiments and manuscript preparation. The archived internal review and results are retained. The work requires independent academic assessment and verification of authorship, novelty, proofs and experiments before formal publication. The manuscript's affiliation identifies the student's institution; it does not imply university endorsement.

## Licensing and citation

See `fastbest/LICENSE`, `fastbest/THIRD_PARTY.md`, and `CITATION.cff`. The existing copyright-holder placeholder requires confirmation before public distribution. External comparison implementations are not bundled in full; their permissions and any derived workloads/patches must be reviewed before public redistribution. The historical harness, drivers, copied and derived query workloads, and detailed logs are not included in this preview. The full archive is retained privately. The included numerical results support consistency checking, not complete reproduction.
