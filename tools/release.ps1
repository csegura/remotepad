param(
    [string]$Version = (Get-Date -Format "yyyyMMdd"),
    [switch]$Installer
)

$ErrorActionPreference = "Stop"

$rootDir = Split-Path $PSScriptRoot -Parent
$buildDir = Join-Path $rootDir "build\vs2022-x64\Release"
$binaries = @(
    (Join-Path $buildDir "remotepad.exe"),
    (Join-Path $buildDir "remotepad-gui.exe")
)
$releaseDir = Join-Path $rootDir "release"
$archive = Join-Path $releaseDir "remotepad-${Version}-win-x64.zip"

foreach ($binary in $binaries) {
    if (!(Test-Path $binary)) {
        Write-Error "Binary not found at $binary`nBuild first: cmake --build --preset vs2022-x64-release"
        exit 1
    }
}

$staging = Join-Path $releaseDir "staging"
if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
New-Item -ItemType Directory -Path $staging -Force | Out-Null

foreach ($binary in $binaries) { Copy-Item $binary $staging }
Copy-Item (Join-Path $rootDir "LICENSE") $staging
Copy-Item (Join-Path $rootDir "readme.md") $staging

if (Test-Path $archive) { Remove-Item $archive -Force }
New-Item -ItemType Directory -Path $releaseDir -Force | Out-Null
Compress-Archive -Path "$staging\*" -DestinationPath $archive

Remove-Item $staging -Recurse -Force

Write-Host "Release: $archive"

if ($Installer) {
    $iscc = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles}\Inno Setup 6\ISCC.exe",
        "${env:LOCALAPPDATA}\Programs\Inno Setup 6\ISCC.exe"
    ) | Where-Object { Test-Path $_ } | Select-Object -First 1

    if (-not $iscc) {
        Write-Error "Inno Setup 6 (ISCC.exe) not found. Install it from https://jrsoftware.org/isinfo.php or omit -Installer."
        exit 1
    }

    $script = Join-Path $rootDir "installer\remotepad.iss"
    & $iscc "/DAppVersion=$Version" "/O$releaseDir" "/FRemotePad-Setup-$Version" $script
    if ($LASTEXITCODE -ne 0) {
        Write-Error "ISCC failed with exit code $LASTEXITCODE"
        exit $LASTEXITCODE
    }
    Write-Host "Installer: $(Join-Path $releaseDir "RemotePad-Setup-$Version.exe")"
}
