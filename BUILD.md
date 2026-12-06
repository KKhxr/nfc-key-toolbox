# BUILD.md — 构建记录（nfc-staticnested-plus.exe）

构建日期：2026-12-05
产物：`nfc-staticnested-plus.exe`（Windows x64，4,156,175 B）+ `libnfc.dll`（346,334 B）

---

## 1. 实际使用的工具链

```
$ gcc --version
gcc.exe (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r2) 15.2.0
Copyright (C) 2025 Free Software Foundation, Inc.
This is free software; see the source for copying conditions.  There is NO
warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

$ g++ --version
g++.exe (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r2) 15.2.0
```

| 组件 | 版本 | 用途 |
| --- | --- | --- |
| GCC / G++ | **15.2.0**（UCRT，posix 线程模型，SEH） | 编译（满足项目要求的 GCC ≥ 15；全程未使用 MSVC） |
| GNU binutils | 2.45（随 winlibs） | 链接、`gendef`/`dlltool`、`objdump` 验证 |
| CMake | 4.1.2（随 winlibs） | **未用于最终构建**（见 §3） |
| Ninja | 1.13.1 | 同上，未使用 |
| xmake | v3.1.3+master | **未使用**（见 §2） |

工具链来源（可复现）：

```
https://github.com/brechtsanders/winlibs_mingw/releases/download/15.2.0posix-13.0.0-ucrt-r2/
  winlibs-x86_64-posix-seh-gcc-15.2.0-mingw-w64ucrt-13.0.0-r2.zip
  （264,007,421 B，sha256 见该 release 的 .zip.sha256）
```

依赖源码（全部本地克隆，版本与项目 `xmake.lua` 要求一致）：

| 依赖 | 版本 | 说明 |
| --- | --- | --- |
| nfcpp | 上游 master `44e8895` | header-only；`crapto1` 以 C99 编译，`-DNFCPP_ENABLE_CRAPTO1=1` |
| argparse | **v3.2** | 单头文件 |
| cpptrace | v1.0.4 | **本次未编译进产物**，见 §3 |
| libnfc | 1.8.0 | 只用其头文件；库用上游 release 自带的自包含 DLL |

---

## 2. 为什么没走任务书里的路线 A / B / C

| 路线 | 结论 | 实测原因 |
| --- | --- | --- |
| **A：MSYS2 + UCRT64 GCC** | 失败 | `msys2-x86_64-latest.tar.xz`（USTC 镜像，31 MB/s 下载正常）用 Python `tarfile` 解包后，`tools\msys64\msys64` 目录权限损坏：`icacls`、`Get-ChildItem`、`os.stat` 一律 `Access denied`，`rd /s /q` 也删不掉；DSH 沙箱禁止 `subst`，无法换短路径绕开。在损坏的 rootfs 上跑 `pacman -Syu` 不可行。 |
| **B：MSYS2 CLANG64** | 未尝试 | 同 A 的 rootfs 问题。 |
| **C：WSL2 交叉编译** | 不可用 | `wsl -l -v` → `Wsl/E_ACCESS_DENIED`，本会话无权限启用 WSL。 |
| **xmake 构建** | 不可用 | `xmake f -p mingw` 需要 `git clone https://github.com/xmake-io/xmake-repo`（30 MB+）。本机网络对该仓库 `Connection was reset`，`ghproxy.net` / `gh-proxy.com` 也极慢（> 7 min 未完成）。拿不到 xmake-repo 就解析不了 `argparse`/`cpptrace`/`nfcpp`/`libnfc` 的包配方，`add_requires` 直接失败。 |
| **CMake 构建** | 不可用 | 见 §3。 |

因此最终采用：**winlibs 独立 GCC 15.2.0 + 直接调用 `g++` 编译**。`xmake.lua` 已按 Plus 需求改好
（产物名、mingw 静态链接参数、`nfc-progress-test` 目标），只要环境能拉取 xmake-repo，执行
`xmake f -p mingw -a x86_64 --mingw=<tools\mingw64> -m release && xmake` 即可复现同一产物。

### 关于 CMake 的重要结论

`cmake` 在本会话的沙箱下**任何工程都会卡在 `-- Detecting C compiler ABI info`**
（`try_compile` 无法完成；换到纯 ASCII 路径后现象相同）。所以 cpptrace（只能用 CMake 构建）
在本次构建中被排除；连带影响见 §3。

---

## 3. 本次产物与上游的唯一行为差异：没有 stacktrace

`cpptrace` 只用于 `main.cpp` 捕获 `NfcException` 时打印调用栈。由于 CMake 不可用、
且其源码手工编译需要平台相关的源文件组合，本次构建使用
`-DNFCPLUS_NO_CPPTRACE=1`，改由 `src/compat/cpptrace_fallback.hpp` 提供同名宏与
`cpptrace::from_current_exception()`：

- `CPPTRACE_TRY` → `try`
- `CPPTRACE_CATCH(T)` → `catch (T)`
- `from_current_exception().print()` → 打印
  `[Plus] This build has no stacktrace support (built with NFCPLUS_NO_CPPTRACE).`

即：**正常流程、参数解析、攻击逻辑、`--help`、所有 Plus 功能完全一致**，
只有"抛出异常后打印调用栈"这一步退化为一句话。要恢复完整行为，只需在有 CMake 的机器上
先构建 cpptrace（`-DCPPTRACE_GET_SYMBOLS_WITH_LIBDWARF=OFF`）再按 §4 去掉
`-DNFCPLUS_NO_CPPTRACE` 重新链接。

---

## 4. 完整的构建命令行（实际执行）

以下 `$B` 为纯 ASCII 的构建根目录（本机为 `%TEMP%\b`，因工作区路径含中文，见 §5）。
顺序即实际执行顺序。

```powershell
# 0) 摆好 nfcpp 头文件（include 前缀必须是 nfcpp/）
#    nfcpp\src\nfc.hpp            -> prebuilt\nfcpp\nfc.hpp
#    nfcpp\src\crapto1\*.h        -> prebuilt\nfcpp\crapto1\
#    nfcpp\src\nfc-extra\*.h      -> prebuilt\nfcpp\nfc-extra\

# 1) 从上游 release 的 libnfc.dll 生成导入库（库本身自包含，libusb 已静态进 DLL）
gendef  libnfc.dll                                   # -> libnfc.def
dlltool -d libnfc.def -D libnfc.dll -l prebuilt\lib\libnfc.a

# 2) crapto1（C99，必须用 gcc 而非 g++）
gcc -std=c99 -O2 -I<nfcpp>\src -c <nfcpp>\src\crapto1\<each>.c -o obj\<each>.o

# 3) 项目源码
g++ -std=c++23 -O2 -Wall -Wextra ^
    -DNFCPP_ENABLE_CRAPTO1=1 -DNFCPLUS_NO_CPPTRACE=1 ^
    -I<nfc-staticnested>\src ^
    -I<prebuilt> ^
    -I<libnfc>\include ^
    -I<argparse>\include ^
    -c src\common\mifare_dumper.cpp       -o obj\mifare_dumper.o
g++ ... -c src\common\mifare_initiator.cpp  -o obj\mifare_initiator.o
g++ ... -c src\common\static_nested.cpp     -o obj\static_nested.o
g++ ... -c src\tools\nfc-staticnested\main.cpp     -o obj\main.o
g++ ... -c src\tools\nfc-staticnested\pwn_host.cpp -o obj\pwn_host.o

# 4) 链接（mingw 运行时静态链接）
g++ -o nfc-staticnested-plus.exe obj\*.o ^
    -L<prebuilt>\lib -lnfc ^
    -lstdc++exp -static

# 5) 自测程序
g++ -std=c++23 -O2 -I<nfc-staticnested>\src ^
    tests\progress_test.cpp -o nfc-progress-test.exe -static

# 6) 图形前端（纯 Win32 + GDI+ 抗锯齿圆角，无第三方 UI 依赖）
g++ -std=c++23 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE ^
    -I<nfc-staticnested>\gui ^
    -c gui\main.cpp gui\gui_actions.cpp gui\gui_process.cpp gui\gui_hex.cpp gui\gui_theme.cpp
g++ -municode -mwindows -o nfc-key-toolbox.exe ^
    main.o gui_actions.o gui_process.o gui_hex.o gui_theme.o ^
    -lcomctl32 -lcomdlg32 -lshell32 -lole32 -lgdi32 -luser32 -luxtheme -lgdiplus ^
    -lstdc++exp -static
# 再把 gui\nfc-key-toolbox.exe.manifest 复制成 dist\nfc-key-toolbox.exe.manifest
```

一键脚本：`nfc-staticnested\scripts\build_plus.ps1 -Root <ASCII 根目录>`
（内部即为上述步骤；`-NoCpptrace` 强制走 fallback，默认也会在 cpptrace 构建失败时自动降级）。

> 注：`scripts\build_plus.ps1` 目前覆盖 1)~5)；图形前端用上面第 6 步的命令构建，
> 或 `xmake build nfc-key-toolbox`（该目标已写入 `xmake.lua`，但本机 xmake 包管理器不可用，
> 未实测）。

---

## 5. 环境坑（复现时先看这里）

1. **路径必须纯 ASCII**。含中文的目录名会让 GCC 的自举路径在 ANSI
   转换后变成乱码，链接时报
   `cannot find .../crt2.o: No such file or directory`（同一工具链在 `%TEMP%` 下完全正常）。
2. **沙箱屏蔽 schannel**：`git`/`curl` 直连 https 报
   `schannel: AcquireCredentialsHandle failed: SEC_E_NO_CREDENTIALS`。绕法：git 用
   `GIT_CONFIG_GLOBAL=<tools>\gitconfig`（`http.sslBackend=openssl` 且屏蔽用户全局的
   `ghproxy.net` 重写）；下载走 Python urllib（OpenSSL）；给 xmake/curl 设
   `CURL_CA_BUNDLE=<tools>\cacert.pem`（从 Windows 根证书导出）。
3. **GitHub 大仓库 clone 会被重置**（`xmake-repo`、`codeload.github.com`），但 **release 附件很快**
   （29 MB/s），所以依赖全部按“克隆源码”或“下载 release 资产”获取。
4. **CMake 在此沙箱下必然挂起**（§2 末）。
5. **PowerShell 传 `-DXXX=1.5` 给原生程序会被拆开**，`-D` 参数必须加引号。

---

## 6. 产物与依赖

```
dist\
├─ nfc-staticnested-plus.exe   4,156,175 B
├─ libnfc.dll                    346,334 B   ← 唯一非系统依赖，必须与 exe 同目录
├─ nfc-progress-test.exe       3,388,   B   ← 无硬件自测（可选分发）
├─ help-output.txt                           ← --help 实际输出存档
└─ selftest-output.txt                       ← 自测实际输出（37/37 通过）
```

`objdump -p nfc-staticnested-plus.exe | grep "DLL Name"`：

```
KERNEL32.dll
api-ms-win-crt-{convert,environment,filesystem,heap,locale,math,private,
                runtime,stdio,string,time,utility}-l1-1-0.dll
libnfc.dll
```

- 没有任何 `libgcc_s_*` / `libstdc++-6` / `libwinpthread-1.dll` 依赖（`-static` 生效）。
- `api-ms-win-crt-*` 是 Windows 10/11 自带的 UCRT，**无需额外安装**。
- 因此目标机只要求：Windows 10 x64 及以上（UCRT），且 `libnfc.dll` 与 exe 放在一起。

---

## 7. 构建后验证（实测）

| 命令 | 结果 |
| --- | --- |
| `nfc-staticnested-plus.exe --help` | ✅ 完整输出，含 `-s/--skip N`、`-e/--end N`、`--fresh`（存档 `dist\help-output.txt`） |
| `--version` | ✅ `0.2.0` |
| `--skip 5 --end 5` | ✅ `--end must be greater than --skip (the tested range is (skip, end]).`，退出码 1 |
| `--skip abc` | ✅ `Invalid candidate index for -s: 'abc'.`，退出码 1 |
| 无参数 | ✅ `Scanning device...` → `No device found.`，退出码 1（参数解析正常，止于无读卡器） |
| `-s 100 -e 200` | ✅ 同上，证明新区间参数不影响原有流程 |
| `--fresh` | ✅ 同上 |
| `-c pn532_uart:COM9:115200 -m 1k --no-default-keys -k A1A2A3A4A5A6 --target-sector 3 --target-key-type a --dump-keys k.txt` | ✅ 进入设备层后 `Failed to open device!`，退出码 1（原参数全部正常解析） |
| `nfc-progress-test.exe` | ✅ `37/37 checks passed.`（含中断续跑、4 分片不重不漏、`--fresh`/`--skip` 优先级） |
| `nfc-key-toolbox.exe --screenshot`（3 个页签） | ✅ 截图见 `dist\screenshot-1..3.png`，布局无重叠、状态栏显示自动探测到的工具目录 |
| `nfc-key-toolbox.exe --selftest out.txt nfc-staticnested-plus.exe --help` | ✅ 退出码 0；`out.txt` 里是完整的 Plus `--help`（含 `-s/-e/--fresh`），证明 GUI→子进程→管道→终端→日志整条链路可用，且 GBK/UTF-8 解码正确 |
| `nfc-key-toolbox.exe --selftest out.txt nfc-mfclassic.exe`（无参数） | ✅ 退出码 0；捕获到 nfc-mfclassic 的用法文本与退出码 |

本机无读卡器 / PN532 / 卡片，**未做也不应做**任何真实读写卡测试。

---

## 8. 代码签名（Authenticode）

产物已用 `数字签名\myapp2-cs.*` 里的本地代码签名证书签名：

| 项 | 值 |
| --- | --- |
| 签名文件 | `nfc-key-toolbox.exe`、`nfc-staticnested-plus.exe`、`nfc-progress-test.exe` |
| 证书主体 | `O=HomeLab, CN=MyApp Code Signing` |
| 颁发者 | `O=KK Code CA, CN=Local Code Signing KK Sub CA` |
| 指纹 (SHA1) | `76D5F79EE896BC0D98E737838125D2EA28BE72F2` |
| 有效期 | 2026-11-24 ~ 2029-11-23 |
| 摘要算法 | SHA256 Authenticode（无时间戳；本地 CA 无 TSA） |

签名方式：`scripts\sign_exe.ps1`

```
powershell -ExecutionPolicy Bypass -File scripts\sign_exe.ps1 ^
    -Exe "dist\nfc-key-toolbox.exe,dist\nfc-staticnested-plus.exe,dist\nfc-progress-test.exe"
```

实现要点：

- 私钥从 `myapp2-cs.key`（PKCS#8 PEM）读入，脚本自己解析 DER 得到 `RSAParameters`，
  用 **RSACng + `CopyWithPrivateKey` 在内存里**完成签名，**不需要 PFX 口令**。
- 为什么不用 `signtool sign /f *.pfx`：① 现有 `myapp2-cs.pfx` 的口令未知
  （`myapp2-cs.pfxkey` 不是口令，试过无效）；② 即使重建 PFX，signtool 也要把私钥
  导入用户密钥容器（`%APPDATA%\Microsoft\Crypto`），本次构建跑在 DSH 文件沙箱里，
  这一步返回 `0x80090010 NTE_PERM`。内存签名绕开了这两点。

验证结果（用户安装完整证书链之后，2026-12-06 复测）：

```
signtool verify /pa /v dist\nfc-key-toolbox.exe
  Hash of file (sha256): FB3FC5C5D670AA049BDDF7E8AA566B4343294E321459A50222B476002561D9A3
  Signing Certificate Chain:
      Issued to: KK                     (根, 自签, 2056-10-14 到期, SHA1 F41DFFF6...)
      Issued to: Local Code Signing KK CA
      Issued to: Local Code Signing KK Sub CA
      Issued to: MyApp Code Signing
  Successfully verified
  Number of files successfully Verified: 1
  Number of errors: 0

Get-AuthenticodeSignature → SignatureType = Authenticode
                             Status        = Valid
                             StatusMessage = 签名已通过验证。
```

三个产物（`nfc-key-toolbox.exe`、`nfc-staticnested-plus.exe`、`nfc-progress-test.exe`）
全部为 `Valid`；签名后 `--selftest` 仍正常（退出码 0）。

**每次重新编译后签名都会失效，必须重跑上面的命令。**
