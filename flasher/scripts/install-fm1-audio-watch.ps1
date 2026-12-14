# Installs (or with -Remove, removes) the "FM-1 audio watcher" scheduled task: it starts fm1-audio-watch.ps1,
# hidden, when you log on. No admin needed.
param([switch]$Remove)
$name = 'FM-1 audio watcher'
Get-CimInstance Win32_Process -Filter "Name = 'pwsh.exe'" | Where-Object { $_.CommandLine -match 'fm1-audio-watch\.ps1' } |
    ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
Unregister-ScheduledTask -TaskName $name -Confirm:$false -ErrorAction SilentlyContinue
if ($Remove) { "Removed '$name'."; return }

$watch = Join-Path $PSScriptRoot 'fm1-audio-watch.ps1'
$pwsh = (Get-Command pwsh).Source
$action = New-ScheduledTaskAction -Execute 'conhost.exe' -Argument "--headless `"$pwsh`" -NoProfile -WindowStyle Hidden -File `"$watch`""
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit 0 -MultipleInstances IgnoreNew
Register-ScheduledTask -TaskName $name -Action $action -Trigger $trigger -Settings $settings `
    -Description 'Re-applies the FM-1 audio pass-through when the FM-1 is plugged in or powered on.' | Out-Null
Start-ScheduledTask -TaskName $name
"Installed and started '$name'."
