// SPDX-License-Identifier: GPL-3.0
/*
 * Child process runner: one job at a time, stdout+stderr merged, output posted
 * to the GUI thread as UTF-8/GBK decoded lines.
 */

#pragma once

#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

class ProcessJob {
public:
    ~ProcessJob();

    bool Start(
        HWND               notify,
        const std::wstring& exe,
        const std::wstring& args,
        const std::wstring& workDir
    );

    void Stop();

    bool Running() const { return m_running.load(std::memory_order_acquire); }

private:
    void ReaderLoop(HANDLE readEnd, HANDLE proc);

    HWND              m_notify{};
    HANDLE            m_proc{};
    std::thread       m_reader;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_stopRequested{false};
    DWORD             m_pid{};
};
