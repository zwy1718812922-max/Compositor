$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'Desktop provisioning is only for an ephemeral GitHub-hosted runner.' }
# GUI fixtures use the application's Chinese UI font and a full desktop viewport.
if (!(Test-Path -LiteralPath (Join-Path $env:WINDIR 'Fonts/msyh.ttc'))) {
    $fontCapability = Get-WindowsCapability -Online -Name 'Language.Fonts.Hans*'
    if (!$fontCapability) { throw 'The runner does not expose the Simplified Chinese font capability.' }
    $fontCapability | Where-Object State -ne Installed | Add-WindowsCapability -Online | Out-Host
}
if (!(Test-Path -LiteralPath (Join-Path $env:WINDIR 'Fonts/msyh.ttc'))) { throw 'Microsoft YaHei is required for the native GUI fixtures.' }
Add-Type -AssemblyName System.Windows.Forms
$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
if ($bounds.Width -lt 1600 -or $bounds.Height -lt 900) {
    Set-DisplayResolution -Width 1920 -Height 1080 -Force
}
$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
if ($bounds.Width -lt 1600 -or $bounds.Height -lt 900) { throw "Native GUI tests require a 1600 x 900 or larger desktop; got $bounds" }
Write-Output "Native GUI desktop: $bounds"
