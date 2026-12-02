param([string]$CMakeBin = '', [string]$Proxy = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
. (Join-Path $PSScriptRoot 'cmake-tools.ps1')
$tools = Resolve-WeiqiCMakeTools -CMakeBin $CMakeBin
$cache = Join-Path $root 'verification\gnugo'
$archive = Join-Path $cache 'gnugo-3.8.tar.gz'
$source = Join-Path $cache 'gnugo-3.8'
$build = Join-Path $root 'build-msvc\gnugo'
$destination = Join-Path $root 'data\engines\gnugo'
$uri = 'https://ftp.gnu.org/gnu/gnugo/gnugo-3.8.tar.gz'
$sha256 = 'da68d7a65f44dcf6ce6e4e630b6f6dd9897249d34425920bfdd4e07ff1866a72'
New-Item -ItemType Directory -Force $cache | Out-Null
if (-not (Test-Path -LiteralPath $archive)) {
    $download = @{ Uri = $uri; OutFile = $archive }
    if ($Proxy) { $download.Proxy = $Proxy }
    Invoke-WebRequest @download
}
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $sha256) {
    throw 'GNU Go source checksum mismatch. No source was extracted or executed.'
}
if (-not (Test-Path -LiteralPath (Join-Path $source 'CMakeLists.txt'))) {
    & tar.exe -xzf $archive -C $cache
    if ($LASTEXITCODE -ne 0) { throw 'GNU Go source extraction failed.' }
}
# Adapt the upstream 2009 build files to current CMake; engine code is unchanged.
$utf8 = New-Object System.Text.UTF8Encoding($false)
$top = Join-Path $source 'CMakeLists.txt'
$content = [IO.File]::ReadAllText($top)
if (-not $content.StartsWith('cmake_minimum_required')) {
    [IO.File]::WriteAllText($top, "cmake_minimum_required(VERSION 3.5)`n$content", $utf8)
}
$patterns = Join-Path $source 'patterns\CMakeLists.txt'
$content = [IO.File]::ReadAllText($patterns)
$content = [regex]::Replace($content, 'GET_TARGET_PROPERTY\((\w+) (\w+) LOCATION\)', 'SET($1 "$$<TARGET_FILE:$2>")')
[IO.File]::WriteAllText($patterns, $content, $utf8)
& $tools.CMake -S $source -B $build -G 'Visual Studio 18 2026' -A x64 *> (Join-Path $cache 'configure.log')
if ($LASTEXITCODE -ne 0) { throw "GNU Go configuration failed. See $cache\configure.log" }
& $tools.CMake --build $build --config Release --target gnugo --parallel 4 *> (Join-Path $cache 'build.log')
if ($LASTEXITCODE -ne 0) { throw "GNU Go build failed. See $cache\build.log" }
New-Item -ItemType Directory -Force $destination | Out-Null
Copy-Item -LiteralPath (Join-Path $build 'interface\Release\gnugo.exe') -Destination $destination
Copy-Item -LiteralPath (Join-Path $source 'COPYING') -Destination $destination
@{ version = '3.8'; source = $uri; sha256 = $sha256; buildPatches = 'CMake minimum version and target file expressions' } |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $destination 'source.json') -Encoding UTF8
Write-Host "GNU Go installed: $destination\gnugo.exe"
Write-Host 'Start with scripts\start-gnugo.ps1 -Configuration Debug'
