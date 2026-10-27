param()
$ErrorActionPreference = 'Stop'
& python (Join-Path $PSScriptRoot 'package.py')
if ($LASTEXITCODE -ne 0) { throw 'Native candidate packaging failed.' }
