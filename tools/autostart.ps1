# Registers deck-controller to start at logon for the current user.
#
# Per-user and at logon rather than a Windows service, because Discord IPC lives in the user's
# session: a service runs in session 0 and would never see the Discord pipe.
#
#   powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Install
#   powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Status
#   powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Uninstall
#
# No administrator rights are needed: the task is registered for the current user only.

[CmdletBinding()]
param(
    [switch]$Install,
    [switch]$Uninstall,
    [switch]$Status
)

$ErrorActionPreference = 'Stop'

$taskName = 'deck-controller'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent $here
$exe = Join-Path $projectRoot 'DeckController.exe'

function Show-Status {
    $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    if ($null -eq $task) {
        Write-Output "$taskName : not registered"
        return
    }
    $info = Get-ScheduledTaskInfo -TaskName $taskName
    Write-Output "$taskName : $($task.State)"
    Write-Output "  action  : $($task.Actions[0].Execute) $($task.Actions[0].Arguments)"
    Write-Output "  user    : $($task.Principal.UserId)"
    Write-Output "  logon   : $($task.Principal.LogonType)"
    Write-Output "  last run: $($info.LastRunTime)"
}

function Install-Task {
    if (-not (Test-Path $exe)) {
        throw "no executable at $exe - run 'ens build' first"
    }
    $action = New-ScheduledTaskAction -Execute $exe -Argument 'run' -WorkingDirectory $projectRoot
    $trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
    # No execution time limit, because this is a daemon that is meant to run until logoff.
    $settings = New-ScheduledTaskSettingsSet -Hidden -AllowStartIfOnBatteries `
        -DontStopIfGoingOnBatteries -StartWhenAvailable `
        -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1) `
        -ExecutionTimeLimit ([TimeSpan]::Zero)
    $principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive `
        -RunLevel Limited
    Register-ScheduledTask -TaskName $taskName -Action $action -Trigger $trigger `
        -Settings $settings -Principal $principal -Force `
        -Description 'Runs the EF44 deck controller at logon, inside this user session.' | Out-Null
    Write-Output "registered '$taskName' to run at logon for $env:USERNAME"
}

function Uninstall-Task {
    if (Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue) {
        Unregister-ScheduledTask -TaskName $taskName -Confirm:$false
        Write-Output "removed '$taskName'"
    } else {
        Write-Output "'$taskName' was not registered"
    }
}

if ($Install) {
    Install-Task
} elseif ($Uninstall) {
    Uninstall-Task
} else {
    Show-Status
}
