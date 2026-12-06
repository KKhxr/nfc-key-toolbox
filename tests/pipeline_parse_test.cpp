// SPDX-License-Identifier: GPL-3.0
/*
 * Parser tests for the two "hands off" flows, using real tool output captured
 * from a PN532 + MIFARE Classic 1K card (no reader needed to run this test).
 */

#include <cstdio>
#include <string>

#include "gui/gui_pipeline.h"

static int g_failed = 0;
static int g_total  = 0;

static void check(bool ok, const std::string& what) {
    ++g_total;
    std::printf(ok ? "  [ok]   %s\n" : "  [FAIL] %s\n", what.c_str());
    if (!ok) ++g_failed;
}

int main() {
    // ---- real capture: sectors 1..4 share one key, rest default ------------
    const std::wstring scan =
        L"NFC device opened: pn532_uart:COM5\n"
        L"ISO14443A-compatible tag selected:\n"
        L"    ATQA : 04 00\n"
        L"    UID  : FC 72 45 06\n"
        L"    SAK  : 08\n"
        L"Auto detected: Mifare Classic 1K\n";

    const std::wstring tableOut =
        L"Testing 4 default keys...\n"
        L"Sector KeyA         KeyB\n"
        L"00     FFFFFFFFFFFF FFFFFFFFFFFF\n"
        L"01     -            -\n"
        L"02     -            -\n"
        L"03     -            -\n"
        L"04     -            -\n"
        L"05     FFFFFFFFFFFF FFFFFFFFFFFF\n"
        L"15     FFFFFFFFFFFF FFFFFFFFFFFF\n";

    check(pipeline::field_after(scan, L"UID") == L"FC 72 45 06", "parse UID");
    check(pipeline::field_after(scan, L"SAK") == L"08", "parse SAK");
    check(pipeline::contains(scan, L"Mifare Classic 1K"), "recognise card type");

    auto t = pipeline::parse_sector_table(tableOut);
    check(t.parsed, "sector table parsed");
    check(t.unknown.size() == 4, "four unknown sectors");
    check(!t.unknown.empty() && t.unknown[0] == 1 && t.unknown[3] == 4, "unknown sectors are 1..4");
    check(t.known.size() == 3, "three known sectors in this excerpt");

    // ---- "全部已开" 的那张卡 ------------------------------------------------
    const std::wstring allOpen =
        L"Sector KeyA         KeyB\n"
        L"00     F1C4D83F16F1 F1C4D83F16F1\n"
        L"01     F1C4D83F16F1 F1C4D83F16F1\n";
    auto t2 = pipeline::parse_sector_table(allOpen);
    check(t2.parsed && t2.unknown.empty() && t2.known.size() == 2, "all-open card has no unknown sectors");

    // ---- 找到密钥 ----------------------------------------------------------
    const std::wstring found =
        L"Found 6 candidate keys.\n"
        L"KeyA found, is FFFFFFFFFFFF. (6 keys tested)\n"
        L"Key chain:\n"
        L"* F1C4D83F16F1\n";
    check(pipeline::found_key(found) == L"FFFFFFFFFFFF", "found_key parses the default key hit");
    check(pipeline::found_key(L"KeyA found, is F1C4D83F16F1. (1 keys tested)\n") == L"F1C4D83F16F1",
          "found_key parses a real hit");

    const std::wstring miss = L"Testing keys... (64207/64207) 5.50 keys/s\n[结束] 退出码 1\n";
    check(pipeline::found_key(miss).empty(), "no false positive when nothing was found");

    // ---- 无卡片 / 无设备 ---------------------------------------------------
    check(pipeline::contains(L"No device found.\n", L"No device found"), "detect missing device");
    check(pipeline::field_after(L"NFC device opened: pn532_uart:COM5\n", L"UID").empty(), "no UID when no tag");

    std::printf("%d/%d checks passed.\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
