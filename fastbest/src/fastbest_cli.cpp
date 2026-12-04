// fastbest -- command-line front end.
//
//   fastbest build  --data D --train Q -o I [--c 0.1] [--keys K | --budget B] [--family best|ngram] [--gram 2]
//                   [--layout inverted|bits] [--state auto|dense|sparse] [--max-literal-len 256]
//   fastbest search --data D --index I (--regex R | --queries F) [--print] [--stats]
//   fastbest verify --data D --index I --queries F        compare every result set with a full RE2 scan
//   fastbest stats  --index I [--list]          (--list: print the keys in selection order, one per line, C-escaped)
// Exit codes: 0 ok, 1 usage error, 2 input error (bad file, bad regex, index/data mismatch), 3 verification failure.
#include <cstdio>
#include <iostream>
#include "fastbest/index.hpp"

using namespace fastbest;
static int usage() {
    std::cerr << "usage:\n"
                 "  fastbest build  --data D --train Q -o I [--c 0.1] [--keys K | --budget B] [--family best|ngram] [--gram 2]\n"
                 "                  [--layout inverted|bits] [--state auto|dense|sparse] [--max-literal-len 256]\n"
                 "  fastbest search --data D --index I (--regex R | --queries F) [--print] [--stats]\n"
                 "  fastbest verify --data D --index I --queries F\n"
                 "  fastbest stats  --index I [--list]\n";
    return 1;
}
static std::vector<std::string> read_lines(const std::string& f) {
    std::ifstream in(f); if (!in) throw std::runtime_error("cannot open " + f);
    std::vector<std::string> v; std::string l;
    while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) v.push_back(l); }
    return v;
}
int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string cmd = argv[1]; std::map<std::string, std::string> a; bool print = false, stats = false, list = false;
    for (int i = 2; i < argc; ++i) {
        std::string k = argv[i];
        if (k == "--print") { print = true; continue; }
        if (k == "--stats") { stats = true; continue; }
        if (k == "--list") { list = true; continue; }
        if (k.rfind("--", 0) != 0 && k != "-o") { std::cerr << "unexpected argument: " << k << "\n"; return usage(); }
        if (i + 1 >= argc) { std::cerr << "missing value for " << k << "\n"; return usage(); }
        a[k] = argv[++i];
    }
    auto need = [&](const char* k) -> std::string { if (!a.count(k)) throw std::invalid_argument(std::string("missing ") + k); return a[k]; };
    try {
        if (cmd == "build") {
            Corpus data = Corpus::load(need("--data")); auto train = read_lines(need("--train"));
            BuildOptions o;
            if (a.count("--c")) o.c = std::stod(a["--c"]);
            if (a.count("--keys")) o.max_keys = std::stoll(a["--keys"]);
            if (a.count("--budget")) o.budget = std::stoll(a["--budget"]);
            if (o.max_keys < -1 || o.budget < -1) throw std::invalid_argument("--keys/--budget must be >= 0");
            if (a.count("--family")) { if (a["--family"] == "best") o.family = Family::Best; else if (a["--family"] == "ngram") o.family = Family::Ngram; else throw std::invalid_argument("--family must be best or ngram"); }
            if (a.count("--gram")) o.gram = std::stoi(a["--gram"]);
            if (a.count("--layout")) { if (a["--layout"] == "inverted") o.layout = Layout::Inverted; else if (a["--layout"] == "bits") o.layout = Layout::Bits; else throw std::invalid_argument("--layout must be inverted or bits"); }
            if (a.count("--state")) { auto s = a["--state"]; o.state = s == "dense" ? StateKind::Dense : s == "sparse" ? StateKind::Sparse : s == "auto" ? StateKind::Auto : throw std::invalid_argument("--state must be auto, dense or sparse"); }
            if (a.count("--max-literal-len")) o.max_literal_len = std::stoul(a["--max-literal-len"]);
            if (o.max_keys < 0 && o.budget < 0) std::cerr << "note: neither --keys nor --budget given: selecting until no candidate has positive benefit\n";
            BuildReport R; Index ix = build_index(data, train, o, &R);
            ix.save(need("-o"));
            for (auto& w : R.warnings) std::cerr << "warning: " << w << "\n";
            std::printf("records=%zu training=%zu invalid=%zu without_literals=%zu candidates=%zu keys=%zu postings=%llu "
                        "index_bytes=%llu state=%s utility=\"%s\" exact_best=%d evals=%llu time_s=%.3f\n",
                        data.size(), R.training, R.invalid, R.without_literals, R.candidates, R.keys, R.postings,
                        ix.compact_bytes(), R.state.c_str(), R.utility.c_str(), (int)R.exact_best, R.evals, R.t["total"]);
            return 0;
        }
        if (cmd == "stats") {
            Index ix = Index::load(need("--index"));
            std::printf("layout=%s records=%llu keys=%zu postings=%llu index_bytes=%llu\n", ix.layout == Layout::Bits ? "bits" : "inverted",
                        (unsigned long long)ix.N, ix.keys.size(), ix.postings(), ix.compact_bytes());
            if (list) for (auto& k : ix.keys) {
                std::string e;
                for (unsigned char ch : k) {
                    if (ch == '\\') e += "\\\\";
                    else if (ch >= 0x20 && ch < 0x7f) e += (char)ch;
                    else { char b[5]; std::snprintf(b, sizeof b, "\\x%02x", ch); e += b; }
                }
                std::printf("%s\n", e.c_str());
            }
            return 0;
        }
        if (cmd == "search" || cmd == "verify") {
            Corpus data = Corpus::load(need("--data")); Index ix = Index::load(need("--index"), &data); Searcher S(data, ix);
            std::vector<std::string> qs = a.count("--regex") ? std::vector<std::string>{a["--regex"]} : read_lines(need("--queries"));
            int bad = 0, failed = 0;
            for (auto& q : qs) {
                auto t = clk::now(); SearchResult r = S.search(q); double dt = since(t);
                if (!r.ok) { std::cerr << "invalid regex: " << q << " (" << r.error << ")\n"; ++bad; continue; }
                if (cmd == "verify") {
                    RE2 re(q); std::vector<uint32_t> truth;
                    for (size_t i = 0; i < data.size(); ++i) { auto v = data[i]; if (RE2::PartialMatch(re2::StringPiece(v.data(), v.size()), re)) truth.push_back((uint32_t)i); }
                    if (truth != r.matches) { ++failed; std::cerr << "MISMATCH: " << q << " index=" << r.matches.size() << " scan=" << truth.size() << "\n"; }
                    continue;
                }
                if (print) for (uint32_t id : r.matches) { auto v = data[id]; std::fwrite(v.data(), 1, v.size(), stdout); std::fputc('\n', stdout); }
                if (stats || !print) std::printf("%zu matches, %zu candidates, index=%s, %.3f ms\t%s\n", r.matches.size(), r.candidates, r.used_index ? "yes" : "no", dt * 1e3, q.c_str());
            }
            if (cmd == "verify") std::printf("verified %zu queries: %d mismatches, %d invalid\n", qs.size() - bad, failed, bad);
            return failed ? 3 : bad ? 2 : 0;
        }
        return usage();
    } catch (const std::invalid_argument& e) { std::cerr << "error: " << e.what() << "\n"; return 1;
    } catch (const std::exception& e) { std::cerr << "error: " << e.what() << "\n"; return 2; }
}
