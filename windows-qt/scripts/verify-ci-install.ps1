# Exercise the actual release installer on a fresh, disposable GitHub runner.
param([Parameter(Mandatory)][string]$Candidate)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:PRISM_RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'Installation tests require an ephemeral GitHub-hosted runner.'
}
$registry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native'
$location = Join-Path $env:LOCALAPPDATA 'Programs\CompositorZH-Native'
if ((Test-Path -LiteralPath $registry) -or (Test-Path -LiteralPath $location)) { throw 'Existing installation detected' }
$setup = @(Get-ChildItem -LiteralPath $Candidate -File -Filter '*-Native-Setup.exe')
if ($setup.Count -ne 1) { throw 'Expected one setup executable' }
$native = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $location 'PrismPhotoStudio.exe'
$expected = (Get-FileHash -LiteralPath (Join-Path $native 'build/Release/Release/PrismPhotoStudio.exe')).Hash
foreach ($attempt in 1,2) {
    $process = Start-Process -WindowStyle Hidden -FilePath $setup[0].FullName -ArgumentList '/S' -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "Installer failed on pass $attempt" }
    $entry = Get-ItemProperty -LiteralPath $registry
    if ($entry.InstallLocation -ne $location -or $entry.DisplayVersion -ne (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion) {
        throw 'Installed version or location mismatch'
    }
    if ((Get-FileHash -LiteralPath $exe).Hash -ne $expected) { throw 'Installed binary differs from the build' }
    $marker = Join-Path $location 'preserve-fixture.txt'
    if ($attempt -eq 1) { Set-Content -LiteralPath $marker -Value 'fixture' }
    if ((Get-Content -LiteralPath $marker) -ne 'fixture') { throw 'Upgrade changed unrelated data' }
}
python "$PSScriptRoot/verify-native-runtime.py" --installed $exe --output "$native/validation/ci/installed"
if ($LASTEXITCODE -ne 0) { throw 'Installed runtime check failed' }
$process = Start-Process -WindowStyle Hidden -FilePath (Join-Path $location '卸载.exe') -ArgumentList '/S' -Wait -PassThru
if ($process.ExitCode -ne 0 -or (Test-Path -LiteralPath $exe) -or (Test-Path -LiteralPath $registry)) {
    throw 'Uninstall did not remove the application'
}
if ((Get-Content -LiteralPath $marker) -ne 'fixture') { throw 'Uninstall changed unrelated data' }
