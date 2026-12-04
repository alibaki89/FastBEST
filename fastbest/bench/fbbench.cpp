// fbbench -- benchmark driver for FastBEST and baselines on one corpus and one query set.
//
//   fbbench --data D --eval E --method M [--train T] [options] [--truth F | --write-truth F] [--reps 3]
// Methods
//   none       RE2 on every record (brute force)                       --write-truth F writes the result sets
//   litscan    grep-like: per query, records containing all mandatory literals (std::string_view::find), then RE2
//   multiscan  one Aho-Corasick pass over the data for the whole query set, then RE2 on each query's candidates
//   fastbest   BEST keys (--c, --keys | --budget), inverted lists            [--layout bits]
//   bits_incr  n-gram keys (--gram 2) chosen by the exact BEST greedy, one k-bit vector per record (--k)
//              [--select-sample S: select on a uniform sample of S records, then index all records]
//   bits_freq  REI: the k n-grams contained in most training queries, one k-bit vector per record
//   trigram    every trigram of the data, uint32 inverted lists (two-pass build)
// Output: one line of key=value pairs on stdout. With --truth, every query's result set is compared with the truth.
#include <malloc.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <cstdio>
#include <iostream>
#include <random>
#include <set>
#include "fastbest/index.hpp"

using namespace fastbest;
static double rss_mb() { std::ifstream f("/proc/self/status"); std::string l; while (std::getline(f, l)) if (l.rfind("VmRSS:", 0) == 0) return std::stod(l.substr(6)) / 1024; return 0; }
static double peak_mb() { struct rusage u; getrusage(RUSAGE_SELF, &u); return u.ru_maxrss / 1024.0; }
static size_t heap() { struct mallinfo2 m = mallinfo2(); return m.uordblks + m.hblkhd; }
static std::vector<std::string> lines_of(const std::string& f) { std::ifstream in(f); std::vector<std::string> v; std::string l; while (std::getline(in, l)) if (!l.empty()) v.push_back(l); return v; }
static u64 varint_bytes(const std::vector<std::vector<uint32_t>>& post) {
    u64 b = 0; auto vb = [](u64 x) { u64 n = 1; while (x >= 128) { x >>= 7; ++n; } return n; };
    for (auto& p : post) { b += vb(p.size()); uint32_t prev = 0; for (uint32_t x : p) { b += vb(x - prev); prev = x; } } return b;
}

// --- trigram baseline: all trigrams, record-level uint32 postings, two passes (count, fill) -------------------------
struct Trigram {
    std::vector<uint64_t> start; std::vector<uint32_t> ids;   // postings of trigram t: ids[start[t] .. start[t+1])
    static uint32_t code(const char* s) { return (uint32_t)(uint8_t)s[0] << 16 | (uint32_t)(uint8_t)s[1] << 8 | (uint8_t)s[2]; }
    void build(const Corpus& C) {
        const size_t T = 1u << 24; std::vector<uint32_t> stamp(T, UINT32_MAX); start.assign(T + 1, 0);
        for (size_t r = 0; r < C.size(); ++r) { auto s = C[r]; for (size_t i = 0; i + 3 <= s.size(); ++i) { uint32_t t = code(s.data() + i); if (stamp[t] != r) { stamp[t] = (uint32_t)r; start[t + 1]++; } } }
        for (size_t t = 0; t < T; ++t) start[t + 1] += start[t];
        ids.resize(start[T]); std::vector<uint64_t> pos(start.begin(), start.end() - 1); std::fill(stamp.begin(), stamp.end(), UINT32_MAX);
        for (size_t r = 0; r < C.size(); ++r) { auto s = C[r]; for (size_t i = 0; i + 3 <= s.size(); ++i) { uint32_t t = code(s.data() + i); if (stamp[t] != r) { stamp[t] = (uint32_t)r; ids[pos[t]++] = (uint32_t)r; } } }
    }
    bool candidates(const std::vector<std::string>& lits, std::vector<uint32_t>& out) const {
        std::vector<uint32_t> ts; for (auto& l : lits) for (size_t i = 0; i + 3 <= l.size(); ++i) ts.push_back(code(l.data() + i));
        std::sort(ts.begin(), ts.end()); ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
        if (ts.empty()) return false;
        std::sort(ts.begin(), ts.end(), [&](uint32_t a, uint32_t b) { return start[a + 1] - start[a] < start[b + 1] - start[b]; });
        out.assign(ids.begin() + start[ts[0]], ids.begin() + start[ts[0] + 1]); std::vector<uint32_t> nx;
        for (size_t j = 1; j < ts.size() && !out.empty(); ++j) {
            auto b = ids.begin() + start[ts[j]], e = ids.begin() + start[ts[j] + 1]; nx.clear();
            if ((size_t)(e - b) > 16 * out.size()) { auto lo = b; for (uint32_t x : out) { lo = std::lower_bound(lo, e, x); if (lo == e) break; if (*lo == x) nx.push_back(x); } }
            else std::set_intersection(out.begin(), out.end(), b, e, std::back_inserter(nx));
            out.swap(nx);
        }
        return true;
    }
    u64 postings() const { return ids.size(); }
    u64 varint() const { u64 b = 0; auto vb = [](u64 x) { u64 n = 1; while (x >= 128) { x >>= 7; ++n; } return n; };
        for (size_t t = 0; t + 1 < start.size(); ++t) { if (start[t + 1] == start[t]) continue; b += 3 + vb(start[t + 1] - start[t]); uint32_t p = 0; for (u64 i = start[t]; i < start[t + 1]; ++i) { b += vb(ids[i] - p); p = ids[i]; } } return b; }
};

int main(int argc, char** argv) {
    std::map<std::string, std::string> a;
    for (int i = 1; i + 1 < argc; i += 2) a[argv[i]] = argv[i + 1];
    auto get = [&](const std::string& k, const std::string& d) { return a.count(k) ? a[k] : d; };
    std::string method = get("--method", "none"); int reps = std::stoi(get("--reps", "3"));
    auto t = clk::now();
    Corpus C = Corpus::load(get("--data", "")); double t_load = since(t);
    std::vector<std::string> evalq = lines_of(get("--eval", "")), train = a.count("--train") ? lines_of(a["--train"]) : std::vector<std::string>{};
    std::vector<std::unique_ptr<RE2>> re; std::vector<std::vector<std::string>> lits;
    for (auto& q : evalq) { re.emplace_back(new RE2(q, RE2::Quiet)); lits.push_back(required_literals(*re.back())); }
    double rss0 = rss_mb(); size_t heap0 = heap();
    std::ostringstream o; o << "method=" << method << ",records=" << C.size() << ",data_bytes=" << C.bytes() << ",queries=" << evalq.size() << ",t_load_s=" << t_load;

    // ---------------- build ----------------
    t = clk::now();
    std::unique_ptr<Index> ix; Trigram tri; BuildReport R; u64 ser = 0, compact = 0;
    if (method == "fastbest" || method == "bits_incr") {
        BuildOptions bo; bo.c = std::stod(get("--c", "0.1"));
        if (a.count("--keys")) bo.max_keys = std::stoll(a["--keys"]);
        if (a.count("--k")) bo.max_keys = std::stoll(a["--k"]);
        if (a.count("--budget")) bo.budget = std::stoll(a["--budget"]);
        bo.layout = (method == "bits_incr" || get("--layout", "inverted") == "bits") ? Layout::Bits : Layout::Inverted;
        if (method == "bits_incr") { bo.family = Family::Ngram; bo.gram = std::stoi(get("--gram", "2")); }
        if (a.count("--state")) bo.state = a["--state"] == "dense" ? StateKind::Dense : StateKind::Sparse;
        long long S = std::stoll(get("--select-sample", "0"));
        if (S > 0 && (size_t)S < C.size()) {
            // select on a uniform sample of records (not exact BEST over all data), then build the index on all records
            std::mt19937_64 g(7); std::vector<size_t> idx(C.size()); std::iota(idx.begin(), idx.end(), 0); std::shuffle(idx.begin(), idx.end(), g);
            idx.resize(S); std::sort(idx.begin(), idx.end()); std::vector<std::string> smp; for (size_t i : idx) smp.emplace_back(C[i]);
            Corpus Cs = Corpus::from_lines(smp); Index sx = build_index(Cs, train, bo, &R);
            Index full; full.layout = bo.layout; full.N = C.size(); full.keys = sx.keys; full.finalize();
            full.post.assign(full.keys.size(), {});
            // postings over all records: one pass, keys looked up by length (keys are at most 8 bytes in this mode)
            std::map<size_t, std::unordered_map<u64, uint32_t>> bylen;
            for (uint32_t i = 0; i < full.keys.size(); ++i) { if (full.keys[i].size() > 8) throw std::runtime_error("select-sample supports keys up to 8 bytes");
                u64 x = 0; std::memcpy(&x, full.keys[i].data(), full.keys[i].size()); bylen[full.keys[i].size()][x] = i; }
            std::vector<uint32_t> last(full.keys.size(), UINT32_MAX);
            for (size_t r = 0; r < C.size(); ++r) { auto s = C[r];
                for (auto& [len, m] : bylen) for (size_t i = 0; i + len <= s.size(); ++i) { u64 x = 0; std::memcpy(&x, s.data() + i, len);
                    auto it = m.find(x); if (it != m.end() && last[it->second] != r) { last[it->second] = (uint32_t)r; full.post[it->second].push_back((uint32_t)r); } } }
            if (bo.layout == Layout::Bits) { full.W = (full.keys.size() + 63) / 64; full.bits.assign(full.N * full.W, 0);
                for (uint32_t i = 0; i < full.keys.size(); ++i) for (uint32_t r : full.post[i]) full.bits[(size_t)r * full.W + (i >> 6)] |= 1ull << (i & 63);
                std::vector<std::vector<uint32_t>>().swap(full.post); }
            ix.reset(new Index(std::move(full))); o << ",select_sample=" << S;
        } else ix.reset(new Index(build_index(C, train, bo, &R)));
        o << ",c=" << bo.c << ",K=" << bo.max_keys << ",B=" << bo.budget << ",candidates=" << R.candidates << ",state=" << R.state << ",evals=" << R.evals
          << ",trie_nodes=" << R.trie_nodes << ",t_prep_s=" << R.t["prep"] << ",t_select_s=" << R.t["select"] << ",state_bytes=" << R.state_bytes << ",exact_best=" << R.exact_best;
    } else if (method == "bits_freq") {
        int n = std::stoi(get("--gram", "2")); long long k = std::stoll(get("--k", "128"));
        std::map<std::string, long long> f;                     // number of training queries containing each n-gram
        for (auto& q : train) { RE2 r(q, RE2::Quiet); if (!r.ok()) continue; std::set<std::string> s;
            for (auto& l : required_literals(r)) for (size_t i = 0; i + n <= l.size(); ++i) s.insert(l.substr(i, n)); for (auto& g : s) f[g]++; }
        std::vector<std::pair<long long, std::string>> v; for (auto& [g, c] : f) v.push_back({-c, g});
        std::sort(v.begin(), v.end()); if ((long long)v.size() > k) v.resize(k);
        Index I; I.layout = Layout::Bits; I.N = C.size(); for (auto& [c, g] : v) I.keys.push_back(g); I.finalize();
        I.W = (I.keys.size() + 63) / 64; I.bits.assign(I.N * I.W, 0);
        for (size_t r = 0; r < C.size(); ++r) { auto s = C[r]; for (size_t i = 0; i + n <= s.size(); ++i) { auto it = I.kid.find(std::string(s.substr(i, n))); if (it != I.kid.end()) I.bits[r * I.W + (it->second >> 6)] |= 1ull << (it->second & 63); } }
        ix.reset(new Index(std::move(I)));
    } else if (method == "trigram") { tri.build(C);
    } else if (method != "none" && method != "litscan" && method != "multiscan") { std::cerr << "unknown method\n"; return 1; }
    double t_build = since(t); double rss1 = rss_mb(); long long heap_ret = (long long)heap() - (long long)heap0;
    if (ix) { compact = ix->compact_bytes(); ser = ix->layout == Layout::Bits ? compact : varint_bytes(ix->post); o << ",keys=" << ix->keys.size() << ",postings=" << ix->postings(); }
    if (method == "trigram") { compact = tri.postings() * 4; ser = tri.varint(); o << ",postings=" << tri.postings(); }
    o << ",t_build_s=" << t_build << ",compact_bytes=" << compact << ",serialized_varint_bytes=" << ser << ",heap_retained_bytes=" << heap_ret
      << ",rss_after_load_mb=" << rss0 << ",rss_after_build_mb=" << rss1;

    // ---------------- search ----------------
    const size_t Q = evalq.size(); std::vector<std::vector<uint32_t>> res(Q); std::vector<size_t> cand(Q, 0); std::vector<char> used(Q, 0);
    std::vector<double> lat(Q, 0), tot;
    auto verify = [&](size_t q, const std::vector<uint32_t>& ids, std::vector<uint32_t>& out) {
        out.clear(); for (uint32_t r : ids) { auto v = C[r]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), *re[q])) out.push_back(r); } };
    auto scan_all = [&](size_t q, std::vector<uint32_t>& out) {
        out.clear(); for (size_t r = 0; r < C.size(); ++r) { auto v = C[r]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), *re[q])) out.push_back((uint32_t)r); } };
    for (int rep = 0; rep < std::max(1, reps); ++rep) {
        auto t_all = clk::now();
        if (method == "multiscan") {
            std::unordered_map<std::string, uint32_t> lid; std::vector<std::vector<uint32_t>> ql(Q);
            for (size_t q = 0; q < Q; ++q) for (auto& l : lits[q]) ql[q].push_back(lid.emplace(l, (uint32_t)lid.size()).first->second);
            std::vector<std::string> L(lid.size()); for (auto& [k, v] : lid) L[v] = k;
            std::vector<std::vector<uint32_t>> lq(L.size()); for (size_t q = 0; q < Q; ++q) { std::sort(ql[q].begin(), ql[q].end()); ql[q].erase(std::unique(ql[q].begin(), ql[q].end()), ql[q].end()); for (uint32_t l : ql[q]) lq[l].push_back((uint32_t)q); }
            SuffixTrieAC T; T.add(); for (auto& l : L) T.insert(l); T.build(); size_t n = T.cbeg.size() - 1;
            std::vector<int32_t> term(n, -1); for (uint32_t i = 0; i < L.size(); ++i) { uint32_t v = 0; for (unsigned char ch : L[i]) v = T.child(v, ch); term[v] = (int32_t)i; }
            std::vector<uint32_t> olink(n, 0); for (size_t h = 1; h < T.order.size(); ++h) { uint32_t v = T.order[h]; olink[v] = term[v] >= 0 ? v : olink[T.fail[v]]; }
            std::vector<std::vector<uint32_t>> cs(Q); std::vector<uint64_t> lst(L.size(), 0), qst(Q, 0); std::vector<uint32_t> qc(Q, 0);
            for (size_t r = 0; r < C.size(); ++r) { uint32_t s = 0; uint64_t stp = r + 1;
                for (unsigned char ch : C[r]) { s = T.step(s, ch);
                    for (uint32_t y = olink[s]; y != 0; y = olink[T.fail[y]]) { uint32_t l = (uint32_t)term[y]; if (lst[l] == stp) continue; lst[l] = stp;
                        for (uint32_t q : lq[l]) { if (qst[q] != stp) { qst[q] = stp; qc[q] = 0; } if (++qc[q] == ql[q].size()) cs[q].push_back((uint32_t)r); } } } }
            for (size_t q = 0; q < Q; ++q) { std::vector<uint32_t> out;
                if (!re[q]->ok()) {} else if (!ql[q].empty()) verify(q, cs[q], out); else scan_all(q, out);
                if (rep == 0) { res[q] = out; cand[q] = ql[q].empty() ? C.size() : cs[q].size(); used[q] = !ql[q].empty(); } }
        } else for (size_t q = 0; q < Q; ++q) {
            auto tq = clk::now(); std::vector<uint32_t> ids, out; bool use = false;
            if (!re[q]->ok()) {}
            else if (method == "litscan") {
                if (!lits[q].empty()) { use = true; for (size_t r = 0; r < C.size(); ++r) { auto v = C[r]; bool ok = true;
                    for (auto& l : lits[q]) if (v.find(l) == std::string_view::npos) { ok = false; break; } if (ok) ids.push_back((uint32_t)r); } }
            } else if (method == "trigram") use = tri.candidates(lits[q], ids);
            else if (ix) { auto req = ix->required_keys(lits[q]); if (!req.empty()) { use = true; ix->candidates(req, ids); } }
            if (re[q]->ok()) { if (use) verify(q, ids, out); else scan_all(q, out); }
            double dt = since(tq);
            if (rep == 0) { res[q] = out; cand[q] = use ? ids.size() : C.size(); used[q] = use; lat[q] = dt * 1e3; } else lat[q] = std::min(lat[q], dt * 1e3);
        }
        tot.push_back(since(t_all));
    }
    std::sort(tot.begin(), tot.end()); std::vector<double> ls = lat; std::sort(ls.begin(), ls.end());
    u64 sres = 0, scand = 0, nused = 0; for (size_t q = 0; q < Q; ++q) { sres += res[q].size(); scand += cand[q]; nused += used[q]; }
    o << ",search_total_s_median=" << tot[tot.size() / 2] << ",search_total_s_min=" << tot[0] << ",search_total_s_max=" << tot.back() << ",reps=" << tot.size()
      << ",lat_p50_ms=" << (Q ? ls[Q / 2] : 0) << ",lat_p95_ms=" << (Q ? ls[(size_t)(0.95 * (Q - 1))] : 0)
      << ",sum_results=" << sres << ",sum_candidates=" << scand << ",precision=" << (scand ? (double)sres / scand : 0) << ",queries_using_index=" << nused
      << ",peak_rss_mb=" << peak_mb();

    // ---------------- truth ----------------
    if (a.count("--write-truth")) { std::ofstream f(a["--write-truth"]); for (size_t q = 0; q < Q; ++q) { f << res[q].size(); for (uint32_t r : res[q]) f << ' ' << r; f << '\n'; } }
    if (a.count("--truth")) {
        std::ifstream f(a["--truth"]); u64 fn = 0, sp = 0, qbad = 0, nq = 0;
        for (size_t q = 0; q < Q; ++q) { size_t n; if (!(f >> n)) break; std::vector<uint32_t> tr(n); for (auto& x : tr) f >> x; ++nq;
            std::vector<uint32_t> d1, d2; std::set_difference(tr.begin(), tr.end(), res[q].begin(), res[q].end(), std::back_inserter(d1));
            std::set_difference(res[q].begin(), res[q].end(), tr.begin(), tr.end(), std::back_inserter(d2)); fn += d1.size(); sp += d2.size(); qbad += (!d1.empty() || !d2.empty()); }
        o << ",verified_queries=" << nq << ",false_negatives=" << fn << ",spurious_results=" << sp << ",queries_mismatched=" << qbad;
    }
    std::cout << o.str() << std::endl;
}
