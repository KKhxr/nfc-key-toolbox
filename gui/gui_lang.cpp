// SPDX-License-Identifier: GPL-3.0
// 首次启动的语言选择窗口（自绘，两选一）。
#include "gui_lang.h"
#include <windowsx.h>

namespace {

constexpr COLORREF kBg      = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF kBand    = RGB(0xF7, 0xF7, 0xF7);
constexpr COLORREF kBorder  = RGB(0xD9, 0xD9, 0xD9);
constexpr COLORREF kTitle   = RGB(0x22, 0x22, 0x22);
constexpr COLORREF kSub     = RGB(0x66, 0x66, 0x66);
constexpr COLORREF kAccent  = RGB(0x00, 0x66, 0xCC);

struct State {
    HFONT      titleFont{};
    HFONT      bodyFont{};
    RECT       zhBtn{};
    RECT       enBtn{};
    int        hotId  = 0;
    bool       done   = false;
    Lang       result = Lang::Zh;
};

void FillR(HDC dc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

void Frame(HDC dc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FrameRect(dc, &r, b);
    DeleteObject(b);
}

void DrawText2(HDC dc, const wchar_t* s, RECT r, COLORREF color, HFONT f, UINT flags) {
    auto old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, s, -1, &r, flags);
    SelectObject(dc, old);
}

void PaintButton(HDC dc, const RECT& r, const wchar_t* text, const wchar_t* sub, bool hot) {
    FillR(dc, r, hot ? RGB(0xEA, 0xF3, 0xFD) : RGB(0xFF, 0xFF, 0xFF));
    Frame(dc, r, hot ? kAccent : kBorder);
    if (hot) {
        RECT inner = {r.left + 1, r.top + 1, r.right - 1, r.bottom - 1};
        Frame(dc, inner, hot ? kAccent : kBorder);
    }
    RECT t = {r.left, r.top + 10, r.right, r.top + 40};
    DrawText2(dc, text, t, kTitle, nullptr, DT_SINGLELINE | DT_CENTER | DT_TOP);
    if (sub && *sub) {
        RECT s2 = {r.left, r.top + 42, r.right, r.bottom - 6};
        DrawText2(dc, sub, s2, kSub, nullptr, DT_SINGLELINE | DT_CENTER | DT_TOP);
    }
}

constexpr int kClientW = 520;
constexpr int kClientH = 300;

LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto* st = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC         dc = BeginPaint(h, &ps);
        RECT        rc{};
        GetClientRect(h, &rc);

        HDC     mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        auto    old = SelectObject(mem, bmp);
        RECT    all{0, 0, rc.right, rc.bottom};
        FillR(mem, all, kBg);
        RECT band = {0, 0, rc.right, 48};
        FillR(mem, band, kBand);
        FillR(mem, RECT{0, 48, rc.right, 49}, kBorder);

        DrawText2(mem, L"选择语言  /  Choose your language", RECT{20, 0, rc.right - 20, 48}, kTitle,
                  st->titleFont, DT_SINGLELINE | DT_VCENTER);
        DrawText2(mem, L"首次启动需要选择界面语言，之后可在“软件设置”里更改。",
                  RECT{20, 66, rc.right - 20, 88}, kSub, st->bodyFont, DT_SINGLELINE | DT_LEFT);
        DrawText2(mem, L"Pick the UI language. You can change it later in Settings.",
                  RECT{20, 88, rc.right - 20, 110}, kSub, st->bodyFont, DT_SINGLELINE | DT_LEFT);

        PaintButton(mem, st->zhBtn, L"简体中文", L"Chinese", st->hotId == 1);
        PaintButton(mem, st->enBtn, L"English", L"English", st->hotId == 2);

        DrawText2(mem, L"选好后点语言按钮即可继续 / Click a language to continue.",
                  RECT{20, rc.bottom - 44, rc.right - 20, rc.bottom - 16}, kSub, st->bodyFont,
                  DT_SINGLELINE | DT_LEFT);

        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int   hit = 0;
        if (pt.x >= st->zhBtn.left && pt.x < st->zhBtn.right && pt.y >= st->zhBtn.top && pt.y < st->zhBtn.bottom) hit = 1;
        if (pt.x >= st->enBtn.left && pt.x < st->enBtn.right && pt.y >= st->enBtn.top && pt.y < st->enBtn.bottom) hit = 2;
        if (hit != st->hotId) {
            st->hotId = hit;
            InvalidateRect(h, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, hit ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_LBUTTONDOWN: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (pt.x >= st->zhBtn.left && pt.x < st->zhBtn.right && pt.y >= st->zhBtn.top && pt.y < st->zhBtn.bottom) {
            st->result = Lang::Zh;
            st->done   = true;
            DestroyWindow(h);
            return 0;
        }
        if (pt.x >= st->enBtn.left && pt.x < st->enBtn.right && pt.y >= st->enBtn.top && pt.y < st->enBtn.bottom) {
            st->result = Lang::En;
            st->done   = true;
            DestroyWindow(h);
            return 0;
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(h);
        return 0;

    case WM_NCDESTROY:
        if (st) {
            if (st->titleFont) DeleteObject(st->titleFont);
            if (st->bodyFont) DeleteObject(st->bodyFont);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

} // namespace

bool ShowLanguageDialog(HWND owner, Lang& out) {
    static bool    registered = false;
    const wchar_t* cls        = L"NfcPlusLanguage";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = Proc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(kBg);
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }

    State st{};
    st.titleFont = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    st.bodyFont  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    RECT ow{};
    if (owner && IsWindow(owner)) GetWindowRect(owner, &ow);
    int x = ow.left + (ow.right - ow.left - kClientW) / 2;
    int y = ow.top + (ow.bottom - ow.top - kClientH) / 2;
    if (!owner || !IsWindow(owner)) {
        x = (GetSystemMetrics(SM_CXSCREEN) - kClientW) / 2;
        y = (GetSystemMetrics(SM_CYSCREEN) - kClientH) / 2;
    }

    HWND h = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, cls, L"Language / 语言", WS_POPUP | WS_CAPTION | WS_SYSMENU,
        x, y, kClientW + 16, kClientH + 39, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
    );
    if (!h) return false;

    st.zhBtn = {40, 130, 240, 230};
    st.enBtn = {280, 130, 480, 230};
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));

    if (owner && IsWindow(owner)) EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);

    MSG msg{};
    while (IsWindow(h)) {
        if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        } else {
            WaitMessage();
        }
    }
    if (owner && IsWindow(owner)) EnableWindow(owner, TRUE);

    if (st.done) {
        out = st.result;
        return true;
    }
    return false;
}
