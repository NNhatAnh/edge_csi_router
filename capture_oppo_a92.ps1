<#
.SYNOPSIS
    Tu dong bat va thu du lieu CSI (.bin + telemetry .jsonl) tu dien thoai OPPO A92
    qua HTTP API cua edge_csi_daemon (port 5243) tren router VNPT.

.DESCRIPTION
    - Tu dong do tim MAC, IP, interface (uu tien 5 GHz) cua thiet bi theo hostname (mac dinh: OPPO-A92).
    - Dem nguoc -WaitSeconds giay (mac dinh 5s) truoc khi bat dau thu du lieu (VD: de ban kip ra khoi phong trong).
    - Goi POST /api/cfr {"action":"start", ...} kem ActiveProber (ICMP + ARP + UDP) de kich/duy tri thiet bi.
    - Theo doi trang thai ket noi va luu telemetry (/latest_csi.json) trong suot thoi gian thu.
    - Dung thu an toan (POST /api/cfr {"action":"stop"}) ke ca khi nhan Ctrl+C, sau do tai file .bin ve may tinh.

.EXAMPLE
    # Thu phong trong 120 giay, doi 5s truoc khi thu:
    .\capture_oppo_a92.ps1 -Label "phong_trong" -DurationSeconds 120 -WaitSeconds 5

.EXAMPLE
    # Thu nhip tho 180 giay voi chu ky probe 20ms (50 Hz):
    .\capture_oppo_a92.ps1 -Label "tho_2m" -DurationSeconds 180 -PeriodMs 20
#>
[CmdletBinding()]
param(
    [string]$RouterIp = "192.168.10.1",
    [int]$WebPort = 5243,
    [string]$DeviceName = "OPPO-A92",
    [string]$Mac = "",
    [string]$Ip = "",
    [string]$Iface = "",
    [int]$WaitSeconds = 10,
    [int]$DurationSeconds = 120,
    [int]$Bandwidth = 2,          # 0=20MHz, 1=40MHz, 2=80MHz
    [int]$PeriodMs = 10,          # 10..2000 ms (10ms = 100Hz, 20ms = 50Hz, 50ms = 20Hz)
    [string]$Label = "phong_trong",
    [string]$OutDir = ""
)

$ErrorActionPreference = "Stop"
[System.Net.ServicePointManager]::Expect100Continue = $false

function Invoke-SinglePacketJsonPost {
    param(
        [string]$TargetHost,
        [int]$Port,
        [string]$Path,
        [string]$JsonBody,
        [int]$TimeoutMs = 10000
    )

    $bodyBytes = [System.Text.Encoding]::UTF8.GetBytes($JsonBody)
    $headerText = "POST $Path HTTP/1.1`r`nHost: ${TargetHost}:${Port}`r`nContent-Type: application/json; charset=utf-8`r`nContent-Length: $($bodyBytes.Length)`r`nConnection: close`r`n`r`n"
    $headerBytes = [System.Text.Encoding]::ASCII.GetBytes($headerText)

    $packet = New-Object byte[] ($headerBytes.Length + $bodyBytes.Length)
    [System.Buffer]::BlockCopy($headerBytes, 0, $packet, 0, $headerBytes.Length)
    [System.Buffer]::BlockCopy($bodyBytes, 0, $packet, $headerBytes.Length, $bodyBytes.Length)

    $tcp = New-Object System.Net.Sockets.TcpClient
    $tcp.NoDelay = $true
    $tcp.SendTimeout = $TimeoutMs
    $tcp.ReceiveTimeout = $TimeoutMs

    try {
        $tcp.Connect($TargetHost, $Port)
        $stream = $tcp.GetStream()
        $stream.Write($packet, 0, $packet.Length)
        $stream.Flush()
        $reader = New-Object System.IO.StreamReader($stream, [System.Text.Encoding]::UTF8)
        $rawResp = $reader.ReadToEnd()
    } finally {
        $tcp.Close()
    }

    $sepIdx = $rawResp.IndexOf("`r`n`r`n")
    if ($sepIdx -lt 0) {
        throw "Phan hoi HTTP khong hop le tu ${TargetHost}:${Port}: $rawResp"
    }
    $head = $rawResp.Substring(0, $sepIdx)
    $respBody = $rawResp.Substring($sepIdx + 4).Trim()

    $firstLine = ($head -split "`r`n")[0]
    $statusCode = 0
    if ($firstLine -match 'HTTP/\S+\s+(\d{3})') {
        $statusCode = [int]$Matches[1]
    }
    if ($statusCode -lt 200 -or $statusCode -ge 300) {
        throw "HTTP $statusCode tu $Path : $respBody"
    }

    if ([string]::IsNullOrWhiteSpace($respBody)) {
        return $null
    }
    return ($respBody | ConvertFrom-Json)
}

if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $PSScriptRoot "report\Nhịp thở\captures"
}
if (-not (Test-Path $OutDir)) {
    New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
}

if ($PeriodMs -lt 10 -or $PeriodMs -gt 2000) {
    throw "PeriodMs phai nam trong khoang 10..2000 ms."
}
if ($WaitSeconds -lt 0) {
    throw "WaitSeconds phai >= 0."
}
if ($DurationSeconds -lt 5) {
    throw "DurationSeconds phai >= 5 giay."
}

$baseUrl = "http://${RouterIp}:${WebPort}"

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  VNPT EDGE CSI - TU DONG THU DU LIEU TEST ($DeviceName)" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan

# 1. Kiem tra edge_csi_daemon dang chay
try {
    $health = Invoke-RestMethod -Uri "$baseUrl/health.json" -Method Get -TimeoutSec 5
    if ($health.status -ne "ok") {
        throw "Trang thai health khong hop le."
    }
} catch {
    Write-Host ""
    Write-Host "[!] Khong ket noi duoc toi $baseUrl/health.json (edge_csi_daemon chua chay tren router)." -ForegroundColor Red
    Write-Host "    Hay SSH vao router va khoi dong dich vu bang lenh:" -ForegroundColor Yellow
    Write-Host "      ssh root@${RouterIp} `"sh /root/build_demo/start_all.sh`"" -ForegroundColor Cyan
    Write-Host "    Chi tiet loi: $($_.Exception.Message)" -ForegroundColor DarkGray
    exit 1
}

# 2. Tu dong tim thiet bi Wi-Fi tu /api/prober (fallback /api/devices)
Write-Host "[1/6] Dang quet danh sach thiet bi Wi-Fi tren router..." -ForegroundColor Yellow
$clients = @()
try {
    $proberInfo = Invoke-RestMethod -Uri "$baseUrl/api/prober" -Method Get -TimeoutSec 5
    if ($proberInfo -and $proberInfo.clients) {
        $clients = @($proberInfo.clients)
    }
} catch {
    Write-Warning "Khong doc duoc /api/prober, thu fallback sang /api/devices..."
}
if ($clients.Count -eq 0) {
    $devResp = Invoke-RestMethod -Uri "$baseUrl/api/devices" -Method Get -TimeoutSec 5
    if ($devResp) {
        $clients = @($devResp)
    }
}

$target = $null
if (-not [string]::IsNullOrWhiteSpace($Mac)) {
    $target = $clients | Where-Object { $_.mac -ieq $Mac } | Select-Object -First 1
}
if (-not $target -and -not [string]::IsNullOrWhiteSpace($Ip)) {
    $ipMatches = @($clients | Where-Object { $_.ip -eq $Ip })
    if ($ipMatches.Count -gt 0) {
        $target = $ipMatches | Where-Object { $_.band -match "5" -or $_.iface -match "phy00\.(0|2)-0" } | Select-Object -First 1
        if (-not $target) {
            $target = $ipMatches | Select-Object -First 1
        }
    }
}
if (-not $target) {
    $matches = @($clients | Where-Object { $_.hostname -and ($_.hostname -ilike "*$DeviceName*") })
    if ($matches.Count -gt 0) {
        # Uu tien bang tan 5 GHz (phy00.0-0 / phy00.2-0)
        $target = $matches | Where-Object { $_.band -match "5" -or $_.iface -match "phy00\.(0|2)-0" } | Select-Object -First 1
        if (-not $target) {
            $target = $matches | Select-Object -First 1
        }
    }
}

if (-not $target) {
    Write-Host "Danh sach thiet bi dang thay tren router:" -ForegroundColor DarkYellow
    $clients | Format-Table hostname, ip, mac, band, iface, signal_dbm -AutoSize
    Write-Error "Khong tim thay thiet bi '$DeviceName'. Hay bat Wi-Fi 5 GHz tren dien thoai OPPO A92 roi thu lai."
    exit 1
}

$targetMac = if (-not [string]::IsNullOrWhiteSpace($Mac)) { $Mac } else { $target.mac }
$targetIp = if (-not [string]::IsNullOrWhiteSpace($Ip)) { $Ip } else { $target.ip }
$targetIface = if (-not [string]::IsNullOrWhiteSpace($Iface)) { $Iface } else { $target.iface }

if ([string]::IsNullOrWhiteSpace($targetIp) -or $targetIp -eq "N/A") {
    Write-Error "Thiet bi $targetMac chua co dia chi IPv4 hop le trong bang ARP/DHCP."
    exit 1
}

Write-Host "  -> Da tim thay: $($target.hostname) | IP=$targetIp | MAC=$targetMac | Band=$($target.band) | Iface=$targetIface | Signal=$($target.signal_dbm)" -ForegroundColor Green

# 3. Dung phien CFR cu neu dang chay do
$cfrStatus = Invoke-RestMethod -Uri "$baseUrl/api/cfr" -Method Get -TimeoutSec 5
if ($cfrStatus.running -eq $true) {
    Write-Host "[2/6] Phat hien phien thu cu dang chay, dang dung an toan truoc khi bat dau..." -ForegroundColor Yellow
    $null = Invoke-SinglePacketJsonPost -TargetHost $RouterIp -Port $WebPort -Path "/api/cfr" -JsonBody '{"action":"stop"}' -TimeoutMs 10000
    Start-Sleep -Seconds 1
} else {
    Write-Host "[2/6] Trang thai CFR dang san sang (idle)." -ForegroundColor Green
}

# 4. Doi dem nguoc N giay (mac dinh 10 giay) truoc khi bat dau thu
if ($WaitSeconds -gt 0) {
    Write-Host "[3/6] Chuan bi thu kich ban '$Label' trong $DurationSeconds giay." -ForegroundColor Cyan
    Write-Host "      Vui long roi khoi phong / giu nguyen vi tri. Bat dau sau:" -ForegroundColor Cyan
    for ($s = $WaitSeconds; $s -ge 1; $s--) {
        Write-Host ("      ... {0} giay" -f $s) -ForegroundColor Magenta
        Start-Sleep -Seconds 1
    }
}

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$safeLabel = ($Label -replace '[^a-zA-Z0-9_\-]', '_')
$baseName = "${stamp}_${safeLabel}_oppo_a92"
$binPath = Join-Path $OutDir "${baseName}.bin"
$jsonlPath = Join-Path $OutDir "${baseName}_telemetry.jsonl"
$summaryPath = Join-Path $OutDir "${baseName}_summary.txt"

$captureStarted = $false
$disconnectDetected = $false
$lastTs = 0
$telemetryCount = 0
$bwShrinkCount = 0
$toneMismatchCount = 0
$expectedTones = -1
$startTime = Get-Date

try {
    # 5. Bat dau thu CFR + ActiveProber burst danh thuc thiet bi
    $startPayload = @{
        action     = "start"
        mac        = $targetMac
        ip         = $targetIp
        iface      = $targetIface
        bandwidth  = $Bandwidth
        period     = $PeriodMs
        auto_probe = $true
    } | ConvertTo-Json -Compress

    Write-Host "[4/6] Dang bat dau thu CFR + ActiveProber (BW=$Bandwidth, Period=${PeriodMs}ms)..." -ForegroundColor Green
    $startResp = Invoke-SinglePacketJsonPost -TargetHost $RouterIp -Port $WebPort -Path "/api/cfr" -JsonBody $startPayload -TimeoutMs 10000
    if ($startResp.running -ne $true) {
        throw "Router khong khoi dong duoc phien CFR: $($startResp | ConvertTo-Json -Compress)"
    }
    $captureStarted = $true

    if ($PeriodMs -ne 10) {
        $updPayload = @{ action = "update_period"; period = $PeriodMs } | ConvertTo-Json -Compress
        $null = Invoke-SinglePacketJsonPost -TargetHost $RouterIp -Port $WebPort -Path "/api/cfr" -JsonBody $updPayload -TimeoutMs 5000
    }

    # 6. Theo doi trong suot DurationSeconds, luu telemetry snapshot & kiem tra mat ket noi (sleep)
    Write-Host "[5/6] Dang thu du lieu ($DurationSeconds s)... Nhan Ctrl+C neu muon dung som van luu file." -ForegroundColor Green
    $deadline = (Get-Date).AddSeconds($DurationSeconds)
    $lastReportSec = -1

    while ((Get-Date) -lt $deadline) {
        $elapsed = [int]((Get-Date) - $startTime).TotalSeconds
        $remaining = [Math]::Max(0, [int]($deadline - (Get-Date)).TotalSeconds)

        try {
            $st = Invoke-RestMethod -Uri "$baseUrl/api/cfr" -Method Get -TimeoutSec 4
            if ($st.running -ne $true) {
                $disconnectDetected = $true
                Write-Warning "Phien CFR da tu dung som tai giay thu ${elapsed}s! Ly do tu router: $($st.last_error)"
                break
            }

            $latestRaw = Invoke-WebRequest -Uri "$baseUrl/latest_csi.json" -Method Get -TimeoutSec 3 -UseBasicParsing
            $latestObj = $latestRaw.Content | ConvertFrom-Json
            if ($latestObj.has_data -eq $true -and $latestObj.timestamp_ns -ne $lastTs) {
                $lastTs = $latestObj.timestamp_ns
                Add-Content -Path $jsonlPath -Value $latestRaw.Content -Encoding UTF8
                $telemetryCount++

                if ($expectedTones -lt 0 -and $latestObj.tones_per_chain -gt 0) {
                    $expectedTones = [int]$latestObj.tones_per_chain
                } elseif ($expectedTones -gt 0 -and $latestObj.tones_per_chain -ne $expectedTones) {
                    $toneMismatchCount++
                }
                if ($latestObj.packet_bw_code -ne $latestObj.channel_bw_code) {
                    $bwShrinkCount++
                }
            }

            if ($elapsed -ne $lastReportSec -and ($elapsed % 5 -eq 0 -or $remaining -le 3)) {
                $lastReportSec = $elapsed
                $sizeKb = [Math]::Round(([double]($st.latest_file_size) / 1024.0), 1)
                $motionVal = if ($null -ne $latestObj.motion_score) { [Math]::Round([double]$latestObj.motion_score, 3) } else { 0 }
                $dopplerHzVal = if ($null -ne $latestObj.doppler_hz) { [Math]::Round([double]$latestObj.doppler_hz, 1) } else { 0 }
                $tonesInfo = if ($latestObj.has_data) { "tones=$($latestObj.tones_per_chain) rssi=$($latestObj.rssi_comb_db)dBm motion=$motionVal doppler=${dopplerHzVal}Hz status=$($latestObj.presence_status)" } else { "waiting_csi" }
                Write-Host ("  [{0,3}s / {1}s] size={2} KB | {3}" -f $elapsed, $DurationSeconds, $sizeKb, $tonesInfo)
            }
        } catch {
            Write-Warning "Loi tam thoi khi doc trang thai (${elapsed}s): $_"
        }

        Start-Sleep -Milliseconds 400
    }
} finally {
    if ($captureStarted) {
        Write-Host "[6/6] Dang dung phien CFR an toan tren router..." -ForegroundColor Yellow
        try {
            $stopResp = Invoke-SinglePacketJsonPost -TargetHost $RouterIp -Port $WebPort -Path "/api/cfr" -JsonBody '{"action":"stop"}' -TimeoutMs 10000
            if ($stopResp -and $stopResp.running -eq $false) {
                Write-Host "  -> Da dung thu CFR an toan (running=false)." -ForegroundColor Green
            }
        } catch {
            Write-Warning "Khong goi duoc stop API: $_"
        }
    }
}

$endTime = Get-Date
$actualDuration = [Math]::Round(($endTime - $startTime).TotalSeconds, 2)

# Tai file .bin tho ve may tinh
Start-Sleep -Milliseconds 500
try {
    Write-Host "Dang tai file .bin tu router ve: $binPath" -ForegroundColor Cyan
    Invoke-WebRequest -Uri "$baseUrl/api/cfr/download" -OutFile $binPath -TimeoutSec 60 -UseBasicParsing
    $binSize = if (Test-Path $binPath) { (Get-Item $binPath).Length } else { 0 }
    if ($binSize -gt 0) {
        Write-Host ("  [OK] Da luu file .bin ({0:N2} MB): {1}" -f ($binSize / 1MB), $binPath) -ForegroundColor Green
    } else {
        Write-Warning "File .bin tai ve rong (0 bytes): $binPath"
    }
} catch {
    $binSize = 0
    Write-Warning "Khong tai duoc file .bin tu /api/cfr/download: $($_.Exception.Message)"
}

$summary = @"
=== TOM TAT PHIEN THU DU LIEU OPPO A92 ===
Nhan kich ban        : $Label
Thoi gian bat dau    : $($startTime.ToString("yyyy-MM-dd HH:mm:ss"))
Thoi gian ket thuc   : $($endTime.ToString("yyyy-MM-dd HH:mm:ss"))
Thoi luong thuc te   : $actualDuration giay (yeu cau: $DurationSeconds s, doi truoc: $WaitSeconds s)
Router               : $baseUrl
Thiet bi             : $($target.hostname) (MAC=$targetMac, IP=$targetIp, Iface=$targetIface, Band=$($target.band))
Cau hinh thu         : bandwidth=$Bandwidth, period_ms=$PeriodMs
Mat ket noi giua chung: $disconnectDetected
File .bin            : $binPath ($binSize bytes)
File telemetry       : $jsonlPath ($telemetryCount snapshots)
Ghi nhan tones/BW    : expected_tones=$expectedTones | tone_mismatch_snapshots=$toneMismatchCount | bw_shrink_snapshots=$bwShrinkCount
"@

Set-Content -Path $summaryPath -Value $summary -Encoding UTF8
Write-Host "`n$summary" -ForegroundColor Gray
