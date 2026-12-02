$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\cmake-tools.ps1')

$fixture = Join-Path ([IO.Path]::GetTempPath()) ('weiqi-cmake-tools-' + [guid]::NewGuid())
$bin = Join-Path $fixture 'tools with spaces'
New-Item -ItemType Directory -Path $bin -Force | Out-Null
try {
    $cmake = Join-Path $bin 'cmake.exe'
    $ctest = Join-Path $bin 'ctest.exe'
    New-Item -ItemType File -Path $cmake, $ctest | Out-Null
    $tools = Resolve-WeiqiCMakeTools -CMakeBin $bin
    if ($tools.CMake -ne $cmake -or $tools.CTest -ne $ctest) {
        throw 'Explicit tool directory with spaces was not preserved.'
    }
    Remove-Item -LiteralPath $ctest
    $rejected = $false
    try { Resolve-WeiqiCMakeTools -CMakeBin $bin | Out-Null }
    catch { $rejected = $_.Exception.Message -like '*ctest.exe*' }
    if (-not $rejected) { throw 'Incomplete toolchain was not rejected before running the build.' }
    $rejected = $false
    try { Resolve-WeiqiCMakeTools -CMakeBin (Join-Path $fixture 'missing') | Out-Null }
    catch { $rejected = $_.Exception.Message -like '*cmake.exe*' }
    if (-not $rejected) { throw 'Missing explicit tool directory was not rejected.' }
    Write-Host 'PASS: CMake tool paths, spaces and incomplete installation checks'
} finally {
    foreach ($file in @((Join-Path $bin 'cmake.exe'), (Join-Path $bin 'ctest.exe'))) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
    Remove-Item -LiteralPath $bin
    Remove-Item -LiteralPath $fixture
}
