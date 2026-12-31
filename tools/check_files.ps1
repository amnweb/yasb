<#
Stops the build of an installer when a program or DLL in the folder needs a DLL that a user's PC doesn't have: one that
is neither in lib nor part of Windows. Here such a program would start, as this PC has the build tools. Also when Qt
doesn't find its own files in lib.
#>
param([Parameter(Mandatory)] [string] $Folder)
$ErrorActionPreference = "Stop"

$shipped = (Get-ChildItem "$Folder/lib" -Filter *.dll).Name
$files = Get-ChildItem $Folder -Recurse -Include *.exe, *.dll
$missing = $files | ForEach-Object -Parallel {
    $file = $_
    dumpbin /nologo /dependents $file.FullName | Where-Object { $_ -match "^\s+(\S+\.dll)$" } | ForEach-Object {
        $dll = $Matches[1]
        # Windows doesn't come with the C++ runtime, but most PCs have got it from some other program
        $inWindows = $dll -match "^(api|ext)-ms-" -or
            ((Test-Path "$env:SystemRoot/System32/$dll") -and $dll -notmatch "^(msvcp|vcruntime|concrt)\d")
        if ($dll -notin $using:shipped -and -not $inWindows) { "$($file.Name) needs $dll" }
    }
}
if ($missing) { throw "These DLLs are not shipped:`n$(($missing | Sort-Object) -join "`n")" }
"All DLLs that $($files.Count) files need are there."

# yasbc writes where Qt looks, which has to be in this folder from wherever it is started
$config = Join-Path ([IO.Path]::GetTempPath()) "yasb-check-$PID"
New-Item $config -ItemType Directory | Out-Null
$before = $env:YASB_CONFIG_HOME
try {
    $env:YASB_CONFIG_HOME = $config
    Push-Location $env:SystemRoot
    & "$Folder/yasbc.exe" write-qml-ini | Out-Null
    $line = (Get-Content "$config/.qmlls.ini" | Select-String '^importPaths="(.*)"$').Matches[0].Groups[1].Value
} finally {
    Pop-Location
    $env:YASB_CONFIG_HOME = $before
    Remove-Item $config -Recurse
}
$root = (Resolve-Path $Folder).Path -replace "\\", "/"
foreach ($path in $line -split ";") {
    if (-not $path.StartsWith($root, "OrdinalIgnoreCase") -or -not (Test-Path $path)) {
        throw "Qt would look for its files in $path"
    }
}
"Qt finds its files."
