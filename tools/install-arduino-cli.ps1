$ErrorActionPreference = 'Stop'
$toolsDir = $PSScriptRoot
$release = Invoke-RestMethod 'https://api.github.com/repos/arduino/arduino-cli/releases/latest'
$asset = $release.assets | Where-Object { $_.name -match 'Windows_64bit\.zip$' } | Select-Object -First 1
if (-not $asset) { throw 'Could not find the Arduino CLI Windows 64-bit release asset.' }
$zip = Join-Path $env:TEMP 'arduino-cli-windows-x64.zip'
Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip
Expand-Archive -LiteralPath $zip -DestinationPath $toolsDir -Force
Remove-Item -LiteralPath $zip -Force
if (-not (Test-Path (Join-Path $toolsDir 'arduino-cli.exe'))) {
    throw 'Arduino CLI extraction completed without arduino-cli.exe.'
}
