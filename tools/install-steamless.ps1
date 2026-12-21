# Optional, for comparing later: put SteamlessController (+ HidHide) back the way it was.
# Run in an ADMIN PowerShell. Downloads the latest official releases from GitHub.
$ErrorActionPreference = 'Stop'
$tmp = Join-Path $env:TEMP 'sc-compare'; New-Item -ItemType Directory $tmp -Force | Out-Null
function Get-Latest($repo, $pattern) {
    $rel = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/latest" -Headers @{ 'User-Agent' = 'ps' }
    $asset = $rel.assets | Where-Object { $_.name -match $pattern } | Select-Object -First 1
    if (-not $asset) { throw "No installer found in $repo $($rel.tag_name)" }
    $out = Join-Path $tmp $asset.name
    Write-Host "Downloading $($asset.name)..."
    Invoke-WebRequest $asset.browser_download_url -OutFile $out
    return $out
}
$hh = Get-Latest 'nefarius/HidHide' '\.exe$'
Write-Host 'Installing HidHide (click through its installer)...'; Start-Process $hh -Wait
$sl = Get-Latest 'ddeverill/SteamlessController' '(?i)setup.*\.exe$|\.exe$'
Write-Host 'Installing SteamlessController (click through its installer)...'; Start-Process $sl -Wait
Write-Host 'Done. Reboot if HidHide asks you to.' -ForegroundColor Green
