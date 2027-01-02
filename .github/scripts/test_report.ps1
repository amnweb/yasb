<#
Turns the results of ctest into the summary of a job and the comment on a pull request.

    After the tests:
        test_report.ps1 -Junit tests.xml -Log build.log -Label X64 -Out report.json -Summary summary.md
    In the PR Comment workflow:
        test_report.ps1 -Reports <folder> -Comment comment.md -Status status.txt

The second runs on the default branch with a write token. The reports come from the pull request, so it only reads them.
#>
param(
    [Parameter(Mandatory, ParameterSetName = "Summarize")] [string] $Junit,
    [Parameter(Mandatory, ParameterSetName = "Summarize")] [string] $Log,
    [Parameter(Mandatory, ParameterSetName = "Summarize")] [string] $Label,
    [Parameter(Mandatory, ParameterSetName = "Summarize")] [string] $Out,
    [Parameter(Mandatory, ParameterSetName = "Summarize")] [string] $Summary,
    [Parameter(Mandatory, ParameterSetName = "Comment")] [string] $Reports,
    [Parameter(Mandatory, ParameterSetName = "Comment")] [string] $Comment,
    [Parameter(Mandatory, ParameterSetName = "Comment")] [string] $Status
)
$ErrorActionPreference = "Stop"
$mostFailures = 25
$longestMessage = 2500
$mostLogLines = 60

# What Qt Test wrote about each failed check: from its FAIL! line to the line that says where it is
function Get-FailedCheck([string[]] $lines) {
    $check = $null
    foreach ($line in $lines) {
        if ($null -eq $check -and $line -cnotmatch "^FAIL!") { continue }
        if ($line) { $check = @($check) + $line | Where-Object { $_ } }
        if (-not $line -or $line -cmatch " : failure location") {
            $check -join "`n"
            $check = $null
        }
    }
    if ($check) { $check -join "`n" }
}

# The reason is ctest's, such as Failed, Timeout or SEGFAULT
function Get-FailureText([string] $reason, [string] $output) {
    $parts = @(Get-FailedCheck ($output -split "\r?\n"))
    $crash = $output.IndexOf("A crash occurred", [StringComparison]::Ordinal)
    if ($crash -ge 0) { $parts += $output.Substring($crash).Trim() }
    if (-not $parts) {
        # It ended early, so the last lines tell how far it got
        $parts = $reason, (($output.Trim() -split "\r?\n" | Select-Object -Last 20) -join "`n")
    }
    $text = ($parts -join "`n`n").Trim()
    if ($env:GITHUB_WORKSPACE) { $text = $text.Replace($env:GITHUB_WORKSPACE + [IO.Path]::DirectorySeparatorChar, "") }
    $text
}

function Get-BuildError([string] $log) {
    if (-not (Test-Path $log)) { return "" }
    $lines = @(Get-Content $log) -replace "\x1b\[[0-9;]*m"
    $errors = $lines -match "\b(fatal )?error [A-Z]+\d+|^CMake Error|^ninja: error|\berror:" | ForEach-Object Trim |
        Select-Object -Unique -First $mostLogLines
    ($errors ? $errors : ($lines | Select-Object -Last $mostLogLines)) -join "`n"
}

function Get-Report([string] $junit, [string] $log, [string] $label) {
    if (-not (Test-Path $junit)) {
        return @{ label = $label; status = "not built"; passed = 0; failures = @(); build_errors = Get-BuildError $log }
    }
    $results = [xml]::new()
    $results.Load((Resolve-Path $junit).Path)
    $cases = $results.SelectNodes("//testcase")
    $failures = @($cases | Where-Object { $_.GetAttribute("status") -ne "run" } | ForEach-Object {
        $failure = $_.SelectSingleNode("failure")
        $message = $failure ? $failure.GetAttribute("message") : ""
        $reason = $message ? $message : $_.GetAttribute("status")
        $output = "$($_.SelectSingleNode("system-out").InnerText)"
        @{ id = $_.GetAttribute("name"); message = Get-FailureText $reason $output }
    })
    @{ label = $label; status = $failures ? "failure" : "success"; passed = $cases.Count - $failures.Count
       failures = $failures; build_errors = "" }
}

function Format-Block([string] $text, [int] $longest) {
    if ($text.Length -gt $longest) { $text = $text.Substring(0, $longest) + "`n... (truncated, see the job log)" }
    # A longer fence than any in the text, so the text can't end the block
    $ticks = ([regex]::Matches($text, "``+") | Measure-Object Length -Maximum).Maximum
    $fence = "``" * [Math]::Max(3, $ticks + 1)
    "${fence}text", $text, $fence, ""
}

function Format-Report([object[]] $reports) {
    $hasFailed = @($reports | Where-Object status -ne "success").Count -gt 0
    $lines = @(
        $hasFailed ? "## ❌ Build or Tests Failed" : "## ✅ Tests Passed"
        "", "| | Passed | Failed |", "|---|---:|---:|"
        foreach ($report in $reports) {
            if ($report.status -eq "not built") { "| $($report.label) | did not build | |" }
            else { "| $($report.label) | $($report.passed) | $(@($report.failures).Count) |" }
        }
        ""
        foreach ($report in $reports | Where-Object status -eq "not built") {
            "### The build failed on $($report.label)", ""
            Format-Block ($report.build_errors ? $report.build_errors : "See the job log.") ($longestMessage * 2)
        }
        # Each failed test once, with everything it failed on
        $tests = [ordered]@{}
        foreach ($report in $reports) {
            foreach ($failure in $report.failures) {
                if (-not $tests.Contains($failure.id)) {
                    $tests[$failure.id] = @{ message = $failure.message; on = @() }
                }
                $tests[$failure.id].on += $report.label
            }
        }
        if ($tests.Count) {
            "### Failures", ""
            foreach ($test in $tests.GetEnumerator() | Select-Object -First $mostFailures) {
                $name = [Net.WebUtility]::HtmlEncode($test.Key)
                "<details><summary><code>$name</code> ($($test.Value.on -join ', '))</summary>", ""
                Format-Block $test.Value.message $longestMessage
                "</details>", ""
            }
            if ($tests.Count -gt $mostFailures) {
                "...and $($tests.Count - $mostFailures) more, see the job summary.", ""
            }
        }
        if ($hasFailed) {
            "---", "**Note:** There is no installer until this passes. ``.\tools\build.ps1 -Test`` runs the same tests."
        }
    )
    ($lines -join "`n") + "`n"
}

if ($PSCmdlet.ParameterSetName -eq "Summarize") {
    $report = Get-Report $Junit $Log $Label
    $report | ConvertTo-Json -Depth 5 | Set-Content $Out
    Format-Report $report | Add-Content $Summary -NoNewline
    return
}

$all = @(Get-ChildItem "$Reports/report-*.json" -ErrorAction Ignore | Sort-Object Name |
    ForEach-Object { Get-Content $_ -Raw | ConvertFrom-Json })
if (-not $all) {
    Set-Content $Status "unknown" -NoNewline
    return
}
Set-Content $Status (@($all | Where-Object status -ne "success") ? "failure" : "success") -NoNewline
"<!-- yasb-bot:tests -->`n" + (Format-Report $all) | Set-Content $Comment -NoNewline
