function Resolve-WeiqiCMakeTools {
    param([string]$CMakeBin = '')

    if (-not $CMakeBin) {
        $command = Get-Command cmake.exe -CommandType Application -ErrorAction SilentlyContinue
        if ($command) {
            $CMakeBin = Split-Path $command.Source -Parent
        } else {
            $standalone = Join-Path $env:ProgramFiles 'CMake\bin'
            $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
            if (Test-Path -LiteralPath (Join-Path $standalone 'cmake.exe') -PathType Leaf) {
                $CMakeBin = $standalone
            } elseif (Test-Path -LiteralPath $vswhere -PathType Leaf) {
                $found = & $vswhere -latest -products '*' `
                    -requires Microsoft.VisualStudio.Component.VC.CMake.Project `
                    -find Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe
                if ($LASTEXITCODE -ne 0) { throw 'Visual Studio CMake discovery failed.' }
                if ($found) { $CMakeBin = Split-Path (@($found)[0]) -Parent }
            }
        }
    }
    if (-not $CMakeBin) {
        throw 'CMake was not found. Install CMake or Visual Studio CMake tools, or pass -CMakeBin.'
    }
    $paths = @{}
    foreach ($tool in @('cmake', 'ctest')) {
        $path = Join-Path $CMakeBin "$tool.exe"
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Required build tool not found: $path"
        }
        $paths[$tool] = (Get-Item -LiteralPath $path).FullName
    }
    [pscustomobject]@{ CMake = $paths['cmake']; CTest = $paths['ctest'] }
}
