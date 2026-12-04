# Dependencies and licensing

| Component | Use | License | Distributed here? |
|---|---|---|---|
| RE2 2023-03-01 (github.com/google/re2) | regex matching and parse tree for literal extraction | BSD 3-Clause | No; fetched by `scripts/get_re2.sh` |
| C++17 standard library, POSIX `mallinfo2` (glibc >= 2.33, benchmark only) | | | No |
| ripgrep 14.1.0 (benchmark baseline only) | brute-force truth and per-query baseline | MIT / Unlicense | No; must be on `PATH` |

FastBEST itself is released under the MIT License (`LICENSE`); the copyright line is a placeholder for the authors to
complete before publication.

Code from other projects is **not** included:

* The research harness used for the paper's rounds 1-3 linked the benchmark framework of Zhang et al.
  (github.com/mush-zhang/RegexIndexComparison). That repository has no license file, so the upstream framework and reference BEST it calls are not bundled; integration scripts and the patch are retained in the private research archive; `tests/` uses an independent
  naive reference (`include/fastbest/reference.hpp`) instead.
* REI (github.com/mush-zhang/REI-Regular-Expression-Indexing) also has no license file. It was compiled locally,
  unmodified, only to validate the reimplementation; none of its code is included. `bench/fbbench.cpp`'s
  `bits_freq` method is an independent implementation of the selection rule described in the REI paper.

The release preview excludes the historical comparison harness, patches, external/derived query workloads and detailed logs. This is a conservative redistribution decision, not a determination that every retained file is legally cleared.
