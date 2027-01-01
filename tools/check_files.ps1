<#
Stops the build of an installer when a program or DLL in the folder needs a DLL that a user's PC doesn't have: one that
is neither in lib nor part of Windows. A developer wouldn't notice, as the build tools bring these DLLs along.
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
