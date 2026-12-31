<#
Makes the installer from a finished build. build.ps1 -Installer builds and then runs this.

    -Step files     collects what gets installed in build\<preset>\installer\files
    -Step pack      packs that folder. In between, a release signs the programs in it.
    -Step all       both
#>
param(
    [string] $Preset = "release",
    [ValidateSet("all", "files", "pack")] [string] $Step = "all"
)
$ErrorActionPreference = "Stop"
# Versions from 6 on ask for a fee, see https://docs.firegiant.com/wix/osmf
$wixVersion = "5.0.2"
$root = Split-Path $PSScriptRoot
$build = "$root/build/$Preset"
$files = "$build/installer/files"
. "$PSScriptRoot/environment.ps1"

function Invoke-Tool([string] $program) {
    & $program @args
    if ($LASTEXITCODE) { throw "$(Split-Path $program -Leaf) failed with exit code $LASTEXITCODE" }
}

if ($Step -ne "pack") {
    # What an earlier version installed must not get into this one
    if (Test-Path $files) { Remove-Item $files -Recurse -Force }
    Invoke-Tool cmake --install $build --prefix $files | Out-Null
    & "$PSScriptRoot/check_files.ps1" $files
    if (-not (Test-Path "$files/lib/plugins/imageformats/qwebp.dll")) {
        Write-Warning "WebP pictures won't show: add 'Qt Image Formats' in Qt's maintenance tool, then build again."
    }
}

if ($Step -ne "files") {
    # .NET keeps WiX in its own cache in the user's profile, so nothing of it is in this folder
    function Invoke-Wix { Invoke-Tool dotnet tool exec "wix@$wixVersion" --yes "--" @args }
    Invoke-Wix extension add --global "WixToolset.UI.wixext/$wixVersion"

    $cache = Get-Content "$build/CMakeCache.txt"
    $setting = { param($name) ($cache | Select-String "^${name}:\w+=(.*)$").Matches[0].Groups[1].Value }
    $channel = (& $setting YASB_CHANNEL) -replace "-.*"
    $version = & $setting CMAKE_PROJECT_VERSION

    $name = switch ($channel) { "stable" { $version } "dev" { "dev" } default { "preview" } }
    $icon = switch ($channel) { "stable" { "app_icon" } "preview" { "app_icon_pre" } default { "app_icon_dev" } }
    $msi = "$build/installer/yasb-$name-$($isArm ? 'aarch64' : 'x64').msi"
    Invoke-Wix build "$PSScriptRoot/wix/yasb.wxs" "$PSScriptRoot/wix/pages.wxs" -arch ($isArm ? "arm64" : "x64") `
        -ext "WixToolset.UI.wixext/$wixVersion" -bindpath "$PSScriptRoot/wix" -d "Files=$files" -d "Version=$version" `
        -d "Icon=$root/src/assets/images/$icon.ico" -intermediatefolder "$build/installer/wix" -pdbtype none -o $msi
    # Windows Installer's own checks, without the four that don't fit: 40 and 61 are about replacing any version, which
    # yasb.wxs explains, and 43 and 57 want a shortcut for one user, but this one is for all
    Invoke-Wix msi validate $msi -sice ICE40 -sice ICE43 -sice ICE57 -sice ICE61 -intermediatefolder "$build/installer/wix"
    "{0}, {1:N1} MB" -f (Get-Item $msi).FullName, ((Get-Item $msi).Length / 1MB)
}
