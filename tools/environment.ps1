# Sets up this PowerShell for building: the compiler and Ninja. build.ps1 and make_installer.ps1 load it.
$isArm = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq "Arm64"

# The compiler's environment, taken from its own script
if (-not (Get-Command cl.exe -ErrorAction Ignore)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $component = "Microsoft.VisualStudio.Component.VC.Tools.$($isArm ? 'ARM64' : 'x86.x64')"
    $tools = & $vswhere -latest -products * -requires $component -property installationPath
    if (-not $tools) { throw "The MSVC build tools are not installed." }
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"
    cmd /c "`"$tools\VC\Auxiliary\Build\$($isArm ? 'vcvarsarm64' : 'vcvars64').bat`" >nul && set" | ForEach-Object {
        if ($_ -match "^([^=]+)=(.*)$") { Set-Item "env:$($Matches[1])" $Matches[2] }
    }
}
# Where Qt's installer puts Ninja
$env:PATH = "C:/Qt/Tools/Ninja;$env:PATH"
