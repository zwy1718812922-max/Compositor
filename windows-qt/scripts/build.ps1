param([ValidateSet('Debug','Release')][string]$Configuration = 'Release', [switch]$Test)
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$qtPrefix = Join-Path $nativeRoot '.tools'
if (!(Test-Path -LiteralPath (Join-Path $qtPrefix 'lib/cmake/Qt6/Qt6Config.cmake'))) { throw 'Run scripts/prepare-qt.py first.' }
$buildPath = Join-Path $nativeRoot ('build/' + $Configuration)
$env:PATH = (Join-Path $qtPrefix 'bin') + ';' + $env:PATH
& cmake -S $nativeRoot -B $buildPath -G 'Visual Studio 18 2026' -A x64 "-DCMAKE_PREFIX_PATH=$qtPrefix"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
& cmake --build $buildPath --config $Configuration --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Native build failed.' }
if ($Test) {
    & ctest --test-dir $buildPath -C $Configuration --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Native tests failed.' }
}
