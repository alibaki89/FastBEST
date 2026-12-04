// fastbest/core.hpp -- exact, fast BEST n-gram selection (header-only).
//
// BEST (Hore et al., CIKM 2004) chooses index keys ("grams") greedily: in every round it picks the candidate with
// the largest utility, where benefit(g) is the number of still-uncovered (query, record) pairs that g would rule out
// (q's literals contain g, the record does not) and utility is benefit (cardinality variant) or benefit/|P_g|
// (storage-budget variant). The reference algorithm recomputes every benefit in every round.
//
// FastBEST computes exactly the same selection sequence, faster, by
//   1. preparation in one pass over the data: an Aho-Corasick automaton over the suffix trie of all training
//      literals counts every literal substring, the BEST candidate rule is read off the trie, and a second pass
//      lists, for every candidate, the records that contain it (P_g);
//   2. a factored coverage state: one uncovered-record set U_q per query (instead of a query x record matrix),
//      so benefit(g) = sum over q in Q_g of |U_q \ P_g|;
//   3. lazy (Minoux) evaluation: benefits only decrease, so a stale benefit is an upper bound and only the heap
//      top needs re-scoring. Ties are broken towards the smallest candidate index, as in the reference.
// See docs/ALGORITHM.md for the proofs of exactness and the complexity analysis.
#pragma once
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <map>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fastbest {
using clk = std::chrono::steady_clock;
inline double since(clk::time_point t) { return std::chrono::duration<double>(clk::now() - t).count(); }
typedef unsigned long long u64;

// Output of preparation. Candidate ids are positions in lexicographic (byte-wise) order.
struct Prep {
    std::vector<std::string> cand;               // candidate grams, sorted
    std::vector<std::vector<uint32_t>> qg;       // per query: sorted ids of candidates contained in its literals
    std::vector<std::vector<uint32_t>> gr;       // per candidate: sorted positions (into rc) of records containing it
    std::vector<uint32_t> rc;                    // R_c: ids of records containing at least one candidate (ascending)
    size_t N = 0;                                // number of records
    size_t trie_nodes = 0;
    std::map<std::string, double> t;             // stage timings (seconds)
};

// ---------------------------------------------------------------------------------------------------------------
// Suffix trie of the literals with Aho-Corasick failure links (children stored as CSR after build()).
// ---------------------------------------------------------------------------------------------------------------
struct SuffixTrieAC {
    std::vector<uint32_t> cbeg; std::vector<uint8_t> clab; std::vector<uint32_t> cnode;
    std::vector<uint32_t> parent, fail, order; std::vector<uint8_t> plab;
    std::vector<std::vector<std::pair<uint8_t, uint32_t>>> tmp;
    uint32_t child(uint32_t v, uint8_t c) const {
        uint32_t b = cbeg[v], e = cbeg[v + 1];
        if (e - b <= 8) { for (uint32_t i = b; i < e; ++i) if (clab[i] == c) return cnode[i]; return UINT32_MAX; }
        auto it = std::lower_bound(clab.begin() + b, clab.begin() + e, c);
        return (it != clab.begin() + e && *it == c) ? cnode[it - clab.begin()] : UINT32_MAX;
    }
    uint32_t add() { tmp.emplace_back(); parent.push_back(0); plab.push_back(0); return (uint32_t)(tmp.size() - 1); }
    void insert(std::string_view s) {
        uint32_t v = 0;
        for (unsigned char c : s) {
            uint32_t nx = UINT32_MAX;
            for (auto& [l, n] : tmp[v]) if (l == c) { nx = n; break; }
            if (nx == UINT32_MAX) { nx = add(); parent[nx] = v; plab[nx] = c; tmp[v].push_back({c, nx}); }
            v = nx;
        }
    }
    void build() {
        size_t n = tmp.size(); cbeg.assign(n + 1, 0);
        for (size_t v = 0; v < n; ++v) { std::sort(tmp[v].begin(), tmp[v].end()); cbeg[v + 1] = cbeg[v] + (uint32_t)tmp[v].size(); }
        clab.resize(cbeg[n]); cnode.resize(cbeg[n]);
        for (size_t v = 0; v < n; ++v) for (size_t i = 0; i < tmp[v].size(); ++i) { clab[cbeg[v] + i] = tmp[v][i].first; cnode[cbeg[v] + i] = tmp[v][i].second; }
        std::vector<std::vector<std::pair<uint8_t, uint32_t>>>().swap(tmp);
        fail.assign(n, 0); order.clear(); order.push_back(0);
        for (size_t h = 0; h < order.size(); ++h) {                       // BFS
            uint32_t u = order[h];
            for (uint32_t i = cbeg[u]; i < cbeg[u + 1]; ++i) {
                uint32_t v = cnode[i]; uint8_t c = clab[i];
                if (u == 0) fail[v] = 0;
                else { uint32_t f = fail[u], x;
                       while ((x = child(f, c)) == UINT32_MAX && f != 0) f = fail[f];
                       fail[v] = (x == UINT32_MAX || x == v) ? 0 : x; }
                order.push_back(v);
            }
        }
    }
    uint32_t step(uint32_t s, uint8_t c) const {
        while (true) { uint32_t x = child(s, c); if (x != UINT32_MAX) return x; if (s == 0) return 0; s = fail[s]; }
    }
};

// Upper bound on suffix-trie nodes: sum over literals of l(l+1)/2.
inline u64 trie_node_bound(const std::vector<std::vector<std::string>>& ql) {
    u64 b = 0; for (auto& lits : ql) for (auto& l : lits) b += (u64)l.size() * (l.size() + 1) / 2; return b;
}

// BEST preparation, exact. Records: any container with size() and operator[] returning a byte string (view).
// Candidate rule (BEST): for every suffix of every literal, the shortest prefix whose number of occurrences in the
// data is at most floor(c * N). Equivalently: trie nodes w with count(w) <= T < count(parent(w)).
template <class Records>
Prep best_prep(const std::vector<std::vector<std::string>>& ql, const Records& data, double c) {
    Prep P; P.N = data.size(); auto t = clk::now();
    SuffixTrieAC T; T.add();
    for (auto& lits : ql) for (auto& l : lits) for (size_t i = 0; i < l.size(); ++i) T.insert(std::string_view(l).substr(i));
    T.build(); P.trie_nodes = T.cbeg.size() - 1; P.t["trie"] = since(t); t = clk::now();
    const size_t n = P.trie_nodes;
    std::vector<u64> cnt(n, 0);                                         // occurrences ending at the longest-suffix state
    for (size_t r = 0; r < data.size(); ++r) { uint32_t s = 0; for (unsigned char ch : data[r]) { s = T.step(s, ch); cnt[s]++; } }
    for (size_t h = T.order.size(); h-- > 1;) { uint32_t v = T.order[h]; cnt[T.fail[v]] += cnt[v]; }   // failure-tree sums
    P.t["count"] = since(t); t = clk::now();
    const long long threshold = (long long)(c * (double)data.size());   // floor(c*N), as in the reference
    std::vector<int32_t> cid(n, -1);
    {   // DFS in byte order: the shallowest node with count <= threshold on each root path is a candidate
        std::vector<std::pair<uint32_t, uint32_t>> st; st.push_back({0, 0}); std::string key;
        while (!st.empty()) {
            auto& [v, i] = st.back();
            if (i == T.cbeg[v + 1] - T.cbeg[v]) { st.pop_back(); if (!key.empty()) key.pop_back(); continue; }
            uint32_t w = T.cnode[T.cbeg[v] + i]; ++i;
            key.push_back((char)T.plab[w]);
            if ((long long)cnt[w] <= threshold) { cid[w] = (int32_t)P.cand.size(); P.cand.push_back(key); key.pop_back(); continue; }
            st.push_back({w, 0});
        }
    }
    std::vector<uint32_t> clink(n, 0);                                  // nearest candidate on the failure chain
    for (size_t h = 1; h < T.order.size(); ++h) { uint32_t v = T.order[h]; clink[v] = cid[v] >= 0 ? v : clink[T.fail[v]]; }
    P.t["cand"] = since(t); t = clk::now();
    const size_t G = P.cand.size();
    std::vector<u64> stamp(G, 0); u64 st = 0;
    auto scan = [&](std::string_view s, std::vector<uint32_t>& out) {
        uint32_t x = 0;
        for (unsigned char ch : s) {
            x = T.step(x, ch);
            for (uint32_t y = clink[x]; y != 0; y = clink[T.fail[y]]) { uint32_t g = (uint32_t)cid[y]; if (stamp[g] != st) { stamp[g] = st; out.push_back(g); } }
        }
    };
    P.qg.resize(ql.size());
    for (size_t q = 0; q < ql.size(); ++q) { ++st; for (auto& l : ql[q]) scan(l, P.qg[q]); std::sort(P.qg[q].begin(), P.qg[q].end()); }
    P.t["qg"] = since(t); t = clk::now();
    P.gr.assign(G, {}); std::vector<uint32_t> found;
    for (size_t r = 0; r < data.size(); ++r) {
        ++st; found.clear(); scan(data[r], found);
        if (!found.empty()) { uint32_t pos = (uint32_t)P.rc.size(); P.rc.push_back((uint32_t)r); for (uint32_t g : found) P.gr[g].push_back(pos); }
    }
    P.t["gr"] = since(t);
    return P;
}

// Fixed-length candidates (e.g. bigrams, as in REI): all distinct n-grams of the literals; universe = all records.
template <class Records>
Prep ngram_prep(const std::vector<std::vector<std::string>>& ql, const Records& data, int n) {
    if (n < 1 || n > 8) throw std::invalid_argument("gram length must be in 1..8");
    Prep P; P.N = data.size(); auto t = clk::now();
    auto pack = [n](const char* s) { u64 x = 0; std::memcpy(&x, s, n); return x; };
    std::unordered_map<u64, uint32_t> id;
    for (auto& lits : ql) for (auto& l : lits) for (size_t i = 0; i + n <= l.size(); ++i) id.emplace(pack(l.data() + i), 0);
    std::vector<std::pair<std::string, u64>> c;
    for (auto& [k, v] : id) c.push_back({std::string((const char*)&k, n), k});
    std::sort(c.begin(), c.end());
    for (uint32_t i = 0; i < c.size(); ++i) { id[c[i].second] = i; P.cand.push_back(c[i].first); }
    const size_t G = P.cand.size(); std::vector<u64> stamp(G, 0); u64 st = 0;
    P.qg.resize(ql.size());
    for (size_t q = 0; q < ql.size(); ++q) {
        ++st;
        for (auto& l : ql[q]) for (size_t i = 0; i + n <= l.size(); ++i) {
            uint32_t g = id.at(pack(l.data() + i)); if (stamp[g] != st) { stamp[g] = st; P.qg[q].push_back(g); } }
        std::sort(P.qg[q].begin(), P.qg[q].end());
    }
    P.rc.resize(data.size()); std::iota(P.rc.begin(), P.rc.end(), 0u);
    P.gr.assign(G, {});
    for (size_t r = 0; r < data.size(); ++r) {
        ++st; std::string_view s = data[r];
        for (size_t i = 0; i + n <= s.size(); ++i) {
            auto it = id.find(pack(s.data() + i));
            if (it != id.end() && stamp[it->second] != st) { stamp[it->second] = st; P.gr[it->second].push_back((uint32_t)r); }
        }
    }
    P.t["prep"] = since(t);
    return P;
}

// ---------------------------------------------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------------------------------------------
struct Params {
    long long K = LLONG_MAX;     // maximum number of keys (cardinality variant)
    u64 B = ~0ull;               // posting budget: sum of |P_g| over selected keys (storage variant)
    bool ratio = false;          // utility = benefit / |P_g| (paper) instead of benefit (benchmark variant)
};
struct Result { std::vector<uint32_t> order; std::vector<u64> sel_benefit; u64 evals = 0; double t = 0; u64 state_bytes = 0; };

inline long double utility(u64 b, u64 cost, bool ratio) {
    if (!ratio) return (long double)b;
    return (long double)b / (long double)cost;                          // cost 0 -> +inf, as in the reference
}

inline std::vector<std::vector<uint32_t>> make_gq(const Prep& p) {
    std::vector<std::vector<uint32_t>> gq(p.cand.size());
    for (uint32_t q = 0; q < p.qg.size(); ++q) for (uint32_t g : p.qg[q]) gq[g].push_back(q);
    return gq;
}

// Coverage states. U_q = records of R_c not yet ruled out for query q.
// Dense: U_q and P_g as bitsets over R_c; memory M*(G+Q)/8 bytes.
struct DenseState {
    size_t W, M; std::vector<uint64_t> P, U; const std::vector<std::vector<uint32_t>>* gq;
    DenseState(const Prep& p, const std::vector<std::vector<uint32_t>>& gq_) : gq(&gq_) {
        M = p.rc.size(); W = (M + 63) / 64; size_t G = p.cand.size(), Q = p.qg.size();
        P.assign(G * W, 0); for (size_t g = 0; g < G; ++g) for (uint32_t r : p.gr[g]) P[g * W + (r >> 6)] |= 1ull << (r & 63);
        U.assign(Q * W, ~0ull); if (M % 64) for (size_t q = 0; q < Q; ++q) U[q * W + W - 1] = (1ull << (M % 64)) - 1;
    }
    static u64 estimate(const Prep& p) { return (u64)((p.rc.size() + 63) / 64) * 8 * (p.cand.size() + p.qg.size()); }
    u64 benefit(uint32_t g) const {
        u64 b = 0; const uint64_t* pg = &P[(size_t)g * W];
        for (uint32_t q : (*gq)[g]) { const uint64_t* u = &U[(size_t)q * W]; for (size_t w = 0; w < W; ++w) b += __builtin_popcountll(u[w] & ~pg[w]); }
        return b;
    }
    void select(uint32_t g) { const uint64_t* pg = &P[(size_t)g * W]; for (uint32_t q : (*gq)[g]) { uint64_t* u = &U[(size_t)q * W]; for (size_t w = 0; w < W; ++w) u[w] &= pg[w]; } }
    u64 bytes() const { return (P.size() + U.size()) * 8; }
};
inline size_t inter_count(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    const auto& s = a.size() <= b.size() ? a : b; const auto& l = a.size() <= b.size() ? b : a;
    if (s.empty()) return 0;
    size_t c = 0;
    if (l.size() > 16 * s.size()) { auto lo = l.begin(); for (uint32_t x : s) { lo = std::lower_bound(lo, l.end(), x); if (lo == l.end()) break; if (*lo == x) { ++c; ++lo; } } return c; }
    size_t i = 0, j = 0;
    while (i < s.size() && j < l.size()) { if (s[i] < l[j]) ++i; else if (s[i] > l[j]) ++j; else { ++c; ++i; ++j; } }
    return c;
}
// Sparse: U_q as a sorted list, materialised at q's first cover (before that U_q = R_c implicitly).
struct SparseState {
    size_t M; const Prep* p; const std::vector<std::vector<uint32_t>>* gq;
    std::vector<char> full; std::vector<std::vector<uint32_t>> U;
    SparseState(const Prep& p_, const std::vector<std::vector<uint32_t>>& gq_) : p(&p_), gq(&gq_) {
        M = p_.rc.size(); full.assign(p_.qg.size(), 1); U.assign(p_.qg.size(), {}); }
    u64 benefit(uint32_t g) const {
        const auto& pg = p->gr[g]; u64 b = 0;
        for (uint32_t q : (*gq)[g]) b += full[q] ? (M - pg.size()) : (U[q].size() - inter_count(U[q], pg));
        return b;
    }
    void select(uint32_t g) {
        const auto& pg = p->gr[g];
        for (uint32_t q : (*gq)[g]) {
            if (full[q]) { U[q] = pg; full[q] = 0; continue; }
            std::vector<uint32_t> out; out.reserve(std::min(U[q].size(), pg.size()));
            std::set_intersection(U[q].begin(), U[q].end(), pg.begin(), pg.end(), std::back_inserter(out)); U[q].swap(out);
        }
    }
    u64 bytes() const { u64 b = 0; for (auto& u : U) b += u.size() * 4; return b + full.size(); }
};

// Reference-order greedy without laziness (every benefit recomputed each round). Used for testing and ablation.
template <class S>
Result eager(const Prep& p, S& st, const Params& pr) {
    Result R; auto t = clk::now(); const size_t G = p.cand.size();
    std::vector<char> in(G, 0); u64 used = 0;
    while ((long long)R.order.size() < pr.K) {
        long double best = 0; int64_t bi = -1; u64 bb = 0;
        for (uint32_t g = 0; g < G; ++g) {
            if (in[g]) continue;
            u64 b = st.benefit(g); ++R.evals;
            if (b == 0) continue;
            u64 cost = p.gr[g].size();
            if (used + cost > pr.B) continue;
            long double u = utility(b, cost, pr.ratio); if (u > best) { best = u; bi = g; bb = b; }
        }
        if (bi < 0) break;
        in[bi] = 1; R.order.push_back((uint32_t)bi); R.sel_benefit.push_back(bb); used += p.gr[bi].size(); st.select((uint32_t)bi);
    }
    R.t = since(t); R.state_bytes = st.bytes(); return R;
}
// Lazy greedy: identical selection sequence to eager() (docs/ALGORITHM.md, Theorem 2).
template <class S>
Result lazy(const Prep& p, S& st, const Params& pr) {
    Result R; auto t = clk::now(); const size_t G = p.cand.size();
    typedef std::pair<long double, uint32_t> E;                           // (-utility, g): max utility, then min g
    std::priority_queue<E, std::vector<E>, std::greater<E>> h;
    std::vector<u64> stamp(G, 0), val(G, 0); u64 it = 1, used = 0;
    for (uint32_t g = 0; g < G; ++g) { val[g] = st.benefit(g); ++R.evals; stamp[g] = it; if (val[g] > 0) h.push({-utility(val[g], p.gr[g].size(), pr.ratio), g}); }
    while ((long long)R.order.size() < pr.K && !h.empty()) {
        auto [nu, g] = h.top(); h.pop();
        u64 cost = p.gr[g].size();
        if (used + cost > pr.B) continue;                                 // cannot fit now, nor later (budget only shrinks)
        if (stamp[g] != it) {                                             // stale: re-score, re-insert
            stamp[g] = it; val[g] = st.benefit(g); ++R.evals;
            if (val[g] > 0) h.push({-utility(val[g], cost, pr.ratio), g});
            continue;
        }
        R.order.push_back(g); R.sel_benefit.push_back(val[g]); used += cost; st.select(g); ++it;
    }
    R.t = since(t); R.state_bytes = st.bytes(); return R;
}
}  // namespace fastbest
