// fastbest/index.hpp -- building, querying, saving and loading a query-aware n-gram index.
//
//   Index ix = build_index(corpus, training_regexes, options, &report);
//   Searcher s(corpus, ix);  SearchResult r = s.search("foo(.+)bar");
//   ix.save("x.fbi");  Index y = Index::load("x.fbi", corpus);   // refuses an index built on other data
#pragma once
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <unordered_map>
#include "fastbest/core.hpp"
#include "fastbest/corpus.hpp"
#include "fastbest/literals.hpp"
#include "re2/re2.h"

namespace fastbest {

enum class Family { Best, Ngram };          // BEST candidate rule (variable length) | all fixed-length n-grams
enum class Layout { Inverted, Bits };       // posting lists | one k-bit vector per record (REI's layout)
enum class StateKind { Auto, Dense, Sparse };

struct BuildOptions {
    Family family = Family::Best;
    double c = 0.1;                         // BEST selectivity threshold: candidates occur at most floor(c*N) times
    int gram = 2;                           // n for Family::Ngram
    long long max_keys = -1;                // cardinality variant: at most this many keys (utility = benefit)
    long long budget = -1;                  // storage variant: at most this many postings (utility = benefit/postings)
    Layout layout = Layout::Inverted;
    StateKind state = StateKind::Auto;
    u64 dense_state_limit = 1ull << 30;     // Auto: dense state if it needs at most this many bytes, else sparse
    size_t max_literal_len = 256;           // longer literals are truncated for selection (sound; breaks exactness)
    u64 max_trie_nodes = 50'000'000;        // refuse selection beyond this many suffix-trie nodes
};

struct BuildReport {
    size_t training = 0, invalid = 0, without_literals = 0, truncated = 0;
    size_t candidates = 0, keys = 0; u64 postings = 0, evals = 0, state_bytes = 0, trie_nodes = 0;
    bool exact_best = true;                 // false if any literal was truncated
    std::string state, utility;
    std::vector<std::string> warnings;
    std::map<std::string, double> t;
};

struct Index {
    Layout layout = Layout::Inverted; uint64_t N = 0, fingerprint = 0;
    std::vector<std::string> keys;
    std::vector<std::vector<uint32_t>> post;              // Inverted
    std::vector<uint64_t> bits; size_t W = 0;              // Bits: record r, word w at bits[r*W + w]
    std::unordered_map<std::string, uint32_t> kid; size_t maxlen = 0;

    void finalize() {
        kid.clear(); maxlen = 0;
        for (uint32_t i = 0; i < keys.size(); ++i) { kid[keys[i]] = i; maxlen = std::max(maxlen, keys[i].size()); }
    }
    // keys that are substrings of a mandatory literal: every matching record contains all of them
    std::vector<uint32_t> required_keys(const std::vector<std::string>& lits) const {
        std::vector<uint32_t> req;
        for (auto& l : lits) for (size_t i = 0; i < l.size(); ++i)
            for (size_t len = 1; len <= maxlen && i + len <= l.size(); ++len) {
                auto it = kid.find(l.substr(i, len)); if (it != kid.end()) req.push_back(it->second); }
        std::sort(req.begin(), req.end()); req.erase(std::unique(req.begin(), req.end()), req.end()); return req;
    }
    void candidates(const std::vector<uint32_t>& req, std::vector<uint32_t>& ids) const {
        ids.clear();
        if (layout == Layout::Bits) {
            std::vector<uint64_t> m(W, 0); for (uint32_t i : req) m[i >> 6] |= 1ull << (i & 63);
            for (uint64_t r = 0; r < N; ++r) { const uint64_t* b = &bits[r * W]; bool ok = true;
                for (size_t w = 0; w < W; ++w) if ((b[w] & m[w]) != m[w]) { ok = false; break; }
                if (ok) ids.push_back((uint32_t)r); }
            return;
        }
        std::vector<const std::vector<uint32_t>*> L; for (uint32_t i : req) L.push_back(&post[i]);
        std::sort(L.begin(), L.end(), [](auto a, auto b) { return a->size() < b->size(); });
        ids = *L[0]; std::vector<uint32_t> nxt;
        for (size_t j = 1; j < L.size() && !ids.empty(); ++j) {
            nxt.clear(); const auto& B = *L[j];
            if (B.size() > 16 * ids.size()) { auto lo = B.begin(); for (uint32_t x : ids) { lo = std::lower_bound(lo, B.end(), x); if (lo == B.end()) break; if (*lo == x) nxt.push_back(x); } }
            else std::set_intersection(ids.begin(), ids.end(), B.begin(), B.end(), std::back_inserter(nxt));
            ids.swap(nxt);
        }
    }
    u64 postings() const { u64 p = 0; for (auto& v : post) p += v.size(); return p; }
    // bytes of the stored index: 4 per posting (or the bit vectors) plus key bytes
    u64 compact_bytes() const { u64 b = 0; for (auto& k : keys) b += k.size(); return b + (layout == Layout::Bits ? bits.size() * 8 : postings() * 4); }

    // ---- binary format v1: magic, version, layout, N, fingerprint, keys, then varint-delta postings or raw bits
    void save(const std::string& path) const {
        std::string o = "FASTBEST"; auto u64w = [&](uint64_t x) { o.append((const char*)&x, 8); };
        auto var = [&](uint64_t x) { while (x >= 128) { o.push_back((char)(x | 128)); x >>= 7; } o.push_back((char)x); };
        u64w(1); u64w(layout == Layout::Bits ? 1 : 0); u64w(N); u64w(fingerprint); u64w(keys.size());
        for (auto& k : keys) { var(k.size()); o += k; }
        if (layout == Layout::Bits) { u64w(W); o.append((const char*)bits.data(), bits.size() * 8); }
        else for (auto& p : post) { var(p.size()); uint64_t prev = 0; for (uint32_t x : p) { var(x - prev); prev = x; } }
        std::ofstream f(path, std::ios::binary); if (!f) throw std::runtime_error("cannot write index: " + path);
        f.write(o.data(), o.size()); if (!f) throw std::runtime_error("write failed: " + path);
    }
    static Index load(const std::string& path, const Corpus* data = nullptr) {
        std::ifstream f(path, std::ios::binary); if (!f) throw std::runtime_error("cannot open index: " + path);
        std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str(); size_t p = 0;
        auto need = [&](size_t n) { if (p + n > s.size()) throw std::runtime_error("truncated or corrupt index: " + path); };
        auto u64r = [&]() { need(8); uint64_t x; std::memcpy(&x, s.data() + p, 8); p += 8; return x; };
        auto var = [&]() { uint64_t x = 0; int sh = 0; while (true) { need(1); uint8_t b = s[p++]; x |= (uint64_t)(b & 127) << sh; if (!(b & 128)) return x; sh += 7; if (sh > 63) throw std::runtime_error("corrupt varint"); } };
        need(8); if (s.compare(0, 8, "FASTBEST") != 0) throw std::runtime_error("not a FastBEST index: " + path); p = 8;
        if (u64r() != 1) throw std::runtime_error("unsupported index version");
        Index ix; ix.layout = u64r() ? Layout::Bits : Layout::Inverted; ix.N = u64r(); ix.fingerprint = u64r();
        uint64_t nk = u64r(); if (nk > s.size()) throw std::runtime_error("corrupt key count");
        for (uint64_t i = 0; i < nk; ++i) { uint64_t l = var(); need(l); ix.keys.emplace_back(s.data() + p, l); p += l; }
        if (ix.layout == Layout::Bits) {
            ix.W = u64r(); if (ix.W != (nk + 63) / 64) throw std::runtime_error("corrupt bit-vector width");
            need(ix.N * ix.W * 8); ix.bits.resize(ix.N * ix.W); std::memcpy(ix.bits.data(), s.data() + p, ix.N * ix.W * 8); p += ix.N * ix.W * 8;
        } else {
            ix.post.resize(nk);
            for (auto& v : ix.post) { uint64_t n = var(); if (n > ix.N) throw std::runtime_error("corrupt posting count");
                v.reserve(n); uint64_t prev = 0; for (uint64_t j = 0; j < n; ++j) { prev += var(); if (prev >= ix.N) throw std::runtime_error("corrupt posting"); v.push_back((uint32_t)prev); } }
        }
        if (p != s.size()) throw std::runtime_error("trailing bytes in index: " + path);
        if (data && (data->size() != ix.N || data->fingerprint() != ix.fingerprint))
            throw std::runtime_error("index was built on different data (record count or fingerprint mismatch)");
        ix.finalize(); return ix;
    }
};

// ---------------------------------------------------------------------------------------------------------------
inline Index build_index(const Corpus& data, const std::vector<std::string>& training, const BuildOptions& o, BuildReport* rep = nullptr) {
    BuildReport local; BuildReport& R = rep ? *rep : local; auto t0 = clk::now();
    if (o.family == Family::Best && !(o.c > 0 && o.c <= 1)) throw std::invalid_argument("c must be in (0, 1]");
    if (o.max_keys == 0 || o.budget == 0) R.warnings.push_back("zero keys/budget requested: every query will scan");
    // 1. literals of the training queries
    std::vector<std::vector<std::string>> ql;
    R.training = training.size();
    for (auto& q : training) {
        RE2 re(q, RE2::Quiet);
        if (!re.ok()) { ++R.invalid; R.warnings.push_back("invalid training regex skipped: " + q.substr(0, 80) + " (" + re.error() + ")"); continue; }
        auto lits = required_literals(re);
        if (lits.empty()) { ++R.without_literals; continue; }
        for (auto& l : lits) if (l.size() > o.max_literal_len) { l.resize(o.max_literal_len); ++R.truncated; }
        ql.push_back(std::move(lits));
    }
    if (R.truncated) { R.exact_best = false; R.warnings.push_back(std::to_string(R.truncated) + " literal(s) truncated to max_literal_len: selection is sound but no longer identical to BEST"); }
    Index ix; ix.layout = o.layout; ix.N = data.size(); ix.fingerprint = data.fingerprint();
    if (ql.empty()) { R.warnings.push_back("no training query has a usable literal: empty index"); ix.finalize(); if (o.layout == Layout::Bits) ix.W = 0; return ix; }
    if (o.family == Family::Best) {
        u64 bound = trie_node_bound(ql);
        if (bound > o.max_trie_nodes) throw std::runtime_error("literals too long: the suffix trie could need " + std::to_string(bound) +
            " nodes (limit " + std::to_string(o.max_trie_nodes) + "); lower max_literal_len or raise max_trie_nodes");
    }
    R.t["literals"] = since(t0); auto t = clk::now();
    // 2. preparation
    Prep P = o.family == Family::Best ? best_prep(ql, data, o.c) : ngram_prep(ql, data, o.gram);
    R.trie_nodes = P.trie_nodes; R.candidates = P.cand.size(); R.t["prep"] = since(t); t = clk::now();
    // 3. exact greedy selection
    Params pr;
    if (o.max_keys >= 0) pr.K = o.max_keys;
    if (o.budget >= 0) { pr.B = (u64)o.budget; pr.ratio = true; }
    R.utility = pr.ratio ? "benefit/postings (storage budget)" : "benefit (key count)";
    auto gq = make_gq(P); Result S;
    bool dense = o.state == StateKind::Dense || (o.state == StateKind::Auto && DenseState::estimate(P) <= o.dense_state_limit);
    if (dense) { DenseState st(P, gq); S = lazy(P, st, pr); R.state = "dense"; }
    else { SparseState st(P, gq); S = lazy(P, st, pr); R.state = "sparse"; }
    R.evals = S.evals; R.state_bytes = S.state_bytes; R.t["select"] = since(t); t = clk::now();
    // 4. index
    for (uint32_t g : S.order) {
        ix.keys.push_back(P.cand[g]); std::vector<uint32_t> ids; ids.reserve(P.gr[g].size());
        for (uint32_t pos : P.gr[g]) ids.push_back(P.rc[pos]);
        ix.post.push_back(std::move(ids));
    }
    if (o.layout == Layout::Bits) {
        ix.W = (ix.keys.size() + 63) / 64; ix.bits.assign((size_t)ix.N * ix.W, 0);
        for (uint32_t i = 0; i < ix.keys.size(); ++i) for (uint32_t r : ix.post[i]) ix.bits[(size_t)r * ix.W + (i >> 6)] |= 1ull << (i & 63);
        std::vector<std::vector<uint32_t>>().swap(ix.post);
    }
    ix.finalize(); R.keys = ix.keys.size();
    for (auto& v : ix.post) R.postings += v.size();
    R.t["index"] = since(t); R.t["total"] = since(t0);
    return ix;
}

// ---------------------------------------------------------------------------------------------------------------
struct SearchResult {
    bool ok = true; std::string error;
    bool used_index = false;                 // false: no usable literal or key, every record was checked
    size_t candidates = 0;
    std::vector<uint32_t> matches;           // ids of matching records, ascending
};
struct Searcher {
    const Corpus& data; const Index& ix;
    Searcher(const Corpus& d, const Index& i) : data(d), ix(i) {
        if (d.size() != i.N) throw std::invalid_argument("index and data have different record counts");
    }
    SearchResult search(const std::string& pattern) const {
        SearchResult R; RE2 re(pattern, RE2::Quiet);
        if (!re.ok()) { R.ok = false; R.error = re.error(); return R; }
        std::vector<uint32_t> ids;
        auto req = ix.required_keys(required_literals(re));
        if (!req.empty()) { R.used_index = true; ix.candidates(req, ids); R.candidates = ids.size();
            for (uint32_t r : ids) { auto v = data[r]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), re)) R.matches.push_back(r); } }
        else { R.candidates = data.size();
            for (size_t r = 0; r < data.size(); ++r) { auto v = data[r]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), re)) R.matches.push_back((uint32_t)r); } }
        return R;
    }
};
}  // namespace fastbest
