<#
Builds YASB from any PowerShell window, with CMake and Ninja.

    .\tools\build.ps1                    build
    .\tools\build.ps1 -Test              build and run the tests
    .\tools\build.ps1 -Run               build and start YASB
    .\tools\build.ps1 -Installer         build and make the installer, in build\release\installer
    .\tools\build.ps1 -Preset debug      a debug build; release is the default
    .\tools\build.ps1 -Channel dev-1a2b3c4   for another release channel than before; stable at first
#>
param(
    [ValidateSet("release", "debug")] [string] $Preset = "release",
    [switch] $Test,
    [switch] $Run,
    [switch] $Installer,
    [string] $Channel
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot

. "$PSScriptRoot/environment.ps1"

Push-Location $root
try {
    if ($Channel -or -not (Test-Path "build/$Preset/build.ninja")) {
        $options = $Channel ? @("-D", "YASB_CHANNEL=$Channel") : @()
        cmake --preset $Preset @options
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    # Without the tests it starts much sooner
    $target = $Run -and -not ($Test -or $Installer) ? "yasb_qt" : "all"
    cmake --build --preset $Preset --target $target
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    if ($Test) {
        ctest --preset $Preset --output-junit tests.xml
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    if ($Installer) { & "$PSScriptRoot/make_installer.ps1" -Preset $Preset }
    if ($Run) { & "build/$Preset/bin/yasb.exe" }
} finally {
    Pop-Location
}
