# Closes the demo, rebuilds it and starts it again.
. "$PSScriptRoot\k.ps1"
function Stop-DemoTree {
  try { $d = Get-Demo 2>$null; Stop-Demo; [void]$d.WaitForExit(5000) } catch {}
  Get-CimInstance Win32_Process |
    Where-Object { $_.CommandLine -like '*tmp/kdemo/home*' } |
    ForEach-Object { Stop-Process -Id $_.ProcessId -Force -Confirm:$false -ErrorAction SilentlyContinue }
  Start-Sleep -Seconds 3
}
# A demo process that just ended can hold its log for a while: try again.
function Invoke-Setup([string]$Setup) {
  foreach ($try in 1..4) {
    & C:\msys64\usr\bin\bash.exe -lc "export PATH=/mingw64/bin:/clang64/bin:`$PATH; bash '$Setup'"
    if ($LASTEXITCODE -eq 0) { return }
    Start-Sleep -Seconds 3
  }
  throw 'setup.sh failed'
}
function Reset-Demo {
  Stop-DemoTree
  $setup = "$PSScriptRoot\setup.sh" -replace '\\', '/'
  Invoke-Setup $setup
  Start-Demo home; Start-Sleep 5; Set-DemoFront
}
