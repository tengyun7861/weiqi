param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [ValidateRange(1, 65535)][int]$Port = 8081,
    [string]$DatabasePath = 'data\weiqi.sqlite3',
    [ValidateRange(1, 10)][int]$Level = 1,
    [string]$EnginePath = ''
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not $EnginePath) { $EnginePath = Join-Path $root 'data\engines\gnugo\gnugo.exe' }
if (-not (Test-Path -LiteralPath $EnginePath -PathType Leaf)) {
    throw 'GNU Go is missing. Run scripts\install-gnugo.ps1 first.'
}
$saved = @{}
foreach ($name in @('WEIQI_AI_ENGINE', 'WEIQI_GNUGO_PATH', 'WEIQI_GNUGO_LEVEL')) {
    $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}
try {
    $env:WEIQI_AI_ENGINE = 'gnugo'
    $env:WEIQI_GNUGO_PATH = (Resolve-Path -LiteralPath $EnginePath).Path
    $env:WEIQI_GNUGO_LEVEL = [string]$Level
    & (Join-Path $PSScriptRoot 'start.ps1') -Configuration $Configuration -Port $Port -DatabasePath $DatabasePath
    if ($LASTEXITCODE -ne 0) { throw "Website exited with code $LASTEXITCODE" }
} finally {
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
}
