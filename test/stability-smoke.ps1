# Windows interactive smoke test for the PORTABLE release. Use a disposable desktop/VM.
# It creates no scheduled tasks and only controls processes started by this script.
param(
    [Parameter(Mandatory=$true)][string]$PortableFolder,
    [ValidateRange(2,200)][int]$Cycles=50,
    [switch]$TestHelperRecovery,
    [switch]$TestIdleTrim,
    [string]$OutputCsv
)
$ErrorActionPreference='Stop'
$exe = (Resolve-Path (Join-Path $PortableFolder 'DesktopTilt.exe')).Path
$folder = Split-Path $exe
if (!$OutputCsv) { $OutputCsv = Join-Path $folder "stability-smoke.csv" }
if (Get-Process DesktopTilt -ErrorAction SilentlyContinue) { throw 'Exit all existing DesktopTilt copies before this test.' }
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class TiltSmoke {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c,string t);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
    public static bool Visible(uint expected) { var h = FindWindow("DesktopTilt.overlay",null); uint id; GetWindowThreadProcessId(h,out id); return id == expected && IsWindowVisible(h); }
}
'@
function Wait-Until([scriptblock]$Condition,[int]$Seconds,[string]$Label) {
    $sw=[Diagnostics.Stopwatch]::StartNew()
    while($sw.Elapsed.TotalSeconds -lt $Seconds) {
        if (&$Condition) { return }
        Start-Sleep -Milliseconds 50
    }
    throw "Timeout: $Label"
}
function Helpers {
    @(Get-CimInstance Win32_Process -Filter "Name='DesktopTilt.exe'" |
        Where-Object { $_.ParentProcessId -eq $main.Id -and $_.ExecutablePath -eq $exe })
}
function Snapshot([int]$Cycle,[string]$Phase,[double]$ToggleMs=-1) {
    $p=Get-Process -Id $main.Id
    $elapsed=$runClock.Elapsed.TotalSeconds
    $h=@(Helpers)
    $ids = @($h | ForEach-Object ProcessId)
    $gpu=$null; $gpuTotal=$null
    try {
        $samples=(Get-Counter "\GPU Process Memory(*)\Dedicated Usage" -ErrorAction Stop).CounterSamples
        $mainSamples=@($samples | Where-Object InstanceName -Like "pid_$($main.Id)_*")
        if ($mainSamples.Count) { $gpu=[math]::Round(($mainSamples|Measure-Object CookedValue -Sum).Sum/1MB,1) }
        $allIds=@($main.Id)+$ids
        $owned=@($samples | Where-Object { $_.InstanceName -match '^pid_(\d+)_' -and $allIds -contains [int]$Matches[1] })
        $seen=@($owned | ForEach-Object { if($_.InstanceName -match '^pid_(\d+)_'){[int]$Matches[1]} } | Sort-Object -Unique)
        if ($owned.Count -and @($allIds | Where-Object { $seen -notcontains $_ }).Count -eq 0) { $gpuTotal=[math]::Round(($owned|Measure-Object CookedValue -Sum).Sum/1MB,1) }
    } catch {} # counter names are localized, so blank means unmeasured, not zero
    $helperProcesses=@($h | ForEach-Object { Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue })
    [pscustomobject]@{ Cycle=$Cycle; Phase=$Phase; ElapsedSeconds=[math]::Round($elapsed,3); ToggleMs=if($ToggleMs -ge 0){[math]::Round($ToggleMs,1)}else{$null}; MainCPUSeconds=$p.CPU; MainPrivateMiB=[math]::Round($p.PrivateMemorySize64/1MB,1);
        MainWorkingSetMiB=[math]::Round($p.WorkingSet64/1MB,1); Handles=$p.HandleCount; HelperCount=$h.Count; HelperPids=($ids -join ";");
        HelperCPUSeconds=($helperProcesses|Measure-Object CPU -Sum).Sum; HelperPrivateMiB=[math]::Round(($helperProcesses|Measure-Object PrivateMemorySize64 -Sum).Sum/1MB,1);
        MainDedicatedGPUMiB=$gpu; OwnedDedicatedGPUMiB=$gpuTotal }
}
function Toggle { $p=Start-Process -FilePath $exe -WorkingDirectory $folder -PassThru; if(!$p.WaitForExit(5000)){throw 'Toggle command did not acknowledge.'} }
$rows=@(); $main=$null; $quitOK=$false; $passed=$false; $runClock=[Diagnostics.Stopwatch]::StartNew()
try {
    $main=Start-Process -FilePath $exe -WorkingDirectory $folder -PassThru
    Start-Sleep -Seconds 4; if($main.HasExited){throw "Startup failed: $($main.ExitCode)"}
    $rows+=Snapshot 0 IdleStart; Start-Sleep -Seconds 10; $rows+=Snapshot 0 IdleEnd
    for ($i=1;$i -le $Cycles;$i++) {
        $transition=[Diagnostics.Stopwatch]::StartNew()
        Toggle; Wait-Until { [TiltSmoke]::Visible([uint32]$main.Id) } 5 "show $i"
        $latency=$transition.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 1200; $rows+=Snapshot $i Open $latency
        if ($TestHelperRecovery -and $i -eq 2) {
            $old=@(Helpers); if($old.Count -ne 1){throw 'Could not identify exactly one owned capture helper.'}
            Stop-Process -Id $old[0].ProcessId -Force
            Wait-Until { @(Helpers | Where-Object ProcessId -ne $old[0].ProcessId).Count -eq 1 } 15 'helper restart'
            if(![TiltSmoke]::Visible([uint32]$main.Id)){throw 'Overlay unexpectedly closed during helper recovery.'}
            Write-Host 'Helper restarted; verify that live thumbnails are updating visually.'
        }
        $transition=[Diagnostics.Stopwatch]::StartNew()
        Toggle; Wait-Until { -not [TiltSmoke]::Visible([uint32]$main.Id) } 5 "hide $i"
        $latency=$transition.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 1200; $rows+=Snapshot $i Hidden $latency
    }
    if ($TestIdleTrim) {
        $line = @(Get-Content (Join-Path $folder 'DesktopTilt.ini') | Where-Object { $_ -match '^\s*idle_release_s\s*=\s*(\d+)' } | Select-Object -Last 1)
        $seconds = 60
        if ($line -and $line[0] -match '=\s*(\d+)') { $seconds = [int]$Matches[1] }
        if ($seconds -le 0 -or $seconds -gt 600) { throw 'Configure a positive idle release delay to test trimming.' }
        Start-Sleep -Seconds ($seconds+5); $rows+=Snapshot $Cycles Trimmed
        if (@(Helpers).Count -ne 0) { throw 'Idle capture helper did not exit.' }
        Toggle; Wait-Until { [TiltSmoke]::Visible([uint32]$main.Id) } 8 'reopen after trim'
        Wait-Until { @(Helpers).Count -eq 1 } 10 'helper recreation'
        $rows+=Snapshot $Cycles Reopened
        Toggle; Wait-Until { -not [TiltSmoke]::Visible([uint32]$main.Id) } 5 'close after trim'
    }
    $q=Start-Process -FilePath $exe -WorkingDirectory $folder -ArgumentList '--quit' -PassThru
    if(!$q.WaitForExit(5000) -or !$main.WaitForExit(8000)){throw 'Quit timed out.'}
    $quitOK=$true
    Wait-Until { @(Helpers).Count -eq 0 } 5 'helper cleanup'
    $passed=$true
    'PASS: interactive open/close cycles and process exit'
} finally {
    foreach($row in $rows){ $row | Add-Member -NotePropertyName RunCompleted -NotePropertyValue $passed }
    $rows|Export-Csv $OutputCsv -Encoding UTF8 -NoTypeInformation
    if($main -and !$main.HasExited -and !$quitOK){
        # Scope cleanup only to the exact executable launched above.
        $children=@(Helpers); foreach($h in $children){Stop-Process -Id $h.ProcessId -Force -ErrorAction SilentlyContinue}
        Stop-Process -Id $main.Id -Force -ErrorAction SilentlyContinue
    }
}
