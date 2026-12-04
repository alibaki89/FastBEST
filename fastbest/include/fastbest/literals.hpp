// fastbest/literals.hpp -- sound extraction of mandatory literals from a regular expression.
//
// required_literals(re) returns byte strings L_1..L_k such that every string matched by `re` contains every L_i.
// An index may therefore discard any record that lacks one of them (no false negatives).
//
// The analysis walks RE2's own parse tree (the tree RE2 matches with), so it agrees with RE2 on syntax, escapes,
// flags and Unicode. Each node n gets
//     exact(n): n matches exactly one string s(n)             (or "not exact")
//     req(n)  : strings contained in every string n matches
// by structural induction (proof in docs/ALGORITHM.md, Theorem 4):
//     literal / single-rune class without case folding  -> exact
//     zero-width assertions (^ $ \b \B \A \z) and ()       -> exact ""   (they consume nothing)
//     concat   -> adjacent exact children are joined into one literal; others contribute req
//     capture  -> child;  x+ and x{m,n} with m >= 1 -> req(x) plus s(x) if exact
//     x*, x?, x{0,n}, alternation, ., classes, case-folded literals -> nothing (conservative)
// Anything not understood contributes nothing, which is always sound (fewer literals = weaker filter).
#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "re2/re2.h"
#include "re2/regexp.h"
#include "util/utf.h"

namespace fastbest {

namespace detail {
struct LitInfo { bool exact = false; std::string s; std::vector<std::string> req; };

inline void append_rune(std::string& out, re2::Rune r, bool latin1) {
    if (latin1) { out.push_back((char)(unsigned char)r); return; }
    char buf[re2::UTFmax]; int n = re2::runetochar(buf, &r); out.append(buf, n);
}
// A rune is case-invariant if folding cannot change it. Conservative: only ASCII non-letters count as invariant.
inline bool fold_invariant(re2::Rune r) { return r < 128 && !((r >= 'a' && r <= 'z') || (r >= 'A' && r <= 'Z')); }

inline LitInfo walk(re2::Regexp* re, int depth) {
    LitInfo I;
    if (depth > 1000) return I;                                            // pathological nesting: give up (sound)
    const bool fold = re->parse_flags() & re2::Regexp::FoldCase;
    const bool latin1 = re->parse_flags() & re2::Regexp::Latin1;
    switch (re->op()) {
        case re2::kRegexpEmptyMatch:
        case re2::kRegexpBeginLine: case re2::kRegexpEndLine:
        case re2::kRegexpBeginText: case re2::kRegexpEndText:
        case re2::kRegexpWordBoundary: case re2::kRegexpNoWordBoundary:
            I.exact = true; return I;                                      // matches only the empty string
        case re2::kRegexpLiteral:
            if (fold && !fold_invariant(re->rune())) return I;
            I.exact = true; append_rune(I.s, re->rune(), latin1); return I;
        case re2::kRegexpLiteralString: {
            // a folded literal string is split at case-variant runes: the invariant runs are required
            std::string run; bool all = true;
            for (int i = 0; i < re->nrunes(); ++i) {
                re2::Rune r = re->runes()[i];
                if (fold && !fold_invariant(r)) { all = false; if (!run.empty()) I.req.push_back(run); run.clear(); }
                else append_rune(run, r, latin1);
            }
            if (all) { I.exact = true; I.s = run; } else if (!run.empty()) I.req.push_back(run);
            return I;
        }
        case re2::kRegexpCharClass: {
            re2::CharClass* cc = re->cc();
            if (cc->size() == 1) { I.exact = true; append_rune(I.s, cc->begin()->lo, latin1); }
            return I;
        }
        case re2::kRegexpCapture:
            return walk(re->sub()[0], depth + 1);
        case re2::kRegexpConcat: {
            std::string run; bool all = true;
            for (int i = 0; i < re->nsub(); ++i) {
                LitInfo c = walk(re->sub()[i], depth + 1);
                if (c.exact) { run += c.s; continue; }
                all = false;
                if (!run.empty()) I.req.push_back(run);
                run.clear();
                I.req.insert(I.req.end(), c.req.begin(), c.req.end());
            }
            if (all) { I.exact = true; I.s = run; } else if (!run.empty()) I.req.push_back(run);
            return I;
        }
        case re2::kRegexpPlus: {
            LitInfo c = walk(re->sub()[0], depth + 1);
            I.req = c.req; if (c.exact && !c.s.empty()) I.req.push_back(c.s);
            return I;
        }
        case re2::kRegexpRepeat: {
            if (re->min() < 1) return I;
            LitInfo c = walk(re->sub()[0], depth + 1);
            if (re->min() == 1 && re->max() == 1) return c;
            I.req = c.req; if (c.exact && !c.s.empty()) I.req.push_back(c.s);
            return I;
        }
        default:  // NoMatch, Alternate, Star, Quest, AnyChar, AnyByte, HaveMatch: nothing required (sound)
            return I;
    }
}
}  // namespace detail

// Mandatory literals of a compiled RE2 (empty if none can be derived; then a full scan is required).
// Literals that are substrings of other returned literals are dropped (they add no filtering power).
inline std::vector<std::string> required_literals(const RE2& re) {
    std::vector<std::string> out;
    if (!re.ok() || re.Regexp() == nullptr) return out;
    detail::LitInfo I = detail::walk(re.Regexp(), 0);
    if (I.exact) I.req.push_back(I.s);
    std::sort(I.req.begin(), I.req.end(), [](const std::string& a, const std::string& b) { return a.size() != b.size() ? a.size() > b.size() : a < b; });
    for (auto& l : I.req) {
        if (l.empty()) continue;
        bool redundant = false;
        for (auto& k : out) if (k.find(l) != std::string::npos) { redundant = true; break; }
        if (!redundant) out.push_back(l);
    }
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace fastbest
