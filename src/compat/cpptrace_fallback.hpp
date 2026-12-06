// SPDX-License-Identifier: GPL-3.0
/*
 * Copyright (C) 2026-present, RedbeanW.
 * This file is part of the NFC++ open source project.
 */

#pragma once

// [Plus] Minimal stand-in for cpptrace, used only when the build environment
// cannot build cpptrace (no network for its CMake dependencies). It keeps the
// exact macro / call shape used by main.cpp, so the sources stay identical;
// only the stack trace dump is replaced by a short notice.
//
// Enable it with -DNFCPLUS_NO_CPPTRACE=1.

#include <print>

namespace cpptrace {

struct FallbackException {
    void print() const {
        std::println(
            "[Plus] This build has no stacktrace support "
            "(built with NFCPLUS_NO_CPPTRACE)."
        );
    }
};

inline FallbackException from_current_exception() {
    return {};
}

} // namespace cpptrace

#define CPPTRACE_TRY try
#define CPPTRACE_CATCH(...) catch (__VA_ARGS__)
