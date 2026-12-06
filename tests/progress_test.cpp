// SPDX-License-Identifier: GPL-3.0
/*
 * Copyright (C) 2026-present, RedbeanW.
 * This file is part of the NFC++ open source project.
 *
 * [Plus] Hardware-free checks for the candidate slicing / resume logic.
 * The NFC and Crypto1 code paths are not exercised: this program only verifies
 * the arithmetic behind `--skip` / `--end` and the progress file protocol.
 */

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "common/candidate_progress.h"

using namespace nfcpp;
using namespace nfcpp::candidate_progress;

namespace {

int failures = 0;
int checks   = 0;

void check(bool condition, const std::string& what) {
    ++checks;
    if (condition) {
        std::printf("  [ok]   %s\n", what.c_str());
    } else {
        ++failures;
        std::printf("  [FAIL] %s\n", what.c_str());
    }
}

std::string temp_dir() {
    auto dir = std::filesystem::current_path() / "plus-selftest-tmp";
    std::filesystem::create_directories(dir);
    return dir.string();
}

// Simulates the online verification loop of static_nested.cpp: it verifies the
// candidates of [begin, end) and checkpoints every `save_interval` candidates,
// exactly like the worker thread does.
struct SimResult {
    std::vector<std::size_t> tested; // global candidate index, in order
    std::optional<std::uint64_t> key;
};

SimResult simulate(
    const std::string&           progress_file,
    std::size_t                  begin,
    std::size_t                  end,
    std::size_t                  stop_after, // interrupt after N candidates
    const std::optional<std::size_t>& key_at
) {
    SimResult result;
    for (auto index = begin; index < end; ++index) {
        if (result.tested.size() >= stop_after) {
            break; // power failure / Ctrl+C
        }
        result.tested.push_back(index);

        if (key_at && index == *key_at) {
            result.key = index;
            // The key is found: the checkpoint is not needed anymore.
            remove(progress_file);
            return result;
        }

        auto verified = index - begin + 1;
        if (verified % save_interval == 0) {
            save(progress_file, begin + verified);
        }
    }

    // Whole range verified: the checkpoint is not needed anymore.
    if (begin + result.tested.size() >= end && !progress_file.empty()) {
        remove(progress_file);
    }
    return result;
}

} // namespace

int main() {
    const auto dir = temp_dir();

    std::printf("== progress file naming ==\n");
    check(
        filename(0, mifare::MifareKey::A) == "progress_0_a.txt",
        "sector 0 key A -> progress_0_a.txt"
    );
    check(
        filename(7, mifare::MifareKey::B) == "progress_7_b.txt",
        "sector 7 key B -> progress_7_b.txt"
    );

    std::printf("== progress file round trip ==\n");
    auto file = dir + "/" + filename(1, mifare::MifareKey::A);
    remove(file);
    check(!load(file).has_value(), "missing file -> no progress");
    check(save(file, 250), "save(250) succeeds");
    check(load(file) == std::size_t{250}, "load() returns 250");
    check(save(file, 350), "overwrite with 350 succeeds");
    check(load(file) == std::size_t{350}, "load() returns overwritten value");
    remove(file);
    check(!load(file).has_value(), "removed file -> no progress");
    check(!std::filesystem::exists(file + ".tmp"), "no temporary file is left");

    {
        std::FILE* f = std::fopen(file.c_str(), "wb");
        std::fputs("not-a-number\n", f);
        std::fclose(f);
        check(!load(file).has_value(), "garbage content -> no progress");
        std::remove(file.c_str());
    }
    {
        std::FILE* f = std::fopen(file.c_str(), "wb");
        std::fputs("  73934  \n", f);
        std::fclose(f);
        check(load(file) == std::size_t{73934}, "surrounding spaces tolerated");
        std::remove(file.c_str());
    }

    std::printf("== --skip / --fresh / progress precedence ==\n");
    using enum BeginSource;
    check(
        resolve_begin(0, false, false, std::nullopt).source == FirstCandidate,
        "no file, no --skip -> first candidate"
    );
    check(
        resolve_begin(0, false, false, std::size_t{250}).begin == 250
            && resolve_begin(0, false, false, std::size_t{250}).source
                   == Progress,
        "recorded 250 -> resume at 250"
    );
    check(
        resolve_begin(100, true, false, std::size_t{250}).begin == 100,
        "--skip 100 wins over recorded 250"
    );
    check(
        resolve_begin(100, true, false, std::size_t{250}).source == ExplicitSkip,
        "--skip source reported as explicit"
    );
    check(
        resolve_begin(0, false, true, std::size_t{250}).begin == 0,
        "--fresh ignores recorded 250"
    );
    check(
        resolve_begin(0, false, true, std::size_t{250}).source == FreshStart,
        "--fresh source reported as fresh"
    );
    check(
        resolve_begin(0, false, false, std::size_t{0}).source == FirstCandidate,
        "recorded 0 -> first candidate"
    );

    std::printf("== range clamping (--skip / --end) ==\n");
    {
        auto r = clamp_range(0, std::numeric_limits<std::size_t>::max(), 73934);
        check(r.begin == 0 && r.end == 73934, "no --end -> whole pool");
        check(r.size() == 73934, "whole pool size");

        r = clamp_range(17500, 35000, 73934);
        check(r.begin == 17500 && r.end == 35000, "shard [17500, 35000)");
        check(r.size() == 17500, "shard size 17500");

        r = clamp_range(70000, std::numeric_limits<std::size_t>::max(), 73934);
        check(r.begin == 70000 && r.end == 73934, "last shard is clamped");

        r = clamp_range(80000, std::numeric_limits<std::size_t>::max(), 73934);
        check(r.begin == 73934 && r.size() == 0, "begin past the pool -> empty");

        r = clamp_range(500, 400, 73934);
        check(r.begin == 500 && r.size() == 0, "end before begin -> empty");
    }

    std::printf("== interruption and resume ==\n");
    {
        auto pfile = dir + "/" + filename(2, mifare::MifareKey::A);
        remove(pfile);

        // Run 1: 73934 candidates, interrupted after 250 verified ones.
        auto run1 = simulate(pfile, 0, 73934, 250, std::nullopt);
        check(run1.tested.size() == 250, "run 1 verified 250 candidates");
        check(load(pfile) == std::size_t{200}, "checkpoint written every 100");

        // Run 2: resumes from the checkpoint.
        auto recorded = load(pfile);
        auto begin    = resolve_begin(0, false, false, recorded).begin;
        check(begin == 200, "resume starts at the checkpoint");

        auto key_at = std::optional<std::size_t>{5000};
        auto run2   = simulate(pfile, begin, 73934, 1000000, key_at);
        check(run2.key.has_value() && *run2.key == 5000, "run 2 finds the key");

        std::set<std::size_t> verified(run1.tested.begin(), run1.tested.end());
        verified.insert(run2.tested.begin(), run2.tested.end());
        check(
            verified.size() == 5001 && *verified.begin() == 0
                && *verified.rbegin() == 5000,
            "every candidate before the key was verified at least once"
        );
        check(
            run1.tested.size() + run2.tested.size() - verified.size()
                < save_interval,
            "at most one checkpoint interval is repeated"
        );
        check(!load(pfile).has_value(), "progress file removed after the key");
    }

    std::printf("== completing the whole range removes the checkpoint ==\n");
    {
        auto pfile = dir + "/" + filename(3, mifare::MifareKey::B);
        remove(pfile);
        auto run = simulate(pfile, 0, 1000, 1000000, std::nullopt);
        check(run.tested.size() == 1000, "all candidates verified");
        check(!load(pfile).has_value(), "checkpoint removed when exhausted");
    }

    std::printf("== four way sharding covers the pool exactly once ==\n");
    {
        constexpr std::size_t total = 70000;
        struct Shard {
            std::size_t skip;
            std::size_t end;
        };
        const std::vector<Shard> shards = {
            {0, 17500},
            {17500, 35000},
            {35000, 52500},
            {52500, std::numeric_limits<std::size_t>::max()},
        };

        std::vector<std::size_t> covered;
        bool                    contiguous = true;
        for (auto shard : shards) {
            auto r = clamp_range(shard.skip, shard.end, total);
            for (auto i = r.begin; i < r.end; ++i) {
                covered.push_back(i);
            }
            contiguous = contiguous && r.begin == shard.skip;
        }

        check(covered.size() == total, "the four shards cover 70000 candidates");
        check(
            std::ranges::is_sorted(covered)
                && std::ranges::adjacent_find(covered) == covered.end(),
            "shards do not overlap and stay ordered"
        );
        check(contiguous, "each shard starts at its requested offset");
    }

    std::printf("\n%d/%d checks passed.\n", checks - failures, checks);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return failures == 0 ? 0 : 1;
}
