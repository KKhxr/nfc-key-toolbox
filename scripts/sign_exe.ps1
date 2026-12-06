# SPDX-License-Identifier: GPL-3.0
#
# Sign Windows executables with the local code-signing certificate.
#
# The private key is loaded from the PEM file and kept in memory (RSACng +
# CopyWithPrivateKey), so nothing is written to the user's crypto key store and
# no PFX password is required.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\sign_exe.ps1 -Exe a.exe,b.exe

param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string]$Crt = '',
    [string]$Key = '',
    [string]$TimestampUrl = ''
)

$ErrorActionPreference = 'Stop'

$signDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$signDir = Split-Path -Parent $signDir          # <repo>\scripts -> <repo>

# The certificate lives in <workspace>\nfc\<涓枃鐩綍>\ ; find it by its file name
# so this script stays ASCII-only (Windows PowerShell 5.1 reads .ps1 as ANSI).
if (-not $Crt -or -not $Key) {
    $certDir = Get-ChildItem (Split-Path -Parent $signDir) -Directory -ErrorAction SilentlyContinue |
        Where-Object { Test-Path (Join-Path $_.FullName 'myapp2-cs.crt') } |
        Select-Object -First 1
    if (-not $certDir) { throw 'certificate directory not found (pass -Crt and -Key explicitly)' }
    if (-not $Crt) { $Crt = Join-Path $certDir.FullName 'myapp2-cs.crt' }
    if (-not $Key) { $Key = Join-Path $certDir.FullName 'myapp2-cs.key' }
}

function Read-TLV([byte[]]$b, [ref]$p) {
    $tag = $b[$p.Value]; $p.Value++
    $len = $b[$p.Value]; $p.Value++
    if ($len -band 0x80) {
        $n = $len -band 0x7F
        $len = 0
        for ($i = 0; $i -lt $n; $i++) { $len = ($len -shl 8) -bor $b[$p.Value]; $p.Value++ }
    }
    $start = $p.Value
    $p.Value += $len
    [pscustomobject]@{ Tag = $tag; Start = $start; Len = $len }
}

# PKCS#8 (BEGIN PRIVATE KEY) -> RSAParameters
$pem = (Get-Content $Key -Raw) -replace '-----[^-]+-----', '' -replace '\s', ''
$der = [Convert]::FromBase64String($pem)

$p = 0
$outer = Read-TLV $der ([ref]$p)
$q = $outer.Start
$null = Read-TLV $der ([ref]$q)      # version
$null = Read-TLV $der ([ref]$q)      # algorithm
$oct = Read-TLV $der ([ref]$q)       # privateKey OCTET STRING

$one = [byte[]]::new($oct.Len)
[Array]::Copy($der, $oct.Start, $one, 0, $oct.Len)

$q = 0
$seq = Read-TLV $one ([ref]$q)
$vals = @()
$q = $seq.Start
while ($q -lt ($seq.Start + $seq.Len)) {
    $t = Read-TLV $one ([ref]$q)
    $raw = [byte[]]::new($t.Len)
    [Array]::Copy($one, $t.Start, $raw, 0, $t.Len)
    while ($raw.Length -gt 1 -and $raw[0] -eq 0) { $raw = $raw[1..($raw.Length - 1)] }
    $vals += , $raw
}
if ($vals.Count -lt 9) { throw "unexpected RSA key structure ($($vals.Count) integers)" }

$pars = New-Object System.Security.Cryptography.RSAParameters
$pars.Modulus  = $vals[1]
$pars.Exponent = $vals[2]
$pars.D        = $vals[3]
$pars.P        = $vals[4]
$pars.Q        = $vals[5]
$pars.DP       = $vals[6]
$pars.DQ       = $vals[7]
$pars.InverseQ = $vals[8]

$cert = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($Crt)
$rsa  = [System.Security.Cryptography.RSACng]::new()
$rsa.ImportParameters($pars)
$withKey = [System.Security.Cryptography.X509Certificates.RSACertificateExtensions]::CopyWithPrivateKey($cert, $rsa)

Write-Host "certificate: $($withKey.Subject)" -ForegroundColor Cyan

$failed = 0
foreach ($file in ($Exe -split ",")) {
    if (-not (Test-Path $file)) {
        Write-Host "  missing: $file" -ForegroundColor Red
        $failed++
        continue
    }
    $params = @{
        FilePath      = $file
        Certificate   = $withKey
        HashAlgorithm = 'SHA256'
        ErrorAction   = 'Stop'
    }
    if ($TimestampUrl) { $params.TimestampServer = $TimestampUrl }

    try {
        $res = Set-AuthenticodeSignature @params
        $sig = Get-AuthenticodeSignature $file
        Write-Host ("  signed: {0}  [{1}]" -f (Split-Path -Leaf $file), $sig.Status) -ForegroundColor Green
    } catch {
        Write-Host "  failed: $file -> $($_.Exception.Message)" -ForegroundColor Red
        $failed++
    }
}

if ($failed -gt 0) { exit 1 }
Write-Host "done." -ForegroundColor Green
