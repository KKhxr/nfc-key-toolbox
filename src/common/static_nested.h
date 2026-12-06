// SPDX-License-Identifier: GPL-3.0
/*
 * Copyright (C) 2026-present, RedbeanW.
 * This file is part of the NFC++ open source project.
 */

#pragma once

#include <limits>

#include "common/mifare_initiator.h"

#include "types.h"

namespace nfcpp::static_nested {

// [Plus] Describes which part of the recovered candidate pool has to be tested
// online, and where the progress has to be persisted.
//
// The candidate pool recovered from the static nonce is randomly ordered but
// fully materialized in memory, so a simple index range is enough to split the
// work between several processes (one reader each) or to resume after a power
// failure.
struct CandidateRange {
    // Index of the first candidate to test (0-based).
    std::size_t begin = 0;

    // Index one past the last candidate to test (exclusive). `npos` means
    // "until the end of the candidate pool".
    std::size_t end = std::numeric_limits<std::size_t>::max();

    // Progress file to update every 100 verified candidates. The content is a
    // single line holding the global index of the next candidate to test, so
    // resuming never repeats an already verified candidate. An empty path
    // disables the persistence (original behavior).
    std::string progress_file;

    // [Plus] Optional path: dump the recovered candidate pool (one 12-hex key
    // per line, in verification order) so several sectors can be intersected
    // offline. Empty path disables the dump.
    std::string dump_candidates;
};

StaticNestedResult execute(
    mifare::MifareClassicInitiator& mf_initiator,
    const ISO14443ACard&            card,
    std::uint8_t                    block,
    mifare::MifareKey               key_type,
    std::uint64_t                   key,
    std::uint8_t                    target_block,
    mifare::MifareKey               target_key_type,
    bool                            force_detect_distance = false,
    CandidateRange                  range                  = {}
);

} // namespace nfcpp::static_nested
