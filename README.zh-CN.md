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
