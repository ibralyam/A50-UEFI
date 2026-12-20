# Usage: .\send-file.ps1 -Port COM28 -File C:\path\rootfs.tar.gz [-Dest /tmp/rootfs.tgz]
# Sends a file to the A50 shell over the USB serial gadget (no network driver needed), then prints sha256 from both sides.
param([string]$Port='COM28',[Parameter(Mandatory=$true)][string]$File,[string]$Dest='/tmp/rootfs.tgz')
$bytes=[System.IO.File]::ReadAllBytes($File); $n=$bytes.Length
$h=[System.BitConverter]::ToString([System.Security.Cryptography.SHA256]::Create().ComputeHash($bytes)).Replace('-','').ToLower()
Write-Host "File: $n bytes, sha256 $h"
$sp=New-Object System.IO.Ports.SerialPort $Port,115200,'None',8,'One'
$sp.DtrEnable=$true; $sp.RtsEnable=$true; $sp.WriteTimeout=30000; $sp.ReadTimeout=2000; $sp.Open()
function Cmd($t,$wait=1){ $sp.Write("$t`n"); Start-Sleep -Seconds $wait }
$null=$sp.ReadExisting()
Cmd 'mkdir -p /tmp'
Cmd 'stty raw -echo -icrnl -onlcr -ixon -ixoff'
Cmd "head -c $n > $Dest" 2
$sw=[Diagnostics.Stopwatch]::StartNew()
for($o=0;$o -lt $n;$o+=4096){
  $c=[Math]::Min(4096,$n-$o); $sp.Write($bytes,$o,$c)
  if(($o/4096)%256 -eq 0){ Write-Progress -Activity 'Sending' -Status "$o / $n" -PercentComplete (100*$o/$n) }
}
Start-Sleep -Seconds 2
$null=$sp.ReadExisting()
Cmd 'stty sane' 1
$null=$sp.ReadExisting()
Cmd "echo HASH:`$(sha256sum $Dest)" 3
$r=$sp.ReadExisting()
Write-Host "Device says: $r"
Write-Host "Expected   : $h"
Write-Host ("Took {0:N0} s" -f $sw.Elapsed.TotalSeconds)
$sp.Close()
