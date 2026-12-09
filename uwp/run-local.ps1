# Installs the loose layout on this PC (developer certificate in CurrentUser\TrustedPeople),
# starts it from the app list, and prints its log. For a first look at the port without a
# console. Remove it with: Remove-AppxPackage -Package (Get-AppxPackage -Name UWPT).PackageFullName
$ErrorActionPreference = 'Stop'
# Developer mode is on for this PC, so the loose layout is registered without a
# signature; that needs no change to the certificate stores.
Add-AppxPackage -Register (Join-Path $PSScriptRoot 'layout\AppxManifest.xml') -ForceUpdateFromAnyVersion
$app = Get-AppxPackage -Name UWPT
Write-Host "[run] installed $($app.PackageFullName)"
Start-Process explorer.exe "shell:AppsFolder\$($app.PackageFamilyName)!App"
Write-Host '[run] started; log:'
Write-Host (Join-Path $env:LOCALAPPDATA "Packages\$($app.PackageFamilyName)\LocalState\pt-uwp.log")
