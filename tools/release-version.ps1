function ConvertTo-ReleaseTag {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)]
        [AllowEmptyString()]
        [string] $Value
    )

    $candidate = $Value.Trim()

    # Release identifiers are strings, but must remain safe as a single Git tag
    # component and as part of the generated ZIP/checksum filenames.
    if ([string]::IsNullOrWhiteSpace($candidate) -or
        $candidate.Length -gt 128 -or
        $candidate -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}$') {
        throw "Invalid release identifier '$Value'. Use 1-128 characters: start with a letter or digit, then use only letters, digits, '.', '_', '+' or '-'."
    }

    & git check-ref-format "refs/tags/$candidate"
    if ($LASTEXITCODE -ne 0) {
        throw "Invalid release identifier '$candidate': it is not a valid Git tag name."
    }

    return $candidate
}
