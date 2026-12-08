> **二次开发分支**：本仓库是 [NFC 密钥工具箱](README.zh-CN.md) 的开发分支，
> 在上游 staticnested 之上增加了候选分片、断点续跑、候选池导出 / 多扇区求交与图形前端。
> 上游原版说明见下方内容。
# nfc-staticnested

This project ports the `hf mf staticnested` command from proxmark3 to the libnfc world.

## 实测性能

同一张卡、同一组样本的对照实测（FM11RF08S，静态 nonce 变体）：

| 方法 | 耗时 | 原因 |
|---|---|---|
| 原版 2nt（撞上两次 NtEnc 相同） | ~4 小时 | 64207 个候选需逐个在线验证，卡速约 5 keys/s |
| 重试碰运气换样本 | 不可控 | 依赖 nonce 窗口位置偶然不同 |
| **本工具多扇区联合过滤** | **~6 秒** | 6 次采集（约 5 秒）+ 内存求交（毫秒级）+ 1 次在线验证（约 1 秒） |

关键点：原卡曾出现两次采集 keystream 完全相同（`F1A762C2 / F1A762C2`）的最坏情况，
原版攻击在该场景下是确定性失败。本工具通过多次采集多窗口求交，
将候选从 64207 收敛到个位数，把最坏情况从 4 小时压缩到约 6 秒。

## 适用卡型

本工具覆盖 **Mifare Classic 体系的双攻击路线**，按芯片弱点自动/手动选择：

| 芯片 | 攻击路线 | 工具入口 | 速度 |
|---|---|---|---|
| FM11RF08S（复旦，2020 后） | staticnested（静态 nonce） | 多扇区同密钥 / 一键爆破 | 秒级 |
| FM11RF08 / FM11RF32 / FM1208-10 | 后门密钥 / staticnested | 多扇区同密钥 | 秒级 |
| 原装 NXP Mifare Classic S50/S70 | nested / HardNested | 高级操作模式 → 破解工具 | 分钟~小时级 |
| Gen1/Gen2/Gen3 魔术卡 | 无需破解，后门直写 | UID/CUID/FUID 卡操作 | 即时 |

- **静态 nonce 变体**（复旦系）：走本项目的核心优化路线——多扇区联合过滤，
  最坏情况从 4 小时压到约 6 秒，详见「实测性能」
- **原装 NXP Classic**：弱点是弱 PRNG 而非静态 nonce，走 nested / HardNested
  路线（GUI「破解工具」分组内含 HardNested，可在软件设置中切换单线程计算）
- **不适用**：Mifare Plus（AES）、DESFire、CPU 卡——协议体系不同

**支持卡型范围**：SAK=08 / 18 / 28 的卡片（SAK 28 无一键解密）。
复制 S70 卡需在高级界面取消勾选「数据写入保护」。

**如何判断手里的卡**：用 `hf mf info`（Proxmark3）或同类工具读取芯片型号；
Classic 家族常见 ATQA `0004` + SAK `08`（1K）/ `18`（4K）。
芯片类型与应用场景无关——同样是“门禁卡”，新旧批次可能分别属于上表的不同行。

## 界面预览

原生 Win32 图形界面，中英双语，三个功能页：

### 复制卡模式

面向常见复制流程的引导式界面：检测连接 → 扫描卡片 → 检测加密 →
读取原卡（一键解原卡 / 知一密破解 / 已知密钥读）→ 写入新卡（UID/CUID/FUID/普通卡）。

![复制卡模式](docs/screenshot-clone.png)

### 高级操作模式

完整功能面板，八个分组：设备控制、普通卡操作、UID/UFUID 卡操作、C/FUID 卡操作、
集成辅助工具（差异比较 / MFF08修复 / Hex编辑器）、破解工具（MFOC读 / 知一密 /
全加密爆破 / 检加密 / 字典测试 / HardNested）、自动流程（一键探测 / 一键爆破 /
多扇区同密钥）、运行与终端（清终端 / 存日志 / 停运行 / 离线端）。

![高级操作模式](docs/screenshot-advanced.png)

### 软件设置

卡操作开关（自动判断Key / 数据写入保护 / CUID写空卡补丁）、界面设置、
优化设置（减少找设备延迟 / 指定设备）、HardNested 单线程计算开关、
多扇区模式弹确认框开关、nfc-bin 工具目录配置。

![软件设置](docs/screenshot-settings.png)

演示视频见 README 顶部链接。命令行用法（分片 / 续跑 / 求交的完整示例）见 [docs/命令行使用示例.md](docs/命令行使用示例.md)。

## Features

- Reimplemented using C++23 and [nfcpp](https://github.com/Redbeanw44602/nfcpp).
- Good cross-platform compatibility.
- Easy to use and works well.

## Why port?

- For non-RFID specialists in developing countries, the proxmark3 might not be cost-effective.
- Furthermore, PN532 can perform almost all tag-based attacks, so it's time to fill that gap.

## Installation

### Via Package Manager

Archlinux ([AUR](https://aur.archlinux.org/packages/nfc-staticnested-git))

```
yay -S nfc-staticnested-git
```

*If you have packaged for other distributions, feel free to add them here.*

### Via Pre-built Binaries

The [release](https://github.com/Redbeanw44602/nfc-staticnested/releases) page provides pre-built binaries for Linux / MacOSX / Windows, covering the latest commits.

*Linux pre-built executables require glibc >= 2.30.*

### Via Self-built

To build this project by yourself, you need:

 - [Xmake](https://xmake.io/guide/quick-start.html)
 - Compiler that supports C++23
   - `GCC >= 15` or `Clang >= 21` are recommended.
   - Clang 20 is not supported: https://github.com/llvm/llvm-project/issues/133132
   - Apple Clang is the worst compiler and is therefore unsupported.
   - MSVC cannot be used because: https://github.com/nfc-tools/libnfc/pull/734

Once you have everything ready:

```
xmake
```

Good luck!

## Usage

The default mode assumes the tag type is 1K and does not save anything, only print the keychain to stdout.

```bash
# If no parameters are specified, the default mode will be used.
nfc-staticnested
```

For `mini`/`2k`/`4k` tags, use -m to specify:

> [!NOTE]
> These tags may lack testing; please see below.

```bash
nfc-staticnested -m 2k
```

To dump tags or generate a list of keys using `--dump` or `--dump-keys`, you need to provide a writable path.

```bash
nfc-staticnested --dump mycard.dump --dump-keys keys.txt
```

Staticnested attacks require at least one valid key; additional keys can be added using the `-k` option.

> [!NOTE]
> You should provide the full 48-bit key.

```bash
nfc-staticnested -k ABCDEFABCDEF -k 114514191981
```

View the full help text.

```bash
nfc-staticnested --help
```

## Important Note ⚠

For tags with two identical NtEncs, we may need to test tens of thousands of keys, which could take hours.

> [!CAUTION]
> **I am not responsible for any damage that may result.**  
> Please be mindful of heat dissipation when running the card reader for extended periods.

```
Attacking sector 1...
NtEnc_0 = 01200145 KeyStream_0 = DB7EFDC7
NtEnc_1 = 01200145 KeyStream_1 = DB7EFDC7
Found 73934 candidate keys.
Testing keys... (252/73934) 4.85 keys/s, estimated time: 4 hr, 13 min, 24 sec. (worst-case scenario)
```

If two different NtEncs can be obtained, a large number of candidate keys will be filtered out, and the attack time will be greatly reduced.

```
Attacking sector 0...
NtEnc_0 = 8EEF8F86 KeyStream_0 = EE5E3073
NtEnc_1 = 422B624D KeyStream_1 = 5CD5B759
Found 1 candidate keys.
KeyA found, is D0A758222680. (1 keys tested)
```

So, good luck! ;)

## Seeking help

I am not an RFID researcher, therefore I lack test samples or some hardwares. If you have any of the following, I would appreciate it if you could submit an issue to let me know if it is works or not.

- Can it work on the ACR122U?
- Can it work on Mifare Classic Mini/2K/4K?
- Can it work on MacOSX?

I have tested it in the following environments:

- PN532 + Mifare Classic 1K + Two Identical NtEncs + Archlinux

## Going further

There are plans to continue implementing `nfc-isen` (for static encrypted nonce) and support the exploit of the [fm11rf08s backdoor](github.com/RfidResearchGroup/proxmark3/blob/master/client/pyscripts/fm11rf08s_recovery.py).

If the tag contains a backdoor, `nfc-staticnested` will exit and print:

```
This tag has fm11rf08s backdoor, try nfc-isen?
```

Please give me a ⭐, thank you.

## Credits

- [Proxmark3](https://github.com/RfidResearchGroup/proxmark3)
- [nfcpp](https://github.com/Redbeanw44602/nfcpp)

## LICENSE

GPLv3
