// SPDX-License-Identifier: GPL-3.0
/*
 * Modal risk-confirmation dialog used by destructive / long-running modes.
 *
 * Deliberately self-drawn (the app has no visual-style manifest, so
 * TaskDialogIndirect is unavailable) and deliberately blocking: the caller
 * only continues when the user presses the confirm button. There is no
 * keyboard shortcut that bypasses it and no auto-confirm path.
 */

#include "gui_confirm.h"

#include <windows.h>
#include <windowsx.h>

#include <string>
#include <vector>

namespace {

struct ConfirmState {
    const wchar_t*       title = L"";
    std::vector<std::wstring> sections;   // 每段：标题行 + 正文
    std::wstring         checkbox;        // 空 = 不显示
    std::wstring         confirmLabel    = L"我已确认，继续";
    std::wstring         cancelLabel     = L"取消";
    bool                 checked = false;
    int                  hotId   = 0;
    bool                 confirmed = false;
    HFONT                titleFont{};
    HFONT                bodyFont{};
    RECT                 confirmBtn{};
    RECT                 cancelBtn{};
    RECT                 checkBox{};
};

constexpr COLORREF cfgBg      = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF cfgBorder  = RGB(0xD9, 0xD9, 0xD9);
constexpr COLORREF cfgText    = RGB(0x1A, 0x1A, 0x1A);
constexpr COLORREF cfgMuted   = RGB(0x60, 0x60, 0x60);
constexpr COLORREF cfgAccent  = RGB(0xC0, 0x30, 0x18);
constexpr COLORREF cfgBlue    = RGB(0x00, 0x00, 0xEE);

void FillR(HDC dc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

void FrameR(HDC dc, const RECT& r, COLORREF c) {
    HPEN   p = CreatePen(PS_SOLID, 1, c);
    auto   ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    auto   op = SelectObject(dc, p);
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(p);
}

void Draw(HDC dc, const std::wstring& s, RECT r, COLORREF c, HFONT f, UINT flags) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    auto old = SelectObject(dc, f);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

void Button(HDC dc, const RECT& r, const wchar_t* text, bool primary, bool hot, HFONT font) {
    COLORREF fill   = primary ? RGB(0xC0, 0x30, 0x18) : (hot ? RGB(0xE5, 0xF1, 0xFB) : RGB(0xFF, 0xFF, 0xFF));
    COLORREF border = primary ? fill : (hot ? RGB(0x00, 0x00, 0xEE) : RGB(0xAD, 0xAD, 0xAD));
    HBRUSH   br     = CreateSolidBrush(fill);
    HPEN     pen    = CreatePen(PS_SOLID, 1, border);
    auto     ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, 8, 8);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
    Draw(dc, text, r, primary ? RGB(0xFF, 0xFF, 0xFF) : cfgText, font,
         DT_SINGLELINE | DT_CENTER | DT_VCENTER);
}

int HitTest(ConfirmState& st, POINT pt) {
    auto in = [&](const RECT& r) { return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom; };
    if (in(st.confirmBtn)) return 1;
    if (in(st.cancelBtn)) return 2;
    if (!st.checkbox.empty() && in(st.checkBox)) return 3;
    return 0;
}

LRESULT CALLBACK ConfirmProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* st = reinterpret_cast<ConfirmState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!st) return DefWindowProcW(h, m, w, l);

    switch (m) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC         dc = BeginPaint(h, &ps);
        RECT        rc{};
        GetClientRect(h, &rc);
        FillR(dc, rc, cfgBg);

        // 顶部标题条
        RECT head = {0, 0, rc.right, 46};
        FillR(dc, head, RGB(0xFD, 0xF3, 0xF1));
        RECT headLine = {0, 45, rc.right, 46};
        FillR(dc, headLine, RGB(0xF0, 0xC8, 0xC0));
        Draw(dc, st->title, {16, 0, rc.right - 16, 46}, cfgAccent, st->titleFont,
             DT_SINGLELINE | DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

        // 正文：每段 = 标题行 + 换行正文
        int y = 58;
        for (const auto& sec : st->sections) {
            RECT r = {18, y, rc.right - 18, st->confirmBtn.top - 6};
            HGDIOBJ oldFont = SelectObject(dc, st->bodyFont);
            int  h2 = DrawTextW(dc, sec.c_str(), (int)sec.size(), &r,
                                DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT);
            SelectObject(dc, oldFont);
            Draw(dc, sec, {18, y, rc.right - 18, y + h2}, cfgText, st->bodyFont,
                 DT_LEFT | DT_TOP | DT_WORDBREAK);
            y += h2 + 10;
        }

        // 复选框
        if (!st->checkbox.empty()) {
            RECT box = {18, st->checkBox.top + 3, 34, st->checkBox.top + 19};
            FillR(dc, box, RGB(0xFF, 0xFF, 0xFF));
            FrameR(dc, box, RGB(0xAD, 0xAD, 0xAD));
            if (st->checked) {
                HPEN p   = CreatePen(PS_SOLID, 2, cfgBlue);
                auto op  = SelectObject(dc, p);
                MoveToEx(dc, box.left + 3, box.top + 8, nullptr);
                LineTo(dc, box.left + 7, box.bottom - 4);
                LineTo(dc, box.right - 3, box.top + 4);
                SelectObject(dc, op);
                DeleteObject(p);
            }
            Draw(dc, st->checkbox, {40, st->checkBox.top, rc.right - 20, st->checkBox.bottom}, cfgMuted,
                 st->bodyFont, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
        }

        Button(dc, st->confirmBtn, st->confirmLabel.c_str(), true, st->hotId == 1, st->bodyFont);
        Button(dc, st->cancelBtn, st->cancelLabel.c_str(), false, st->hotId == 2, st->bodyFont);
        EndPaint(h, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int   hit = HitTest(*st, pt);
        if (hit != st->hotId) {
            st->hotId = hit;
            InvalidateRect(h, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        SetCursor(LoadCursorW(nullptr, hit ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        st->hotId = 0;
        InvalidateRect(h, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int   hit = HitTest(*st, pt);
        if (hit == 3) {
            st->checked = !st->checked;
            InvalidateRect(h, nullptr, FALSE);
        } else if (hit == 1) {
            st->confirmed = true;
            DestroyWindow(h);
        } else if (hit == 2) {
            st->confirmed = false;
            DestroyWindow(h);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (w == VK_RETURN) {  // 回车等同「取消」，避免顺手确认
            st->confirmed = false;
            DestroyWindow(h);
        } else if (w == VK_ESCAPE) {
            st->confirmed = false;
            DestroyWindow(h);
        }
        return 0;

    case WM_CLOSE:
        st->confirmed = false;
        DestroyWindow(h);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

} // namespace

bool ShowRiskConfirm(
    HWND                       owner,
    const wchar_t*             title,
    const std::vector<std::wstring>& sections,
    const wchar_t*             checkbox,
    bool*                      checkboxValue,
    const wchar_t*             confirmLabel,
    const wchar_t*             cancelLabel
) {
    static bool    registered = false;
    const wchar_t* cls        = L"NfcPlusRiskConfirm";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = ConfirmProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(cfgBg);
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }

    ConfirmState st{};
    st.title    = title;
    st.sections = sections;
    st.checkbox = checkbox ? checkbox : L"";
    st.confirmLabel = confirmLabel ? confirmLabel : L"我已确认，继续";
    st.cancelLabel  = cancelLabel ? cancelLabel : L"取消";
    st.checked  = checkboxValue ? *checkboxValue : false;
    st.titleFont = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                               L"Microsoft YaHei UI");
    st.bodyFont  = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                               L"Microsoft YaHei UI");

    const int w = 720;
    const int h = 560;
    RECT      orc{};
    GetWindowRect(owner, &orc);
    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        cls, title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        orc.left + (orc.right - orc.left - w) / 2,
        orc.top + (orc.bottom - orc.top - h) / 2,
        w, h, owner, nullptr, GetModuleHandleW(nullptr), nullptr
    );
    SetWindowLongPtrW(dlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));
    {
        RECT cr{};
        GetClientRect(dlg, &cr);
        {
            // 按文字宽度自适应，避免英文按钮被截断
            HDC  dc = GetDC(dlg);
            auto old = SelectObject(dc, st.bodyFont);
            auto widthOf = [&](const std::wstring& s) {
                SIZE sz{};
                GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
                return (int)sz.cx + 40;
            };
            int wc = widthOf(st.confirmLabel);
            int wx = widthOf(st.cancelLabel);
            if (wc < 110) wc = 110;
            if (wx < 90) wx = 90;
            int y0 = cr.bottom - 56, y1 = cr.bottom - 14;
            int xr = cr.right - 16;
            st.cancelBtn  = {xr - wx, y0, xr, y1};
            st.confirmBtn = {xr - wx - 10 - wc, y0, xr - wx - 10, y1};
            st.checkBox   = {18, cr.bottom - 54, st.confirmBtn.left - 16, cr.bottom - 18};
            SelectObject(dc, old);
            ReleaseDC(dlg, dc);
        }
    }

    // 模态：禁用宿主窗口，弹窗打开期间调用方无法启动任何任务
    EnableWindow(owner, FALSE);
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
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);

    if (checkboxValue) *checkboxValue = st.checked;
    DeleteObject(st.titleFont);
    DeleteObject(st.bodyFont);
    return st.confirmed;
}
