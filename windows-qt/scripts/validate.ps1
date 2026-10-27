param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$nativeRoot = Split-Path -Parent $PSScriptRoot
$runId = Get-Date -Format 'yyyyMMdd-HHmmss'
$evidence = Join-Path $nativeRoot ('validation/' + $runId)
New-Item -ItemType Directory -Path $evidence -Force | Out-Null
Start-Transcript -LiteralPath (Join-Path $evidence 'commands.log') | Out-Null
try {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration $Configuration
    $env:PATH = (Join-Path $nativeRoot '.tools/bin') + ';' + $env:PATH
    $env:COMPOSITOR_TEST_EVIDENCE = $evidence
    $bin = Join-Path $nativeRoot ("build/$Configuration/$Configuration")
    $coreOutput = (Join-Path $evidence 'core.xml') + ',junitxml'
    & (Join-Path $bin 'core_tests.exe') -o $coreOutput
    if ($LASTEXITCODE -ne 0) { throw 'Core test failure.' }
    $guiOutput = (Join-Path $evidence 'gui.xml') + ',junitxml'
    & (Join-Path $bin 'gui_tests.exe') -platform offscreen -o $guiOutput
    if ($LASTEXITCODE -ne 0) { throw 'GUI test failure.' }
    $identity = Get-ChildItem -LiteralPath (Join-Path $nativeRoot 'src'),(Join-Path $nativeRoot 'tests'),$PSScriptRoot -File -Recurse |
        ForEach-Object { [pscustomobject]@{ path = $_.FullName; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash } }
    $identity | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidence 'source-manifest.json') -Encoding UTF8
    [pscustomobject]@{ run = $runId; configuration = $Configuration; qt = '6.11.3'; result = 'passed'; scope = 'Current core and GUI cases only; full parity is incomplete.' } |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'summary.json') -Encoding UTF8
    Write-Output "Evidence: $evidence"
} finally { Stop-Transcript | Out-Null }
