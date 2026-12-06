// SPDX-License-Identifier: GPL-3.0
/*
 * Reusable modal risk-confirmation dialog.
 *
 * Used by long-running / destructive modes (multi-sector key reuse brute force,
 * card writing) that must not start before the operator has read and accepted
 * an explicit warning. The dialog is modal: the owner window is disabled while
 * it is open, so no background job can be started from the UI.
 */

#pragma once

#include <windows.h>

#include <string>
#include <vector>

// Shows the dialog and blocks until the user picks a button.
//   title          - window caption / header line
//   sections       - body paragraphs (already contain their own headings)
//   checkbox       - optional "do not show again" label, nullptr to hide
//   checkboxValue  - in/out state of that checkbox
// Returns true only when the user pressed the confirm button.
bool ShowRiskConfirm(
    HWND                             owner,
    const wchar_t*                   title,
    const std::vector<std::wstring>& sections,
    const wchar_t*                   checkbox,
    bool*                            checkboxValue,
    const wchar_t*                   confirmLabel = L"我已确认，继续",
    const wchar_t*                   cancelLabel  = L"取消"
);
