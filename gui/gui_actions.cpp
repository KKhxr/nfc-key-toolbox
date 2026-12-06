// SPDX-License-Identifier: GPL-3.0
#include "gui_actions.h"

#include "gui_ids.h"

// Placeholders understood by the GUI:
//   {dump} 当前转储文件  {keys} keys.mfd  {key} 12 位密钥
//   {uid}  卡 UID        {skip} {end} 分片参数
const ActionDef kActions[] = {
    // -------------------------------------------------------------- 复制卡模式
    {IDC_P1_RESTORE, L"一键还原卡", L"mfoc.exe", L"-O \"{dump}\"", 0},
    {IDC_P1_READUID, L"从UID卡读回", L"nfc-mfclassic.exe", L"R a u \"{dump}\"", 0},
    {IDC_P1_NESTED,
     L"知一密破解",
     L"nfc-staticnested-plus.exe",
     L"--dump \"{dump}\" --dump-keys \"{dump}.keys.txt\"",
     kFlagNeedKey | kFlagPlus},
    {IDC_P1_READKNOWN, L"已知密钥读取", L"nfc-mfclassic.exe", L"r a u \"{dump}\" \"{keys}\"", kFlagNeedKeys},
    {IDC_P1_WRITE_TPUID,
     L"写(TP)UID卡",
     L"nfc-mfclassic.exe",
     L"W a u \"{dump}\" \"{keys}\"",
     kFlagWrite | kFlagNeedKeys},
    {IDC_P1_WRITE_CFUID, L"写C/FUID卡", L"nfc-mfclassic.exe", L"W a u \"{dump}\"", kFlagWrite},
    {IDC_P1_LOCKUID, L"锁UID卡", L"nfc-mfsetuid.exe", L"-l", kFlagWrite},
    {IDC_P1_WRITE_NORMAL,
     L"写入普通卡",
     L"nfc-mfclassic.exe",
     L"w a u \"{dump}\" \"{keys}\"",
     kFlagWrite | kFlagNeedKeys},

    // ------------------------------------------------------------ 高级操作模式
    {IDC_P2_READ1, L"读M1", L"nfc-mfclassic.exe", L"r a u \"{dump}\"", 0},
    {IDC_P2_WRITE1, L"写M1", L"nfc-mfclassic.exe", L"w a u \"{dump}\" \"{keys}\"", kFlagWrite | kFlagNeedKeys},
    {IDC_P2_CLEAR1, L"清M1", L"nfc-mfclassic.exe", L"f a u \"{dump}\"", kFlagWrite},
    {IDC_P2_UIDREAD, L"UID读", L"nfc-list.exe", L"-v", 0},
    {IDC_P2_UIDRESET, L"UID重置", L"nfc-mfsetuid.exe", L"-f", kFlagWrite},
    {IDC_P2_UIDFULL, L"UID全格", L"nfc-mfsetuid.exe", L"-f", kFlagWrite},
    {IDC_P2_UIDWRITE, L"UID写", L"nfc-mfclassic.exe", L"W a u \"{dump}\"", kFlagWrite},
    {IDC_P2_UIDNUMBER, L"UID写号", L"nfc-mfsetuid.exe", L"\"{uid}\"", kFlagWrite | kFlagNeedUid},
    {IDC_P2_LOCKUID, L"锁uid", L"nfc-mfsetuid.exe", L"-l", kFlagWrite},
    {IDC_P2_CUIDWRITE, L"CUID写", L"nfc-mfclassic.exe", L"W a u \"{dump}\"", kFlagWrite},
    {IDC_P2_MF08FIX, L"MF08 CUID修复", L"mff08.exe", L"w a u \"{dump}\" \"{keys}\"", kFlagWrite | kFlagNeedKeys},
    {IDC_P2_MF0READ, L"MF0读", L"nfc-mfultralight.exe", L"r \"{dump}\"", 0},
    {IDC_P2_MFOC, L"全加密爆破", L"mfoc.exe", L"-O \"{dump}\"", 0},
    {IDC_P2_DETECT, L"检加密", L"mfdetect.exe", L"-O \"{dump}\"", 0},
    {IDC_P2_DICT, L"字典测试", L"mfoc.exe", L"-f \"{keys}\" -O \"{dump}\"", kFlagNeedKeys},
    {IDC_P2_HARDNESTED, L"HardNested", L"libnfc_hardnested.exe", L"", 0},

    {0, nullptr, nullptr, nullptr, 0},
};
