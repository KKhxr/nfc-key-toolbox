// SPDX-License-Identifier: GPL-3.0
#include "gui_hex.h"

#include <commdlg.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

struct HexState {
    HWND        hwnd{};
    HWND        edit{};
    HWND        btnOpen{};
    HWND        btnSave{};
    HFONT       font{};
    std::wstring path;
};

HexState g_hex;

std::vector<unsigned char> ReadFileBytes(const std::wstring& path) {
    std::vector<unsigned char> out;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    DWORD size = GetFileSize(h, nullptr);
    out.resize(size);
    DWORD read = 0;
    ReadFile(h, out.data(), size, &read, nullptr);
    CloseHandle(h);
    out.resize(read);
    return out;
}

std::wstring Render(const std::vector<unsigned char>& bytes) {
    std::wstring out;
    wchar_t      line[256];
    for (size_t off = 0; off < bytes.size(); off += 16) {
        size_t count = bytes.size() - off < 16 ? bytes.size() - off : 16;
        swprintf(line, 256, L"%08zX  ", off);
        out += line;
        for (size_t i = 0; i < 16; ++i) {
            if (i < count) swprintf(line, 256, L"%02X ", bytes[off + i]);
            else out += L"   ";
            if (i < count) out += line;
        }
        out += L" |";
        for (size_t i = 0; i < count; ++i) {
            unsigned char c = bytes[off + i];
            out += (c >= 32 && c < 127) ? (wchar_t)c : L'.';
        }
        out += L"|\r\n";
    }
    return out;
}

int HexVal(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

bool Parse(const std::wstring& text, std::vector<unsigned char>& out) {
    out.clear();
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl  = text.find(L'\n', pos);
        auto   end = (nl == std::wstring::npos) ? text.size() : nl;
        std::wstring line = text.substr(pos, end - pos);
        pos = end + 1;

        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        if (line.empty()) continue;

        // drop the ascii column
        auto bar = line.find(L'|');
        if (bar != std::wstring::npos) line = line.substr(0, bar);

        // tokens: offset then bytes
        size_t i = 0;
        bool   first = true;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == L' ' || line[i] == L'\t')) ++i;
            size_t start = i;
            while (i < line.size() && line[i] != L' ' && line[i] != L'\t') ++i;
            if (i == start) continue;
            std::wstring token = line.substr(start, i - start);
            if (first) {
                first = false;
                continue;
            }
            if (token.size() != 2) return false;
            int hi = HexVal(token[0]);
            int lo = HexVal(token[1]);
            if (hi < 0 || lo < 0) return false;
            out.push_back((unsigned char)((hi << 4) | lo));
        }
    }
    return !out.empty();
}

std::wstring PickFile(HWND owner, const wchar_t* title) {
    wchar_t        buf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = owner;
    ofn.lpstrFilter = L"MiFare Dump (*.mfd)\0*.mfd\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = buf;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrTitle  = title;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) return buf;
    return L"";
}

void LoadInto(const std::wstring& path) {
    auto bytes = ReadFileBytes(path);
    if (bytes.empty()) {
        MessageBoxW(g_hex.hwnd, L"无法读取文件（为空或不存在）。", L"Hex 编辑器", MB_ICONERROR);
        return;
    }
    g_hex.path = path;
    auto text  = Render(bytes);
    SetWindowTextW(g_hex.edit, text.c_str());
    SetWindowTextW(g_hex.hwnd, (L"Hex 编辑器 — " + path).c_str());
}

void SaveFrom() {
    int len = GetWindowTextLengthW(g_hex.edit);
    std::wstring text(len + 1, L'\0');
    GetWindowTextW(g_hex.edit, text.data(), len + 1);
    text.resize(len);

    std::vector<unsigned char> bytes;
    if (!Parse(text, bytes)) {
        MessageBoxW(g_hex.hwnd, L"解析失败：请保持每行 16 个字节的格式。", L"Hex 编辑器", MB_ICONERROR);
        return;
    }
    HANDLE h = CreateFileW(g_hex.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hex.hwnd, L"无法写入文件。", L"Hex 编辑器", MB_ICONERROR);
        return;
    }
    DWORD written = 0;
    WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(h);

    wchar_t msg[160];
    swprintf(msg, 160, L"已保存 %zu 字节到：\n%s", bytes.size(), g_hex.path.c_str());
    MessageBoxW(g_hex.hwnd, msg, L"Hex 编辑器", MB_ICONINFORMATION);
}

LRESULT CALLBACK HexProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_hex.hwnd = hwnd;
        g_hex.edit = CreateWindowExW(
            WS_EX_CLIENTEDGE,
            L"EDIT",
            L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL
                | ES_AUTOHSCROLL | WS_TABSTOP,
            10, 10, 60, 60, hwnd, (HMENU)1, nullptr, nullptr
        );
        SendMessageW(g_hex.edit, WM_SETFONT, (WPARAM)g_hex.font, TRUE);
        g_hex.btnOpen = CreateWindowExW(
            0, L"BUTTON", L"打开...", WS_CHILD | WS_VISIBLE, 10, 10, 90, 30, hwnd, (HMENU)2, nullptr, nullptr
        );
        g_hex.btnSave = CreateWindowExW(
            0, L"BUTTON", L"保存", WS_CHILD | WS_VISIBLE, 110, 10, 90, 30, hwnd, (HMENU)3, nullptr, nullptr
        );
        SendMessageW(g_hex.btnOpen, WM_SETFONT, (WPARAM)g_hex.font, TRUE);
        SendMessageW(g_hex.btnSave, WM_SETFONT, (WPARAM)g_hex.font, TRUE);
        return 0;

    case WM_SIZE: {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        MoveWindow(g_hex.edit, 10, 48, rc.right - 20, rc.bottom - 58, TRUE);
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case 2: {
            auto p = PickFile(hwnd, L"打开 mfd 文件");
            if (!p.empty()) LoadInto(p);
            return 0;
        }
        case 3:
            if (g_hex.path.empty()) {
                MessageBoxW(hwnd, L"请先打开一个文件。", L"Hex 编辑器", MB_ICONINFORMATION);
                return 0;
            }
            SaveFrom();
            return 0;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

void ShowHexEditorWindow(HWND owner, HFONT uiFont, const std::wstring& initialFile) {
    static bool registered = false;
    const wchar_t* cls = L"NfcPlusHex";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = HexProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }
    g_hex.font = uiFont;
    g_hex.path.clear();

    HWND h = CreateWindowExW(
        0,
        cls,
        L"Hex 编辑器",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        900,
        640,
        owner,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr
    );
    ShowWindow(h, SW_SHOW);
    if (!initialFile.empty()) LoadInto(initialFile);
}
