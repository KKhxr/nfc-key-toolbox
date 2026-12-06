// SPDX-License-Identifier: GPL-3.0
/*
 * Offline candidate-pool intersection for the "multi-sector same key" case.
 *
 * A static-nested attack on one sector yields a candidate key pool. When the
 * same key is reused on several sectors, each sector gives an independent
 * pool, and the true key is the only one present in all of them. This header
 * keeps that set logic (plus file IO) away from the crypto code so it can be
 * unit tested without any reader.
 */

#pragma once

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace candidate_intersect {

// Parse one line of an ASCII hex key ("F1C4D83F16F1", case insensitive).
// Returns std::nullopt for blank / malformed lines so a hand-edited file does
// not abort the whole intersection.
inline std::optional<std::uint64_t> parse_key_line(const std::string& raw) {
    std::string s;
    for (char c : raw) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        s.push_back(c);
    }
    if (s.size() != 12) return std::nullopt;
    std::uint64_t v = 0;
    for (char c : s) {
        int d;
        if (c >= '0' && c <= '9') {
            d = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            d = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            d = c - 'A' + 10;
        } else {
            return std::nullopt;
        }
        v = (v << 4) | static_cast<std::uint64_t>(d);
    }
    return v;
}

// Load one candidate file. Missing / unreadable files come back empty, which
// makes the caller report "empty intersection" instead of silently passing.
inline std::vector<std::uint64_t> load_candidates(const std::string& path, std::size_t* bad_lines = nullptr) {
    std::vector<std::uint64_t> out;
    std::ifstream              ifs(path);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        if (auto v = parse_key_line(line)) {
            out.push_back(*v);
        } else if (bad_lines) {
            ++*bad_lines;
        }
    }
    return out;
}

// Intersection of N pools. Duplicates inside one pool are ignored, and the
// result keeps the order of the first pool so the output is reproducible.
inline std::vector<std::uint64_t> intersect(const std::vector<std::vector<std::uint64_t>>& pools) {
    if (pools.empty()) return {};
    if (pools.size() == 1) {
        std::set<std::uint64_t>   once;
        std::vector<std::uint64_t> only;
        for (auto v : pools.front()) {
            if (once.insert(v).second) only.push_back(v);
        }
        return only;
    }
    std::set<std::uint64_t> others;
    for (std::size_t i = 1; i < pools.size(); ++i) {
        others.insert(pools[i].begin(), pools[i].end());
    }

    std::vector<std::uint64_t> out;
    std::set<std::uint64_t>    seen;
    for (auto v : pools.front()) {
        if (!seen.insert(v).second) continue;      // duplicate in first pool
        if (others.count(v) == 0) continue;        // missing from another pool
        bool in_all = true;
        for (std::size_t i = 1; i < pools.size() && in_all; ++i) {
            in_all = std::find(pools[i].begin(), pools[i].end(), v) != pools[i].end();
        }
        if (in_all) out.push_back(v);
    }
    return out;
}

inline std::string format_key(std::uint64_t key) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%012llX", static_cast<unsigned long long>(key));
    return buf;
}

inline bool write_candidates(const std::string& path, const std::vector<std::uint64_t>& keys) {
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs) return false;
    for (auto k : keys) ofs << format_key(k) << '\n';
    return true;
}

} // namespace candidate_intersect
