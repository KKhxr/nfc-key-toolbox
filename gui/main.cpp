// SPDX-License-Identifier: GPL-3.0
/*
 * nfc-key-toolbox — 原生 Win32 前端（紧凑小巧，风格对照 MifareOne Tool）。
 *
 * 真页签 + 原生 3D 按钮 + 刻线分组框 + 黑底控制台 + 状态栏。
 * 业务逻辑（任务运行、自动流程、多扇区求交、设置）与 UI 无关，保持不变。
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>

#include <algorithm>
#include <string>
#include <vector>

#include "gui_actions.h"
#include "gui_confirm.h"
#include "gui_hex.h"
#include "gui_ids.h"
#include "gui_pipeline.h"
#include "gui_process.h"
#include "gui_about.h"
#include "gui_lang.h"

Lang gLang = Lang::Zh;

// ------------------------------------------------------------------ palette
namespace ui {
constexpr COLORREF bg      = RGB(0xF0, 0xF0, 0xF0);
constexpr COLORREF blue    = RGB(0x00, 0x00, 0xEE);
constexpr COLORREF green   = RGB(0x00, 0xA0, 0x00);
constexpr COLORREF grey    = RGB(0x60, 0x60, 0x60);
constexpr COLORREF orange  = RGB(0xE8, 0x60, 0x2C);
constexpr COLORREF logBg   = RGB(0x00, 0x00, 0x00);
constexpr COLORREF logText = RGB(0xC8, 0xC8, 0xC8);
constexpr COLORREF logInfo = RGB(0x40, 0xC8, 0xC8);
constexpr COLORREF logOk   = RGB(0x40, 0xC8, 0x40);
} // namespace ui

// ---------------------------------------------------------------- application
struct App {
    HINSTANCE inst{};
    HWND      hwnd{};
    HWND      hTab{};
    HWND      hTerm{};
    HWND      hKey{}, hSkip{}, hEnd{}, hFontSize{}, hToolDir{}, hDevice{};
    HFONT     uiFont{};
    HFONT     termFont{};
    HBRUSH    termBrush{};
    COLORREF  termColor{RGB(0xC8, 0xC8, 0xC8)};
    int       currentTab = 0;
    std::vector<HWND> pages[3];

    // settings
    bool         autoDetectKey = true;
    bool         autoKeysFile  = true;
    bool         writeProtect  = true;
    bool         cuidPatch     = true;
    bool         singleThread  = false;
    bool         reduceDelay   = true;
    bool         autoAdvance   = false;
    bool         autoUidName   = false;
    bool         suppressMultiConfirm = false;
    bool         agreed        = false;   // 已同意使用说明与免责协议
    int          termSize      = 12;
    std::wstring device;
    std::wstring toolDir;
    std::wstring dumpFile;
    std::wstring keyFile;
    std::wstring keyHex;
    std::wstring uid;
    std::wstring lastUid;
    std::wstring lastCmd;
    std::wstring multiSectors;
    std::wstring plusSkip;
    std::wstring plusEnd;
    bool         plusFresh = false;

    ProcessJob   job;
    std::wstring logPath;
    HANDLE       logFile = INVALID_HANDLE_VALUE;
    std::wstring exeDir;

    // 自动流程 / 多扇区状态机
    enum class Pipeline { None, Probe, Brute, MultiReuse };
    Pipeline        pipeline = Pipeline::None;
    int             pipeStep = 0;
    int             pipeSectorIdx = 0;
    std::vector<int> pipeUnknown;
    std::wstring    stepOutput;
    std::vector<int> mrSectors;
    int             mrIdx = 0;
    std::wstring    mrKey;
    std::wstring    foundKeys;
    std::wstring    statusText = L"空闲";
};

static App g;

// ------------------------------------------------------------------- helpers
static std::wstring ExeDir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    auto pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

static bool FileExists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static std::wstring Join(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}

// ---- 目录约定：GUI 同级 data\（用户数据）、ext\（工具依赖）、read\（展示图）----
static std::wstring DataDir() {
    std::wstring d = Join(g.exeDir, L"data");
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

static std::wstring ExtDir() {
    std::wstring d = Join(g.exeDir, L"ext");
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

static std::wstring Timestamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[64]{};
    swprintf(buf, 64, L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

static std::wstring DefaultDumpPath() {
    if (!g.dumpFile.empty()) return g.dumpFile;
    if (g.autoUidName && !g.lastUid.empty()) return Join(DataDir(), g.lastUid + L".mfd");
    return Join(DataDir(), L"card-" + Timestamp() + L".mfd");
}

static void AppendTerm(const std::wstring& text, COLORREF color = ui::logText);
static void SetStatus(const std::wstring& text);
static void ShowPage(int index);
static void PipeOnJobDone(int code);
static void ApplyFonts();
static void ApplyFonts();

// ---------------------------------------------------------------- log / term
static void WriteLog(const std::wstring& text) {
    if (g.logFile == INVALID_HANDLE_VALUE) return;
    int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return;
    std::string utf8((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), utf8.data(), need, nullptr, nullptr);
    DWORD written = 0;
    WriteFile(g.logFile, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
}

static void OpenLog() {
    if (g.logFile != INVALID_HANDLE_VALUE) return;
    g.logPath = Join(DataDir(), L"keytoolbox-log-" + Timestamp() + L".txt");
    g.logFile = CreateFileW(
        g.logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr
    );
}

// 黑底控制台：颜色太暗就等于看不见，这里做个兜底提亮。
static COLORREF EnsureVisible(COLORREF c) {
    int lum = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
    if (lum >= 70) return c;
    int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
    if (r + g + b == 0) return RGB(0xC8, 0xC8, 0xC8);   // 纯黑直接换成浅灰
    // 按比例提到亮度 70
    double k = 70.0 / (lum == 0 ? 1 : lum);
    auto up = [&](int v) { int n = (int)(v * k); return n > 255 ? 255 : n; };
    return RGB(up(r), up(g), up(b));
}
static void AppendTermNow(const std::wstring& s, COLORREF color) {
    if (!g.hTerm) return;
    int len = GetWindowTextLengthW(g.hTerm);
    CHARRANGE cr{len, len};
    SendMessageW(g.hTerm, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMAT2W cf{};
    cf.cbSize      = sizeof(cf);
    cf.dwMask      = CFM_COLOR;
    cf.crTextColor = EnsureVisible(color);
    SendMessageW(g.hTerm, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    SendMessageW(g.hTerm, EM_REPLACESEL, FALSE, (LPARAM)s.c_str());
    SendMessageW(g.hTerm, EM_SCROLLCARET, 0, 0);
}

static void AppendTerm(const std::wstring& text, COLORREF color) {
    auto* payload = new std::pair<std::wstring, COLORREF>(text, color);
    PostMessageW(g.hwnd, WM_APP + 1, 0, reinterpret_cast<LPARAM>(payload));
}

// ---------------------------------------------------------------- job control
static std::wstring ReplaceAll(std::wstring s, const std::wstring& from, const std::wstring& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

static std::wstring BuildArgs(const ActionDef& def) {
    std::wstring args = def.args;
    args = ReplaceAll(args, L"{dump}", DefaultDumpPath());
    args = ReplaceAll(args, L"{keys}", g.keyFile);
    args = ReplaceAll(args, L"{key}", g.keyHex);
    args = ReplaceAll(args, L"{uid}", g.uid);
    if ((def.flags & kFlagNeedKey) && !g.keyHex.empty()) args += L" -k " + g.keyHex;
    if (def.flags & kFlagPlus) {
        if (!g.device.empty()) args += L" -c \"" + g.device + L"\"";
        if (!g.plusSkip.empty()) args += L" -s " + g.plusSkip;
        if (!g.plusEnd.empty()) args += L" -e " + g.plusEnd;
        if (g.plusFresh) args += L" --fresh";
    }
    return args;
}

static void StartJob(const std::wstring& exe, const std::wstring& args, const std::wstring& title) {
    if (g.job.Running()) {
        AppendTerm(L"[提示] 已有任务在运行，请先停止。\r\n", ui::logInfo);
        return;
    }
    std::wstring exePath = exe;
    if (exePath.find(L'\\') == std::wstring::npos && exePath.find(L'/') == std::wstring::npos) {
        const std::wstring candidates[] = {
            Join(g.toolDir, exe),
            Join(ExtDir(), exe),
            Join(ExtDir(), L"nfc-bin\\" + exe),
            Join(g.exeDir, exe),
            Join(g.exeDir, L"..\\nfc-staticnested\\dist\\" + exe),
        };
        exePath.clear();
        for (const auto& c : candidates) {
            if (FileExists(c)) {
                exePath = c;
                break;
            }
        }
        if (exePath.empty()) exePath = Join(g.toolDir, exe);
    }
    if (!FileExists(exePath)) {
        AppendTerm(L"[错误] 找不到工具：" + exePath + L"\r\n", ui::orange);
        SetStatus(L"工具缺失");
        return;
    }

    std::wstring workDir = exePath;
    auto         slash   = workDir.find_last_of(L"\\/");
    workDir              = slash == std::wstring::npos ? g.toolDir : workDir.substr(0, slash);

    OpenLog();
    AppendTerm(L"\r\n> " + exe + (args.empty() ? L"" : L" " + args) + L"\r\n", ui::logInfo);
    WriteLog(L"\r\n> " + exe + L" " + args + L"\r\n");

    g.lastCmd = exe + (args.empty() ? L"" : L" " + args);
    if (!g.job.Start(g.hwnd, exePath, args, workDir)) {
        AppendTerm(L"[错误] 无法创建进程。\r\n", ui::orange);
        return;
    }
    SetStatus(T(L"忙碌", L"Busy"));
    AppendTerm(L"[运行] " + title + L"\r\n", ui::logInfo);
}

static void StopJob() {
    if (g.pipeline != App::Pipeline::None) {
        g.pipeline = App::Pipeline::None;
        AppendTerm(L"[自动流程] 已手动停止。\r\n", ui::orange);
    }
    if (!g.job.Running()) {
        SetStatus(T(L"空闲", L"Idle"));
        return;
    }
    AppendTerm(L"[已请求停止]\r\n", ui::orange);
    g.job.Stop();
}

static void OnJobDone(int code) {
    wchar_t buf[160];
    swprintf(buf, 160, L"[结束] 退出码 %d\r\n", code);
    AppendTerm(buf, code == 0 ? ui::logOk : ui::orange);
    SetStatus(T(L"空闲", L"Idle"));
    if (g.autoAdvance && code == 0 && g.currentTab == 0) ShowPage(1);
    PipeOnJobDone(code);
    PipeOnJobDone(code);
}

// --------------------------------------------------------------- parameters
static bool PromptText(const wchar_t* title, const wchar_t* label, std::wstring& value) {
    struct State {
        std::wstring value;
        bool         ok = false;
    } state{value, false};

    static bool    registered = false;
    const wchar_t* cls        = L"NfcPlusPrompt2";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize      = sizeof(wc);
        wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
            auto* st = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));
            if (m == WM_COMMAND) {
                int id = LOWORD(w);
                if (id == IDOK) {
                    wchar_t buf[512]{};
                    GetDlgItemTextW(h, 2001, buf, 512);
                    if (st) {
                        st->value = buf;
                        st->ok    = true;
                    }
                    DestroyWindow(h);
                } else if (id == IDCANCEL) {
                    DestroyWindow(h);
                }
                return 0;
            }
            if (m == WM_CLOSE) {
                DestroyWindow(h);
                return 0;
            }
            return DefWindowProcW(h, m, w, l);
        };
        wc.hInstance     = g.inst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(ui::bg);
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }

    RECT owner{};
    GetWindowRect(g.hwnd, &owner);
    HWND h = CreateWindowExW(
        WS_EX_DLGMODALFRAME, cls, title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
        owner.left + 140, owner.top + 140, 560, 180, g.hwnd, nullptr, g.inst, nullptr
    );
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));

    HWND lbl  = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, 16, 14, 520, 40, h, nullptr, g.inst, nullptr);
    HWND edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        16, 60, 512, 24, h, (HMENU)2001, g.inst, nullptr
    );
    SendMessageW(lbl, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    SendMessageW(edit, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    HWND ok = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                              352, 104, 80, 30, h, (HMENU)IDOK, g.inst, nullptr);
    HWND no = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
                              440, 104, 80, 30, h, (HMENU)IDCANCEL, g.inst, nullptr);
    SendMessageW(ok, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    SendMessageW(no, WM_SETFONT, (WPARAM)g.uiFont, TRUE);

    ShowWindow(h, SW_SHOW);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);

    MSG msg{};
    while (IsWindow(h)) {
        if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            if (!IsDialogMessageW(h, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        } else {
            WaitMessage();
        }
    }
    if (state.ok) {
        value = state.value;
        return true;
    }
    return false;
}

static std::wstring OpenFileDialog(const wchar_t* title, const wchar_t* filter) {
    wchar_t       buf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g.hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile   = buf;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrTitle  = title;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) return buf;
    return L"";
}

// ------------------------------------------------------------------ actions
// 写卡前的确认：普通小提示框（警告图标 + 确定/取消），按操作类型给一句话后果。
static bool ConfirmWriteAction(const ActionDef& def) {
    const std::wstring tool  = def.tool ? def.tool : L"";
    const std::wstring args  = def.args ? def.args : L"";
    const std::wstring label = def.label ? def.label : L"";

    std::wstring impact;
    if (tool.find(L"mfsetuid") != std::wstring::npos) {
        if (args.find(L"-l") != std::wstring::npos) {
            impact = T(L"该操作将会锁死卡片 UID！\n锁死后不可恢复，无法再次更改 UID！",
                       L"This will permanently lock the card UID!\nIt cannot be undone or changed later!");
        } else {
            impact = T(L"该操作会重置 / 格式化卡片 UID 区！\n卡片可能因此无法再识别或写入。",
                       L"This resets/formats the card UID block!\nThe card may stop being readable or writable.");
        }
    } else if (tool.find(L"mfclassic") != std::wstring::npos &&
               (args.find(L"W ") == 0 || args.find(L"w ") == 0)) {
        impact = T(L"该操作会把转储数据整卡写入，覆盖卡片原有内容！\n原卡数据不可恢复。",
                   L"This writes the whole dump over the card!\nThe original data cannot be recovered.");
    } else if (tool.find(L"mff08") != std::wstring::npos) {
        impact = T(L"该操作会重写卡片数据区！原有内容将被覆盖。",
                   L"This rewrites the card data area!\nExisting content will be overwritten.");
    } else if (args.find(L"f ") == 0) {
        impact = T(L"该操作会清空卡片数据区！原有内容将丢失。",
                   L"This erases the card data area!\nExisting content will be lost.");
    } else {
        impact = T(L"该操作会写入卡片，卡内原有数据可能被覆盖。",
                   L"This writes to the card; existing data may be overwritten.");
    }

    std::wstring text;
    if (g.writeProtect) {
        text += T(L"数据写入保护已开启，将临时关闭后写入。\n\n",
                  L"Write protection is ON; it will be disabled for this write.\n\n");
    }
    text += T(L"【", L"[") + label + T(L"】\n", L"]\n");
    text += impact;
    text += T(L"\n\n确认要继续吗？", L"\n\nContinue?");

    const wchar_t* title = T(L"危险操作警告", L"Dangerous operation");
    if (MessageBoxW(g.hwnd, text.c_str(), title,
                    MB_ICONWARNING | MB_OKCANCEL | MB_DEFBUTTON2) != IDOK) {
        AppendTerm(L"[取消] 未执行写卡操作。\r\n", ui::logInfo);
        return false;
    }
    if (g.writeProtect) g.writeProtect = false;
    AppendTerm(L"[确认] 已确认写卡：" + label + L"\r\n", ui::logOk);
    return true;
}

static void RunAction(const ActionDef& def) {
    if ((def.flags & kFlagWrite) && !ConfirmWriteAction(def)) return;
    if (def.flags & kFlagNeedKey) {
        std::wstring v = g.keyHex;
        if (v.empty() && !PromptText(L"输入已知密钥", L"12 位十六进制密钥（例如 A0A1A2A3A4A5）：", v)) return;
        g.keyHex = v;
    }
    if (def.flags & kFlagNeedUid) {
        std::wstring v = g.uid;
        if (v.empty() && !PromptText(L"输入 UID", L"8 位十六进制 UID（例如 01A2B3C4）：", v)) return;
        g.uid = v;
    }
    if ((def.flags & kFlagNeedKeys) && g.keyFile.empty()) {
        AppendTerm(L"[提示] 还没有加载密钥文件，请先点“加载密钥…”。\r\n", ui::orange);
        return;
    }
    StartJob(def.tool, BuildArgs(def), def.label);
}

static void OnLoadKeys() {
    auto path = OpenFileDialog(L"选择密钥文件 (keys.mfd)", L"MiFare Dump (*.mfd)\0*.mfd\0所有文件 (*.*)\0*.*\0");
    if (path.empty()) return;
    g.keyFile = path;
    AppendTerm(L"[信息] 已加载密钥文件：" + path + L"\r\n", ui::logInfo);
    SetStatus(L"密钥已加载");
}

static void OnSelectDump() {
    auto path = OpenFileDialog(L"选择卡片转储文件 (*.mfd)", L"MiFare Dump (*.mfd)\0*.mfd\0所有文件 (*.*)\0*.*\0");
    if (path.empty()) return;
    g.dumpFile = path;
    AppendTerm(L"[信息] 当前转储文件：" + path + L"\r\n", ui::logInfo);
}

static void OnManualCli() {
    std::wstring v;
    if (!PromptText(L"手动 CLI", L"输入完整命令行（工具名会自动到工具目录查找）：", v)) return;
    if (v.empty()) return;
    size_t       sp   = v.find(L' ');
    std::wstring exe  = sp == std::wstring::npos ? v : v.substr(0, sp);
    std::wstring args = sp == std::wstring::npos ? L"" : v.substr(sp + 1);
    StartJob(exe, args, L"手动 CLI");
}

static std::vector<unsigned char> ReadWholeFile(const std::wstring& path) {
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

static void OnDiff() {
    auto a = OpenFileDialog(L"选择第一个文件", L"所有文件 (*.*)\0*.*\0");
    if (a.empty()) return;
    auto b = OpenFileDialog(L"选择第二个文件", L"所有文件 (*.*)\0*.*\0");
    if (b.empty()) return;
    auto da = ReadWholeFile(a);
    auto db = ReadWholeFile(b);
    if (da.empty() || db.empty()) {
        AppendTerm(L"[错误] 文件读取失败（为空或不存在）。\r\n", ui::orange);
        return;
    }
    wchar_t line[256];
    swprintf(line, 256, L"[比较] A=%zu B=%zu 字节\r\n", da.size(), db.size());
    AppendTerm(line, ui::logInfo);
    size_t n = std::min(da.size(), db.size());
    size_t diffs = 0;
    for (size_t i = 0; i < n; ++i) {
        if (da[i] == db[i]) continue;
        if (diffs < 50) {
            swprintf(line, 256, L"  偏移 %06zX: %02X != %02X\r\n", i, da[i], db[i]);
            AppendTerm(line, ui::logText);
        }
        ++diffs;
    }
    swprintf(line, 256, L"[结果] %zu 处不同，%zu 字节相同。\r\n", diffs, n - diffs);
    AppendTerm(line, diffs ? ui::orange : ui::logOk);
}

// ------------------------------------------------------- widget construction
static HWND MakeButton(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
    HWND h2 = CreateWindowExW(
        0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    return h2;
}

static HWND MakeGroup(HWND parent, const wchar_t* text, int x, int y, int w, int h) {
    HWND h2 = CreateWindowExW(
        0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
        x, y, w, h, parent, nullptr, g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    return h2;
}

static HWND MakeCheck(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h, bool checked) {
    HWND h2 = CreateWindowExW(
        0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    SendMessageW(h2, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    return h2;
}

static HWND MakeEdit(HWND parent, int id, const std::wstring& text, int x, int y, int w, int h) {
    HWND h2 = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    return h2;
}

static HWND MakeCombo(HWND parent, int id, const std::wstring& text, int x, int y, int w) {
    HWND h2 = CreateWindowExW(
        0, WC_COMBOBOXW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
        x, y, w, 120, parent, (HMENU)(INT_PTR)id, g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    for (const wchar_t* preset : {L"pn532_uart:COM3:115200", L"pn532_uart:COM4:115200",
                                  L"pn532_i2c:/dev/i2c-1", L"acr122_usb"}) {
        SendMessageW(h2, CB_ADDSTRING, 0, (LPARAM)preset);
    }
    SetWindowTextW(h2, text.c_str());
    return h2;
}

// kind: 0 normal, 1 blue, 2 green, 3 grey
static HWND MakeLabel(HWND parent, const wchar_t* text, int x, int y, int w, int h, int kind = 0) {
    HWND h2 = CreateWindowExW(
        0, L"STATIC", text, WS_CHILD | WS_VISIBLE,
        x, y, w, h, parent, (HMENU)(INT_PTR)(5000 + kind), g.inst, nullptr
    );
    SendMessageW(h2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    return h2;
}

static void AddPageControl(int page, HWND c) {
    if (c) g.pages[page].push_back(c);
}

// 工具目录在 exe 下面时，界面只显示相对路径（nfc-bin），避免长绝对路径被截断
static std::wstring ToolDirDisplay() {
    const std::wstring& p = g.toolDir;
    if (!p.empty() && p.size() > g.exeDir.size()
        && _wcsnicmp(p.c_str(), g.exeDir.c_str(), g.exeDir.size()) == 0) {
        std::wstring rel = p.substr(g.exeDir.size());
        while (!rel.empty() && (rel.front() == L'\\' || rel.front() == L'/')) rel.erase(rel.begin());
        if (!rel.empty()) return rel;
    }
    return p;
}

static std::wstring ResolveToolDir(const std::wstring& s) {
    if (s.empty()) return s;
    bool absolute = (s.size() >= 2 && s[1] == L':')
                    || (s.size() >= 2 && s[0] == L'\\' && s[1] == L'\\');
    return absolute ? s : Join(g.exeDir, s);
}
// ------------------------------------------------------------------- pages
static void BuildPage1() {
    const int p = 0;

    AddPageControl(p, MakeLabel(g.hwnd, T(L"从这里开始", L"Start here"), 14, 42, 200, 18, 1));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_CONNECT, T(L"检测连接", L"Connect"), 14, 62, 72, 26));
    AddPageControl(p, MakeLabel(g.hwnd, L">>", 90, 66, 20, 18, 1));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_SCAN, T(L"扫描卡片", L"Scan card"), 110, 62, 72, 26));
    AddPageControl(p, MakeLabel(g.hwnd, L">>>", 186, 66, 26, 18, 1));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"请放\n原卡", L"Place\nold"), 34, 94, 44, 34, 2));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_DETECT, T(L"检测加密", L"Detect keys"), 90, 96, 72, 26));

    AddPageControl(
        p,
        MakeLabel(
            g.hwnd,
            T(L"本工具仅支持SAK=08/18/28的\n"
              L"卡片复制。SAK28无一键解密。\n"
              L"若要复制S70卡片，请在高级界\n"
              L"面上取消勾选“数据写入保护”。",
              L"Supports SAK=08/18/28 cards only.\n"
              L"SAK28 has no one-click crack.\n"
              L"For S70, uncheck Write\n"
              L"protection on the Advanced page."),
            14,
            134,
            240,
            72,
            1
        )
    );

    AddPageControl(p, MakeGroup(g.hwnd, T(L"[2]读取原卡", L"[2] Read source"), 262, 42, 112, 196));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_RESTORE, T(L"一键解原卡", L"Auto crack"), 272, 62, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_READUID, T(L"从UID卡读回", L"Read back UID"), 272, 92, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_NESTED, T(L"知一密破解", L"Nested attack"), 272, 122, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_LOADKEYS, T(L"加载密钥…", L"Load keys..."), 272, 152, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_READKNOWN, T(L"已知密钥读", L"Read with key"), 272, 182, 94, 26));

    AddPageControl(p, MakeLabel(g.hwnd, T(L"请放\n新卡", L"Place\nnew"), 382, 62, 44, 34, 2));
    AddPageControl(p, MakeLabel(g.hwnd, L">>>>>", 382, 96, 50, 18, 1));
    AddPageControl(p, MakeGroup(g.hwnd, T(L"[3]写入新卡", L"[3] Write target"), 432, 42, 112, 196));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_WRITE_TPUID, T(L"写(UF)UID卡", L"Write (UF)UID"), 442, 62, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_WRITE_CFUID, T(L"写C/FUID卡", L"Write C/FUID"), 442, 92, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_LOCKUID, T(L"锁UFUID卡", L"Lock UFUID"), 442, 122, 94, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_WRITE_NORMAL, T(L"写入普通卡", L"Write normal"), 442, 152, 94, 26));

    AddPageControl(p, MakeLabel(g.hwnd, T(L">>>  尝试一下是否成功", L">>>  Try it"), 552, 96, 168, 18, 1));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P1_STOP, T(L"停止", L"Stop"), 616, 176, 96, 30));
}

static void BuildPage2() {
    const int p = 1;

    // —— 第一行 y=34..132 ——
    AddPageControl(p, MakeGroup(g.hwnd, T(L"设备控制", L"Reader"), 10, 34, 152, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_DEVICE, T(L"检测设备", L"Detect reader"), 20, 52, 64, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MANUALCLI, T(L"手动CLI", L"Manual CLI"), 88, 52, 62, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MANUALSCAN, T(L"手动扫描", L"Manual scan"), 20, 82, 64, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"普通卡操作", L"Normal card"), 170, 34, 172, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_READ1, T(L"读M1", L"Read M1"), 180, 52, 46, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_WRITE1, T(L"写M1", L"Write M1"), 230, 52, 46, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_CLEAR1, T(L"清M1", L"Clear M1"), 280, 52, 46, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_SELECTKEY, T(L"选择key.mfd", L"Pick key.mfd"), 180, 82, 146, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"UID/UFUID卡操作", L"UID / UFUID"), 350, 34, 190, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_UIDREAD, T(L"UID读", L"UID read"), 360, 52, 54, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_UIDRESET, T(L"UID重置", L"UID reset"), 418, 52, 54, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_UIDFULL, T(L"UID全格", L"UID wipe"), 476, 52, 54, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_UIDWRITE, T(L"UID写", L"UID write"), 360, 82, 54, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_UIDNUMBER, T(L"UID写号", L"UID number"), 418, 82, 54, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_LOCKUID, T(L"锁uid", L"Lock uid"), 476, 82, 54, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"C/FUID卡操作", L"C / FUID"), 548, 34, 168, 98));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"该卡种读取同普通卡", L"Reads like normal card"), 558, 52, 150, 14, 3));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_CUIDWRITE, T(L"CUID写", L"CUID write"), 558, 70, 90, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_DUMPFILE, T(L"选择dump", L"Pick dump"), 558, 98, 90, 26));

    // —— 第二行 y=140..238 ——
    AddPageControl(p, MakeGroup(g.hwnd, T(L"集成辅助工具", L"Utilities"), 10, 140, 182, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_DIFF, T(L"差异比较", L"Diff"), 20, 158, 70, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MF08FIX, T(L"MFF08修复", L"MFF08 fix"), 94, 158, 86, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_HEX, T(L"Hex编辑器", L"Hex editor"), 20, 188, 70, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"破解工具", L"Cracking"), 200, 140, 230, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MF0READ, T(L"MFOC读", L"MFOC read"), 210, 158, 64, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_NESTED, T(L"知一密", L"Nested"), 278, 158, 64, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MFOC, T(L"全加密爆破", L"Full crack"), 346, 158, 74, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_DETECT, T(L"检加密", L"Check keys"), 210, 188, 64, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_DICT, T(L"字典测试", L"Dictionary"), 278, 188, 64, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_HARDNESTED, L"HardNested", 346, 188, 74, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"自动流程", L"Automation"), 438, 140, 150, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_AUTOPROBE, T(L"一键探测", L"Auto probe"), 448, 158, 60, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_AUTOBRUTE, T(L"一键爆破", L"Auto brute"), 512, 158, 60, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_MULTI, T(L"多扇区同密钥", L"Multi-sector"), 448, 188, 124, 26));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"运行/终端", L"Run / Console"), 596, 140, 120, 98));
    AddPageControl(p, MakeButton(g.hwnd, IDC_BTN_CLEAR, T(L"清终端", L"Clear"), 606, 158, 56, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_BTN_LOG, T(L"存日志", L"Save log"), 666, 158, 56, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_STOPRUN, T(L"停运行", L"Stop job"), 606, 188, 56, 26));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P2_OFFLINE, T(L"离线端", L"Offline"), 666, 188, 56, 26));
}
static void BuildPage3() {
    const int p = 2;

    // —— 第一行 y=34..128 ——
    AddPageControl(p, MakeGroup(g.hwnd, T(L"卡操作相关", L"Card options"), 10, 34, 158, 94));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_AUTOKEY, T(L"自动判断Key(beta)", L"Auto detect key (beta)"), 20, 50, 140, 18, g.autoDetectKey));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_AUTOKEYSFILE, T(L"自动加载uid.Key文件", L"Auto load uid.Key"), 20, 70, 140, 18, g.autoKeysFile));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_WRITEPROTECT, T(L"数据写入保护(建议)", L"Write protection (recommended)"), 20, 90, 140, 18, g.writeProtect));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_CUIDPATCH, T(L"CUID写空卡补丁", L"CUID blank patch"), 20, 110, 140, 18, g.cuidPatch));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"界面设置", L"Interface"), 176, 34, 150, 94));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P3_TERMCOLOR, T(L"终端文字颜色", L"Console color"), 186, 50, 88, 26));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"终端文字大小", L"Console size"), 186, 84, 76, 14));
    AddPageControl(p, MakeEdit(g.hwnd, IDC_P3_FONTSIZE, std::to_wstring(g.termSize), 264, 82, 50, 22));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"优化设置", L"Optimization"), 334, 34, 192, 94));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_REDUCEDELAY, T(L"减少找设备延迟", L"Faster reader detect"), 344, 50, 172, 18, g.reduceDelay));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"指定设备", L"Device"), 344, 74, 60, 14));
    AddPageControl(p, MakeCombo(g.hwnd, IDC_P3_DEVCOMBO, g.device, 344, 88, 172));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"多实例请自行指定设备", L"Set devices manually for multiple instances"), 344, 114, 172, 14, 3));

    // —— 第二行 y=136..238 ——
    AddPageControl(p, MakeGroup(g.hwnd, T(L"偏好设置", L"Preferences"), 10, 136, 158, 102));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_AUTOADV, T(L"自动转到高级操作", L"Jump to Advanced"), 20, 152, 140, 18, g.autoAdvance));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_AUTOUIDNAME, T(L"自动以UID名保存", L"Save as UID name"), 20, 174, 140, 18, g.autoUidName));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_MULTICONFIRM, T(L"多扇区模式弹确认框", L"Confirm for multi-sector"), 20, 196, 140, 18, !g.suppressMultiConfirm));

    AddPageControl(p, MakeGroup(g.hwnd, L"HardNested", 176, 136, 104, 102));
    AddPageControl(p, MakeCheck(g.hwnd, IDC_P3_SINGLETHREAD, T(L"单线程计算", L"Single thread"), 186, 152, 88, 18, g.singleThread));

    AddPageControl(p, MakeGroup(g.hwnd, T(L"工具目录", L"Tool folder"), 288, 136, 420, 102));
    AddPageControl(p, MakeLabel(g.hwnd, T(L"nfc-bin 目录（与 exe 同级）", L"nfc-bin folder (next to exe)"), 298, 152, 200, 14));
    AddPageControl(p, MakeEdit(g.hwnd, IDC_P3_TOOLDIR, ToolDirDisplay(), 298, 170, 240, 22));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P3_BROWSE, T(L"浏览", L"Browse"), 544, 170, 44, 22));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P3_APPLY, T(L"应用", L"Apply"), 592, 170, 44, 22));
    AddPageControl(p, MakeButton(g.hwnd, IDC_P3_ABOUT, T(L"关于…", L"About..."), 640, 170, 58, 22));
}static void BuildTabs() {
    g.hTab = CreateWindowExW(
        0, WC_TABCONTROLW, L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | TCS_FOCUSNEVER,
        2, 2, 722, 246, g.hwnd, (HMENU)(INT_PTR)IDC_TAB1, g.inst, nullptr
    );
    SendMessageW(g.hTab, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    const wchar_t* names[3] = {T(L"复制卡模式", L"Copy card"), T(L"高级操作模式", L"Advanced"), T(L"软件设置", L"Settings")};
    for (int i = 0; i < 3; ++i) {
        TCITEMW item{};
        item.mask    = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(names[i]);
        TabCtrl_InsertItem(g.hTab, i, &item);
    }

    BuildPage1();
    BuildPage2();
    BuildPage3();
    ShowPage(0);
}

static void ShowPage(int index) {
    g.currentTab = index;
    if (g.hTab && (int)TabCtrl_GetCurSel(g.hTab) != index) TabCtrl_SetCurSel(g.hTab, index);
    for (int i = 0; i < 3; ++i) {
        for (auto* c : g.pages[i]) ShowWindow(c, i == index ? SW_SHOW : SW_HIDE);
    }
}

// 控制台默认字符格式：背景是纯黑，默认字色必须显式设为浅色，
// 否则任何没有单独上色的文本都会变成“黑字黑底”。
static void ApplyConsoleDefaultFormat() {
    if (!g.hTerm) return;
    CHARFORMAT2W cf{};
    cf.cbSize      = sizeof(cf);
    cf.dwMask      = CFM_COLOR | CFM_FACE | CFM_SIZE;
    cf.crTextColor = EnsureVisible(ui::logText);
    cf.yHeight     = g.termSize * 20;
    lstrcpynW(cf.szFaceName, L"Consolas", LF_FACESIZE);
    SendMessageW(g.hTerm, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    // 光标处的插入格式也设一遍，保证后续追加也是浅色
    SendMessageW(g.hTerm, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

static void BuildConsole() {
    g.hTerm = CreateWindowExW(
        WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        4, 262, 718, 270, g.hwnd, (HMENU)IDC_TERM, g.inst, nullptr
    );
    SendMessageW(g.hTerm, WM_SETFONT, (WPARAM)g.termFont, TRUE);
    SendMessageW(g.hTerm, EM_SETBKGNDCOLOR, 0, (LPARAM)ui::logBg);
    SendMessageW(g.hTerm, EM_SETLIMITTEXT, 0, 0);
    g.termBrush = CreateSolidBrush(ui::logBg);
    ApplyFonts();
    ApplyConsoleDefaultFormat();
}

static void ApplyFonts() {
    if (g.hTerm) {
        if (g.termFont) DeleteObject(g.termFont);
        g.termFont = CreateFontW(
            -g.termSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            FIXED_PITCH | FF_MODERN, L"Consolas"
        );
        SendMessageW(g.hTerm, WM_SETFONT, (WPARAM)g.termFont, TRUE);
        SendMessageW(g.hTerm, EM_SETBKGNDCOLOR, 0, (LPARAM)ui::logBg);
        ApplyConsoleDefaultFormat();
        InvalidateRect(g.hTerm, nullptr, TRUE);
    }
}

// ---------------------------------------------------------------- settings IO
static std::wstring SettingsPath() { return Join(DataDir(), L"nfc-key-toolbox.ini"); }

static void LoadSettings() {
    auto    path = SettingsPath();
    wchar_t buf[1024];
    auto getStr = [&](const wchar_t* key, const wchar_t* def) -> std::wstring {
        GetPrivateProfileStringW(L"gui", key, def, buf, 1024, path.c_str());
        return buf;
    };
    auto getInt = [&](const wchar_t* key, int def) -> int {
        return (int)GetPrivateProfileIntW(L"gui", key, def, path.c_str());
    };
    g.toolDir       = getStr(L"toolDir", L"");
    g.device        = getStr(L"device", L"");
    g.keyHex        = getStr(L"keyHex", L"");
    g.plusSkip      = getStr(L"plusSkip", L"");
    g.plusEnd       = getStr(L"plusEnd", L"");
    g.multiSectors  = getStr(L"multiSectors", L"");
    g.termSize      = getInt(L"termSize", 12);
    g.autoDetectKey = getInt(L"autoDetectKey", 1) != 0;
    g.autoKeysFile  = getInt(L"autoKeysFile", 1) != 0;
    g.writeProtect  = getInt(L"writeProtect", 1) != 0;
    g.cuidPatch     = getInt(L"cuidPatch", 1) != 0;
    g.singleThread  = getInt(L"singleThread", 0) != 0;
    g.reduceDelay   = getInt(L"reduceDelay", 1) != 0;
    g.autoAdvance   = getInt(L"autoAdvance", 0) != 0;
    g.autoUidName   = getInt(L"autoUidName", 0) != 0;
    g.suppressMultiConfirm = getInt(L"suppressMultiConfirm", 0) != 0;
    g.agreed        = getInt(L"agreed", 0) != 0;
    if (g.termSize < 10) g.termSize = 10;
    if (g.termSize > 30) g.termSize = 30;

    // 工具目录：ini 里只存相对 exe 的路径（通常就是 "nfc-bin"），
    // 这样整个目录搬到哪都能用，不会把哪台机器的绝对路径写死。
    if (!g.toolDir.empty()) {
        bool absolute = (g.toolDir.size() >= 2 && g.toolDir[1] == L':')
                        || (g.toolDir.size() >= 2 && g.toolDir[0] == L'\\' && g.toolDir[1] == L'\\');
        if (!absolute) g.toolDir = Join(g.exeDir, g.toolDir);
        if (!FileExists(Join(g.toolDir, L"nfc-list.exe"))) g.toolDir.clear();
    }

    if (g.toolDir.empty()) {
        // 只认 exe 同级的 nfc-bin（打包结构就是 nfc-bin 与 exe 并排）
        const std::wstring candidates[] = {
            Join(ExtDir(), L"nfc-bin"),
            Join(g.exeDir, L"nfc-bin"),
            Join(g.exeDir, L"..\\nfc-bin"),
            g.exeDir,
        };
        for (const auto& c : candidates) {
            if (FileExists(Join(c, L"nfc-list.exe"))) {
                wchar_t full[MAX_PATH]{};
                GetFullPathNameW(c.c_str(), MAX_PATH, full, nullptr);
                g.toolDir = full;
                break;
            }
        }
    }
    if (const wchar_t* env = _wgetenv(L"NFC_GUI_TOOLDIR")) {
        if (*env) g.toolDir = env;
    }
}

static void SaveSettings() {
    auto path = SettingsPath();
    auto setStr = [&](const wchar_t* key, const std::wstring& v) {
        WritePrivateProfileStringW(L"gui", key, v.c_str(), path.c_str());
    };
    auto setInt = [&](const wchar_t* key, int v) {
        WritePrivateProfileStringW(L"gui", key, std::to_wstring(v).c_str(), path.c_str());
    };
    {
        // 若工具目录就在 exe 下面，只存相对路径（例如 "nfc-bin"）
        std::wstring stored = g.toolDir;
        if (!stored.empty() && stored.size() > g.exeDir.size()
            && _wcsnicmp(stored.c_str(), g.exeDir.c_str(), g.exeDir.size()) == 0) {
            std::wstring rel = stored.substr(g.exeDir.size());
            while (!rel.empty() && (rel.front() == L'\\' || rel.front() == L'/')) rel.erase(rel.begin());
            if (!rel.empty()) stored = rel;
        }
        setStr(L"toolDir", stored);
    }
    setStr(L"device", g.device);
    setStr(L"keyHex", g.keyHex);
    setStr(L"plusSkip", g.plusSkip);
    setStr(L"plusEnd", g.plusEnd);
    setStr(L"multiSectors", g.multiSectors);
    setInt(L"termSize", g.termSize);
    setInt(L"autoDetectKey", g.autoDetectKey);
    setInt(L"autoKeysFile", g.autoKeysFile);
    setInt(L"writeProtect", g.writeProtect);
    setInt(L"cuidPatch", g.cuidPatch);
    setInt(L"singleThread", g.singleThread);
    setInt(L"reduceDelay", g.reduceDelay);
    setInt(L"autoAdvance", g.autoAdvance);
    setInt(L"autoUidName", g.autoUidName);
    setInt(L"suppressMultiConfirm", g.suppressMultiConfirm);
    setInt(L"agreed", g.agreed);
}

static void PushUiToSettings() {
    wchar_t buf[512]{};
    if (g.hKey) { GetWindowTextW(g.hKey, buf, 512); g.keyHex = buf; }
    if (g.hSkip) { GetWindowTextW(g.hSkip, buf, 512); g.plusSkip = buf; }
    if (g.hEnd) { GetWindowTextW(g.hEnd, buf, 512); g.plusEnd = buf; }
    if (g.hToolDir) { GetWindowTextW(g.hToolDir, buf, 512); if (buf[0]) g.toolDir = ResolveToolDir(buf); }
    if (g.hDevice) { GetWindowTextW(g.hDevice, buf, 512); g.device = buf; }
    if (g.hFontSize) {
        GetWindowTextW(g.hFontSize, buf, 512);
        int v = _wtoi(buf);
        if (v >= 10 && v <= 30) g.termSize = v;
    }
}

// --------------------------------------------------------------- status strip
static void SetStatus(const std::wstring& text) {
    g.statusText = text;
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static void PaintStatusStrip(HDC dc) {
    RECT rc{};
    GetClientRect(g.hwnd, &rc);
    const int y = rc.bottom - 24;
    RECT bar = {0, y, rc.right, rc.bottom};
    HBRUSH b = CreateSolidBrush(ui::bg);
    FillRect(dc, &bar, b);
    DeleteObject(b);
    RECT top = {0, y, rc.right, y + 1};
    b = CreateSolidBrush(RGB(0xD9, 0xD9, 0xD9));
    FillRect(dc, &top, b);
    DeleteObject(b);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ui::orange);
    auto old = SelectObject(dc, g.uiFont);
    TextOutW(dc, 12, y + 4, g.statusText.c_str(), (int)g.statusText.size());
    SetTextColor(dc, RGB(0x33, 0x33, 0x33));
    {
        const wchar_t* v = T(L"本地版本 1.7.0.0", L"Version 1.7.0.0");
        int len = (int)wcslen(v);
        SIZE sz{};
        GetTextExtentPoint32W(dc, v, len, &sz);
        TextOutW(dc, (rc.right - sz.cx) / 2, y + 4, v, len);
    }
    SetTextColor(dc, ui::grey);
    {
        // 只画文字，三角自己画（字体缺 U+25BE 时会变成方框）
        const wchar_t* u = T(L"检查更新", L"Check update");
        int len = (int)wcslen(u);
        SIZE sz{};
        GetTextExtentPoint32W(dc, u, len, &sz);
        int tx = rc.right - sz.cx - 34;
        TextOutW(dc, tx, y + 4, u, len);
        POINT tri[3] = {{tx + sz.cx + 8, y + 11}, {tx + sz.cx + 18, y + 11}, {tx + sz.cx + 13, y + 17}};
        HBRUSH tb = CreateSolidBrush(ui::grey);
        HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        HGDIOBJ oldBr  = SelectObject(dc, tb);
        Polygon(dc, tri, 3);
        SelectObject(dc, oldBr);
        SelectObject(dc, oldPen);
        DeleteObject(tb);
    }

    int gx = rc.right - 14, gy = rc.bottom - 14;
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k <= r; ++k) {
            RECT dot = {gx - k * 5, gy - (2 - r) * 5, gx - k * 5 + 2, gy - (2 - r) * 5 + 2};
            HBRUSH db = CreateSolidBrush(RGB(0xA8, 0xA8, 0xA8));
            FillRect(dc, &dot, db);
            DeleteObject(db);
        }
    }
    SelectObject(dc, old);
}

static void ScanForUid(const std::wstring& text) {
    size_t pos = 0;
    while ((pos = text.find(L"UID", pos)) != std::wstring::npos) {
        size_t       i   = pos + 3;
        std::wstring hex;
        size_t       j = i;
        while (j < text.size() && j < i + 80 && hex.size() < 8) {
            wchar_t c = text[j++];
            if (iswxdigit(c)) {
                hex.push_back(c);
            } else if (c == L' ' || c == L':' || c == L'(' || c == L')' || c == L'-') {
                continue;
            } else if (!hex.empty()) {
                break;
            }
        }
        if (hex.size() == 8) {
            g.lastUid = hex;
            return;
        }
        pos += 3;
    }
}


// SPDX-License-Identifier: GPL-3.0
// 自动流程（一键探测 / 一键爆破）与多扇区同密钥的状态机。

static void PipeLog(const std::wstring& s) { AppendTerm(s + L"\r\n", ui::logInfo); }

static void PipeFinish(const std::wstring& reason) {
    g.pipeline = App::Pipeline::None;
    AppendTerm(L"======== 自动流程结束：" + reason + L" ========\r\n", ui::logOk);
    SetStatus(T(L"空闲", L"Idle"));
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static void PipeStep();
static void MrRunSector();

static void PipeStart(bool brute) {
    if (g.job.Running()) {
        AppendTerm(L"[提示] 已有任务在运行，请先停止。\r\n", ui::logInfo);
        return;
    }
    g.pipeline      = brute ? App::Pipeline::Brute : App::Pipeline::Probe;
    g.pipeStep      = 0;
    g.pipeSectorIdx = 0;
    g.pipeUnknown.clear();
    g.stepOutput.clear();
    g.foundKeys.clear();
    AppendTerm(L"\r\n######## ", ui::logOk);
    AppendTerm(brute ? L"一键爆破：开始" : L"一键探测：开始", ui::logOk);
    AppendTerm(L" ########\r\n", ui::logOk);
    PipeStep();
}

static void MrStart(const std::vector<int>& sectors) {
    if (g.job.Running()) {
        AppendTerm(L"[提示] 已有任务在运行，请先停止。\r\n", ui::logInfo);
        return;
    }
    g.pipeline  = App::Pipeline::MultiReuse;
    g.mrSectors = sectors;
    g.mrIdx     = 0;
    g.mrKey.clear();
    g.stepOutput.clear();
    AppendTerm(L"\r\n######## 多扇区同密钥爆破：开始 ########\r\n", ui::logOk);
    std::wstring list;
    for (std::size_t i = 0; i < sectors.size(); ++i) list += (i ? L"," : L"") + std::to_wstring(sectors[i]);
    AppendTerm(L"[计划] 扇区 " + list + L"：每个扇区导出候选池，再求交。\r\n", ui::logInfo);
    g.pipeStep = 10;
    PipeStep();
}

static void MrRunSector() {
    if (g.mrIdx >= (int)g.mrSectors.size()) {
        std::wstring files;
        for (std::size_t i = 0; i < g.mrSectors.size(); ++i) {
            files += (i ? L"," : L"") + std::wstring(L"mr_") + std::to_wstring(g.mrSectors[i]) + L".txt";
        }
        AppendTerm(L"[求交] " + files + L"\r\n", ui::logInfo);
        g.pipeStep = 11;
        g.stepOutput.clear();
        StartJob(L"nfc-staticnested-plus.exe", L"--intersect " + files + L" --out mr_found.txt", L"多扇区·求交");
        return;
    }
    int sector = g.mrSectors[(std::size_t)g.mrIdx];
    AppendTerm(L"[采集] 扇区 " + std::to_wstring(sector) + L"（" + std::to_wstring(g.mrIdx + 1) + L"/" +
                   std::to_wstring(g.mrSectors.size()) + L"），只导出候选不验证\r\n",
               ui::logInfo);
    g.pipeStep = 10;
    g.stepOutput.clear();
    StartJob(L"nfc-staticnested-plus.exe",
             L"--target-sector " + std::to_wstring(sector) + L" --target-key-type a --end 1 --dump-candidates mr_" +
                 std::to_wstring(sector) + L".txt",
             L"多扇区·采集扇区 " + std::to_wstring(sector));
}

static void PipeStep() {
    g.stepOutput.clear();
    switch (g.pipeStep) {
    case 0:
        PipeLog(L"[1/4] 检测设备（nfc-scan-device）");
        StartJob(L"nfc-scan-device.exe", L"-v", L"自动流程·检测设备");
        return;
    case 1:
        PipeLog(L"[2/4] 扫描卡片（nfc-list）");
        StartJob(L"nfc-list.exe", L"-v", L"自动流程·扫描卡片");
        return;
    case 2:
        PipeLog(L"[3/4] 试默认密钥并列出扇区状态（plus）");
        StartJob(L"nfc-staticnested-plus.exe", g.keyHex.empty() ? L"" : L"-k " + g.keyHex, L"自动流程·密钥扫描");
        return;
    case 3: {
        if (g.pipeUnknown.empty()) {
            PipeLog(L"[4/4] 全部扇区已有密钥，无需破解。");
            PipeFinish(L"全部扇区已打开");
            return;
        }
        std::wstring list;
        for (std::size_t i = 0; i < g.pipeUnknown.size(); ++i) {
            if (i) list += L",";
            list += std::to_wstring(g.pipeUnknown[i]);
        }
        if (g.pipeline == App::Pipeline::Probe) {
            PipeLog(L"[4/4] 探测完成：未知扇区 " + list);
            PipeLog(L"建议：点“一键爆破”自动逐扇区破解，或用“多扇区同密钥”导出候选后求交。");
            PipeFinish(L"探测完成");
            return;
        }
        if (g.pipeSectorIdx >= (int)g.pipeUnknown.size()) {
            PipeFinish(L"候选扇区已处理完");
            return;
        }
        int sector = g.pipeUnknown[(std::size_t)g.pipeSectorIdx];
        PipeLog(L"[4/4] 破解扇区 " + std::to_wstring(sector) + L"（" +
                std::to_wstring(g.pipeSectorIdx + 1) + L"/" + std::to_wstring(g.pipeUnknown.size()) + L"）");
        StartJob(L"nfc-staticnested-plus.exe",
                 L"--target-sector " + std::to_wstring(sector) + L" --target-key-type a",
                 L"自动流程·破解扇区 " + std::to_wstring(sector));
        return;
    }
    case 10:
        MrRunSector();
        return;
    case 11: {
        if (pipeline::contains(g.stepOutput, L"未发现复用密钥")) {
            PipeLog(L"[结果] 未发现复用密钥：这些扇区的候选池没有交集。");
            PipeLog(L"提示：若密钥并非复用，本模式不适用；请改用单扇区 nested 或 mfoc。");
            PipeFinish(L"未发现复用密钥");
            return;
        }
        auto pos = g.stepOutput.find(L"Intersection: ");
        if (pos == std::wstring::npos) {
            PipeLog(L"[判定] 没能解析求交结果。");
            PipeFinish(L"求交结果解析失败");
            return;
        }
        int count = _wtoi(g.stepOutput.c_str() + pos + 14);
        AppendTerm(L"[结果] 交集候选数：" + std::to_wstring(count) + L"\r\n", ui::logOk);
        std::wstring key;
        auto lineStart = g.stepOutput.find(L"  ", pos);
        if (lineStart != std::wstring::npos) {
            std::size_t i = lineStart;
            while (i < g.stepOutput.size() && key.size() < 12) {
                wchar_t ch = g.stepOutput[i++];
                if (iswxdigit(ch)) key.push_back(ch);
            }
        }
        if (key.size() != 12) {
            PipeLog(L"[判定] 交集非空但没能取到密钥文本。");
            PipeFinish(L"求交结果解析失败");
            return;
        }
        g.mrKey = key;
        AppendTerm(L"[验证] 用 " + key + L" 测试全部目标扇区…\r\n", ui::logInfo);
        g.pipeStep = 12;
        g.stepOutput.clear();
        StartJob(L"nfc-staticnested-plus.exe", L"--no-default-keys -k " + key, L"多扇区·验证密钥");
        return;
    }
    case 12:
        PipeFinish(L"多扇区爆破完成");
        return;
    default:
        PipeFinish(L"完成");
        return;
    }
}

static void PipeOnJobDone(int code) {
    if (g.pipeline == App::Pipeline::None) return;
    if (g.pipeline == App::Pipeline::MultiReuse) {
        if (g.pipeStep == 10) {
            auto pos = g.stepOutput.find(L"Found ");
            if (pos != std::wstring::npos) {
                int n = _wtoi(g.stepOutput.c_str() + pos + 6);
                AppendTerm(L"[采集] 本扇区候选 " + std::to_wstring(n) + L" 个\r\n", ui::logInfo);
            } else {
                AppendTerm(L"[采集] 本扇区未得到候选（退出码 " + std::to_wstring(code) + L"）\r\n", ui::orange);
            }
            ++g.mrIdx;
            MrRunSector();
            return;
        }
        if (g.pipeStep == 11) {
            AppendTerm(L"[完成] 求交候选已写入 mr_found.txt（详见上方结果）\r\n", ui::logOk);
            PipeFinish(L"多扇区求交完成");
            return;
        }
        if (g.pipeStep == 12) {
            PipeFinish(L"验证完成");
            return;
        }
    }
    switch (g.pipeStep) {
    case 0:
        if (pipeline::contains(g.stepOutput, L"No device found")) {
            PipeLog(L"[判定] 没有检测到读卡器，流程停止。");
            PipeFinish(L"无读卡器");
            return;
        }
        g.pipeStep = 1;
        PipeStep();
        return;
    case 1: {
        auto uid = pipeline::field_after(g.stepOutput, L"UID");
        auto sak = pipeline::field_after(g.stepOutput, L"SAK");
        if (uid.empty()) {
            PipeLog(L"[判定] 没有扫到卡片，请放卡后重试。");
            PipeFinish(L"未检测到卡片");
            return;
        }
        AppendTerm(L"[判定] 卡片 UID " + uid + L"，SAK " + sak + L"\r\n", ui::logOk);
        g.pipeStep = 2;
        PipeStep();
        return;
    }
    case 2: {
        auto table = pipeline::parse_sector_table(g.stepOutput);
        if (!table.parsed) {
            PipeLog(L"[判定] 没能解析出扇区表，流程停止。");
            PipeFinish(L"解析失败");
            return;
        }
        std::wstring known, unknown;
        for (int s : table.known) known += (known.empty() ? L"" : L",") + std::to_wstring(s);
        for (int s : table.unknown) unknown += (unknown.empty() ? L"" : L",") + std::to_wstring(s);
        AppendTerm(L"[判定] 已知扇区 " + (known.empty() ? L"无" : known) + L"\r\n", ui::logOk);
        AppendTerm(L"[判定] 未知扇区 " + (unknown.empty() ? L"无" : unknown) + L"\r\n", ui::logOk);
        g.pipeUnknown = table.unknown;
        g.pipeStep    = 3;
        PipeStep();
        return;
    }
    case 3: {
        if (g.pipeline == App::Pipeline::Brute) {
            auto key = pipeline::found_key(g.stepOutput);
            int sector = g.pipeUnknown.empty() ? -1 : g.pipeUnknown[(std::size_t)g.pipeSectorIdx];
            if (!key.empty()) {
                AppendTerm(L"[结果] 扇区 " + std::to_wstring(sector) + L" 密钥 " + key + L"\r\n", ui::logOk);
                g.foundKeys += L"扇区 " + std::to_wstring(sector) + L"：" + key + L"\r\n";
            } else {
                AppendTerm(L"[结果] 扇区 " + std::to_wstring(sector) + L" 未找到\r\n", ui::orange);
                g.foundKeys += L"扇区 " + std::to_wstring(sector) + L"：未找到\r\n";
            }
            ++g.pipeSectorIdx;
        }
        PipeStep();
        return;
    }
    default:
        return;
    }
}

// ------------------------------------------------------------------- wndproc
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g.hwnd = hwnd;
        return 0;

    case WM_NOTIFY: {
        auto* hdr = reinterpret_cast<NMHDR*>(lParam);
        if (hdr && hdr->code == TCN_SELCHANGE && hdr->idFrom == IDC_TAB1) {
            ShowPage(TabCtrl_GetCurSel(g.hTab));
            return 0;
        }
        break;
    }

    case WM_SIZE: {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        if (g.hTab) MoveWindow(g.hTab, 2, 2, rc.right - 4, 246, TRUE);
        if (g.hTerm) MoveWindow(g.hTerm, 4, 262, rc.right - 8, rc.bottom - 262 - 26, TRUE);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC         dc = BeginPaint(hwnd, &ps);
        PaintStatusStrip(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC  dc = (HDC)wParam;
        HWND h  = (HWND)lParam;
        if (h == g.hTerm) {
            SetTextColor(dc, g.termColor);
            SetBkColor(dc, ui::logBg);
            return (LRESULT)g.termBrush;
        }
        int id = GetDlgCtrlID(h);
        if (id == 5001) {
            SetTextColor(dc, ui::blue);
        } else if (id == 5002) {
            SetTextColor(dc, ui::green);
        } else if (id == 5003) {
            SetTextColor(dc, ui::grey);
        } else {
            SetTextColor(dc, RGB(0x10, 0x10, 0x10));
        }
        SetBkMode(dc, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    }
    case WM_CTLCOLOREDIT: {
        if ((HWND)lParam == g.hTerm) {
            HDC dc = (HDC)wParam;
            SetTextColor(dc, g.termColor);
            SetBkColor(dc, ui::logBg);
            return (LRESULT)g.termBrush;
        }
        break;
    }

    case WM_APP + 1: {
        auto* p = reinterpret_cast<std::pair<std::wstring, COLORREF>*>(lParam);
        if (p) {
            AppendTermNow(p->first, p->second);
            WriteLog(p->first);
            if (g.autoUidName) ScanForUid(p->first);
            if (g.pipeline != App::Pipeline::None) g.stepOutput += p->first;
            delete p;
        }
        return 0;
    }
    case WM_APP + 2:
        OnJobDone((int)wParam);
        return 0;


    case WM_COMMAND: {
        int id = LOWORD(wParam);
        switch (id) {
        case IDC_TAB1: ShowPage(0); return 0;
        case IDC_TAB2: ShowPage(1); return 0;
        case IDC_TAB3: ShowPage(2); return 0;
        case IDC_BTN_STOP:
        case IDC_P1_STOP:
        case IDC_P2_STOPRUN:
            StopJob();
            return 0;
        case IDC_BTN_CLEAR:
            SetWindowTextW(g.hTerm, L"");
            ApplyConsoleDefaultFormat();
            return 0;
        case IDC_BTN_LOG:
        case IDC_P3_SAVELOG:
            OpenLog();
            if (g.logFile != INVALID_HANDLE_VALUE) {
                CloseHandle(g.logFile);
                g.logFile = INVALID_HANDLE_VALUE;
            }
            if (!g.logPath.empty()) {
                ShellExecuteW(nullptr, L"open", L"notepad.exe", g.logPath.c_str(), nullptr, SW_SHOWNORMAL);
            }
            return 0;
        case IDC_P1_CONNECT:
            StartJob(L"nfc-scan-device.exe", L"-v", T(L"检测连接", L"Connect"));
            return 0;
        case IDC_P1_SCAN:
        case IDC_P2_UIDREAD:
            StartJob(L"nfc-list.exe", L"-v", T(L"扫描卡片", L"Scan card"));
            return 0;
        case IDC_P2_DEVICE:
        case IDC_P2_MANUALSCAN:
            StartJob(L"nfc-scan-device.exe", L"-v", T(L"检测设备", L"Detect reader"));
            return 0;
        case IDC_P1_DETECT:
            StartJob(L"mfdetect.exe", std::wstring(L"-O \"") + DefaultDumpPath() + L"\"", T(L"检测加密", L"Detect keys"));
            return 0;
        case IDC_P2_AUTOPROBE:
            PipeStart(false);
            return 0;
        case IDC_P2_AUTOBRUTE:
            PipeStart(true);
            return 0;
        case IDC_P2_MULTI: {
            std::wstring sectors = g.multiSectors.empty() ? std::wstring(L"1,3,5") : g.multiSectors;
            if (!PromptText(L"多扇区同密钥爆破", L"目标扇区列表（逗号分隔，至少 2 个）：", sectors)) return 0;
            std::vector<int> parsed;
            std::wstring cur;
            for (std::size_t i = 0; i <= sectors.size(); ++i) {
                wchar_t ch = i < sectors.size() ? sectors[i] : L',';
                if (ch == L',' || ch == L' ' || ch == L'，') {
                    if (!cur.empty()) { parsed.push_back(_wtoi(cur.c_str())); cur.clear(); }
                } else cur.push_back(ch);
            }
            if (parsed.size() < 2) {
                AppendTerm(L"[错误] 至少需要 2 个扇区，已取消。\r\n", ui::orange);
                return 0;
            }
            for (int x : parsed) if (x < 0 || x > 15) {
                AppendTerm(L"[错误] 扇区号超出 0..15。\r\n", ui::orange);
                return 0;
            }
            g.multiSectors = sectors;
            if (!g.suppressMultiConfirm) {
                bool checked = false;
                std::vector<std::wstring> sec{
                    L"一、前置条件自查\n  · 你是否已确认目标密钥至少写在 2 个扇区（或多张卡）上？\n  · 未满足时本模式会跑完全部候选仍无法收敛，白白消耗时间。",
                    L"二、原理说明\n  本模式采集多个扇区的首次认证应答（uid + 加密 nonce + 奇偶校验错误位），对候选密钥空间做多列表求交过滤，再在线验证剩余候选。",
                    L"三、时间预期\n  · 采集阶段：数秒至数十秒\n  · 候选过滤：取决于复用样本数，N\u22653 通常分钟级\n  · 在线验证：候选多时可达小时级，期间设备持续工作、可能发热",
                    L"四、硬件依赖警告\n  本模式依赖 parity error（奇偶校验错误位）采集；若当前设备/驱动采不到该值，过滤强度下降、验证时间大幅延长。",
                    L"五、授权声明\n  仅限对自有卡片及获得明确授权的系统进行安全评估，不得用于未授权用途。"};
                if (!ShowRiskConfirm(hwnd, L"\u26a0 多扇区同密钥爆破模式 \u2014 执行前请确认", sec,
                                     L"不再提示（\u201c软件设置\u201d里可重新开启）", &checked)) {
                    AppendTerm(L"[取消] 未执行任何采集动作。\r\n", ui::logInfo);
                    return 0;
                }
                if (checked) g.suppressMultiConfirm = true;
            }
            MrStart(parsed);
            return 0;
        }
        case IDC_P2_MANUALCLI:
            OnManualCli();
            return 0;
        case IDC_P1_LOADKEYS:
        case IDC_P2_SELECTKEY:
            OnLoadKeys();
            return 0;
        case IDC_P2_DUMPFILE:
            OnSelectDump();
            return 0;
        case IDC_P2_DIFF:
            OnDiff();
            return 0;
        case IDC_P2_HEX:
            ShowHexEditorWindow(hwnd, g.uiFont, g.dumpFile);
            return 0;
        case IDC_P2_OFFLINE:
            AppendTerm(L"[离线端] 只做本地文件操作：差异比较、Hex 编辑器。\r\n", ui::logInfo);
            return 0;
        case IDC_P3_APPLY:
            PushUiToSettings();
            SaveSettings();
            ApplyFonts();
            AppendTerm(L"[信息] 设置已保存。\r\n", ui::logOk);
            SetStatus(T(L"空闲", L"Idle"));
            return 0;
        case IDC_P3_BROWSE: {
            std::wstring dir = g.toolDir;
            if (PromptText(T(L"工具目录", L"Tool folder"), L"nfc-bin 所在目录（绝对路径）：", dir)) {
                g.toolDir = dir;
                SetWindowTextW(g.hToolDir, dir.c_str());
            }
            return 0;
        }
        case IDC_P3_TERMCOLOR: {
            static COLORREF custom[16]{};
            CHOOSECOLORW     cc{};
            cc.lStructSize  = sizeof(cc);
            cc.hwndOwner    = hwnd;
            cc.lpCustColors = custom;
            cc.rgbResult    = g.termColor;
            cc.Flags        = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorW(&cc)) {
                g.termColor = EnsureVisible(cc.rgbResult);
                InvalidateRect(g.hTerm, nullptr, TRUE);
                SaveSettings();
            }
            return 0;
        }
        case IDC_P3_ABOUT:
            ShowAboutDialog(hwnd);
            return 0;
        default:
            break;
        }

        for (const auto* def = kActions; def->label; ++def) {
            if (def->id == id && def->tool && *def->tool) {
                RunAction(*def);
                return 0;
            }
        }
        return 0;
    }

    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_CLOSE) {
            if (g.job.Running()) {
                if (MessageBoxW(hwnd, L"还有任务在运行，确定退出并终止它吗？", L"确认退出",
                                MB_ICONQUESTION | MB_YESNO) != IDYES) {
                    return 0;
                }
                g.job.Stop();
            }
        }
        break;

    case WM_CLOSE:
        PushUiToSettings();
        SaveSettings();
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g.logFile != INVALID_HANDLE_VALUE) CloseHandle(g.logFile);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ------------------------------------------------------------------- entry
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
    g.inst   = inst;
    g.exeDir = ExeDir();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);
    LoadLibraryW(L"Msftedit.dll");

    g.uiFont = CreateFontW(
        -12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"SimSun"
    );

    LoadSettings();

    const wchar_t* cls = L"NfcPlusGui";
    WNDCLASSEXW    wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = cls;

    wchar_t icoPath[MAX_PATH]{};
    lstrcpyW(icoPath, g.exeDir.c_str());
    lstrcatW(icoPath, L"\\nfc_128.ico");
    if (HICON ico = (HICON)LoadImageW(nullptr, icoPath, IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE)) {
        wc.hIcon   = ico;
        wc.hIconSm = ico;
    }
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, cls, L"NFC 密钥工具箱 — MIFARE Classic",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 742, 598,
        nullptr, nullptr, inst, nullptr
    );
    if (!hwnd) return 1;

    if (cmdLine && wcsstr(cmdLine, L"--about")) {
        ShowWindow(hwnd, SW_HIDE);
        ShowAboutDialog(nullptr);
        DestroyWindow(hwnd);
        return 0;
    }

    // ---- 1) 首次启动：选择语言 ----
    {
        wchar_t buf[64]{};
        GetPrivateProfileStringW(L"gui", L"lang", L"", buf, 64, SettingsPath().c_str());
        if (buf[0] == 0) {
            Lang chosen = Lang::Zh;
            if (!ShowLanguageDialog(hwnd, chosen)) {
                DestroyWindow(hwnd);
                return 0;
            }
            gLang = chosen;
            WritePrivateProfileStringW(L"gui", L"lang", gLang == Lang::En ? L"en" : L"zh",
                                       SettingsPath().c_str());
        } else {
            gLang = (buf[0] == L'e' || buf[0] == L'E') ? Lang::En : Lang::Zh;
        }
    }

    // ---- 2) 使用前必须先同意《使用说明与免责协议》 ----
    if (!g.agreed) {
        bool forever = false;
        std::vector<std::wstring> terms{
            T(L"一、使用说明\n"
              L"  · 本工具通过读卡器读写 MIFARE Classic 卡片，需要 PN532 / ACR122U 等 libnfc 兼容设备。\n"
              L"  · 常规流程：检测连接 → 扫描卡片 → 读取/破解 → 写入。\n"
              L"  · 写卡前请到“软件设置”取消勾选“数据写入保护”，否则写卡会被拦截。\n"
              L"  · 每张卡只能保证对你自己的数据有效，写错卡无法还原，请自行备份。",
              L"1. Usage\n"
              L"  · This tool reads/writes MIFARE Classic cards through a PN532 / ACR122U or compatible reader.\n"
              L"  · Typical flow: detect reader -> scan card -> read/crack -> write.\n"
              L"  · Before writing, uncheck \"Write protection\" in Settings, or the write is blocked.\n"
              L"  · Only your own data is guaranteed to work; a wrong write may be unrecoverable. Back up first."),

            T(L"二、免责协议\n"
              L"  · 仅限对自有卡片，或已获得明确书面授权的系统，进行安全评估与数据恢复。\n"
              L"  · 不得用于未授权用途；因使用本工具造成的任何直接或间接损失，由使用者自行承担。\n"
              L"  · 本软件按“原样”提供，不附带任何明示或默示担保。\n"
              L"  · 请遵守你所在国家/地区的法律法规；继续使用即视为你已理解并接受本协议。",
              L"2. Disclaimer\n"
              L"  · For security assessment and data recovery on cards you own or systems you are explicitly\n"
              L"    authorized in writing to test.\n"
              L"  · Do not use for unauthorized purposes. Any loss caused by using this tool is your own.\n"
              L"  · Provided \"AS IS\", without warranty of any kind, express or implied.\n"
              L"  · Follow your local laws. Continuing means you understand and accept these terms."),

            T(L"三、关于“我永远同意此协议”\n"
              L"  · 勾选后本协议不再弹出，记录保存在 data\\nfc-key-toolbox.ini 的 agreed=1。\n"
              L"  · 想重新查看：删除该 ini，或把 agreed 改为 0。",
              L"3. About \"I always agree\"\n"
              L"  · If checked, this dialog will not show again; stored as agreed=1 in data\\nfc-key-toolbox.ini.\n"
              L"  · To review again: delete that ini or set agreed=0.")
        };
        if (!ShowRiskConfirm(hwnd,
                             T(L"使用说明与免责协议 — 请阅读后同意", L"Usage & Disclaimer - please read before use"),
                             terms, T(L"我永远同意此协议", L"I always agree to this agreement"), &forever,
                             T(L"同意并继续", L"Agree and continue"), T(L"不同意，退出", L"Decline and exit"))) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (forever) {
            g.agreed = true;
            SaveSettings();
        }
    }

    // ---- 3) 语言确定后构建界面 ----
    BuildTabs();
    BuildConsole();
    SetStatus(T(L"空闲", L"Idle"));

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    AppendTermNow(L"Hello, cardman!\r\n", ui::logText);
    AppendTermNow(T(L"首次运行建议点击“检测设备”以加快后续运行速度\r\n",
                    L"Tip: click \"Detect reader\" once to speed up later runs.\r\n"),
                  ui::logInfo);
    AppendTermNow(L"#软件版本 0.2.0-plus\r\n", ui::logOk);
    SetStatus(T(L"空闲", L"Idle"));

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
