// random regex generator shared by the tests
std::string gen_regex(std::mt19937_64& g, int depth) {
    static const std::vector<std::string> atoms = {"a", "b", "A", "1", " ", "ab", "ba", "aA", "\\.", ".", "[ab]", "[^a]", "\\d", "\\w", "\\s",
                                                   "(?i:a)", "(?i:ab)", "(?i:1a)", "\\b", "^", "$", "\\x61", "[a]", "(?:)"};
    static const std::vector<std::string> quants = {"", "", "", "*", "+", "?", "{2}", "{1,3}", "{0,2}", "{2,}"};
    std::string s; int terms = 1 + g() % 4;
    for (int i = 0; i < terms; ++i) {
        std::string t;
        if (depth < 3 && g() % 5 == 0) t = std::string(g() % 2 ? "(" : "(?:") + gen_regex(g, depth + 1) + ")";
        else t = atoms[g() % atoms.size()];
        const std::string& q = quants[g() % quants.size()];
        if (!q.empty() && t != "^" && t != "$" && t != "\\b") t = (t.size() > 1 && t[0] != '(' && t[0] != '[' && t[0] != '\\') ? "(?:" + t + ")" + q : t + q;
        s += t;
    }
    if (depth < 2 && g() % 6 == 0) s += "|" + gen_regex(g, depth + 1);
    return s;
}
