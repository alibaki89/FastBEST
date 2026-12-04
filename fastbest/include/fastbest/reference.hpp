// fastbest/reference.hpp -- a deliberately naive BEST, written from the definitions, for testing only.
// It shares no data structures with core.hpp: substring counts by std::string::find, an explicit
// query x record coverage matrix, and full recomputation of every benefit in every round.
#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "fastbest/core.hpp"

namespace fastbest::reference {
inline unsigned long long occurrences(const std::string& text, const std::string& pat) {
    unsigned long long c = 0; for (size_t p = text.find(pat); p != std::string::npos; p = text.find(pat, p + 1)) ++c; return c;
}
struct Instance { std::vector<std::string> cand; std::vector<std::vector<int>> Qg; std::vector<std::vector<int>> Pg; std::vector<int> Rc; };

inline Instance best_candidates(const std::vector<std::vector<std::string>>& ql, const std::vector<std::string>& data, double c) {
    const long long T = (long long)(c * (double)data.size());
    std::vector<std::string> cand;
    for (auto& lits : ql) for (auto& l : lits) for (size_t i = 0; i < l.size(); ++i)
        for (size_t j = i + 1; j <= l.size(); ++j) {                       // shortest prefix of the suffix l[i..] with count <= T
            std::string s = l.substr(i, j - i); unsigned long long n = 0; for (auto& r : data) n += occurrences(r, s);
            if ((long long)n <= T) { cand.push_back(s); break; }
        }
    std::sort(cand.begin(), cand.end()); cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
    Instance I; I.cand = cand;
    std::vector<char> inRc(data.size(), 0);
    I.Pg.resize(cand.size()); I.Qg.resize(cand.size());
    for (size_t g = 0; g < cand.size(); ++g) {
        for (size_t r = 0; r < data.size(); ++r) if (data[r].find(cand[g]) != std::string::npos) { I.Pg[g].push_back((int)r); inRc[r] = 1; }
        for (size_t q = 0; q < ql.size(); ++q) for (auto& l : ql[q]) if (l.find(cand[g]) != std::string::npos) { I.Qg[g].push_back((int)q); break; }
    }
    for (size_t r = 0; r < data.size(); ++r) if (inRc[r]) I.Rc.push_back((int)r);
    return I;
}
// Greedy exactly as defined: every round, every candidate's benefit over the explicit coverage matrix.
inline std::vector<uint32_t> greedy(const Instance& I, size_t Q, size_t N, const Params& pr) {
    std::vector<std::vector<char>> covered(Q, std::vector<char>(N, 0));
    std::vector<char> in(I.cand.size(), 0); std::vector<uint32_t> order; unsigned long long used = 0;
    while ((long long)order.size() < pr.K) {
        long double best = 0; long bi = -1;
        for (size_t g = 0; g < I.cand.size(); ++g) {
            if (in[g]) continue;
            std::vector<char> has(N, 0); for (int r : I.Pg[g]) has[r] = 1;
            unsigned long long b = 0;
            for (int q : I.Qg[g]) for (int r : I.Rc) if (!has[r] && !covered[q][r]) ++b;
            if (b == 0) continue;
            unsigned long long cost = I.Pg[g].size(); if (used + cost > pr.B) continue;
            long double u = utility(b, cost, pr.ratio); if (u > best) { best = u; bi = (long)g; }
        }
        if (bi < 0) break;
        in[bi] = 1; order.push_back((uint32_t)bi); used += I.Pg[bi].size();
        std::vector<char> has(N, 0); for (int r : I.Pg[bi]) has[r] = 1;
        for (int q : I.Qg[bi]) for (int r : I.Rc) if (!has[r]) covered[q][r] = 1;
    }
    return order;
}
}  // namespace fastbest::reference
