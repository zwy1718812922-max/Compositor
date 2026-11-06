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
    & python (Join-Path $PSScriptRoot 'verify-native-suite.py') --configuration $Configuration --output (Join-Path $evidence 'suites')
    if ($LASTEXITCODE -ne 0) { throw 'Native test failure; see suites/summary.json.' }
    $identity = Get-ChildItem -LiteralPath (Join-Path $nativeRoot 'src'),(Join-Path $nativeRoot 'tests'),$PSScriptRoot -File -Recurse |
        ForEach-Object { [pscustomobject]@{ path = $_.FullName; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash } }
    $identity | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidence 'source-manifest.json') -Encoding UTF8
    [pscustomobject]@{ run = $runId; configuration = $Configuration; qt = '6.11.3'; result = 'passed'; scope = 'All native test executables including 30 lifecycle cycles. Optional external fixtures and input tests are reported as skips in suites/summary.json.' } |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence 'summary.json') -Encoding UTF8
    Write-Output "Evidence: $evidence"
} finally { Stop-Transcript | Out-Null }
