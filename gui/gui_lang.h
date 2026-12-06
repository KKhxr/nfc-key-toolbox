// SPDX-License-Identifier: GPL-3.0
// 极简双语支持：T(中文, English) 根据当前语言返回其一。
#pragma once

#include <windows.h>

enum class Lang { Zh, En };

extern Lang gLang;

inline const wchar_t* T(const wchar_t* zh, const wchar_t* en) {
    return gLang == Lang::En ? en : zh;
}

// 语言选择对话框：返回 true 表示已选择；取消/关闭返回 false
bool ShowLanguageDialog(HWND owner, Lang& out);
