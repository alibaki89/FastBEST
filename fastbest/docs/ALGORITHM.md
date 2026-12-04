# FastBEST: algorithm, exactness and complexity

This note states what FastBEST computes, why its output equals BEST's greedy selection, and what it costs.
Measured results are in the paper; nothing here depends on them.

## 1. Problem

* Data: records `r_1 … r_N` (byte strings). `L` = total length.
* Workload: training regexes `q_1 … q_m`. Each has a set `Lit(q)` of mandatory literals (Section 5).
* For a gram `g` (byte string): `occ(g)` = number of (record, position) occurrences; `P_g` = records containing `g`.
* **Candidates (BEST rule).** With `T = floor(c·N)`, for every literal `ℓ` and every start `i`, the shortest prefix of
  `ℓ[i..]` with `occ ≤ T` is a candidate. `Cand` is the set of these, ordered lexicographically (byte order);
  a candidate's *index* is its rank.
* `Q_g` = queries with a literal containing `g`; `R_c` = records containing at least one candidate; `M = |R_c|`.
* Universe `U = Q × R_c`. A gram covers `Cov(g) = {(q, r) : q ∈ Q_g, r ∈ R_c \ P_g}`: the index proves that `r`
  cannot match `q`. For a key set `S`, `f(S) = |⋃_{g∈S} Cov(g)|`, and `Δ(g | S) = f(S ∪ {g}) − f(S)`.
* **BEST greedy.** Start from `S = ∅`. Repeatedly choose, among unselected `g` with `Δ(g|S) > 0` and
  `cost(S) + |P_g| ≤ B`, the one with the largest utility `u`, ties to the smallest index; stop when no gram
  qualifies or `|S| = K`. Utility is `Δ` (key-count variant, used by the 2025 benchmark) or `Δ / |P_g|`
  (storage-budget variant, the original paper).

## 2. Preparation (Theorem 1)

FastBEST inserts every suffix of every literal into a trie (so the trie's nodes are exactly the distinct substrings
of the literals), adds Aho–Corasick failure links, and runs the automaton once over the data.

**Theorem 1.** `best_prep` returns exactly `Cand` (in index order), `Q_g`, `P_g` and `R_c`.

*Proof.*
1. After reading position `p` of a record, the automaton is in the node for the longest suffix of the text read so
   far that is a substring of some literal. The trie is suffix-closed, so the substrings of literals that end at `p`
   are exactly the nodes on the failure chain from that node to the root. Adding 1 at that node for every position,
   then summing counts up the failure tree, therefore gives `occ(v)` for every node `v`.
2. `occ` never increases along a root path: every occurrence of `v·a` contains an occurrence of `v`. So on the
   root path of `ℓ[i..]` the nodes with `occ ≤ T` form a suffix of the path, and its first node is the shortest
   qualifying prefix. The depth-first pass marks exactly the first node with `occ ≤ T` on each root path and does
   not descend below it. Every root path is a prefix of some literal suffix, so the marked set is `Cand`. Children
   are visited in byte order, so candidates are emitted in lexicographic order.
3. Every candidate occurring in a string ends at some position `p`. It is a suffix of the text up to `p`, so it lies
   on the failure chain of the state at `p`. The candidate links (nearest candidate on the failure chain) enumerate
   exactly the candidate nodes on that chain. Scanning a literal therefore yields every candidate it contains
   (`Q_g`), and scanning a record yields every candidate it contains (`P_g`, `R_c`). ∎

**Corollary (postings bound).** No candidate is a proper prefix of another (the pass stops at the first
qualifying node). So at most one candidate starts at each text position, and `Σ_g |P_g| ≤ Σ_g occ(g) ≤ L`.

The suffix-closed trie also makes failure links cheap. For a node `u·a`, the string `suffix(u)·a` is again a
substring of a literal, hence a node. So `fail(u·a) = child(fail(u), a)` is found with one child lookup.

## 3. Factored state and laziness

**Lemma 1 (factorisation).** Let `U_q(S) = R_c ∩ ⋂ {P_h : h ∈ S, q ∈ Q_h}` (records not yet ruled out for
`q`). Then `Δ(g | S) = Σ_{q ∈ Q_g} |U_q(S) \ P_g|`.

*Proof.* A pair `(q, r)` is uncovered by `S` iff no `h ∈ S` with `q ∈ Q_h` misses `r`, i.e. iff `r ∈ U_q(S)`.
`g` covers `(q, r)` iff `q ∈ Q_g` and `r ∉ P_g`. Count the pairs that are both. ∎

So the state is one record set per query (`U_q`) plus one per candidate (`P_g`): `M·(m + |Cand|)` bits, instead
of a `m × M` bit matrix for every candidate. Selecting `g` updates `U_q ← U_q ∩ P_g` for `q ∈ Q_g`.
* Dense state: bitsets over `R_c`; `Δ` is a popcount of `U_q & ~P_g` summed over `Q_g`.
* Sparse state: sorted lists. `U_q` is materialised at `q`'s first cover; before that it is `R_c`, and the
  contribution is `M − |P_g|`.

**Lemma 2 (diminishing benefits).** If `S ⊆ S'` then `U_q(S') ⊆ U_q(S)` for every `q`, hence
`Δ(g|S') ≤ Δ(g|S)`. For a fixed `g`, `|P_g|` is fixed, so both utilities are also non-increasing.
(This is the submodularity of the coverage function `f`.)

**Theorem 2 (exactness).** For every `K`, `B` and either utility, lazy greedy returns the same key sequence as the
greedy of Section 1. This includes tie-breaking.

*Proof.* The heap holds at most one live entry per candidate, keyed `(−ū_g, g)`. Invariant at round `t`
(after `t` selections, key set `S_t`):
- (a) every unselected candidate with `Δ(g|S_t) > 0` that still fits the budget has a live entry;
- (b) every entry's `ū_g` is at least `u(Δ(g|S_t))`, with equality for entries scored in round `t`.

(b) holds because entries are scored at some earlier `S_{t'} ⊆ S_t` (Lemma 2). An entry is dropped only if
`Δ = 0` or the candidate does not fit. Both persist: benefits only fall, and used space only grows. So (a) holds.

Lazy accepts the first popped entry that is fresh and fits, say `(−u, g)`. Every other live entry `h` precedes it in
neither key nor index. So for every eligible `h`: `u(Δ(h|S_t)) ≤ ū_h ≤ u`, and if `u(Δ(h|S_t)) = u` then
`ū_h = u` and `h > g`. Entries popped earlier in the round were re-scored exactly, so they obey the same bound.
Hence `g` has maximum utility and the smallest index among maximisers: it is the greedy choice. If the greedy has
no eligible candidate, every remaining entry is eventually dropped and both stop. ∎

*Floating point.* The ratio utility is computed as `(long double) b / (long double) c`. Benefits are below 2^64,
so they are exact in the 64-bit significand. Correctly rounded division is monotone in `b` for fixed `c`, so
Lemma 2 also holds for the computed values. The reference uses the same expression, so equal computed utilities
are broken by index in both.

**Theorem 3 (state equivalence).** Both states return `Δ(g|S)` as in Lemma 1 and apply the same update, so
lazy greedy over either state returns the same sequence.

## 4. Complexity

Notation: `Λ` = total literal length, `ℓ` = longest literal, `T_n ≤ Σ ℓ_i(ℓ_i+1)/2` trie nodes, `σ` = alphabet
size, `G = |Cand|`, `S_qg = Σ_q |Q_g|` (query–candidate incidences), `E` = benefit evaluations, `K` = keys chosen.

| Step | Time | Working memory |
|---|---|---|
| Trie of all literal suffixes | `O(Σ ℓ_i²)` insertions, `O(T_n log σ)` to sort children | about 70 B per node during build, 38 B after |
| Failure links | `O(T_n log σ)` (one child lookup per node) | 4 B per node |
| Counting pass | `O(L log σ)` amortised | 8 B per node |
| Failure-tree sums, candidate pass | `O(T_n)` | key bytes `≤ G·ℓ` |
| `Q_g` | `O(Λ log σ + S_qg)` | 4·`S_qg` bytes (twice, both directions) |
| `P_g`, `R_c` | `O(L log σ + occ_c)`, `occ_c ≤ L` | 4·`occ_c` ≤ 4`L` bytes |
| Benefit evaluation | dense `O(|Q_g|·⌈M/64⌉)`; sparse `O(Σ_{q∈Q_g} |U_q| + |P_g|)` | dense `M(G+m)/8` bytes; sparse `4·Σ_q |U_q|` |
| Lazy greedy | `E` evaluations + `O(E log G)` heap | `O(G)` |

* **Laziness never costs more than eager evaluation**: `E ≤ G + K·G`. The bound is attained by adversarial
  instances in which every remaining benefit falls in every round. In all workloads measured, `E/G` was between
  1 and about 6.
* **The reference.** The released implementation recomputes every benefit from adjacency lists in every round. The
  2025 evaluation states this as `O(|I|·|G'|·|Q'|·|D|)` per run. FastBEST changes neither the objective nor the
  candidate set, only how they are computed.
* **The one super-linear term** is the trie, quadratic in literal length. FastBEST inherits it from BEST's candidate
  definition. `BuildOptions::max_trie_nodes` refuses inputs above a limit. `max_literal_len` truncates literals:
  this is still sound, but no longer identical to BEST, and is reported as such.
* **Index size versus working memory.** The stored index is `Σ_{g∈S} |P_g|` postings plus key bytes. Building it
  also holds the data, the trie, all candidates' postings and the selection state. These are reported
  separately in every benchmark.

## 5. Sound literal extraction (Theorem 4)

`required_literals` walks RE2's parse tree. For each node `n` it computes `exact(n)` (whether `n` matches exactly
one string `s(n)`) and `req(n)` (strings contained in every match of `n`). The rules are in
`include/fastbest/literals.hpp`.

**Theorem 4.** For every node `n` and every string `w` matched by `n`: if `exact(n)` then `w = s(n)`; and every
`x ∈ req(n)` is a substring of `w`.

*Proof by structural induction.*
- Literals and single-rune classes match exactly one string. Zero-width assertions match only the empty string,
  as does `()`.
- A concatenation matches `w = w_1 … w_k` with each `w_i` matched by child `i`. A maximal run of exact children
  matches a contiguous substring equal to the concatenation of their strings. A child's required strings are
  substrings of its `w_i`, hence of `w`.
- `x+` and `x{m,n}` with `m ≥ 1` match `w = u_1 … u_j` with `j ≥ 1`, each `u_i` matched by `x`. So `u_1`, and
  hence `w`, contains `req(x)`, and contains `s(x)` if `x` is exact.
- Every other operator contributes nothing, which is trivially sound. ∎

**Corollary (no false negatives).** If record `r` matches `q`, it contains every literal of `q`. Every required
key is a substring of such a literal, so `r` is in every required key's posting list (or has every required bit
set). It is therefore a candidate, and verification with RE2 keeps it. Verification also removes every
non-match, so result sets are exact.
