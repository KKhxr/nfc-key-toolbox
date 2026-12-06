// SPDX-License-Identifier: GPL-3.0
/*
 * Minimal hex viewer/editor for .mfd dumps.
 *
 * It renders the classic "offset  16 bytes  |ascii|" layout into an editable
 * text box; "淇濆瓨" parses the hex columns back into bytes. Only whole lines of
 * 16 bytes are accepted, which is what every .mfd produced by the libnfc tools
 * looks like.
 */

#pragma once

#include <windows.h>

#include <string>

void ShowHexEditorWindow(HWND owner, HFONT uiFont, const std::wstring& initialFile);
