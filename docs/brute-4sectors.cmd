@echo off
chcp 936 >nul
setlocal enabledelayedexpansion
title NFC 密钥工具箱 - 1~4 扇区同密钥爆破

rem ============================================================
rem  多扇区同密钥爆破：逐扇区采集候选池 -> 离线求交 -> 验证
rem  用法：把本脚本放在 nfc-key-toolbox.exe 同级目录，双击运行
rem  可按需修改下面的配置区
rem ============================================================

set "EXE=%~dp0ext\nfc-staticnested-plus.exe"
set "WORK=%~dp0work"
set "SECTORS=1 2 3 4"
set "KT=a"
set "CONN="

if not exist "%EXE%" (
    echo [错误] 找不到程序：%EXE%
    echo        请把本脚本放在 nfc-key-toolbox.exe 同级目录。
    goto :fail
)
if not exist "%WORK%" mkdir "%WORK%" >nul 2>&1
if not exist "%WORK%" (
    echo [错误] 无法创建目录：%WORK%
    goto :fail
)

echo.
echo ============================================================
echo   NFC 密钥工具箱   多扇区同密钥爆破
echo ------------------------------------------------------------
echo   程序    ：%EXE%
echo   扇区    ：%SECTORS%
echo   密钥类型：%KT%    ^(a = KeyA, b = KeyB^)
echo   工作目录：%WORK%
echo ============================================================
if defined CONN echo   设备参数：-c "%CONN%"
echo   请确认读卡器已连接，并把卡片放在感应区。
echo.
pause

del /q "%WORK%\p*.txt"       >nul 2>&1
del /q "%WORK%\hit.txt"      >nul 2>&1
del /q "%WORK%\sector_*.log" >nul 2>&1

set "FILELIST="
set "FAILED=0"

for %%S in (%SECTORS%) do (
    if "!FAILED!"=="0" (
        echo.
        echo [采集] 扇区 %%S - 只导出候选池，不逐条验证
        if defined CONN (
            "%EXE%" -c "%CONN%" --target-sector %%S --target-key-type %KT% --end 1 --dump-candidates "%WORK%\p%%S.txt" > "%WORK%\sector_%%S.log" 2>&1
        ) else (
            "%EXE%" --target-sector %%S --target-key-type %KT% --end 1 --dump-candidates "%WORK%\p%%S.txt" > "%WORK%\sector_%%S.log" 2>&1
        )
        set "RC=!errorlevel!"

        findstr /c:"No device found" "%WORK%\sector_%%S.log" >nul 2>&1
        if not errorlevel 1 (
            echo   [失败] 没有找到读卡器，请检查连接后重试
            set "FAILED=1"
        )
        if "!FAILED!"=="0" if "!RC!" neq "0" (
            echo   [失败] 程序退出码 !RC!
            type "%WORK%\sector_%%S.log"
            set "FAILED=1"
        )
        if "!FAILED!"=="0" if not exist "%WORK%\p%%S.txt" (
            echo   [失败] 没有生成候选文件，攻击可能未成功
            type "%WORK%\sector_%%S.log"
            set "FAILED=1"
        )
        if "!FAILED!"=="0" (
            for /f "tokens=2 delims=: " %%C in ('findstr /c:"Found" "%WORK%\sector_%%S.log"') do echo   [完成] 候选池 %%C 个
            if defined FILELIST (
                set "FILELIST=!FILELIST!,%WORK%\p%%S.txt"
            ) else (
                set "FILELIST=%WORK%\p%%S.txt"
            )
        )
    )
)

if "!FAILED!"=="1" (
    echo.
    echo [中止] 采集阶段失败，未执行求交。
    goto :fail
)

echo.
echo ============================================================
echo [求交] 各扇区候选池取交集（离线，不打开设备）
echo ------------------------------------------------------------
"%EXE%" --intersect "%FILELIST%" --out "%WORK%\hit.txt"
set "IRC=!errorlevel!"
echo ============================================================

if "!IRC!"=="1" (
    echo.
    echo [结果] 这些扇区没有公共候选，说明它们不是同一把密钥。
    echo        改用单扇区逐个破解，或确认扇区号、密钥类型 a/b 是否正确。
    goto :fail
)
if "!IRC!"=="2" (
    echo.
    echo [错误] 候选文件少于两个，采集不完整。
    goto :fail
)
if "!IRC!"=="3" (
    echo.
    echo [错误] 结果文件写不进去，检查工作目录权限。
    goto :fail
)
if "!IRC!" neq "0" (
    echo.
    echo [错误] 求交异常退出，退出码 !IRC!
    goto :fail
)
if not exist "%WORK%\hit.txt" (
    echo [错误] 没有生成 hit.txt
    goto :fail
)

set "KEY="
for /f "usebackq delims=" %%K in ("%WORK%\hit.txt") do (
    if not defined KEY set "KEY=%%K"
)
if not defined KEY (
    echo [错误] hit.txt 是空的
    goto :fail
)

set /a KEYCOUNT=0
for /f "usebackq delims=" %%K in ("%WORK%\hit.txt") do set /a KEYCOUNT+=1

echo.
echo [密钥] !KEY!
if !KEYCOUNT! GTR 1 (
    echo [注意] 交集里有 !KEYCOUNT! 把密钥，先试第一把；失败再依次试 hit.txt 里其它行。
)
echo.

echo ============================================================
echo [验证] 用 !KEY! 读全卡，请勿移动卡片
echo ------------------------------------------------------------
if defined CONN (
    "%EXE%" -c "%CONN%" --no-default-keys -k !KEY! -d "%WORK%\card.mfd" --dump-keys "%WORK%\keys.txt"
) else (
    "%EXE%" --no-default-keys -k !KEY! -d "%WORK%\card.mfd" --dump-keys "%WORK%\keys.txt"
)
set "VRC=!errorlevel!"
echo ============================================================

if "!VRC!"=="0" (
    echo.
    echo [成功] 密钥 !KEY! 验证通过
    echo        整卡转储：%WORK%\card.mfd
    echo        密钥列表：%WORK%\keys.txt
    echo        求交结果：%WORK%\hit.txt
    goto :done
)

echo.
echo [失败] 密钥 !KEY! 验证未通过，退出码 !VRC!
if !KEYCOUNT! GTR 1 echo        交集里还有 !KEYCOUNT! 把，可以换一行重试。
echo        也可能是卡片移开，或该扇区并非 Key %KT%。
goto :fail

:done
echo.
echo 全部完成。
pause
endlocal
exit /b 0

:fail
echo.
echo 脚本已中止。日志目录：%WORK%
pause
endlocal
exit /b 1