// SPDX-License-Identifier: GPL-3.0
/*
 * Output parsers for the two "hands off" flows.
 *
 * The GUI never talks to a card itself: it runs the bundled tools and reads
 * their console output. Those parsers live here so the decision logic stays
 * readable, and so a wording change in a tool shows up as "unknown" instead of
 * a wrong branch.
 */

#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace pipeline {

// "Sector KeyA KeyB" table printed by nfc-staticnested-plus / mfoc.
struct SectorTable {
    std::vector<int> known;    // sectors with at least one key
    std::vector<int> unknown;  // sectors printed as "-"
    bool             parsed = false;
};

inline std::wstring trim(const std::wstring& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r')) --b;
    return s.substr(a, b - a);
}

// Walk the "Sector KeyA KeyB" block. A row looks like
//   01     F1C4D83F16F1 F1C4D83F16F1
//   01     -            -
// Rows outside 0..15 or without two columns are ignored.
inline SectorTable parse_sector_table(const std::wstring& output) {
    SectorTable table;
    std::size_t pos = 0;
    bool        inTable = false;

    while (pos < output.size()) {
        std::size_t eol  = output.find(L'\n', pos);
        std::wstring line = output.substr(pos, eol == std::wstring::npos ? std::wstring::npos : eol - pos);
        pos               = eol == std::wstring::npos ? output.size() : eol + 1;
        line              = trim(line);

        if (line.find(L"Sector") != std::wstring::npos && line.find(L"KeyA") != std::wstring::npos) {
            inTable = true;
            continue;
        }
        if (!inTable || line.size() < 4) continue;

        // leading sector number
        int  sector = -1;
        int  digits = 0;
        while (digits < (int)line.size() && line[digits] >= L'0' && line[digits] <= L'9') {
            sector = (sector < 0 ? 0 : sector * 10) + (line[digits] - L'0');
            ++digits;
        }
        if (sector < 0 || sector > 15) {
            // table ends once a non-row shows up after we started
            if (!table.known.empty() || !table.unknown.empty()) break;
            continue;
        }

        std::wstring rest = trim(line.substr((std::size_t)digits));
        bool hasKey = rest.find_first_not_of(L"- \t") != std::wstring::npos;
        if (hasKey) {
            table.known.push_back(sector);
        } else {
            table.unknown.push_back(sector);
        }
        table.parsed = true;
    }
    return table;
}

// "UID  : 9F C8 12 E4" / "SAK  : 08"
inline std::wstring field_after(const std::wstring& output, const std::wstring& label) {
    std::size_t pos = output.find(label);
    if (pos == std::wstring::npos) return {};
    std::size_t eol  = output.find(L'\n', pos);
    std::wstring line = output.substr(pos + label.size(), eol == std::wstring::npos ? std::wstring::npos : eol - pos - label.size());
    while (!line.empty() && (line.front() == L':' || line.front() == L' ' || line.front() == L'\t')) line.erase(line.begin());
    return trim(line);
}

inline bool contains(const std::wstring& haystack, const wchar_t* needle) {
    return haystack.find(needle) != std::wstring::npos;
}

// "KeyA found, is F1C4D83F16F1."
inline std::wstring found_key(const std::wstring& output) {
    std::size_t pos = output.find(L"found, is ");
    if (pos == std::wstring::npos) return {};
    pos += 10;
    std::wstring key;
    while (pos < output.size() && key.size() < 12) {
        wchar_t c = output[pos++];
        bool hex = (c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'F') || (c >= L'a' && c <= L'f');
        if (!hex) break;
        key.push_back(c);
    }
    return key.size() == 12 ? key : std::wstring{};
}

} // namespace pipeline
