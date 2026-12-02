param(
    [Parameter(Mandatory=$true)][string]$Build,
    [Parameter(Mandatory=$true)][string]$Qt,
    [string]$Output = "dist",
    [string]$SignCertificate = "",
    [string]$SignPassword = ""
)
$ErrorActionPreference = "Stop"
$Source = Split-Path $PSScriptRoot -Parent
$Build = (Resolve-Path $Build).Path
$Qt = (Resolve-Path $Qt).Path
New-Item -ItemType Directory -Force $Output | Out-Null
$Output = (Resolve-Path $Output).Path
$Stage = Join-Path $Build "windows-package"
if (Test-Path $Stage) { throw "Package staging folder already exists: $Stage" }
& cmake --install $Build --config Release --prefix $Stage
if ($LASTEXITCODE) { throw "CMake install failed" }
& "$Qt/bin/windeployqt.exe" --release --compiler-runtime --no-translations --dir $Stage "$Stage/levoria.exe"
if ($LASTEXITCODE) { throw "Qt deployment failed" }
# SQLite is loaded dynamically by the Levoria V1 importer.
New-Item -ItemType Directory -Force "$Stage/sqldrivers" | Out-Null
Copy-Item "$Qt/plugins/sqldrivers/qsqlite.dll" "$Stage/sqldrivers/"
Copy-Item "$Source/LICENSE", "$Source/COPYING.md" $Stage
Copy-Item "$Source/program_info/levoria-licenses" "$Stage/licenses" -Recurse
if (-not (Test-Path "$Stage/platforms/qwindows.dll")) { throw "Missing Qt Windows platform plugin" }
if (-not (Test-Path "$Stage/jars/NewLaunch.jar")) {
    if (-not (Get-ChildItem "$Stage/jars" -Filter *.jar)) { throw "Missing Minecraft launch JARs" }
}
function Sign-File([string]$Path) {
    if ($SignCertificate) {
        & signtool sign /fd SHA256 /f $SignCertificate /p $SignPassword /tr http://timestamp.digicert.com /td SHA256 $Path
        if ($LASTEXITCODE) { throw "Code signing failed" }
    }
}
Get-ChildItem $Stage -Recurse -File | Where-Object { $_.Extension -in '.exe', '.dll' } | ForEach-Object { Sign-File $_.FullName }
$UninstallLines = @()
Get-ChildItem $Stage -Recurse -File | ForEach-Object {
    $Relative = $_.FullName.Substring($Stage.Length + 1).Replace('$', '$$')
    $UninstallLines += 'Delete "$INSTDIR\' + $Relative + '"'
}
Get-ChildItem $Stage -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending | ForEach-Object {
    $Relative = $_.FullName.Substring($Stage.Length + 1).Replace('$', '$$')
    $UninstallLines += 'RMDir "$INSTDIR\' + $Relative + '"'
}
$UninstallLines += 'Delete "$INSTDIR\uninstall-files.nsh"'
$UninstallLines | Set-Content "$Stage/uninstall-files.nsh" -Encoding utf8
$Installer = Join-Path $Output "Levoria-2.0.0-Windows-x86_64-Setup.exe"
if (Test-Path $Installer) { throw "Refusing to overwrite $Installer" }
& makensis "/DSTAGE=$Stage" "/DOUTPUT=$Installer" "/DICON=$Source/program_info/levoria.ico" "$Source/packaging/levoria-installer.nsi"
if ($LASTEXITCODE) { throw "NSIS failed" }
Sign-File $Installer
(Get-FileHash $Installer -Algorithm SHA256).Hash.ToLower() + '  ' + (Split-Path $Installer -Leaf) | Set-Content "$Installer.sha256" -Encoding ascii
Write-Host $Installer
