// SPDX-License-Identifier: GPL-3.0
/*
 * "关于" 对话框。
 *
 * 这是一个基于开源项目二次开发的版本，许可证要求保留上游署名，所以这里
 * 明确列出：上游 nfc-staticnested、nfc-bin 工具链、以及界面参考项目。
 */

#include "gui_about.h"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include <string>
#include <vector>

namespace {

struct Link {
    std::wstring text;
    std::wstring url;   // 空 = 占位（不可点）
    RECT         rc{};
};

struct AboutState {
    int                       hotId  = 0;
    int                       hotLink = -1;
    std::vector<Link>         links;
    RECT                 okBtn{};
    HFONT                titleFont{};
    HFONT                bodyFont{};
    std::vector<std::wstring> lines;
};

constexpr COLORREF abBg     = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF abBorder = RGB(0xD9, 0xD9, 0xD9);
constexpr COLORREF abText   = RGB(0x1A, 0x1A, 0x1A);
constexpr COLORREF abMuted  = RGB(0x60, 0x60, 0x60);
constexpr COLORREF abAccent = RGB(0x0E, 0x9A, 0x8A);

void FillR(HDC dc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

void Draw(HDC dc, const std::wstring& s, RECT r, COLORREF c, HFONT f, UINT flags) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    auto old = SelectObject(dc, f);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags);
    SelectObject(dc, old);
}

LRESULT CALLBACK AboutProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* st = reinterpret_cast<AboutState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!st) return DefWindowProcW(h, m, w, l);

    switch (m) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC         dc = BeginPaint(h, &ps);
        RECT        rc{};
        GetClientRect(h, &rc);
        FillR(dc, rc, abBg);

        // 顶部色条 + 标题
        RECT band = {0, 0, rc.right, 56};
        FillR(dc, band, RGB(0xF2, 0xFB, 0xF9));
        RECT line = {0, 55, rc.right, 56};
        FillR(dc, line, abBorder);
        Draw(dc, L"关于 NFC 密钥工具箱", {18, 0, rc.right - 18, 56}, abAccent, st->titleFont,
             DT_SINGLELINE | DT_LEFT | DT_VCENTER);

        int y = 68;
        for (const auto& text : st->lines) {
            RECT r = {18, y, rc.right - 18, st->okBtn.top - 10};
            HGDIOBJ old = SelectObject(dc, st->bodyFont);
            int     h2  = DrawTextW(dc, text.c_str(), (int)text.size(), &r,
                                    DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT);
            SelectObject(dc, old);
            Draw(dc, text, {18, y, rc.right - 18, y + h2},
                 text.rfind(L"  ", 0) == 0 ? abMuted : abText, st->bodyFont,
                 DT_LEFT | DT_TOP | DT_WORDBREAK);
            y += h2 + 8;
        }

        // 项目链接（可点击）
        int ly = y + 4;
        for (std::size_t i = 0; i < st->links.size(); ++i) {
            auto& lk = st->links[i];
            lk.rc    = {24, ly, rc.right - 24, ly + 24};
            bool live = !lk.url.empty();
            bool hot  = live && st->hotLink == (int)i;
            Draw(dc, lk.text, lk.rc, !live ? abMuted : (hot ? RGB(0x00, 0x00, 0xB0) : RGB(0x00, 0x66, 0xCC)),
                 st->bodyFont, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
            if (live) {
                // 下划线
                SIZE sz{};
                auto old = SelectObject(dc, st->bodyFont);
                GetTextExtentPoint32W(dc, lk.text.c_str(), (int)lk.text.size(), &sz);
                SelectObject(dc, old);
                RECT ul = {lk.rc.left, lk.rc.top + 20, lk.rc.left + sz.cx, lk.rc.top + 21};
                FillR(dc, ul, hot ? RGB(0x00, 0x00, 0xB0) : RGB(0x99, 0xBB, 0xEE));
            }
            ly += 26;
        }

        // 确定按钮
        bool     hot = st->hotId == 1;
        COLORREF fill = hot ? RGB(0xE5, 0xF1, 0xFB) : RGB(0xFF, 0xFF, 0xFF);
        COLORREF bd   = hot ? abAccent : RGB(0xAD, 0xAD, 0xAD);
        HBRUSH   br   = CreateSolidBrush(fill);
        HPEN     pen  = CreatePen(PS_SOLID, 1, bd);
        auto     ob = SelectObject(dc, br), op = SelectObject(dc, pen);
        RoundRect(dc, st->okBtn.left, st->okBtn.top, st->okBtn.right, st->okBtn.bottom, 8, 8);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
        DeleteObject(pen);
        Draw(dc, L"确定", st->okBtn, abText, st->bodyFont, DT_SINGLELINE | DT_CENTER | DT_VCENTER);

        EndPaint(h, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        bool  in = pt.x >= st->okBtn.left && pt.x < st->okBtn.right && pt.y >= st->okBtn.top &&
                  pt.y < st->okBtn.bottom;
        int  linkHit = -1;
        for (std::size_t i = 0; i < st->links.size(); ++i) {
            const RECT& r = st->links[i].rc;
            if (pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom) {
                linkHit = (int)i;
                break;
            }
        }
        bool changed = (in ? 1 : 0) != st->hotId || linkHit != st->hotLink;
        st->hotId   = in ? 1 : 0;
        st->hotLink = linkHit;
        if (changed) InvalidateRect(h, nullptr, FALSE);
        bool hand = in || (linkHit >= 0 && !st->links[(std::size_t)linkHit].url.empty());
        SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        for (const auto& lk : st->links) {
            if (!lk.url.empty() && pt.x >= lk.rc.left && pt.x < lk.rc.right && pt.y >= lk.rc.top &&
                pt.y < lk.rc.bottom) {
                ShellExecuteW(nullptr, L"open", lk.url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
        }
        if (pt.x >= st->okBtn.left && pt.x < st->okBtn.right && pt.y >= st->okBtn.top &&
            pt.y < st->okBtn.bottom) {
            DestroyWindow(h);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_RETURN || w == VK_ESCAPE) DestroyWindow(h);
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

} // namespace

void ShowAboutDialog(HWND owner) {
    static bool    registered = false;
    const wchar_t* cls        = L"NfcPlusAbout";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = AboutProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(abBg);
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }

    AboutState st{};
    st.titleFont = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                               L"Microsoft YaHei UI");
    st.bodyFont  = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                               L"Microsoft YaHei UI");

    st.lines = {
        L"版本：1.0.0（GUI + nfc-staticnested-plus）",
        L"",
        L"本程序是二次开发版本，不是上游原版，基于以下开源项目：",
        L"  · nfc-staticnested（RedbeanW44602，GPL-3.0）：staticnested 攻击与 libnfc 封装。"
        L"本项目在其之上增加了候选区间分片（--skip / --end）、断点续跑（progress 文件）、"
        L"候选池导出（--dump-candidates）与多扇区求交（--intersect）。",
        L"  · nfc-bin 工具链（libnfc / mfoc / mfcuk / nfc-mfclassic 等）：由上游发行包提供，"
        L"遵循各自原许可证。",
        L"  · 界面布局与文案参考 MifareOneTool（GPL-3.0）。",
        L"",
        L"许可证：GPL-3.0。完整源码随“发布版\\源码”提供，可自行编译核对。",
        L"声明：仅限对自有卡片或获得明确授权的系统做安全评估，不得用于未授权用途。",
        L"",
        L"项目主页"
    };

    // 项目地址：填上 URL 即可点击；留空显示为“待填/暂无”。
    st.links = {
        {L"B 站介绍视频：BV17wC3zXEKM", L"https://www.bilibili.com/video/BV17wC3zXEKM/", {}},
        {L"B 站作者主页：space.bilibili.com/3546940740470917", L"https://space.bilibili.com/3546940740470917", {}},
        {L"Gitee 仓库：gitee.com/KKhxr/nfc-key-toolbox", L"https://gitee.com/KKhxr/nfc-key-toolbox", {}},
        {L"GitHub 仓库：github.com/KKhxr/nfc-key-toolbox", L"https://github.com/KKhxr/nfc-key-toolbox", {}}
    };

    const int w = 760;
    const int h = 600;
    RECT      orc{};
    if (owner) GetWindowRect(owner, &orc);
    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        cls, L"关于",
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        orc.left + 120, orc.top + 120, w, h,
        owner, nullptr, GetModuleHandleW(nullptr), nullptr
    );
    SetWindowLongPtrW(dlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));

    RECT cr{};
    GetClientRect(dlg, &cr);
    st.okBtn = {cr.right - 120, cr.bottom - 54, cr.right - 24, cr.bottom - 16};

    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);

    MSG msg{};
    while (IsWindow(dlg)) {
        if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            if (!IsDialogMessageW(dlg, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        } else {
            WaitMessage();
        }
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    DeleteObject(st.titleFont);
    DeleteObject(st.bodyFont);
}
