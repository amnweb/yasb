<#
Puts the files that came back from signing in the place of the unsigned ones. Stops when one is missing, is not signed,
or has no unsigned file to replace, so a release never has unsigned programs.
#>
param(
    [Parameter(Mandatory)] [string] $From,
    [Parameter(Mandatory)] [string] $To,
    [Parameter(Mandatory)] [int] $Count
)
$ErrorActionPreference = "Stop"

$signed = @(Get-ChildItem $From -Recurse -File)
if ($signed.Count -ne $Count) { throw "Expected $Count signed files in $From, but there are $($signed.Count)." }
foreach ($file in $signed) {
    if ((Get-AuthenticodeSignature $file.FullName).Status -eq "NotSigned") { throw "$($file.Name) is not signed." }
    if (-not (Test-Path "$To/$($file.Name)")) { throw "$($file.Name) is not in $To." }
}
$signed | Copy-Item -Destination $To -Force
"Signed: $($signed.Name -join ', ')"
