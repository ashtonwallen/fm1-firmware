# Watches for the FM-1 being plugged in or powered on and runs `fm1-audio.ps1 apply`, so its sound is passed
# through to the PC output again (Windows drops the pass-through after a power cycle).
# Started at logon by the "FM-1 audio watcher" scheduled task (see install-fm1-audio-watch.ps1). It waits on
# Windows' device-arrival events (no polling) and only acts when the FM-1 goes from absent to present.
$ErrorActionPreference = 'Continue'
$apply = Join-Path $PSScriptRoot 'fm1-audio.ps1'
$log = Join-Path $PSScriptRoot 'fm1-audio-watch.log'

function Test-Fm1 {
    [bool](Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object {
        $_.InstanceId -match '^USB\\VID_4C4A&PID_[0-9A-F]{4}\\' -or
        ($_.Class -eq 'MEDIA' -and $_.InstanceId -like 'USB\*' -and $_.FriendlyName -match 'FM-1')
    } | Select-Object -First 1)
}
function Write-Log($msg) {
    if ((Test-Path $log) -and (Get-Item $log).Length -gt 200KB) { Remove-Item $log }
    "$(Get-Date -Format s)  $msg" | Add-Content $log
}

Register-CimIndicationEvent -Query 'SELECT * FROM Win32_DeviceChangeEvent WHERE EventType = 2' -SourceIdentifier fm1arrive | Out-Null
$present = Test-Fm1
Write-Log "watcher started; FM-1 present: $present"
while ($true) {
    $e = Wait-Event -SourceIdentifier fm1arrive -Timeout 3600
    if (-not $e) { $present = Test-Fm1; continue }
    Start-Sleep -Seconds 4                                   # let the sound devices finish appearing
    Get-Event -SourceIdentifier fm1arrive -ErrorAction SilentlyContinue | Remove-Event   # one run per burst
    $now = Test-Fm1
    if ($now -and -not $present) {
        $out = & pwsh -NoProfile -File $apply apply 2>&1 | Out-String
        Write-Log "FM-1 connected; apply: $($out.Trim() -replace '\r?\n', ' | ')"
    }
    $present = $now
}
