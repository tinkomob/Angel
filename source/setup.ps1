$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitOperatingSystem) { throw 'Angel requires Windows x64.' }

$root = Join-Path $env:LOCALAPPDATA 'Angel\Modern'
$base = Join-Path $root 'python-3.14.5'
$python = Join-Path $base 'tools\python.exe'
$sha = '03AD5810986AFD8273A34A28C15CB594300BA7F4749F24362D69206FA1B6AC15'
Write-Host 'Angel Modern uses separately licensed TIGER and LIEE voices. See README.md for usage restrictions.'
if (-not (Test-Path -LiteralPath $python)) {
    Write-Host 'Downloading private Python 3.14.5 x64 for Angel...'
    [IO.Directory]::CreateDirectory($root) | Out-Null
    $stage = Join-Path $root ([guid]::NewGuid().ToString())
    $zip = "$stage.zip"
    try {
        $client = New-Object Net.WebClient
        try {
            $client.DownloadFile('https://api.nuget.org/v3-flatcontainer/python/3.14.5/python.3.14.5.nupkg', $zip)
        } finally { $client.Dispose() }
        $hasher = [Security.Cryptography.SHA256]::Create()
        try {
            $digest = [BitConverter]::ToString($hasher.ComputeHash([IO.File]::ReadAllBytes($zip))).Replace('-', '')
        } finally { $hasher.Dispose() }
        if ($digest -ne $sha) {
            throw 'Python package checksum mismatch. Please retry setup.'
        }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, $stage)
        [IO.Directory]::Move($stage, $base)
    } finally {
        if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
        if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse }
    }
}
& $python -I (Join-Path $PSScriptRoot 'install-modern.py')
exit $LASTEXITCODE
