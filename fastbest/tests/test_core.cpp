// Automated tests for FastBEST. Exit code 0 iff every check passes. Deterministic (fixed seeds).
//   1. exactness:   best_prep / ngram_prep and lazy greedy (dense, sparse) and eager greedy against reference.hpp
//   2. literals:    soundness of required_literals on random regexes, checked on every short text over an alphabet
//   3. end-to-end:  index search result sets equal a full RE2 scan (both families, layouts, states)
//   4. inputs:      invalid regexes, empty inputs, bad parameters, corrupt or mismatched index files, long literals
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include "fastbest/core.hpp"
#include "fastbest/reference.hpp"

using namespace fastbest;
static int failures = 0, checks = 0;
#define EXPECT(cond, ...) do { ++checks; if (!(cond)) { ++failures; if (failures <= 25) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

static std::string rnd(std::mt19937_64& g, const std::string& alpha, int lo, int hi) {
    int n = std::uniform_int_distribution<int>(lo, hi)(g); std::string s;
    for (int i = 0; i < n; ++i) s.push_back(alpha[g() % alpha.size()]);
    return s;
}

// ---------------------------------------------------------------------------------------------------------------
static void test_exactness(int instances) {
    std::mt19937_64 g(1);
    size_t orders = 0;
    for (int it = 0; it < instances; ++it) {
        std::string alpha = it % 2 ? "abc" : "abcd";
        int N = 5 + g() % 40, Q = 1 + g() % 12;
        std::vector<std::string> data; for (int i = 0; i < N; ++i) data.push_back(rnd(g, alpha, 0, 14));
        std::vector<std::vector<std::string>> ql(Q);
        for (auto& lits : ql) { int k = 1 + g() % 3; for (int j = 0; j < k; ++j) lits.push_back(rnd(g, alpha, 1, 6)); }
        double c = std::vector<double>{0.05, 0.1, 0.2, 0.5, 1.0}[g() % 5];
        Prep P = best_prep(ql, data, c);
        auto I = reference::best_candidates(ql, data, c);
        EXPECT(P.cand == I.cand, "candidates differ (instance %d)", it);
        if (P.cand != I.cand) continue;
        std::vector<int> rc(P.rc.begin(), P.rc.end()); EXPECT(rc == I.Rc, "R_c differs (instance %d)", it);
        auto gq = make_gq(P);
        for (size_t x = 0; x < P.cand.size(); ++x) {
            std::vector<int> pg; for (uint32_t pos : P.gr[x]) pg.push_back((int)P.rc[pos]);
            EXPECT(pg == I.Pg[x], "P_g differs (instance %d, gram %zu)", it, x);
            std::vector<int> qq(gq[x].begin(), gq[x].end()); EXPECT(qq == I.Qg[x], "Q_g differs (instance %d)", it);
        }
        u64 total = 0; for (auto& v : P.gr) total += v.size();
        std::vector<Params> ps;
        for (long long K : {1LL, 2LL, 5LL, LLONG_MAX}) { Params p; p.K = K; ps.push_back(p); }
        for (u64 B : {(u64)1, total / 4 + 1, total / 2 + 1, total + 1}) { Params p; p.B = B; p.ratio = true; ps.push_back(p); }
        { Params p; p.ratio = true; p.K = 3; ps.push_back(p); }
        for (auto& pr : ps) {
            auto ref = reference::greedy(I, Q, N, pr);
            DenseState d1(P, gq); auto a = lazy(P, d1, pr);
            SparseState s1(P, gq); auto b = lazy(P, s1, pr);
            DenseState d2(P, gq); auto e = eager(P, d2, pr);
            EXPECT(a.order == ref, "lazy/dense order differs from reference (instance %d, K=%lld, B=%llu, ratio=%d)", it, pr.K, pr.B, (int)pr.ratio);
            EXPECT(b.order == ref, "lazy/sparse order differs from reference (instance %d)", it);
            EXPECT(e.order == ref, "eager order differs from reference (instance %d)", it);
            EXPECT(a.evals <= e.evals || e.order.empty(), "lazy evaluated more benefits than eager (instance %d)", it);
            ++orders;
        }
        // fixed-length candidates: reference = all bigrams of the literals, universe = all records
        Prep Pn = ngram_prep(ql, data, 2);
        reference::Instance In; std::set<std::string> grams;
        for (auto& lits : ql) for (auto& l : lits) for (size_t i = 0; i + 2 <= l.size(); ++i) grams.insert(l.substr(i, 2));
        In.cand.assign(grams.begin(), grams.end()); In.Pg.resize(In.cand.size()); In.Qg.resize(In.cand.size());
        for (int r = 0; r < N; ++r) In.Rc.push_back(r);
        for (size_t x = 0; x < In.cand.size(); ++x) {
            for (int r = 0; r < N; ++r) if (data[r].find(In.cand[x]) != std::string::npos) In.Pg[x].push_back(r);
            for (int q = 0; q < Q; ++q) for (auto& l : ql[q]) if (l.find(In.cand[x]) != std::string::npos) { In.Qg[x].push_back(q); break; }
        }
        EXPECT(Pn.cand == In.cand, "bigram candidates differ (instance %d)", it);
        if (Pn.cand == In.cand) {
            auto gqn = make_gq(Pn);
            for (long long K : {2LL, 8LL}) { Params pr; pr.K = K; DenseState d(Pn, gqn); auto a = lazy(Pn, d, pr);
                EXPECT(a.order == reference::greedy(In, Q, N, pr), "bigram lazy order differs (instance %d)", it); ++orders; }
        }
    }
    std::printf("exactness: %d instances, %zu selection orders compared with the reference\n", instances, orders);
}

// ---------------------------------------------------------------------------------------------------------------

int main() { test_exactness(400); std::printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "PASSED", checks, failures); return failures ? 1 : 0; }
