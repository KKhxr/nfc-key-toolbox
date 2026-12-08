# NFC 密钥工具箱（nfc-staticnested 二次开发分支）

> 本项目是 [nfc-staticnested](https://github.com/RedbeanW44602/nfc-staticnested) 的**二次开发分支**，
> 不是上游原版。在上游 staticnested 攻击的基础上增加了候选区间分片、断点续跑、
> 候选池导出 / 多扇区求交，并附带一个 Windows 图形前端。

## 项目地址

| 平台 | 地址 |
| --- | --- |
| B 站介绍视频 | <https://www.bilibili.com/video/BV17wC3zXEKM/> |
| B 站作者主页 | <https://space.bilibili.com/3546940740470917> |
| Gitee 仓库 | <https://gitee.com/KKhxr/nfc-key-toolbox> |
| GitHub 仓库 | <https://github.com/KKhxr/nfc-key-toolbox> |

## 相对上游多了什么

| 功能 | 说明 |
| --- | --- |
| 候选区间分片 | `--skip N` / `--end N`：把几万级候选池切给多台读卡器并行验证 |
| 断点续跑 | 每 100 个候选写一次 `progress_<sector>_<keytype>.txt`，中断后重跑自动续上 |
| 候选池导出 | `--dump-candidates FILE`：把恢复出的候选密钥写成一行一个，便于离线复算与求交 |
| 多扇区求交 | `--intersect a.txt,b.txt --out k.txt`：同一把密钥复用多个扇区时，用多个候选池求交把 2^16 级候选收敛到个位数 |
| 采样独立性告警 | 两次采样得到相同 keystream 时提示"样本不独立、候选池不会收缩"，避免白跑几小时 |
| 图形前端 | `gui/`：自绘 Win32 界面，含一键探测 / 一键爆破 / 多扇区同密钥爆破（带强制确认框）、日志落盘 |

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

## 目录

```
src/            攻击实现（上游代码 + Plus 改动）
  common/candidate_progress.h     候选分片 / 断点续跑
  common/candidate_intersect.h    候选池求交（纯集合运算，可单测）
  tools/nfc-staticnested/         Plus 主程序（--skip/--end/--dump-candidates/--intersect）
gui/            图形前端（自绘 UI，纯 Win32，无第三方依赖）
tests/          自检：分片与断点（37 项）、求交（18 项）、输出解析（13 项）
scripts/        构建与签名脚本
BUILD.md        构建记录、踩坑与实测结果
CHANGELOG.md    Plus 改动清单
```

## 构建

需要 MinGW-w64 GCC 15+（UCRT，x86_64），静态链接：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build_plus.ps1 -Root C:\nfcplus
```

`-Root` 必须是**纯 ASCII 路径**（GCC 在非 ASCII 路径下会找不到 crt/lib）。
详细步骤与依赖放置见 [BUILD.md](BUILD.md)。

## 自检

```powershell
nfc-progress-test.exe    # 37/37 checks passed.
pipeline-test.exe        # 13/13 checks passed.（GUI 输出解析）
intersect-test.exe       # 18/18 checks passed.（候选求交）
```

## 许可证

GPL-3.0，与上游一致。上游 `nfc-staticnested`、`nfcpp`、`libnfc` 及各命令行工具
遵循各自原许可证，本人仅对新增部分负责。

## 声明

仅限对**自有卡片**或获得明确授权的系统做安全评估，不得用于未授权用途。
