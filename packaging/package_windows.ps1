param(
  [string]$Version = "0.1.0",
  [string]$Binary = "nimbus.exe"
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path "$PSScriptRoot\.."
$Dist = Join-Path $Root "dist"
$Stage = Join-Path $Dist "win_stage"

if (-not (Test-Path $Binary)) {
  throw "Binary not found: $Binary"
}

if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force -Path (Join-Path $Stage "assets") | Out-Null

Copy-Item $Binary (Join-Path $Stage "nimbus.exe")
Copy-Item (Join-Path $Root "assets\logo.png") (Join-Path $Stage "assets\logo.png")
if (Test-Path (Join-Path $Root "assets\art")) {
  Copy-Item -Recurse (Join-Path $Root "assets\art") (Join-Path $Stage "assets\art")
}
Copy-Item (Join-Path $Root "assets\windows\nimbus.ico") (Join-Path $Stage "assets\nimbus.ico")
Copy-Item (Join-Path $Root "oauth.example.json") (Join-Path $Stage "oauth.example.json")
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $Stage "LICENSE")
Copy-Item (Join-Path $Root "README.md") (Join-Path $Stage "README.md")

$ZipPath = Join-Path $Dist "Nimbus-$Version-windows-x86_64.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path "$Stage\*" -DestinationPath $ZipPath
Write-Host "Wrote portable archive: $ZipPath"

$IsccCmd = Get-Command iscc -ErrorAction SilentlyContinue
$IsccExe = $null
if ($IsccCmd) {
  $IsccExe = $IsccCmd.Source
} elseif (Test-Path "C:\Program Files (x86)\Inno Setup 6\ISCC.exe") {
  $IsccExe = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
}
if ($IsccExe) {
  & $IsccExe "/DMyAppVersion=$Version" (Join-Path $PSScriptRoot "nimbus.iss")
  if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
  Write-Host "Wrote Windows installer in $Dist"
} else {
  Write-Warning "Inno Setup (iscc) not found; skipped setup.exe generation."
}
