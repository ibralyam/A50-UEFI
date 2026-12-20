# sync-wifi.ps1 - copy the Wi-Fi this laptop is on right now to the A50 over the USB serial cable (no network needed).
#   .\sync-wifi.ps1                 dry run: shows which SSID would be sent (password hidden), sends nothing
#   .\sync-wifi.ps1 -Send           really sends it (run PowerShell as Administrator, Windows only reveals saved passwords to admins)
#   .\sync-wifi.ps1 -Send -Port COM28 -Priority 5
# Works for open and WPA2/WPA3-Personal networks. WPA2-Enterprise (school/office with a username) is refused: the phone cannot use it this way.
param([string]$Port = 'COM28', [int]$Priority = 5, [switch]$Send)
$ErrorActionPreference = 'Stop'

function Get-CurrentWifi {
    $m = netsh wlan show interfaces | Select-String -Pattern '^\s+SSID\s+:\s(.+)$' | Select-Object -First 1
    if (-not $m) { throw 'This laptop is not connected to Wi-Fi right now.' }
    $ssid = $m.Matches[0].Groups[1].Value.Trim()
    $dir = Join-Path $env:TEMP ('a50wifi_' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $dir | Out-Null
    try {
        netsh wlan export profile name="$ssid" key=clear folder="$dir" | Out-Null
        $f = Get-ChildItem $dir -Filter '*.xml' | Select-Object -First 1
        if (-not $f) { throw "Could not export the Wi-Fi profile for '$ssid'." }
        [xml]$x = Get-Content -LiteralPath $f.FullName -Raw
        $ns = New-Object System.Xml.XmlNamespaceManager($x.NameTable); $ns.AddNamespace('w', 'http://www.microsoft.com/networking/WLAN/profile/v1')
        $auth = $x.SelectSingleNode('//w:authEncryption/w:authentication', $ns).InnerText
        $oneX = $x.SelectSingleNode('//w:authEncryption/w:useOneX', $ns)
        $key = $x.SelectSingleNode('//w:sharedKey/w:keyMaterial', $ns)
        if ($oneX -and $oneX.InnerText -eq 'true') { throw "'$ssid' is an Enterprise (802.1X) network; the phone cannot join it with a password." }
        if ($auth -match 'open') { return @{ Ssid = $ssid; Pass = ''; Auth = $auth } }
        if (-not $key) { throw "No password available for '$ssid'. Run PowerShell as Administrator." }
        return @{ Ssid = $ssid; Pass = $key.InnerText; Auth = $auth }
    } finally { Remove-Item -Recurse -Force $dir -ErrorAction SilentlyContinue }
}

function Send-ToPhone($ssid, $pass, $prio, $port) {
    if ($pass -ne '' -and ($pass.Length -lt 8 -or $pass.Length -gt 63)) { throw "The password has $($pass.Length) characters; WPA needs 8..63." }
    $q = { param($s) "'" + ($s -replace "'", "'\''") + "'" }      # single-quote for the phone's bash
    $cmd = 'a50-wifi-add ' + (& $q $ssid) + ' ' + (& $q $pass) + ' ' + $prio
    $sp = New-Object System.IO.Ports.SerialPort $port, 115200, 'None', 8, 'One'
    $sp.DtrEnable = $true; $sp.RtsEnable = $true; $sp.ReadTimeout = 2000; $sp.WriteTimeout = 5000
    $sp.Open()
    try {
        $null = $sp.ReadExisting()
        $sp.Write("`n"); Start-Sleep -Milliseconds 500; $null = $sp.ReadExisting()
        $sp.Write($cmd + "`n"); Start-Sleep -Seconds 4
        $out = $sp.ReadExisting()
    } finally { $sp.Close() }
    if ($pass -ne '') { $out = $out.Replace($pass, '********') }     # the phone echoes what we typed
    $out
}

$w = Get-CurrentWifi
$masked = if ($w.Pass -eq '') { '(open network)' } else { ('*' * [Math]::Min($w.Pass.Length, 12)) + " ($($w.Pass.Length) chars)" }
Write-Host "Laptop Wi-Fi: SSID '$($w.Ssid)'  security $($w.Auth)  password $masked"
if (-not $Send) { Write-Host 'Dry run: nothing sent. Add -Send to push it to the phone.'; return }
if (-not ([System.IO.Ports.SerialPort]::GetPortNames() -contains $Port)) { throw "$Port not found. Is the phone booted into Linux and plugged in? Ports: $([System.IO.Ports.SerialPort]::GetPortNames() -join ', ')" }
Write-Host (Send-ToPhone $w.Ssid $w.Pass $Priority $Port)
Write-Host 'Done. The phone should connect within a few seconds (SSH: ssh root@a50.local once avahi is installed).'
