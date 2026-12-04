# FastBEST

Exact, fast BEST n-gram selection for query-aware regular-expression indexing.

BEST (Hore et al., CIKM 2004) chooses which substrings ("grams") to index by greedily maximising the number of
(query, record) pairs the index can rule out, given a training workload of regexes. The algorithm recomputes every
candidate's benefit in every round. The two most recent studies (Zhang et al., PVLDB 2025; REI, SIGMOD 2025) report
it as too slow to run at their scale.

FastBEST returns **the same keys in the same order** as that greedy, but:

* **one automaton pass** over the data prepares all candidates;
* **a factored coverage state** keeps one record set per query instead of a query × record matrix;
* **lazy evaluation** re-scores only the candidate at the top of the heap.

Proofs and complexity are in [docs/ALGORITHM.md](docs/ALGORITHM.md).

FastBEST is **not** a general replacement for trigram or sparse n-gram indexes. It pays off for **recurring
queries** (known rule sets, saved searches) under a space budget. On queries whose literals were never seen
in training, full n-gram indexes filter far better. A known rule set run in bulk is served better by one
multi-pattern scan than by any index. See the paper for the measurements.

## Build

Needs a C++17 compiler (tested with g++ 13.3) and RE2's *source tree*: the literal extractor uses RE2's parse tree,
whose headers distribution packages do not install.

    ./scripts/get_re2.sh          # clones and builds RE2 2023-03-01 into third_party/re2
    make                          # bin/fastbest, bin/test_fastbest, bin/fbbench
    make test                     # automated tests (about 10 s)

Use `make RE2_DIR=/path/to/re2` if RE2 is already built elsewhere.

## Command line

    # records: one per line; training queries: one regex per line (RE2 syntax)
    bin/fastbest build  --data logs.txt --train rules.txt -o logs.fbi --c 0.1 --budget 4000000
    bin/fastbest search --data logs.txt --index logs.fbi --regex 'error(.+)disk' --print
    bin/fastbest search --data logs.txt --index logs.fbi --queries more_rules.txt --stats
    bin/fastbest verify --data logs.txt --index logs.fbi --queries more_rules.txt   # compare with a full scan
    bin/fastbest stats  --index logs.fbi          # add --list to print the selected keys in selection order

Options of `build`:

| Option | Meaning | Default |
|---|---|---|
| `--c` | candidate threshold: a candidate occurs at most `floor(c·N)` times | 0.1 |
| `--budget B` | storage variant: at most `B` postings, utility = benefit / postings (the paper's BEST) | none |
| `--keys K` | key-count variant: at most `K` keys, utility = benefit (the 2025 benchmark's BEST) | none |
| `--family` | `best` (variable-length BEST candidates) or `ngram` (all n-grams of the literals) | best |
| `--gram n` | n for `--family ngram` | 2 |
| `--layout` | `inverted` (posting lists) or `bits` (one k-bit vector per record, REI's layout) | inverted |
| `--state` | selection state: `dense`, `sparse` or `auto` (dense if it needs at most 1 GiB) | auto |
| `--max-literal-len` | longer literals are truncated (sound, but no longer identical to BEST; reported) | 256 |

If neither `--budget` nor `--keys` is given, selection runs until no candidate has positive benefit.

## Library

    #include "fastbest/index.hpp"
    fastbest::Corpus data = fastbest::Corpus::load("logs.txt");
    fastbest::BuildOptions o; o.budget = 4'000'000;
    fastbest::BuildReport rep;
    fastbest::Index ix = fastbest::build_index(data, training_regexes, o, &rep);
    fastbest::Searcher s(data, ix);
    fastbest::SearchResult r = s.search("error(.+)disk");   // r.matches: ids of matching records

The selection engine alone is in `include/fastbest/core.hpp` (`best_prep`, `ngram_prep`, `DenseState`,
`SparseState`, `lazy`, `eager`).

## Guarantees and unsupported inputs

* **Exact results.** Search returns exactly the records a full RE2 scan returns. Mandatory literals are derived
  soundly from RE2's parse tree (docs/ALGORITHM.md, Theorem 4), and every candidate is verified with RE2.
* **Exact selection.** Given the same literals, the keys equal BEST's greedy choice, unless a literal was truncated.
  `BuildReport::exact_best` and the CLI's `exact_best=` say which.
* **Records** are lines; any byte except `\n` may occur (NUL and invalid UTF-8 included). At most 2^32−2 records.
* **Invalid regexes** in training are skipped with a warning; in search they are an error (exit code 2).
* **Regexes without a usable literal** (`.*`, case-insensitive words, alternations) are answered by a full scan.
* **An index built on other data** is refused on load (record count and a 64-bit fingerprint).
* **Corrupt or truncated index files** are refused.
* **Very long literals:** the suffix trie is quadratic in literal length. Builds needing more than
  `max_trie_nodes` (50 million) are refused with a message, rather than exhausting memory.
* The exact greedy's state needs `O(M·(G+m))` bits dense, or the queries' surviving record lists sparse. Over tens of
  millions of records with very frequent grams (bigrams) this can exceed memory. `bench/fbbench --select-sample`
  then selects on a sample, which is not exact BEST.

## Benchmarks

`bin/fbbench` runs FastBEST and baselines on one corpus and query set, verifying every result set against a truth
file:
* REI-style bit vectors with frequency selection;
* the same bit vectors with exact greedy selection;
* a compact trigram index;
* a one-pass multi-literal scan;
* a grep-like literal scan;
* RE2 brute force.

`../research/` holds the drivers used for the paper; `docs/REPRODUCE.md` lists the commands.

## License

MIT (see LICENSE and THIRD_PARTY.md).
