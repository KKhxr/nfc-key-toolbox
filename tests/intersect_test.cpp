// SPDX-License-Identifier: GPL-3.0
/*
 * Unit tests for the offline candidate intersection (no reader required).
 *
 * The cases mirror what the real "multi-sector same key" workflow produces:
 * several candidate files, one shared true key, and noise lines that must be
 * ignored rather than aborting the whole run.
 */

#include <cstdio>
#include <string>
#include <vector>

#include "common/candidate_intersect.h"

namespace ci = candidate_intersect;

static int g_failed = 0;
static int g_total  = 0;

static void check(bool ok, const std::string& what) {
    ++g_total;
    if (ok) {
        std::printf("  [ok]   %s\n", what.c_str());
    } else {
        ++g_failed;
        std::printf("  [FAIL] %s\n", what.c_str());
    }
}

int main() {
    std::printf("candidate_intersect tests\n");

    // ---- parsing -----------------------------------------------------------
    check(ci::parse_key_line("F1C4D83F16F1").value() == 0xF1C4D83F16F1ull, "parse upper case");
    check(ci::parse_key_line("f1c4d83f16f1").value() == 0xF1C4D83F16F1ull, "parse lower case");
    check(ci::parse_key_line("  F1C4D83F16F1 \r").value() == 0xF1C4D83F16F1ull, "tolerate spaces/CR");
    check(!ci::parse_key_line("").has_value(), "empty line rejected");
    check(!ci::parse_key_line("F1C4D83F16").has_value(), "short line rejected");
    check(!ci::parse_key_line("F1C4D83F16F1ZZ").has_value(), "non-hex rejected");
    check(ci::format_key(0xF1C4D83F16F1ull) == "F1C4D83F16F1", "format is 12 upper hex");

    // ---- intersection ------------------------------------------------------
    using Pools = std::vector<std::vector<std::uint64_t>>;
    const std::uint64_t kTrue = 0xF1C4D83F16F1ull;

    {
        Pools p{{kTrue, 0x111111111111ull}, {0x222222222222ull, kTrue}, {kTrue}};
        auto  r = ci::intersect(p);
        check(r.size() == 1 && r[0] == kTrue, "single shared key survives three pools");
    }
    {
        // empty intersection must stay empty (report "no reuse found")
        Pools p{{0x111111111111ull}, {0x222222222222ull}};
        check(ci::intersect(p).empty(), "disjoint pools give empty intersection");
    }
    {
        // duplicates inside one pool are collapsed
        Pools p{{kTrue, kTrue, kTrue}, {kTrue}};
        auto  r = ci::intersect(p);
        check(r.size() == 1, "duplicates in one pool collapsed");
    }
    {
        Pools p{{kTrue}, {kTrue}};
        check(ci::intersect(p).size() == 1, "two identical pools intersect");
    }
    {
        check(ci::intersect({}).empty(), "no pools -> empty");
        Pools one{{kTrue, 0x111111111111ull}};
        auto  r = ci::intersect(one);
        check(r.size() == 2, "one pool is returned as is");
    }
    {
        // 64207-style large pool intersected with a singleton
        std::vector<std::uint64_t> big;
        for (std::uint64_t i = 0; i < 5000; ++i) big.push_back(0x100000000000ull + i);
        big.push_back(kTrue);
        Pools p{big, {kTrue}};
        auto  r = ci::intersect(p);
        check(r.size() == 1 && r[0] == kTrue, "large pool collapses onto singleton");
    }

    // ---- file round trip ---------------------------------------------------
    {
        const std::string a = "a.txt", b = "b.txt", out = "out.txt";
        ci::write_candidates(a, {kTrue, 0xAAAAAAAAAAAAull});
        ci::write_candidates(b, {kTrue, 0xBBBBBBBBBBBBull});
        std::size_t bad = 0;
        auto        pa  = ci::load_candidates(a, &bad);
        auto        pb  = ci::load_candidates(b, &bad);
        check(pa.size() == 2 && pb.size() == 2 && bad == 0, "files load two keys each");
        auto r = ci::intersect({pa, pb});
        check(r.size() == 1 && r[0] == kTrue, "file intersection keeps the shared key");
        check(ci::write_candidates(out, r), "write result file");
        auto back = ci::load_candidates(out);
        check(back.size() == 1 && back[0] == kTrue, "result file round trips");
        std::remove(a.c_str());
        std::remove(b.c_str());
        std::remove(out.c_str());
    }

    std::printf("%d/%d checks passed.\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
