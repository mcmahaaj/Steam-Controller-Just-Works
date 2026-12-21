# Steam Controller test: wipe the slate clean.
# Removes Steam Controller Just Works, SteamlessController, HidHide and the ViGEmBus driver,
# plus their settings, so you can test like a friend with a fresh PC would.
# Run in an ADMIN PowerShell. Reboot afterwards.

$ErrorActionPreference = 'Continue'
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrator')) {
    Write-Host 'Please run this in PowerShell opened with "Run as administrator".' -ForegroundColor Red; return
}

Write-Host 'Closing the apps...'
Get-Process | Where-Object { $_.ProcessName -match '^(SCJustWorks|Steamless.*|HidHide.*)$' } | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep 1

$keys = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*'
# Order matters: apps first, drivers last.
$targets = 'Steam Controller Just Works', 'Steamless*', 'HidHide*', 'ViGEm Bus Driver*'

foreach ($t in $targets) {
    $entries = Get-ItemProperty $keys -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -like $t }
    foreach ($e in $entries) {
        Write-Host "Removing $($e.DisplayName) $($e.DisplayVersion)..." -ForegroundColor Cyan
        if ($e.PSChildName -match '^\{[0-9A-Fa-f-]+\}$') {
            Start-Process msiexec.exe -ArgumentList "/x $($e.PSChildName) /qn /norestart" -Wait
        } else {
            $cmd = if ($e.QuietUninstallString) { $e.QuietUninstallString } else { $e.UninstallString }
            if (-not $cmd) { Write-Host '  (no uninstaller registered, skipping)'; continue }
            # split "C:\path\uninstall.exe" extra args
            if ($cmd -match '^\s*"([^"]+)"\s*(.*)$') { $exe = $Matches[1]; $extra = $Matches[2] }
            elseif ($cmd -match '^\s*(\S+\.exe)\s*(.*)$') { $exe = $Matches[1]; $extra = $Matches[2] }
            else { $exe = $cmd; $extra = '' }
            if ($exe -match '(?i)msiexec') {
                $extra = ($extra -replace '(?i)/I', '/X') + ' /qn /norestart'
            } elseif (-not $e.QuietUninstallString) {
                if ($exe -match '(?i)unins\d+\.exe') { $extra += ' /VERYSILENT /SUPPRESSMSGBOXES /NORESTART' }  # Inno Setup
                else { $extra += ' /S' }                                                                     # NSIS
            }
            try {
                if ($extra.Trim()) { Start-Process -FilePath $exe -ArgumentList $extra.Trim() -Wait -ErrorAction Stop }
                else { Start-Process -FilePath $exe -Wait -ErrorAction Stop }
            }
            catch { Write-Host "  Couldn't run the uninstaller: $_" -ForegroundColor Red }
            Start-Sleep 3
        }
    }
}

Write-Host 'Removing leftover settings...'
Remove-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name SCJustWorks -ErrorAction SilentlyContinue
Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -ErrorAction SilentlyContinue |
    ForEach-Object { $_.PSObject.Properties } | Where-Object { $_.Name -match 'Steamless' } |
    ForEach-Object { Remove-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name $_.Name -ErrorAction SilentlyContinue }
Remove-Item 'HKCU:\Software\SCJustWorks' -Recurse -ErrorAction SilentlyContinue
Remove-Item "$env:APPDATA\SCJustWorks", "$env:LOCALAPPDATA\SCJustWorks" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item "$env:ProgramFiles\Steam Controller Just Works" -Recurse -Force -ErrorAction SilentlyContinue

Write-Host ''
Write-Host 'What is still installed (should be nothing below this line):' -ForegroundColor Yellow
Get-ItemProperty $keys -ErrorAction SilentlyContinue |
    Where-Object { $_.DisplayName -match 'Steam Controller Just Works|Steamless|HidHide|ViGEm' } |
    Select-Object DisplayName, DisplayVersion | Format-Table -AutoSize
foreach ($s in 'ViGEmBus', 'HidHide') { if (Get-Service $s -ErrorAction SilentlyContinue) { Write-Host "Driver still present: $s (a reboot usually finishes removing it)" } }
Write-Host 'Done. Please REBOOT now, then run the installer.' -ForegroundColor Green
