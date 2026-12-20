# a50-hotspot.ps1 - control the Windows Mobile Hotspot (Windows 10/11) so the A50 can always join the same SSID.
#   .\a50-hotspot.ps1 -Setup -Ssid A50-NET -Pass "your-password"   configure + start it (SSID without spaces, password 8..63 chars)
#   .\a50-hotspot.ps1 -Setup -Ssid A50-NET -Pass "..." -Send       ...and also store it on the phone over the USB serial cable
#   .\a50-hotspot.ps1 -Start | -Stop | -Status
# The hotspot shares the laptop's current internet connection (Wi-Fi-over-Wi-Fi needs an adapter that supports it; if Start fails, see the message).
param([switch]$Setup, [switch]$Start, [switch]$Stop, [switch]$Status, [string]$Ssid = 'A50-NET', [string]$Pass,
      [switch]$Send, [string]$Port = 'COM28', [int]$Priority = 10)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$asOp = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
$asAct = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' })[0]
function Await-Op($op, $type) { $t = $asOp.MakeGenericMethod($type).Invoke($null, @($op)); $t.Wait(-1) | Out-Null; $t.Result }
function Await-Act($act) { $t = $asAct.Invoke($null, @($act)); $t.Wait(-1) | Out-Null }
$null = [Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType = WindowsRuntime]
$null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType = WindowsRuntime]
$prof = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
if (-not $prof) { throw 'No internet connection on this laptop to share. Connect to Wi-Fi/Ethernet first.' }
$tm = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($prof)

if ($Setup) {
    if (-not $Pass -or $Pass.Length -lt 8 -or $Pass.Length -gt 63) { throw 'Give -Pass with 8..63 characters (your real hotspot password, not a placeholder).' }
    if ($Ssid -match '\s') { throw 'Use an SSID without spaces (e.g. A50-NET).' }
    $cfg = New-Object Windows.Networking.NetworkOperators.NetworkOperatorTetheringAccessPointConfiguration
    $cfg.Ssid = $Ssid; $cfg.Passphrase = $Pass
    try { $cfg.Band = [Windows.Networking.NetworkOperators.TetheringWiFiBand]::TwoPointFourGigahertz } catch { Write-Host '(this Windows build cannot pick the band; leave it on 2.4 GHz in Settings > Mobile hotspot if the phone cannot see it)' }
    Await-Act ($tm.ConfigureAccessPointAsync($cfg))
    Write-Host "Configured hotspot '$Ssid'."
    $Start = $true
}
if ($Start) {
    if ($tm.TetheringOperationalState -ne 'On') {
        $r = Await-Op ($tm.StartTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
        if ($r.Status -ne 'Success') { throw "Hotspot did not start: $($r.Status) $($r.AdditionalErrorMessage). If it says the adapter cannot share, use Ethernet/another connection as the source, or turn it on in Settings > Network & internet > Mobile hotspot." }
    }
    Write-Host 'Hotspot is ON.'
}
if ($Stop) { $null = Await-Op ($tm.StopTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult]); Write-Host 'Hotspot is OFF.' }
if ($Status -or -not ($Setup -or $Start -or $Stop)) {
    $c = $tm.GetCurrentAccessPointConfiguration()
    Write-Host "Hotspot: $($tm.TetheringOperationalState)  SSID '$($c.Ssid)'  clients $($tm.ClientCount)/$($tm.MaxClientCount)"
}
if ($Send) {
    if (-not $Pass) { throw '-Send needs -Pass (same as the one you set).' }
    if (-not ([System.IO.Ports.SerialPort]::GetPortNames() -contains $Port)) { throw "$Port not found. Is the phone booted into Linux and plugged in?" }
    $q = { param($s) "'" + ($s -replace "'", "'\''") + "'" }
    $cmd = 'a50-wifi-add ' + (& $q $Ssid) + ' ' + (& $q $Pass) + ' ' + $Priority
    $sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
    $sp.DtrEnable = $true; $sp.RtsEnable = $true; $sp.ReadTimeout = 2000; $sp.WriteTimeout = 5000; $sp.Open()
    try { $null = $sp.ReadExisting(); $sp.Write("`n"); Start-Sleep -Milliseconds 500; $null = $sp.ReadExisting(); $sp.Write($cmd + "`n"); Start-Sleep -Seconds 4; $out = $sp.ReadExisting() } finally { $sp.Close() }
    Write-Host ($out.Replace($Pass, '********'))
    Write-Host "Stored '$Ssid' on the phone with priority $Priority."
}
