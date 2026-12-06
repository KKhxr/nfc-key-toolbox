// SPDX-License-Identifier: GPL-3.0
/*
 * Copyright (C) 2026-present, RedbeanW.
 * This file is part of the NFC++ open source project.
 */

#include <charconv>
#include <print>
#include <string>

#include <argparse/argparse.hpp>
#ifdef NFCPLUS_NO_CPPTRACE
#    include "compat/cpptrace_fallback.hpp"
#else
#    include <cpptrace/from_current.hpp>
#endif
#include <nfcpp/nfc.hpp>

#include "common/candidate_intersect.h"
#include "pwn_host.h"

#include "utility.h"

#ifdef _WIN32
// [Plus] The progress / resume messages are UTF-8, so switch the console code
// page. Declared by hand to keep <windows.h> out of the nfcpp headers.
extern "C" __declspec(dllimport) int __stdcall
SetConsoleOutputCP(unsigned int code_page);
extern "C" __declspec(dllimport) int __stdcall
SetConsoleCP(unsigned int code_page);
#endif

using namespace nfcpp;
using namespace nfcpp::mifare;

auto load_args(int argc, char* argv[]) {
    argparse::ArgumentParser program("nfc-staticnested-plus", "0.2.0");

    InputArguments args;

    program.add_argument("-c", "--connstring")
        .default_value("")
        .store_into(args.connstring)
        .help("Specify the device's connstring.");
    program.add_argument("-m", "--mifare-classic")
        .default_value("auto")
        .choices("auto", "mini", "1k", "2k", "4k")
        .help("Specify the card type so that we know the sector structure.");
    program.add_argument("--force-detect-distance")
        .default_value(false)
        .implicit_value(true)
        .store_into(args.force_detect_distance)
        .help("Disable optimization for the Nt_1 = 0x009080A2 tag.");
    program.add_argument("--dump-keys")
        .store_into(args.dump_keys)
        .help("Dump all valid keys to a text file.");
    program.add_argument("-d", "--dump")
        .store_into(args.dump)
        .help("Dump the full card into a binary file.");
    program.add_argument("--no-default-keys")
        .default_value(false)
        .implicit_value(true)
        .store_into(args.no_default_keys)
        .help("Only test the keys specified by the user.");
    program.add_argument("-k", "--key")
        .append()
        .scan<'X', std::uint64_t>()
        .help("Add a key to the default key test list.");
    program.add_argument("--target-sector")
        .help("Specify the target sector; the dump function may fail.")
        .scan<'i', std::uint8_t>();
    program.add_argument("--target-key-type")
        .choices("a", "b")
        .help("Specify the target key type.");

    // [Plus] Candidate range / resume support.
    program.add_argument("-s", "--skip")
        .metavar("N")
        .help(
            "[Plus] Skip the first N candidate keys and start the online "
            "verification at candidate N+1. Default: 0 (original behavior)."
        );
    program.add_argument("-e", "--end")
        .metavar("N")
        .help(
            "[Plus] Only verify the candidate range (skip, N]. Use it to split "
            "a huge candidate pool between several readers. "
            "Default: until the end of the pool."
        );
    program.add_argument("--fresh")
        .default_value(false)
        .implicit_value(true)
        .help(
            "[Plus] Ignore and remove progress_<sector>_<keytype>.txt, starting "
            "from the first candidate."
        );

    program.add_argument("--dump-candidates")
        .default_value(std::string{})
        .help(
            "[Plus] Write the recovered candidate pool (one 12-hex key per "
            "line) to this file, so several sectors that share one key can be "
            "intersected offline."
        );

    program.add_argument("--intersect")
        .default_value(std::string{})
        .help(
            "[Plus] Offline mode: comma separated candidate files produced by "
            "--dump-candidates. Prints the keys present in every file and "
            "writes them to --out. No device is opened."
        );
    program.add_argument("--out")
        .default_value(std::string{})
        .help("[Plus] Output file for --intersect.");

    program.add_description(
        "Staticnested attack implemented in libnfc world. "
    );
    program.add_epilog(
        "Bug report: https://github.com/Redbeanw44602/nfc-staticnested/issues"
    );

    program.parse_args(argc, argv);

    // [Plus] Offline intersection: pure file work, no device is opened. This is
    // the "multi-sector same key" step that runs after each sector's attack
    // dumped its candidate pool.
    if (auto files = program.get<std::string>("--intersect"); !files.empty()) {
        std::vector<std::string>             paths;
        std::vector<std::vector<std::uint64_t>> pools;
        std::string                          item;
        for (std::size_t i = 0; i <= files.size(); ++i) {
            if (i == files.size() || files[i] == ',') {
                if (!item.empty()) {
                    paths.push_back(item);
                    pools.push_back(candidate_intersect::load_candidates(item));
                    std::println(
                        "[Plus] {}: {} candidates",
                        item,
                        pools.back().size()
                    );
                    item.clear();
                }
            } else if (files[i] != ' ') {
                item.push_back(files[i]);
            }
        }
        if (pools.size() < 2) {
            std::println("[Plus] --intersect needs at least two candidate files.");
            std::exit(2);
        }
        auto result = candidate_intersect::intersect(pools);
        if (result.empty()) {
            std::println("[Plus] 未发现复用密钥：{} 个候选池没有交集。", pools.size());
            std::exit(1);
        }
        std::println("[Plus] Intersection: {} key(s)", result.size());
        for (auto k : result) {
            std::println("  {}", candidate_intersect::format_key(k));
        }
        if (auto out = program.get<std::string>("--out"); !out.empty()) {
            if (candidate_intersect::write_candidates(out, result)) {
                std::println("[Plus] Written to {}.", out);
            } else {
                std::println("[Plus] Cannot write {}.", out);
                std::exit(3);
            }
        }
        std::exit(0);
    }

    auto type      = program.get<std::string>("-m");
    args.type      = type == "mini" ? MifareCard::ClassicMini
                   : type == "1k"   ? MifareCard::Classic1K
                   : type == "2k"   ? MifareCard::Classic2K
                   : type == "4k"   ? MifareCard::Classic4K
                                    : MifareCard::NotSpecified;
    args.user_keys = program.get<std::vector<std::uint64_t>>("-k");
    if (program.is_used("--target-sector")) {
        args.target_sector = program.get<std::uint8_t>("--target-sector");
    }
    if (program.is_used("--target-key-type")) {
        auto target_key_type = program.get<std::string>("--target-key-type");
        args.target_key_type =
            target_key_type == "a" ? MifareKey::A : MifareKey::B;
    }

    // [Plus] Parse the candidate range options by hand so that a bad value
    // yields the usual error message instead of a parser exception.
    auto parse_count = [&program](const std::string& name) -> std::size_t {
        auto        text = program.get<std::string>(name);
        std::size_t value{};
        auto [ptr, ec] =
            std::from_chars(text.data(), text.data() + text.size(), value);
        if (ec != std::errc{} || ptr != text.data() + text.size()) {
            throw std::runtime_error(
                "Invalid candidate index for " + name + ": '" + text + "'."
            );
        }
        return value;
    };

    args.skip_explicit = program.is_used("-s");
    args.skip          = args.skip_explicit ? parse_count("-s") : 0;
    if (program.is_used("-e")) {
        args.end = parse_count("-e");
    }
    args.fresh = program.get<bool>("--fresh");
    args.dump_candidates = program.get<std::string>("--dump-candidates");

    if (args.end && *args.end <= args.skip) {
        throw std::runtime_error(
            "--end must be greater than --skip (the tested range is "
            "(skip, end])."
        );
    }

    for (auto key : args.user_keys) {
        if (key > (1ull << 48)) {
            throw std::runtime_error(
                "The input key must be 48 bits, for example: A1A2A3A4A5A6."
            );
        }
    }

    if (args.target_key_type.has_value() != args.target_sector.has_value()) {
        throw std::runtime_error(
            "--target-sector and --target-key-type must be provided together."
        );
    }

    return args;
}

int main(int argc, char* argv[]) CPPTRACE_TRY {
#ifdef _WIN32
    // [Plus] UTF-8 console so that the Chinese progress messages are readable.
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    auto args = load_args(argc, argv);

    // Start libnfc lifecycle
    NfcContext context;

    auto hack_ctx = reinterpret_cast<libhack::nfc_context*>(context.get());

    // We do not want to scan for new devices in nfc_open.
    hack_ctx->allow_autoscan = false;

    auto device = context.open_device(args.connstring);
    if (!device && args.connstring.empty()) {
        std::println("Scanning device...");

        // Re-enable it.
        hack_ctx->allow_autoscan       = true;
        hack_ctx->allow_intrusive_scan = true;

        auto connstrings = context.list_devices();
        if (connstrings.empty()) {
            throw std::runtime_error("No device found.");
        }
        // TODO: Libc++ does not yet support C++23 std::views::enumerate
        for (auto i : std::views::iota(0uz, connstrings.size())) {
            std::println("{} {}", i == 0 ? "*" : "-", connstrings[i]);
        }
        args.connstring = connstrings[0];
        std::println(
            "You can use '--connstring \"{}\"' or add it to libnfc.conf to "
            "avoid duplicated scanning.",
            args.connstring
        );
        device = context.open_device(args.connstring);
    }
    if (!device) {
        throw std::runtime_error("Failed to open device!");
    }

    std::println("NFC device opened: {}", device->get_name());

    auto initiator = device->as_initiator();

    // Enter raw mode
    device->set_property(NP_EASY_FRAMING, false);
    device->set_property(NP_HANDLE_CRC, false);
    device->set_property(NP_HANDLE_PARITY, false);

    // Run pwn host.
    PwnHost host(*initiator, args);

    host.run();

    return 0;
}
CPPTRACE_CATCH(const NfcException& e) {
    std::println("{}\n", e.what());
    cpptrace::from_current_exception().print();
    std::println("\n    [Note from the developer]\n");
    std::println(
        "Stacktrace generation doesn't necessarily mean there's a "
        "bug in the software. More often, it's just a way to help "
        "locate the problem. If you're sure there's a bug, please "
        "open an issue on GitHub."
    );
    return 1;
}
catch (const std::runtime_error& e) {
    // std::runtime_error is expected, so no stacktrace is provided.
    std::println("{}", e.what());
    return 1;
}
catch (...) {
    // It is impossible to throw other exceptions;
    // Otherwise, it would be a serious error and be handled by the operating
    // system (generating a coredump).
    throw;
}
