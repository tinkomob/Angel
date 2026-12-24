$ErrorActionPreference="Stop"
$build="$env:TEMP/angel-build"
cmake -S $PSScriptRoot -B $build -A x64
if($LASTEXITCODE){throw "configure"}
cmake --build $build --config Release --target check --parallel 8 *> "$build/build.log"
if($LASTEXITCODE){Get-Content "$build/build.log" | Select-String 'error ' | Select-Object -First 10;throw "build"}
Push-Location $build
try { & ./Release/check.exe; if($LASTEXITCODE){throw "Test $LASTEXITCODE"} } finally {Pop-Location}
Copy-Item "$build/speech/Release/angelvoice25~.mxe64" "$PSScriptRoot/.."
