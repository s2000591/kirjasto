param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Destination | Out-Null
$zip = Join-Path $Destination pluginval.zip
Invoke-WebRequest -Uri https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Windows.zip -OutFile $zip -MaximumRetryCount 3
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne 'c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab') {
    throw 'Unexpected pluginval archive digest'
}
Expand-Archive $zip -DestinationPath $Destination -Force
$exe = Join-Path $Destination pluginval.exe
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'pluginval.exe missing' }
Write-Host "Verified pluginval 1.0.4 at $exe"
