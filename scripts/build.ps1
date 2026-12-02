param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$CMakeBin = ''
)
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
. (Join-Path $PSScriptRoot 'cmake-tools.ps1')
$tools = Resolve-WeiqiCMakeTools -CMakeBin $CMakeBin
function Invoke-Checked([string]$Program, [string[]]$CommandArgs) {
    & $Program @CommandArgs
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
Push-Location $projectRoot
try {
    Invoke-Checked 'npm.cmd' @('--prefix', 'client-web', 'ci')
    Invoke-Checked 'npm.cmd' @('--prefix', 'client-web', 'run', 'lint')
    Invoke-Checked 'npm.cmd' @('--prefix', 'client-web', 'run', 'format:check')
    Invoke-Checked 'npm.cmd' @('--prefix', 'client-web', 'run', 'build')
    Invoke-Checked $tools.CMake @('--preset', 'windows-msvc')
    Invoke-Checked $tools.CMake @('--build', 'build-msvc', '--config', $Configuration, '--parallel', '4')
    Invoke-Checked $tools.CTest @('--test-dir', 'build-msvc', '-C', $Configuration, '--output-on-failure')
    Invoke-Checked $tools.CMake @('--install', 'build-msvc', '--config', $Configuration, '--prefix', 'build-msvc/site-package')
    Write-Host "Website package: $projectRoot\build-msvc\site-package\bin"
} finally { Pop-Location }
