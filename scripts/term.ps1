# Minimal interactive terminal for the A50 serial shell.  .\term.ps1 -Port COM28     (exit with Ctrl+])
param([string]$Port='COM28')
$sp=New-Object System.IO.Ports.SerialPort $Port,115200,'None',8,'One'
$sp.DtrEnable=$true; $sp.RtsEnable=$true; $sp.Open()
[Console]::TreatControlCAsInput=$true
$sp.Write("`r")
try {
  while($true){
    if($sp.BytesToRead -gt 0){ $t=$sp.ReadExisting() -replace "`e\[[0-9;?]*[A-Za-z]",''; [Console]::Write($t) }
    if([Console]::KeyAvailable){
      $k=[Console]::ReadKey($true)
      if($k.Key -eq 'Oem6' -and ($k.Modifiers -band 'Control')){ break }
      if($k.Key -eq 'C' -and ($k.Modifiers -band 'Control')){ $sp.Write([byte[]](3),0,1) }
      elseif($k.Key -eq 'Enter'){ $sp.Write("`r") }
      elseif($k.Key -eq 'Backspace'){ $sp.Write([byte[]](127),0,1) }
      elseif($k.Key -eq 'Tab'){ $sp.Write("`t") }
      elseif($k.KeyChar -ne [char]0){ $sp.Write([string]$k.KeyChar) }
    } else { Start-Sleep -Milliseconds 15 }
  }
} finally { [Console]::TreatControlCAsInput=$false; $sp.Close() }
