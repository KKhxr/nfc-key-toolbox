// SPDX-License-Identifier: GPL-3.0
/*
 * Action table for the GUI frontend. Each entry maps a button id to a child
 * process invocation; the GUI only ever runs these tools, it never talks to
 * the card itself.
 */

#pragma once

#include <windows.h>

// Behaviour flags attached to a button.
enum : DWORD {
    kFlagWrite    = 1u << 0, // 写卡，受“数据写入保护”约束
    kFlagNeedKey  = 1u << 1, // 需要 12 位十六进制密钥（nfc-staticnested-plus -k）
    kFlagNeedKeys = 1u << 2, // 需要已加载的 keys.mfd
    kFlagNeedUid  = 1u << 3, // 需要用户输入 UID
    kFlagPlus     = 1u << 4, // nfc-staticnested-plus：追加 --skip/--end/--fresh
};

struct ActionDef {
    int            id;
    const wchar_t* label;
    const wchar_t* tool;
    const wchar_t* args;
    DWORD          flags;
};

// Terminated by an entry with a null label.
extern const ActionDef kActions[];
