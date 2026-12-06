// SPDX-License-Identifier: GPL-3.0
#include "gui_process.h"

#include <cstring>
#include <vector>

namespace {

constexpr UINT WM_APP_TERM_OUT = WM_APP + 1;
constexpr UINT WM_APP_JOB_DONE = WM_APP + 2;

// The bundled tools are 32-bit MinGW builds and print GBK; the Plus executable
// prints UTF-8. Try UTF-8 first and fall back to the ANSI code page.
std::wstring Decode(const char* data, size_t size) {
    if (size == 0) return {};

    int wide = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, data, static_cast<int>(size), nullptr, 0
    );
    if (wide > 0) {
        std::wstring out(static_cast<size_t>(wide), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(size), out.data(), wide);
        return out;
    }

    wide = MultiByteToWideChar(CP_ACP, 0, data, static_cast<int>(size), nullptr, 0);
    if (wide <= 0) return {};
    std::wstring out(static_cast<size_t>(wide), L'\0');
    MultiByteToWideChar(CP_ACP, 0, data, static_cast<int>(size), out.data(), wide);
    return out;
}

// Normalise a decoded line to exactly one CRLF, so the read-only edit control
// renders one line break per source line (the tools already emit CRLF).
std::wstring ToCrlf(const std::wstring& line) {
    std::wstring out = line;
    while (!out.empty() && (out.back() == L'\n' || out.back() == L'\r')) {
        out.pop_back();
    }
    for (auto& c : out) {
        if (c == L'\n') c = L' ';
    }
    out.append(L"\r\n");
    return out;
}

} // namespace

ProcessJob::~ProcessJob() {
    Stop();
    if (m_reader.joinable()) m_reader.detach();
}

bool ProcessJob::Start(
    HWND                notify,
    const std::wstring& exe,
    const std::wstring& args,
    const std::wstring& workDir
) {
    if (m_running.load()) return false;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength        = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) return false;
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb          = sizeof(si);
    si.dwFlags     = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput  = writeEnd;
    si.hStdError   = writeEnd;
    si.hStdInput   = nullptr;

    PROCESS_INFORMATION pi{};

    std::wstring cmd = L"\"" + exe + L"\"";
    if (!args.empty()) cmd += L" " + args;

    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    BOOL ok = CreateProcessW(
        exe.c_str(),
        cmdBuf.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        workDir.empty() ? nullptr : workDir.c_str(),
        &si,
        &pi
    );
    CloseHandle(writeEnd);

    if (!ok) {
        CloseHandle(readEnd);
        return false;
    }

    m_notify        = notify;
    m_proc          = pi.hProcess;
    m_pid           = pi.dwProcessId;
    m_running.store(true);
    m_stopRequested.store(false);
    if (pi.hThread) CloseHandle(pi.hThread);

    if (m_reader.joinable()) m_reader.detach();
    m_reader = std::thread(&ProcessJob::ReaderLoop, this, readEnd, m_proc);
    return true;
}

void ProcessJob::Stop() {
    m_stopRequested.store(true);
    if (m_proc && m_running.load()) {
        TerminateProcess(m_proc, 1);
    }
}

void ProcessJob::ReaderLoop(HANDLE readEnd, HANDLE proc) {
    std::string pending;
    char        buf[4096];

    for (;;) {
        DWORD got = 0;
        BOOL  ok  = ReadFile(readEnd, buf, sizeof(buf), &got, nullptr);
        if (!ok || got == 0) break;

        pending.append(buf, got);

        // Emit complete lines, keep the tail for the next read.
        size_t nl;
        while ((nl = pending.find('\n')) != std::string::npos) {
            auto line = Decode(pending.data(), nl + 1);
            pending.erase(0, nl + 1);
            auto* text = new std::wstring(ToCrlf(line));
            if (m_notify) PostMessageW(m_notify, WM_APP_TERM_OUT, 0, reinterpret_cast<LPARAM>(text));
            else delete text;
        }
    }

    if (!pending.empty()) {
        auto* text = new std::wstring(ToCrlf(Decode(pending.data(), pending.size())));
        if (m_notify) PostMessageW(m_notify, WM_APP_TERM_OUT, 0, reinterpret_cast<LPARAM>(text));
        else delete text;
    }

    CloseHandle(readEnd);

    DWORD exitCode = 0;
    WaitForSingleObject(proc, INFINITE);
    GetExitCodeProcess(proc, &exitCode);
    CloseHandle(proc);
    m_proc = nullptr;
    m_running.store(false);

    if (m_notify) {
        PostMessageW(m_notify, WM_APP_JOB_DONE, static_cast<WPARAM>(exitCode), 0);
    }
}
