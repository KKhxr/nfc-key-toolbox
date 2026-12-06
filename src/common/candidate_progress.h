// SPDX-License-Identifier: GPL-3.0
/*
 * Copyright (C) 2026-present, RedbeanW.
 * This file is part of the NFC++ open source project.
 */

#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>

#include "types.h"

// [Plus] Candidate range sharding and crash-safe progress persistence.
//
// Nothing in this file touches the candidate generation or the Crypto1 code: it
// only decides which slice of the recovered candidate pool has to be verified
// online, and remembers how far the previous run got.
namespace nfcpp::candidate_progress {

// Verify this many candidates between two writes of the progress file.
inline constexpr std::size_t save_interval = 100;

// The progress file is named after the attacked sector and key type, so that a
// single run can keep one checkpoint per (sector, key type) pair.
inline std::string filename(std::uint8_t sector, mifare::MifareKey type) {
    return std::format(
        "progress_{}_{}.txt",
        static_cast<unsigned>(sector),
        type == mifare::MifareKey::A ? "a" : "b"
    );
}

// Write the global index of the next candidate to verify.
//
// The value is written to a temporary file first and then renamed over the
// target, so an interruption can never leave a truncated number behind.
inline bool save(const std::string& file, std::size_t next_candidate) {
    if (file.empty()) {
        return false;
    }

    auto tmp = file + ".tmp";
    {
        std::ofstream ofs(tmp, std::ios::trunc);
        if (!ofs) {
            return false;
        }
        ofs << next_candidate << '\n';
        if (!ofs) {
            return false;
        }
    }

    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

// Read the global index of the next candidate to verify.
inline std::optional<std::size_t> load(const std::string& file) {
    if (file.empty()) {
        return std::nullopt;
    }

    std::ifstream ifs(file);
    if (!ifs) {
        return std::nullopt;
    }

    std::string line;
    if (!std::getline(ifs, line)) {
        return std::nullopt;
    }

    auto first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return std::nullopt;
    }
    auto last = line.find_last_not_of(" \t\r\n");
    auto text = line.substr(first, last - first + 1);

    std::size_t value{};
    auto [ptr, ec] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || ptr != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

inline void remove(const std::string& file) {
    if (file.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::remove(file, ec);
}

// Half-open candidate range [begin, end) clamped onto the pool size.
struct Range {
    std::size_t begin;
    std::size_t end;

    constexpr std::size_t size() const {
        return end - begin;
    }
};

inline Range clamp_range(
    std::size_t begin,
    std::size_t end,
    std::size_t total
) {
    auto clamped_begin = std::min(begin, total);
    auto clamped_end   = std::min(end, total);
    if (clamped_end < clamped_begin) {
        clamped_end = clamped_begin;
    }
    return {clamped_begin, clamped_end};
}

// Where the online verification of this run starts.
enum class BeginSource {
    FirstCandidate, // Nothing recorded, nothing requested.
    Progress,       // Resumed from the progress file.
    ExplicitSkip,   // `--skip` was given, the progress file is ignored.
    FreshStart,     // `--fresh` was given, the progress file is discarded.
};

struct BeginDecision {
    std::size_t begin;
    BeginSource source;
};

// An explicit `--skip` wins over the progress file, `--fresh` discards it.
inline BeginDecision resolve_begin(
    std::size_t                       skip,
    bool                              skip_explicit,
    bool                              fresh,
    const std::optional<std::size_t>& recorded
) {
    if (fresh) {
        return {skip, BeginSource::FreshStart};
    }
    if (skip_explicit) {
        return {skip, BeginSource::ExplicitSkip};
    }
    if (recorded && *recorded > 0) {
        return {*recorded, BeginSource::Progress};
    }
    return {skip, BeginSource::FirstCandidate};
}

} // namespace nfcpp::candidate_progress
