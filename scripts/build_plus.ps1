# SPDX-License-Identifier: GPL-3.0
#
# [Plus] Windows x86_64 build script for nfc-staticnested-plus.
#
# It builds the executable with the MinGW-w64 GCC 15 toolchain that is already
# present under <Root>\tools\mingw64, links the mingw runtime statically, and
# uses the self-contained libnfc.dll taken from the upstream release zip.
#
# IMPORTANT: <Root> must be a pure ASCII path (for example C:\nfcplus).
# GCC/ld/cmake on Windows mangle non-ASCII characters in their own paths
# (the Chinese workspace name breaks the crt/lib lookup), so the whole tree has
# to live under an ASCII directory.
#
# Usage (from an ASCII path):
#   powershell -ExecutionPolicy Bypass -File .\scripts\build_plus.ps1 -Root C:\nfcplus
#   powershell -ExecutionPolicy Bypass -File .\scripts\build_plus.ps1 -Root C:\nfcplus -NoCpptrace
#
# Expected layout under -Root:
#   <Root>\nfc-staticnested\            <- this repository
#   <Root>\tools\mingw64\bin\gcc.exe    <- winlibs GCC 15.2.0 UCRT x86_64
#   <Root>\tools\src\{nfcpp,argparse,libnfc,cpptrace}
#   <Root>\tools\prefix\nfcpp\...       <- staged nfcpp headers (prefix = "nfcpp")
#   <Root>\tools\prefix\lib\libnfc.a    <- import library generated from libnfc.dll
#   <Root>\tools\libnfc.dll             <- from nfc-staticnested-release-mingw-x86_64.zip

param(
    [Parameter(Mandatory = $true)][string]$Root,
    [switch]$NoCpptrace
)

$ErrorActionPreference = 'Stop'

function Step($msg) { Write-Host "`n=== $msg ===" -ForegroundColor Cyan }
function Fail($msg) { throw $msg }

if ($Root -match '[^\x00-\x7F]') {
    Fail "Root must be an ASCII-only path, got: $Root"
}
$Root = (Resolve-Path $Root).Path

$Proj     = Join-Path $Root 'nfc-staticnested'
$Tools    = Join-Path $Root 'tools'
$TC       = Join-Path $Tools 'mingw64'
$Src      = Join-Path $Tools 'src'
$Prefix   = Join-Path $Tools 'prefix'
$Prebuilt = Join-Path $Tools 'prebuilt'
$Build    = Join-Path $Root 'build'
$ObjDir   = Join-Path $Build 'obj'
$Dist     = Join-Path $Proj 'dist'

$Gcc = Join-Path $TC 'bin\gcc.exe'
$Gxx = Join-Path $TC 'bin\g++.exe'
$CMake = Join-Path $TC 'bin\cmake.exe'
$Ninja = Join-Path $TC 'bin\ninja.exe'

Step 'Checking the toolchain'
foreach ($tool in @($Gcc, $Gxx, $CMake)) {
    if (-not (Test-Path $tool)) { Fail "missing tool: $tool" }
}
$gccVersion = (& $Gcc -dumpfullversion) + ''
Write-Host "gcc: $gccVersion ($Gcc)"
if ([version]($gccVersion) -lt [version]'15.0.0') {
    Fail "GCC >= 15 is required (this project does not support MSVC)."
}
$env:PATH = "$TC\bin;$env:PATH"

Step 'Checking the dependency sources'
foreach ($dir in @('nfcpp', 'argparse', 'libnfc')) {
    if (-not (Test-Path (Join-Path $Src $dir))) { Fail "missing source: $Src\$dir" }
}

# ---------------------------------------------------------------- nfcpp staging
Step 'Staging the nfcpp headers (include layout: nfcpp/*, nfcpp/crapto1, nfcpp/nfc-extra)'
$nfcppSrc = Join-Path $Src 'nfcpp\src'
$nfcppOut = Join-Path $Prefix 'nfcpp'
New-Item -ItemType Directory -Force -Path $nfcppOut | Out-Null
Copy-Item -Force (Join-Path $nfcppSrc 'nfc.hpp') $nfcppOut
foreach ($sub in @('crapto1', 'nfc-extra')) {
    New-Item -ItemType Directory -Force -Path (Join-Path $nfcppOut $sub) | Out-Null
    Copy-Item -Force (Join-Path $nfcppSrc "$sub\*.h") (Join-Path $nfcppOut $sub)
}

# ------------------------------------------------ libnfc import library (DLL)
Step 'Preparing the libnfc import library'
$dll = Join-Path $Tools 'libnfc.dll'
$def = Join-Path $Tools 'libnfc.def'
$imp = Join-Path $Prefix 'lib\libnfc.a'
New-Item -ItemType Directory -Force -Path (Join-Path $Prefix 'lib') | Out-Null
if (-not (Test-Path $imp)) {
    if (-not (Test-Path $dll)) { Fail "missing libnfc.dll (extract it from the upstream release zip)" }
    Push-Location $Tools
    try {
        Remove-Item $def -Force -ErrorAction SilentlyContinue
        & (Join-Path $TC 'bin\gendef.exe') 'libnfc.dll' | Out-Null
        if (-not (Test-Path $def)) { Fail 'gendef failed to produce libnfc.def' }
        & (Join-Path $TC 'bin\dlltool.exe') '-d' 'libnfc.def' '-D' 'libnfc.dll' '-l' $imp | Out-Null
    } finally {
        Pop-Location
    }
}
if (-not (Test-Path $imp)) { Fail "failed to create $imp" }
Write-Host "import library: $imp"

# ------------------------------------------------------------------- cpptrace
$haveCpptrace = -not $NoCpptrace
$cpptraceLib = Join-Path $Prebuilt 'lib\libcpptrace.a'
if ($haveCpptrace -and -not (Test-Path $cpptraceLib)) {
    Step 'Building cpptrace (static, dbghelp backend)'
    $cpptraceSrc = Join-Path $Src 'cpptrace'
    if (-not (Test-Path $cpptraceSrc)) {
        Write-Host 'cpptrace sources missing, falling back to -NoCpptrace' -ForegroundColor Yellow
        $haveCpptrace = $false
    } else {
        $cfgArgs = @(
            '-S', $cpptraceSrc,
            '-B', (Join-Path $Build 'cpptrace'),
            '-G', 'Ninja',
            '-DCMAKE_BUILD_TYPE=Release',
            "-DCMAKE_C_COMPILER=$Gcc",
            "-DCMAKE_CXX_COMPILER=$Gxx",
            '-DBUILD_SHARED_LIBS=OFF',
            '-DCPPTRACE_BUILD_TESTS=OFF',
            '-DCPPTRACE_BUILD_EXAMPLES=OFF',
            '-DCPPTRACE_BUILD_TOOLS=OFF',
            '-DCPPTRACE_GET_SYMBOLS_WITH_LIBDWARF=OFF',
            '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
            "-DCMAKE_INSTALL_PREFIX=$Prebuilt"
        )
        & $CMake @cfgArgs
        if ($LASTEXITCODE -ne 0) {
            Write-Host 'cpptrace configure failed, falling back to -NoCpptrace' -ForegroundColor Yellow
            $haveCpptrace = $false
        } else {
            & $CMake --build (Join-Path $Build 'cpptrace') --target install
            if ($LASTEXITCODE -ne 0 -or -not (Test-Path $cpptraceLib)) {
                Write-Host 'cpptrace build failed, falling back to -NoCpptrace' -ForegroundColor Yellow
                $haveCpptrace = $false
            }
        }
    }
}

# --------------------------------------------------------------- compile step
Step 'Compiling nfc-staticnested-plus'
New-Item -ItemType Directory -Force -Path $ObjDir, $Dist | Out-Null
Get-ChildItem $ObjDir -Filter '*.o' -ErrorAction SilentlyContinue | Remove-Item -Force

$includes = @(
    "-I$Proj\src",
    "-I$Prefix",
    "-I$Src\libnfc\include",
    "-I$Src\argparse\include"
)
$defines = @('-DNFCPP_ENABLE_CRAPTO1=1')
if ($haveCpptrace) {
    $includes += "-I$Src\cpptrace\include"
    $includes += "-I$Prebuilt\include"
} else {
    $defines += '-DNFCPLUS_NO_CPPTRACE=1'
}
$cxxflags = @('-std=c++23', '-O2', '-Wall', '-Wextra') + $defines + $includes

$objects = @()

# crapto1 is C99: compile it with gcc, not g++.
foreach ($c in Get-ChildItem (Join-Path $Src 'nfcpp\src\crapto1') -Filter '*.c') {
    $obj = Join-Path $ObjDir ($c.BaseName + '.o')
    Write-Host "  cc  $($c.Name)"
    & $Gcc '-std=c99' '-O2' "-I$($Src)\nfcpp\src" '-c' $c.FullName '-o' $obj
    if ($LASTEXITCODE -ne 0) { Fail "failed to compile $($c.Name)" }
    $objects += $obj
}

$cppFiles = @()
$cppFiles += Get-ChildItem (Join-Path $Proj 'src\common') -Filter '*.cpp' | Select-Object -ExpandProperty FullName
$cppFiles += Get-ChildItem (Join-Path $Proj 'src\tools\nfc-staticnested') -Filter '*.cpp' | Select-Object -ExpandProperty FullName

foreach ($file in $cppFiles) {
    $obj = Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($file) + '.o')
    Write-Host "  cxx $([IO.Path]::GetFileName($file))"
    & $Gxx @cxxflags '-c' $file '-o' $obj
    if ($LASTEXITCODE -ne 0) { Fail "failed to compile $file" }
    $objects += $obj
}

Step 'Linking (static mingw runtime)'
$exe = Join-Path $Dist 'nfc-staticnested-plus.exe'
$linkArgs = @('-o', $exe) + $objects + @(
    "-L$Prefix\lib", '-lnfc'
)
if ($haveCpptrace) {
    $linkArgs += @("-L$Prebuilt\lib", '-lcpptrace', '-ldbghelp')
}
$linkArgs += @('-lstdc++exp', '-static')
& $Gxx @linkArgs
if ($LASTEXITCODE -ne 0) { Fail 'link failed' }

Copy-Item -Force $dll (Join-Path $Dist 'libnfc.dll')

# ------------------------------------------------------------------ self test
Step 'Building and running the hardware-free self test'
$testExe = Join-Path $Dist 'nfc-progress-test.exe'
& $Gxx '-std=c++23' '-O2' "-I$Proj\src" (Join-Path $Proj 'tests\progress_test.cpp') '-o' $testExe '-static'
if ($LASTEXITCODE -eq 0) {
    Push-Location $Dist
    try { & $testExe } finally { Pop-Location }
} else {
    Write-Host 'self test build failed' -ForegroundColor Yellow
}

Step 'Verifying the executable'
& $exe --help
Write-Host ''
Write-Host ("exe: {0} ({1:N0} bytes)" -f $exe, (Get-Item $exe).Length)
Write-Host 'DLL imports:'
& (Join-Path $TC 'bin\objdump.exe') -p $exe | Select-String 'DLL Name' | ForEach-Object { $_.Line.Trim() }

Write-Host "`nDone: $exe" -ForegroundColor Green
