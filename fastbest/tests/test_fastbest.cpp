// Automated tests for FastBEST. Exit code 0 iff every check passes. Deterministic (fixed seeds).
//   1. exactness:   best_prep / ngram_prep and lazy greedy (dense, sparse) and eager greedy against reference.hpp
//   2. literals:    soundness of required_literals on random regexes, checked on every short text over an alphabet
//   3. end-to-end:  index search result sets equal a full RE2 scan (both families, layouts, states)
//   4. inputs:      invalid regexes, empty inputs, bad parameters, corrupt or mismatched index files, long literals
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include "fastbest/index.hpp"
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
std::string gen_regex(std::mt19937_64& g, int depth);
#include "gen_regex.inc"
static void test_literals(int regexes) {
    std::mt19937_64 g(2);
    std::vector<std::string> texts{""}; const std::string alpha = "abA1 .";
    for (size_t len = 1, start = 0; len <= 6; ++len) { size_t end = texts.size(); for (size_t i = start; i < end; ++i) for (char ch : alpha) texts.push_back(texts[i] + ch); start = end; }
    size_t tested = 0, with_lits = 0, matched_pairs = 0;
    for (int it = 0; it < regexes; ++it) {
        std::string p = gen_regex(g, 0); RE2 re(p, RE2::Quiet); if (!re.ok()) continue;
        ++tested; auto lits = required_literals(re); if (!lits.empty()) ++with_lits;
        for (auto& t : texts) {
            if (!RE2::PartialMatch(t, re)) continue;
            ++matched_pairs;
            for (auto& l : lits) EXPECT(t.find(l) != std::string::npos, "unsound literal '%s' for regex '%s' on text '%s'", l.c_str(), p.c_str(), t.c_str());
        }
    }
    // fixed regressions: the patterns that break naive extractors
    struct Case { const char* re; std::vector<std::string> expect; };
    std::vector<Case> cases = {
        {"a.b", {"a", "b"}}, {"abc\\d+def", {"abc", "def"}}, {"(?i)abc", {}}, {"x(?i:ab)y", {"x", "y"}}, {"foo|bar", {}},
        {"(ab)+c", {"ab", "c"}}, {"ab*c", {"a", "c"}}, {"a{2,}b", {"a", "b"}}, {"^abc$", {"abc"}}, {"a\\bb", {"ab"}},
        {"\\.foo\\(", {".foo("}}, {"[x]yz", {"xyz"}}, {"tokA(.+)tokB", {"tokA", "tokB"}}, {"(?:abc)?d", {"d"}}, {"caf\xc3\xa9", {"caf\xc3\xa9"}},
    };
    for (auto& cse : cases) { RE2 re(cse.re); auto l = required_literals(re); EXPECT(l == cse.expect, "literals of '%s' are not as expected (%zu found)", cse.re, l.size()); }
    std::printf("literals: %zu valid random regexes (%zu with literals), %zu matching (regex, text) pairs checked, %zu fixed cases\n",
                tested, with_lits, matched_pairs, cases.size());
}

// ---------------------------------------------------------------------------------------------------------------
static void test_end_to_end() {
    std::mt19937_64 g(3); size_t queries = 0, configs = 0;
    for (int it = 0; it < 6; ++it) {
        std::vector<std::string> lines; for (int i = 0; i < 3000; ++i) lines.push_back(rnd(g, "abcdeAB1 .", 0, 40));
        Corpus C = Corpus::from_lines(lines);
        std::vector<std::string> train, eval;
        for (int i = 0; i < 300; ++i) { std::string q = rnd(g, "abcde", 2, 5) + "(.*)" + rnd(g, "abcdeAB1", 1, 4); (i < 200 ? train : eval).push_back(q); }
        for (int i = 0; i < 100; ++i) eval.push_back(gen_regex(g, 0));
        for (auto fam : {Family::Best, Family::Ngram}) for (auto lay : {Layout::Inverted, Layout::Bits}) for (auto st : {StateKind::Dense, StateKind::Sparse}) {
            BuildOptions o; o.family = fam; o.layout = lay; o.state = st; o.c = 0.05; if (it % 2) o.max_keys = 40; else o.budget = 20000;
            Index ix = build_index(C, train, o); Searcher S(C, ix); ++configs;
            for (auto& q : eval) {
                RE2 re(q, RE2::Quiet); if (!re.ok()) continue;
                std::vector<uint32_t> truth; for (size_t r = 0; r < C.size(); ++r) { auto v = C[r]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), re)) truth.push_back((uint32_t)r); }
                auto res = S.search(q); ++queries;
                EXPECT(res.ok && res.matches == truth, "result set differs from a full scan for '%s' (%zu vs %zu)", q.c_str(), res.matches.size(), truth.size());
            }
        }
    }
    std::printf("end-to-end: %zu configurations, %zu queries compared with a full scan\n", configs, queries);
}

// ---------------------------------------------------------------------------------------------------------------
template <class F> static bool throws(F f) { try { f(); } catch (const std::exception&) { return true; } return false; }
static void test_inputs() {
    std::vector<std::string> lines = {"alpha beta", "gamma", std::string("nul\0byte", 8), "caf\xc3\xa9", "\xff\xfe bad utf8", "", "beta alpha"};
    Corpus C = Corpus::from_lines(lines);
    BuildReport R; BuildOptions o; o.c = 0.5;
    Index ix = build_index(C, {"alpha", "(unclosed", ".*", "beta(.*)alpha"}, o, &R);
    EXPECT(R.invalid == 1 && R.without_literals == 1, "invalid/without-literal training regexes not reported (%zu, %zu)", R.invalid, R.without_literals);
    Searcher S(C, ix);
    EXPECT(!S.search("(bad").ok, "invalid query regex not reported");
    EXPECT(S.search(".*").matches.size() == C.size() && !S.search(".*").used_index, "literal-free query must scan");
    EXPECT(S.search("nul\\x00byte").matches == std::vector<uint32_t>{2}, "NUL byte record not found");
    EXPECT(S.search("caf\xc3\xa9").matches == std::vector<uint32_t>{3}, "UTF-8 literal not found");
    EXPECT(S.search("(?i)ALPHA").matches.size() == 2, "case-insensitive query wrong");
    EXPECT(throws([&] { BuildOptions b; b.c = 0; build_index(C, {"a"}, b); }), "c = 0 accepted");
    EXPECT(throws([&] { BuildOptions b; b.c = 1.5; build_index(C, {"a"}, b); }), "c > 1 accepted");
    EXPECT(throws([&] { Corpus::from_lines({}); }), "empty corpus accepted");
    EXPECT(throws([&] { Corpus::from_lines({"a\nb"}); }), "record with newline accepted");
    { BuildReport r; Index e = build_index(C, {".*", "\\d+"}, BuildOptions(), &r); EXPECT(e.keys.empty() && !r.warnings.empty(), "no-literal training must give an empty index with a warning");
      EXPECT(Searcher(C, e).search("alpha").matches.size() == 2, "empty index must still answer correctly"); }
    { BuildOptions b; b.max_keys = 0; Index e = build_index(C, {"alpha"}, b); EXPECT(e.keys.empty(), "max_keys = 0 must select nothing"); }
    { BuildOptions b; b.max_literal_len = 3; BuildReport r; build_index(C, {"alphabetagamma"}, b, &r); EXPECT(r.truncated == 1 && !r.exact_best, "long literal not truncated or not flagged"); }
    { BuildOptions b; b.max_trie_nodes = 10; EXPECT(throws([&] { build_index(C, {"alphabetagamma"}, b); }), "trie node limit not enforced"); }
    // index files
    ix.save("/tmp/fb_test.fbi"); Index l = Index::load("/tmp/fb_test.fbi", &C);
    EXPECT(l.keys == ix.keys && l.post == ix.post, "save/load round trip changed the index");
    Corpus D = Corpus::from_lines({"other", "data"});
    EXPECT(throws([&] { Index::load("/tmp/fb_test.fbi", &D); }), "index accepted for different data");
    { std::ofstream f("/tmp/fb_bad.fbi", std::ios::binary); f << "FASTBEST\x01"; }
    EXPECT(throws([&] { Index::load("/tmp/fb_bad.fbi"); }), "truncated index accepted");
    { std::ofstream f("/tmp/fb_bad.fbi", std::ios::binary); f << "NOTANINDEXFILE"; }
    EXPECT(throws([&] { Index::load("/tmp/fb_bad.fbi"); }), "non-index file accepted");
    BuildOptions bb; bb.layout = Layout::Bits; Index bi = build_index(C, {"alpha", "gamma"}, bb); bi.save("/tmp/fb_test2.fbi");
    Index bl = Index::load("/tmp/fb_test2.fbi", &C); EXPECT(bl.bits == bi.bits, "bit-vector round trip changed the index");
    EXPECT(Searcher(C, bl).search("gamma").matches == std::vector<uint32_t>{1}, "bit-vector search wrong");
    std::printf("inputs: unsupported and malformed inputs handled\n");
}

int main(int argc, char** argv) {
    int scale = argc > 1 ? std::atoi(argv[1]) : 1;
    test_exactness(400 * scale);
    test_literals(1500 * scale);
    test_end_to_end();
    test_inputs();
    std::printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "PASSED", checks, failures);
    return failures ? 1 : 0;
}
