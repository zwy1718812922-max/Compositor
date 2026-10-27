param([Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=New-Object System.Text.UTF8Encoding($false)
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.IO.Compression.FileSystem
$manifest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'runtime.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$Root=[IO.Path]::GetFullPath($Root)
$runtime=Join-Path $Root 'runtime'
$staging=Join-Path $Root 'downloads'
New-Item -ItemType Directory -Path $staging -Force | Out-Null
function Progress([int]$Percent,[string]$Stage) { @{progress=$Percent;stage=$Stage}|ConvertTo-Json -Compress }
function Download($Asset,$File,[int]$Start,[int]$End) {
    $request=[Net.WebRequest]::Create($Asset.url);$request.Timeout=30000;$response=$request.GetResponse();$stream=$response.GetResponseStream();$output=[IO.File]::Create($File);$buffer=New-Object byte[] 262144;$count=0;$last=-1
    try {while(($read=$stream.Read($buffer,0,$buffer.Length)) -gt 0){$output.Write($buffer,0,$read);$count+=$read;$progress=if($response.ContentLength -gt 0){$Start+[int](($End-$Start)*$count/$response.ContentLength)}else{$Start};if($progress -ne $last){Progress $progress 'Downloading AI runtime';$last=$progress}}}finally{$output.Dispose();$stream.Dispose();$response.Dispose()}
    $hashStream=[IO.File]::OpenRead($File);$algorithm=[Security.Cryptography.SHA256]::Create()
    try {$digest=([BitConverter]::ToString($algorithm.ComputeHash($hashStream))).Replace('-','').ToLowerInvariant()}
    finally {$hashStream.Dispose();$algorithm.Dispose()}
    if($digest -ne $Asset.sha256){throw 'Runtime checksum mismatch; please retry'}
}
try {
    $archive=Join-Path $staging 'python.zip';Download $manifest.python $archive 0 10
    $engine=Join-Path $staging 'engine';[IO.Compression.ZipFile]::ExtractToDirectory($archive,$engine)
    $site=Join-Path $engine 'Lib\site-packages';New-Item -ItemType Directory -Path $site -Force | Out-Null
    $index=0
    foreach($wheel in $manifest.wheels){$archive=Join-Path $staging ($wheel.filename+'.zip');Download $wheel $archive (10+$index*20) (30+$index*20);[IO.Compression.ZipFile]::ExtractToDirectory($archive,$site);$index++}
    [IO.File]::WriteAllText((Join-Path $engine 'python312._pth'),"python312.zip`n.`nLib\site-packages`nimport site`n",[Text.Encoding]::ASCII)
    # Root is a new native-owned staging directory. Publication and rollback
    # happen in the parent only after this entire process group has exited.
    Move-Item -LiteralPath $engine -Destination $runtime
    Progress 100 'AI runtime prepared'
    @{result=@{installed=$true}} | ConvertTo-Json -Compress
} catch { @{error=$_.Exception.Message}|ConvertTo-Json -Compress;exit 1 }
finally { if([IO.Path]::GetFullPath($staging).StartsWith($Root+[IO.Path]::DirectorySeparatorChar)){Remove-Item -LiteralPath $staging -Recurse -Force -ErrorAction SilentlyContinue} }
