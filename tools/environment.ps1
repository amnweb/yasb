# Loads the Visual C++ compiler. build.ps1 and make_installer.ps1 use it.
if (Get-Command cl.exe -ErrorAction Ignore) { return }

$arch = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq "Arm64" ? "arm64" : "amd64"
$env:PATH += ";${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$studio = vswhere -latest -products * -property installationPath
if (-not $studio) { throw "The Build Tools for Visual Studio are not installed." }
& "$studio\Common7\Tools\Launch-VsDevShell.ps1" -Arch $arch -HostArch $arch -SkipAutomaticLocation
