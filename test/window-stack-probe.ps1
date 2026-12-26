# Read-only diagnosis of issue #6. Launch separately and reproduce the switch manually.
# No calls to ShowWindow, SetWindowPos, virtual desktop COM, or settings changes.
param(
    [ValidateRange(5,180)][int]$Seconds=45,
    [ValidateRange(50,1000)][int]$IntervalMs=100,
    [string]$OutputCsv=(Join-Path (Get-Location) 'window-stack-probe.csv')
)
$ErrorActionPreference='Stop'
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class WindowStackProbe {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L,T,R,B; }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd,out RECT rect);
    [DllImport("user32.dll")] public static extern IntPtr GetTopWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr hwnd,uint cmd);
    [DllImport("dwmapi.dll")] private static extern int DwmGetWindowAttribute(IntPtr hwnd,uint attr,out uint val,uint bytes);
    public static int Cloak(IntPtr hwnd) {
        uint flags; return hwnd!=IntPtr.Zero && DwmGetWindowAttribute(hwnd,14,out flags,4)==0 ? (int)flags : -1;
    }
    // A rapidly changing Z order can produce cycles or invalidate an HWND.
    // Return -1 for an unobserved rank; never infer that missing means hidden.
    public static int[] Ranks(IntPtr a,IntPtr b) {
        var seen=new HashSet<IntPtr>(); int[] result={-1,-1};
        IntPtr h=GetTopWindow(IntPtr.Zero);
        for(int i=0;h!=IntPtr.Zero && i<4096 && seen.Add(h);i++,h=GetWindow(h,2)) {
            if(h==a)result[0]=i;
            if(h==b)result[1]=i;
            if(result[0]>=0 && result[1]>=0)break;
        }
        return result;
    }
    public static long Overlap(IntPtr a,IntPtr b) {
        RECT x,y;
        if(a==IntPtr.Zero || b==IntPtr.Zero || !GetWindowRect(a,out x) || !GetWindowRect(b,out y)) return -1;
        long w=Math.Max(0L,(long)Math.Min(x.R,y.R)-Math.Max(x.L,y.L));
        long h=Math.Max(0L,(long)Math.Min(x.B,y.B)-Math.Max(x.T,y.T));
        return w*h;
    }
}
'@
$clock=[Diagnostics.Stopwatch]::StartNew()
$rows=New-Object 'System.Collections.Generic.List[object]'
Write-Host "Reproduce the issue now; capturing read-only visibility and z-order data for $Seconds seconds."
try {
    while($clock.Elapsed.TotalSeconds -lt $Seconds) {
        $overlay=[WindowStackProbe]::FindWindow('DesktopTilt.overlay',$null)
        $taskbar=[WindowStackProbe]::FindWindow('Shell_TrayWnd',$null)
        $r=[WindowStackProbe]::Ranks($overlay,$taskbar)
        $ov=[WindowStackProbe]::IsWindowVisible($overlay)
        $tv=[WindowStackProbe]::IsWindowVisible($taskbar)
        $oc=[WindowStackProbe]::Cloak($overlay)
        $tc=[WindowStackProbe]::Cloak($taskbar)
        $overlap=[WindowStackProbe]::Overlap($overlay,$taskbar)
        $above=$null
        if($r[0] -ge 0 -and $r[1] -ge 0 -and $oc -ge 0 -and $tc -ge 0 -and $overlap -ge 0){
            $above=($ov -and $tv -and $oc -eq 0 -and $tc -eq 0 -and $overlap -gt 0 -and $r[1] -lt $r[0])
        }
        $rows.Add([pscustomobject]@{
            ElapsedMs=[math]::Round($clock.Elapsed.TotalMilliseconds,1)
            OverlayVisible=$ov; OverlayCloak=$oc; OverlayRank=$r[0]
            TaskbarVisible=$tv; TaskbarCloak=$tc; TaskbarRank=$r[1]
            OverlapArea=$overlap; VisibleTaskbarAboveOverlay=$above
        })
        Start-Sleep -Milliseconds $IntervalMs
    }
} finally {
    $rows | Export-Csv $OutputCsv -NoTypeInformation -Encoding UTF8
}
Write-Host "Saved $OutputCsv; a blank result means the relative stacking could not be observed."
