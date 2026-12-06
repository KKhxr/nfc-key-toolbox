# CHANGELOG

## nfc-staticnested-plus 0.2.0-plus

基于上游 [nfc-staticnested](https://github.com/Redbeanw44602/nfc-staticnested)
(`main`, commit `a0891c8`) 的 Plus 版本，仅新增**候选密钥测试阶段**的分段执行
与断点续跑能力。候选生成、密钥流计算、Crypto1 相关代码未做任何修改。

许可证沿用上游 GPL-3.0，`LICENSE` 未改动。

---

## 新增命令行参数

| 参数 | 说明 | 默认 |
| --- | --- | --- |
| `-s N`, `--skip N` | 跳过候选密钥池的前 N 个候选，从第 N+1 个开始在线验证 | `0`（与上游一致） |
| `-e N`, `--end N` | 只验证候选区间 `(skip, N]`，`N` 为候选池中的 1-based 序号 | 到候选池末尾 |
| `--fresh` | 忽略并删除同名进度文件，从第一个候选重新开始 | 关闭 |

参数校验：

- `--skip` / `--end` 必须是十进制无符号整数，否则报 `Invalid candidate index
  for ...`。
- `--end` 必须大于 `--skip`（被测区间是左开右闭的 `(skip, end]`），否则报
  `--end must be greater than --skip`。
- `--skip 0` 与不传 `--skip` 在行为上等价，但**显式传 `--skip` 会屏蔽进度
  文件**（见下）。

## 进度文件（断点续跑）

- 文件名：`progress_<sector>_<keytype>.txt`，例如 `progress_1_a.txt`，
  位于**当前工作目录**。每个 (扇区, 密钥类型) 一个文件。
- 内容：一行十进制数字，含义是**下一个待验证候选的全局序号（0-based）**，
  等价于"已经验证完成的候选数量"。
- 写入时机：每验证 100 个候选写一次；先写 `*.tmp` 再原子重命名，中断不会留下
  半截数字。
- 删除时机：**找到密钥**或**该区间全部验证完毕**时自动删除。
- 程序启动（开始攻击前）若发现同名进度文件且用户未显式指定 `--skip`，
  自动从记录位置继续，并打印：

  ```
  [Plus] 从第 251 个候选继续 (progress_1_a.txt).
  ```

优先级（高 → 低）：`--fresh` > 显式 `--skip` > 进度文件 > 从头开始。

- `--fresh`：删除旧进度文件（有则提示），从 `--skip`（默认 0）开始。
- 显式 `--skip`：忽略进度文件并提示，从给定位置开始；不删除进度文件。
- 两者都没有：从进度文件记录的位置继续。

> 续跑的位置是候选池中的**下标**。候选池由每次运行重新恢复（静态 nonce 的
> 随机性），所以续跑保证"不跳过未验证的候选"，最坏情况下重复验证不到 100 个
> 候选（即上次未落盘的尾部区间）。

## 进度行输出

原来：

```
Testing keys... (252/73934) 4.85 keys/s, estimated time: 4 hr, 13 min, 4 sec. (worst-case scenario)
```

现在（`N` 已包含 skip 偏移，为全局位置；`M` 为本次跳过的候选数）：

```
Testing keys... (252/73934) 4.85 keys/s, estimated time: 4 hr, 13 min, 4 sec. (worst-case scenario)
Testing keys... (17752/35000)  [已跳过 17500] 4.90 keys/s, estimated time: 58 min, 34 sec. (worst-case scenario)
```

未使用 `--skip` / 续跑时，输出与上游**逐字节一致**；仅在跳过数大于 0 时追加
`  [已跳过 M]` 片段。

其余输出（`Attacking sector ...`、`NtEnc_*`、`Found N candidate keys.`、
`KeyX found, is ...`、`Key chain:`、`--dump` / `--dump-keys` 的落盘提示）
保持原样。

## 新增的 `[Plus]` 日志

| 日志 | 含义 |
| --- | --- |
| `[Plus] 从第 N 个候选继续 (progress_X_y.txt).` | 从进度文件续跑 |
| `[Plus] --fresh: ignoring and removing progress_X_y.txt (recorded N).` | `--fresh` 丢弃进度 |
| `[Plus] --skip N given, ignoring progress file ... (recorded M).` | 显式 skip 覆盖进度 |
| `[Plus] Testing candidates [A, B] out of T (N keys).` | 本次验证的子区间 |
| `[Plus] Progress file: ... (saved every 100 tested keys).` | 启用的进度文件 |
| `[Plus] Progress saved: next candidate N, file ....` | 异常退出前保存的位置 |
| `[Plus] Candidate range is empty (skip=..., end=...), skipping sector ...` | 区间为空，跳过该扇区（避免死循环） |
| `[Plus] 进度 N 已到达该分片末尾 M。` | 进度文件已越过 `--end` |

## 行为差异 / 注意事项

1. `--end` 指定分片时，若该分片验证完仍未找到密钥，程序与上游一样以
   `No valid key found.` 退出（退出码 1）。多进程分片场景下这是预期结果：
   该分片的候选已全部排除。
2. 同一个工作目录下并行跑多个进程时，**只有攻击同一 (扇区, 密钥类型) 的进程
   才会共享进度文件**。要让 4 个读卡器分片同时跑同一张卡，请给每个进程不同的
   工作目录（或分片之间扇区不同），避免它们的检查点互相覆盖。
3. Windows 控制台会切换到 UTF-8 代码页（`SetConsoleOutputCP(65001)`），
   否则 `[已跳过 N]` 之类的中文进度文本会乱码。
4. 可执行文件名改为 `nfc-staticnested-plus.exe`（xmake `set_filename`），
   目标名仍为 `nfc-staticnested`；`nfc-isen` 目标未改动。
5. 新增自测程序 `tests/progress_test.cpp`（目标 `nfc-progress-test`），
   在无读卡器的机器上验证 `--skip` / `--end` / `--fresh` 与进度文件的
   全部边界行为。

## 未改动的部分

- `src/common/static_nested.cpp` 中 `collect_data` / `crypto1_get_16bits` /
  `recovery_sort` / `rollback_paired_states` / `find_intersection` 等候选生成与
  Crypto1 代码：零改动。
- `src/common/mifare_initiator.*`、`src/common/mifare_dumper.*`、
  `src/types.h`、`src/utility.h`：零改动。
- 原参数 `-c` / `-m` / `--force-detect-distance` / `--dump-keys` / `-d` /
  `--no-default-keys` / `-k` / `--target-sector` / `--target-key-type`：
  解析与语义完全一致。

## 文件清单

```
src/common/candidate_progress.h     新增：分片区间计算 + 进度文件读写（可单测）
src/common/static_nested.h          改：新增 CandidateRange 参数
src/common/static_nested.cpp        改：验证循环支持区间 + 进度落盘 + 全局进度行
src/tools/nfc-staticnested/main.cpp 改：新增 -s/-e/--fresh、UTF-8 控制台
src/tools/nfc-staticnested/pwn_host.h/.cpp
                                    改：解析续跑位置、构造区间、空区间保护
src/compat/cpptrace_fallback.hpp    新增：构建环境无 cpptrace 时的替身
                                        （-DNFCPLUS_NO_CPPTRACE，仅影响 stacktrace 打印）
tests/progress_test.cpp             新增：无硬件自测（37 项断言，全部通过）
scripts/build_plus.ps1              新增：MinGW GCC 15 一键构建脚本
gui/                                新增：图形化前端（nfc-key-toolbox.exe）
    main.cpp / gui_ids.h / gui_actions.{h,cpp}   窗口、三个页签、按钮→命令表
    gui_process.{h,cpp}                          子进程 + 管道 + 编码回退 + 停止
    gui_hex.{h,cpp}                              Hex 查看/编辑窗口
    gui_theme.{h,cpp}                            主题：深色标题栏、圆角卡片、
                                                 自绘按钮/页签、悬停与按下态
    nfc-key-toolbox.exe.manifest                    启用 ComCtl32 v6 视觉样式
dist/README-图形前端.md              新增：图形前端使用说明（按钮→命令对照表）
BUILD.md                            新增：工具链版本、完整命令行、绕行说明
xmake.lua                           改：产物名 nfc-staticnested-plus.exe、
                                        静态链接运行时、nfc-progress-test 与
                                        nfc-key-toolbox 目标
```

## 图形前端（nfc-key-toolbox.exe，新增）

纯 Win32 实现（无 Qt/wx 等第三方依赖，静态链接，约 870 KB），把 `nfc-bin` 里的
命令行工具与 `nfc-staticnested-plus.exe` 包成三页签界面：

- **复制卡模式**：检测连接 / 扫描卡片 / 一键还原卡 / 从UID卡读回 / 知一密破解 /
  加载密钥 / 已知密钥读取 / 写(TP)UID / 写C-FUID / 锁UID / 写入普通卡，
  以及 Plus 的 `skip / end / --fresh` 分片断点输入。
- **高级操作模式**：设备控制、读/写/清 M1、UID 全格/重置/写号/锁uid、CUID 写、
  差异比较、Hex 编辑器、MF0读、知一密、全加密爆破、检加密、字典测试、HardNested。
- **软件设置**：数据写入保护（默认开）、终端字号/颜色、工具目录、指定设备等。

行为约定：

- 界面上每次执行都会先打印**完整命令行**，再输出子进程的 stdout/stderr（UTF-8 优先、
  失败回退 GBK 解码），并同时写入 `gui-log-<时间戳>.txt`。
- **不直接读写卡片**，只调用 `nfc-bin` 里已有的工具；写卡类按钮默认被写入保护拦截，
  且需要二次确认。
- 找不到工具时提示它尝试过的路径；`--selftest <out.txt> <tool> [args]` 可在无界面
  情况下跑一遍工具并把终端内容写入文件，`--screenshot <bmp> --tab N` 用于截图。
- 详见 `dist/README-图形前端.md`。

## 构建说明

- 编译器：**GCC 15.2.0**（MinGW-w64 UCRT x86_64，winlibs r2）。本项目不支持 MSVC。
- 链接：`-static`（mingw 运行时静态），产物只依赖 `KERNEL32.dll`、系统 UCRT
  （`api-ms-win-crt-*`）以及 `libnfc.dll`；`libnfc.dll` 取自上游 release，
  自包含（libusb 已静态链接进该 DLL），须与 exe 放在同一目录。
- 本机（无 CMake 可用）的构建产物使用 `-DNFCPLUS_NO_CPPTRACE=1`，异常时只打印一句提示
  而不打印调用栈，其余行为与上游一致。详见 `BUILD.md`。
- 无读卡器环境下只验证到 `--help` / 参数校验 / 自测层面，未做真实卡片读写测试。
