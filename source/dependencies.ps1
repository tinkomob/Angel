$ErrorActionPreference = 'Stop'
function Install-AngelSource([string]$Repo, [string]$Folder, [string]$Revision) {
    $target = Join-Path $env:TEMP $Folder
    if (Test-Path -LiteralPath $target) {
        $current = git -C $target rev-parse HEAD
        if ($LASTEXITCODE -or $current -ne $Revision) {
            throw "Expected $Revision in $target. Move that directory aside before retrying."
        }
        return
    }
    git init --quiet $target
    if ($LASTEXITCODE) { throw "Cannot initialize $target" }
    git -C $target remote add origin "https://github.com/$Repo.git"
    if ($LASTEXITCODE) { throw "Cannot set remote for $Repo" }
    git -C $target fetch --depth 1 origin $Revision
    if ($LASTEXITCODE) { throw "Cannot fetch $Repo at $Revision" }
    git -C $target checkout --quiet --detach $Revision
    if ($LASTEXITCODE) { throw "Cannot check out $Repo at $Revision" }
}
Install-AngelSource 'glebasos/TalkIt_OSS' 'angel-speech' '6cb35a063399e45909b12222e0cbfa1dd8cad18e'
Install-AngelSource 'Cycling74/max-sdk-base' 'angel-sdk' 'c03a2922a2a8ff149165a1e2ea134e9321d6e202'
