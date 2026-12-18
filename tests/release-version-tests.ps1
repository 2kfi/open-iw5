$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

. (Join-Path $PSScriptRoot "../tools/release-version.ps1")

$valid = @(
    @{ Input = "1.3.7"; Expected = "1.3.7" },
    @{ Input = "PR1-2.0.0"; Expected = "PR1-2.0.0" },
    @{ Input = "v2.1.0-rc.1"; Expected = "v2.1.0-rc.1" },
    @{ Input = "v2.1.0-rc.1+build.12"; Expected = "v2.1.0-rc.1+build.12" },
    @{ Input = "nightly_2026.12.18"; Expected = "nightly_2026.12.18" },
    @{ Input = "  PR1-2.0.0  "; Expected = "PR1-2.0.0" }
)

foreach ($case in $valid) {
    $actual = ConvertTo-ReleaseTag -Value $case.Input
    if ($actual -cne $case.Expected) {
        throw "Expected '$($case.Expected)' but got '$actual'."
    }
}

$invalid = @(
    "",
    "   ",
    "-starts-with-hyphen",
    ".starts-with-dot",
    "release candidate",
    "release/1.2.0",
    "bad..tag",
    "trailing.",
    "name.lock",
    ("x" * 129)
)

foreach ($candidate in $invalid) {
    $rejected = $false
    try {
        [void](ConvertTo-ReleaseTag -Value $candidate)
    }
    catch {
        $rejected = $true
    }

    if (-not $rejected) {
        throw "Expected invalid release identifier '$candidate' to be rejected."
    }
}

Write-Output "release identifier tests: all checks passed"
