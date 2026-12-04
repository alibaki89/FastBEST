// fastbest/corpus.hpp -- a line-oriented corpus held in one buffer. Record i is line i (without its '\n').
#pragma once
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fastbest {
struct Corpus {
    std::string buf;                 // all records, each terminated by '\n'
    std::vector<uint64_t> off;       // off[i] = start of record i; off[N] = buf.size()
    size_t size() const { return off.empty() ? 0 : off.size() - 1; }
    std::string_view operator[](size_t i) const { return std::string_view(buf.data() + off[i], off[i + 1] - off[i] - 1); }
    uint64_t bytes() const { return buf.size(); }

    static Corpus from_lines(const std::vector<std::string>& lines) {
        Corpus c; c.off.push_back(0);
        for (auto& l : lines) {
            if (l.find('\n') != std::string::npos) throw std::invalid_argument("record contains a newline");
            c.buf += l; c.buf.push_back('\n'); c.off.push_back(c.buf.size());
        }
        c.check(); return c;
    }
    // Reads a file of '\n'-separated records. A final record without '\n' is accepted. Any byte except '\n' may occur.
    static Corpus load(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open data file: " + path);
        Corpus c; in.seekg(0, std::ios::end); std::streamoff n = in.tellg(); in.seekg(0);
        if (n < 0) throw std::runtime_error("cannot size data file: " + path);
        c.buf.resize((size_t)n);
        if (n > 0 && !in.read(&c.buf[0], n)) throw std::runtime_error("cannot read data file: " + path);
        if (!c.buf.empty() && c.buf.back() != '\n') c.buf.push_back('\n');
        c.off.push_back(0);
        for (size_t i = 0; i < c.buf.size(); ++i) if (c.buf[i] == '\n') c.off.push_back(i + 1);
        c.check(); return c;
    }
    void check() const {
        if (size() == 0) throw std::invalid_argument("corpus is empty");
        if (size() >= UINT32_MAX) throw std::invalid_argument("corpus has 2^32-1 or more records; record ids are 32-bit");
    }
    // 64-bit FNV-1a over the buffer, mixed with the record count: detects an index used with other data.
    uint64_t fingerprint() const {
        uint64_t h = 1469598103934665603ull;
        const unsigned char* p = (const unsigned char*)buf.data(); size_t n = buf.size(), i = 0;
        for (; i + 8 <= n; i += 8) { uint64_t w; std::memcpy(&w, p + i, 8); h = (h ^ w) * 1099511628211ull; h ^= h >> 29; }
        for (; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
        return h ^ (size() * 0x9E3779B97F4A7C15ull);
    }
};
}  // namespace fastbest
