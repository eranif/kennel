# Drives and records the demo copy of Kennel, and nothing else.
#   . k.ps1 ; Start-Demo home ; Send-Keys '^+r' ; Save-Shot name
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool r);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, IntPtr e);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int attr, out RECT r, int size);
}
'@
[void][Win]::SetProcessDPIAware()
$global:Out = [IO.Path]::GetFullPath("$PSScriptRoot\..\..\captures")
$global:Exe = [IO.Path]::GetFullPath("$PSScriptRoot\..\..\..\..\.build-release\installer\bin\kennel.exe")
$global:State = 'C:\msys64\tmp\kdemo-state'
New-Item -ItemType Directory -Force $State | Out-Null
$global:PidFile = "$State\pid.txt"
New-Item -ItemType Directory -Force $Out | Out-Null

function Get-Demo { Get-Process -Id ([int](Get-Content $PidFile)) -ErrorAction Stop }
function Start-Demo([string]$HomeName) {
  $old = @{ HOME = $env:HOME; PATH = $env:PATH }
  $env:HOME = "C:\msys64\tmp\kdemo\$HomeName"
  $env:PATH = "C:\msys64\clang64\bin;C:\msys64\usr\bin;$env:PATH"
  $p = Start-Process $Exe -PassThru
  $env:HOME = $old.HOME; $env:PATH = $old.PATH
  Set-Content $PidFile $p.Id
  foreach ($i in 1..40) { Start-Sleep -Milliseconds 250; $p.Refresh(); if ($p.MainWindowHandle -ne 0) { break } }
  Set-Content "$State\hwnd.txt" ([long]$p.MainWindowHandle)
  Set-DemoFront
}
function Set-DemoFront {
  $p = Get-Demo
  # A tap of Alt lets this process move a window to the front.
  [Win]::keybd_event(0x12, 0, 0, [IntPtr]::Zero); [Win]::keybd_event(0x12, 0, 2, [IntPtr]::Zero)
  [void][Win]::ShowWindow($p.MainWindowHandle, 9)
  [void][Win]::MoveWindow($p.MainWindowHandle, 40, 40, 1920, 1200, $true)
  [void][Win]::SetForegroundWindow($p.MainWindowHandle)
  Start-Sleep -Milliseconds 400
}
function Assert-Front {
  $id = 0
  [void][Win]::GetWindowThreadProcessId([Win]::GetForegroundWindow(), [ref]$id)
  if ($id -ne (Get-Demo).Id) { throw 'The demo window is not in front: stopped.' }
}
function Get-Hwnd { [IntPtr][long](Get-Content "$State\hwnd.txt") }
function Get-Rect {
  $r = New-Object Win+RECT
  [void][Win]::DwmGetWindowAttribute((Get-Hwnd), 9, [ref]$r, 16)
  $r
}
function Send-Keys([string]$Keys, [int]$Wait = 700) {
  Assert-Front
  [System.Windows.Forms.SendKeys]::SendWait($Keys)
  Start-Sleep -Milliseconds $Wait
}
function Send-Text([string]$Text, [int]$Gap = 90) {
  foreach ($c in $Text.ToCharArray()) {
    $k = if ('+^%~(){}[]'.Contains($c)) { "{$c}" } else { "$c" }
    Send-Keys $k $Gap
  }
}
# x, y are pixels inside the window.
function Send-Click([int]$X, [int]$Y, [int]$Wait = 900, [switch]$Right) {
  Assert-Front
  $r = Get-Rect
  [void][Win]::SetCursorPos($r.L + $X, $r.T + $Y); Start-Sleep -Milliseconds 150
  $down, $up = if ($Right) { 8, 16 } else { 2, 4 }
  [Win]::mouse_event($down, 0, 0, 0, [IntPtr]::Zero); [Win]::mouse_event($up, 0, 0, 0, [IntPtr]::Zero)
  Start-Sleep -Milliseconds $Wait
}
function Save-Shot([string]$Name) {
  Assert-Front
  $r = Get-Rect
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
  $bmp.Save("$Out\$Name.png"); $g.Dispose(); $bmp.Dispose()
}
function Start-Rec([string]$Name, [int]$Seconds) {
  Assert-Front
  $r = Get-Rect
  $w = ($r.R - $r.L) -band -bnot 1; $h = ($r.B - $r.T) -band -bnot 1
  $a = "-hide_banner -loglevel error -y -f gdigrab -framerate 30 -offset_x $($r.L) -offset_y $($r.T) -video_size ${w}x$h -i desktop -t $Seconds -c:v libx264 -preset veryfast -crf 16 -pix_fmt yuv420p `"$Out\$Name.mp4`""
  $global:Rec = Start-Process ffmpeg -ArgumentList $a -PassThru -WindowStyle Hidden
  Start-Sleep -Milliseconds 600
}
function Wait-Rec { $global:Rec.WaitForExit() }
function Stop-Demo { Stop-Process -Id (Get-Demo).Id -Force -Confirm:$false }

# Ctrl stays down while Tab is tapped, so that the page switcher stays open.
function Send-CtrlTab([int]$Taps, [int]$Gap = 900, [string]$Shot = '') {
  Assert-Front
  [Win]::keybd_event(0x11, 0, 0, [IntPtr]::Zero)
  try {
    foreach ($i in 1..$Taps) {
      Assert-Front
      [Win]::keybd_event(0x09, 0, 0, [IntPtr]::Zero); [Win]::keybd_event(0x09, 0, 2, [IntPtr]::Zero)
      Start-Sleep -Milliseconds $Gap
    }
    if ($Shot) { Save-Shot $Shot }
  } finally { [Win]::keybd_event(0x11, 0, 2, [IntPtr]::Zero) }
  Start-Sleep -Milliseconds 1200
}

# Drags with the left button held, in small steps so that the app follows.
function Send-Drag([int]$X1, [int]$Y1, [int]$X2, [int]$Y2, [int]$Steps = 30, [int]$Wait = 1000) {
  Assert-Front
  $r = Get-Rect
  [void][Win]::SetCursorPos($r.L + $X1, $r.T + $Y1); Start-Sleep -Milliseconds 300
  [Win]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero)
  try { Move-Pointer $X1 $Y1 $X2 $Y2 $Steps }
  finally { [Win]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero) }
  Start-Sleep -Milliseconds $Wait
}
function Move-Pointer([int]$X1, [int]$Y1, [int]$X2, [int]$Y2, [int]$Steps) {
  $r = Get-Rect
  foreach ($i in 1..$Steps) {
    Assert-Front
    $x = $X1 + [int](($X2 - $X1) * $i / $Steps); $y = $Y1 + [int](($Y2 - $Y1) * $i / $Steps)
    [void][Win]::SetCursorPos($r.L + $x, $r.T + $y)
    [Win]::mouse_event(1, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 25
  }
  Start-Sleep -Milliseconds 400
}

# Moves the pointer onto a place and rests there (a tab shows its buttons then).
function Send-Hover([int]$X, [int]$Y, [int]$Wait = 900) {
  Assert-Front
  $r = Get-Rect
  [void][Win]::SetCursorPos($r.L + $X, $r.T + $Y)
  [Win]::mouse_event(1, 0, 0, 0, [IntPtr]::Zero)
  Start-Sleep -Milliseconds $Wait
}
