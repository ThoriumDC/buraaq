# Prove the product compiler rebuilds itself.
# Stage0 is a previous guest binary or clang-linked boot/stage0.ll.
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$GuestSrc = Join-Path $Root "compiler-buraaq\src\main.bq"
$Selftest = Join-Path $Root "compiler-buraaq\selftest\main.bq"
$RtDir = Join-Path $Root "stdlib\runtime"
$Rts = @(
    "bq_core.c", "buraaq_rt.c", "buraaq_std.c", "buraaq_board.c", "buraaq_grid.c",
    "buraaq_hold.c", "buraaq_stream.c", "buraaq_gfx.c", "buraaq_lumen.c",
    "buraaq_ai.c", "buraaq_flowdesk.c", "buraaq_server.c"
) | ForEach-Object { Join-Path $RtDir $_ }
$env:BURAAQ_SYSROOT = Join-Path $Root "stdlib"
$Want = "413489"

function Find-Clang {
    if ($env:BURAAQ_CLANG -and (Test-Path $env:BURAAQ_CLANG)) { return $env:BURAAQ_CLANG }
    $sidecar = Join-Path $env:LOCALAPPDATA "buraaq\llvm\bin\clang.exe"
    if (Test-Path $sidecar) { return $sidecar }
    $stock = "C:\Program Files\LLVM\bin\clang.exe"
    if (Test-Path $stock) { return $stock }
    $cmd = Get-Command clang -ErrorAction SilentlyContinue
    if ($cmd -and $cmd.Source) { return $cmd.Source }
    return "clang"
}

function Dedupe-LlDeclares([string]$path) {
    if (-not (Test-Path $path)) { throw "missing LLVM IR $path" }
    $seen = New-Object 'System.Collections.Generic.HashSet[string]'
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($line in [System.IO.File]::ReadLines($path)) {
        if ($line.StartsWith("declare ")) {
            if (-not $seen.Add($line)) { continue }
        }
        [void]$out.Add($line)
    }
    [System.IO.File]::WriteAllLines($path, $out)
}

function Link-Guest($ir, $exe) {
    if ($ir -like "*.ll") { Dedupe-LlDeclares $ir }
    $libs = @(
        "-D_CRT_SECURE_NO_WARNINGS",
        "-lwininet", "-ladvapi32", "-lws2_32", "-lgdi32", "-luser32", "-lwinmm",
        "-lole32", "-loleaut32", "-Wl,/STACK:16777216"
    )
    $lld = @()
    $clangDir = Split-Path $Clang
    $lldLink = Join-Path $clangDir "lld-link.exe"
    if (-not (Test-Path $lldLink)) { $lldLink = "C:\Program Files\LLVM\bin\lld-link.exe" }
    if (Test-Path $lldLink) { $lld = @("-fuse-ld=lld") }
    & $Clang -Wno-override-module -Wno-deprecated-declarations -O0 @lld -o $exe $ir @Rts @libs
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exe)) { throw "clang link of $exe failed" }
}

function Probe-Version($exe) {
    $out = Join-Path $env:TEMP "bq-stage0-ver.out"
    $err = Join-Path $env:TEMP "bq-stage0-ver.err"
    cmd /c "`"$exe`" --version > `"$out`" 2> `"$err`""
    $v = ""
    if (Test-Path $out) { $v = Get-Content -Raw $out -ErrorAction SilentlyContinue }
    return $v
}

function Find-Stage0 {
    $selfhosted = @(
        (Join-Path $Root "compiler-buraaq\target\debug\buraaq-compiler.exe"),
        (Join-Path $Root "dist\buraaq.exe")
    )
    foreach ($c in $selfhosted) {
        if (Test-Path $c) {
            $v = Probe-Version $c
            if ($v -match "sysroot: MISSING") { continue }
            if ($v -match "buraaq 1\.0\.0 self-hosted") { return $c }
        }
    }
    $ir = Join-Path $Root "compiler-buraaq\boot\stage0.ll"
    if (Test-Path $ir) {
        $exe = Join-Path $env:TEMP "bq-stage0-seed.exe"
        Link-Guest $ir $exe
        return $exe
    }
    throw "selfhost-test needs a self-hosted Buraaq compiler or compiler-buraaq/boot/stage0.ll."
}

function Hide-Rustc {
    $clang = Find-Clang
    $clangDir = Split-Path $clang
    $llvm = "C:\Program Files\LLVM\bin"
    $parts = @()
    if ($clangDir) { $parts += $clangDir }
    if (Test-Path $llvm) { $parts += $llvm }
    $kept = $env:PATH -split ';' | Where-Object { $_ -and $_ -notmatch '(?i)(\\cargo\\|\\rustc\\|\\rustup\\)' }
    $env:PATH = ($parts + $kept) -join ';'
    foreach ($name in @("CARGO", "RUSTC", "CARGO_HOME", "RUSTUP_HOME")) {
        Remove-Item "Env:$name" -ErrorAction SilentlyContinue
    }
}

function Invoke-Native($exe, $argList, $outFile, $errFile) {
    $argStr = ($argList | ForEach-Object { '"' + ($_ -replace '"','') + '"' }) -join ' '
    cmd /c "`"$exe`" $argStr > `"$outFile`" 2> `"$errFile`""
    return $LASTEXITCODE
}

function Assert-Selftest($exe, $label) {
    $runOut = Join-Path $Work "selftest-$label.exe"
    $outFile = Join-Path $Work "selftest-$label.out"
    $errFile = Join-Path $Work "selftest-$label.err"
    $env:BURAAQ_RUN_OUT = $runOut
    $code = Invoke-Native $exe @("test", $Selftest) $outFile $errFile
    $printed = ""
    if (Test-Path $outFile) { $printed = Get-Content -Raw $outFile -ErrorAction SilentlyContinue }
    $err = ""
    if (Test-Path $errFile) { $err = Get-Content -Raw $errFile -ErrorAction SilentlyContinue }
    if ($code -ne 0) {
        $flatErr = (($err | Out-String) -replace '\s+', ' ').Trim()
        $flatOut = (($printed | Out-String) -replace '\s+', ' ').Trim()
        throw "$label test failed code=$code err=$flatErr out=$flatOut"
    }
    $got = ($printed | ForEach-Object { $_.Trim() })
    if ($got -ne $Want) { throw "$label stdout want $Want got '$got'" }
    Write-Host "PASS $label selftest -> $Want"
}

Hide-Rustc
$Clang = Find-Clang
$Work = Join-Path $env:TEMP "bq-selfhost-test"
New-Item -ItemType Directory -Force -Path $Work | Out-Null
$Stage0 = Find-Stage0

$Ir = Join-Path $Work "guest.ll"
$Err = Join-Path $Work "guest.err"
$Product = Join-Path $Work "product.exe"

$GuestOut = Join-Path $Work "guest.out"
$code = Invoke-Native $Stage0 @("build", $GuestSrc, "--emit-ir", "-o", $Ir) $GuestOut $Err
if ($code -ne 0 -or -not (Test-Path $Ir)) {
    $flatErr = (((Get-Content -Raw $Err -ErrorAction SilentlyContinue) | Out-String) -replace '\s+', ' ').Trim()
    $flatOut = (((Get-Content -Raw $GuestOut -ErrorAction SilentlyContinue) | Out-String) -replace '\s+', ' ').Trim()
    throw "stage0 llvm of the guest failed code=$code err=$flatErr out=$flatOut"
}
Link-Guest $Ir $Product

Assert-Selftest $Product "product"

$Ir2 = Join-Path $Work "guest2.ll"
$Err2 = Join-Path $Work "guest2.err"
$Stage1 = Join-Path $Work "stage1.exe"
$GuestOut2 = Join-Path $Work "guest2.out"
$code = Invoke-Native $Product @("build", $GuestSrc, "--emit-ir", "-o", $Ir2) $GuestOut2 $Err2
if ($code -ne 0 -or -not (Test-Path $Ir2)) {
    $flatErr = (((Get-Content -Raw $Err2 -ErrorAction SilentlyContinue) | Out-String) -replace '\s+', ' ').Trim()
    $flatOut = (((Get-Content -Raw $GuestOut2 -ErrorAction SilentlyContinue) | Out-String) -replace '\s+', ' ').Trim()
    throw "product llvm of the guest failed code=$code err=$flatErr out=$flatOut"
}
Link-Guest $Ir2 $Stage1
Assert-Selftest $Stage1 "stage1"

$boot = Join-Path $Root "compiler-buraaq\boot"
New-Item -ItemType Directory -Force -Path $boot | Out-Null
Copy-Item -Force $Ir2 (Join-Path $boot "stage0.ll")

Write-Host "selfhost-test: guest rebuilt itself and passed selftest."
