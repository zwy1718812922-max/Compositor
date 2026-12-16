$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'Desktop provisioning is only for an ephemeral GitHub-hosted runner.' }
# GUI fixtures use the application's Chinese UI font and a full desktop viewport.
if (!(Test-Path -LiteralPath (Join-Path $env:WINDIR 'Fonts/msyh.ttc'))) {
    $fontCapability = Get-WindowsCapability -Online -Name 'Language.Fonts.Hans*'
    if (!$fontCapability) { throw 'The runner does not expose the Simplified Chinese font capability.' }
    $fontCapability | Where-Object State -ne Installed | Add-WindowsCapability -Online | Out-Host
}
if (!(Test-Path -LiteralPath (Join-Path $env:WINDIR 'Fonts/msyh.ttc'))) { throw 'Microsoft YaHei is required for the native GUI fixtures.' }
# WinForms can cache the primary Screen until a display-change message is
# pumped. A non-interactive PowerShell runner has no WinForms message loop.
Add-Type -Name Desktop -Namespace NativeCI -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern int GetSystemMetrics(int index);
'@
function Get-DesktopSize {
    [pscustomobject]@{ Width = [NativeCI.Desktop]::GetSystemMetrics(0); Height = [NativeCI.Desktop]::GetSystemMetrics(1) }
}
$bounds = Get-DesktopSize
foreach ($mode in @('1920x1080','1600x900')) {
    if ($bounds.Width -ge 1600 -and $bounds.Height -ge 900) { break }
    $width, $height = $mode.Split('x')
    Write-Output "Changing desktop from $bounds to $mode"
    try { Set-DisplayResolution -Width $width -Height $height -Force }
    catch { Write-Warning $_.Exception.Message }
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        Start-Sleep -Milliseconds 500
        $bounds = Get-DesktopSize
        if ($bounds.Width -ge 1600 -and $bounds.Height -ge 900) { break }
    }
}
if ($bounds.Width -lt 1600 -or $bounds.Height -lt 900) { throw "Native GUI tests require a 1600 x 900 or larger desktop; got $bounds" }
Write-Output "Native GUI desktop: $bounds"
