[CmdletBinding()]
param(
    [Parameter(Mandatory, Position=0)]
    [ValidateSet('list','capture','status')][string]$Action,
    [ValidatePattern('^COM[1-9][0-9]*$')][string]$Port,
    [ValidateRange(1,3600)][int]$Seconds = 15,
    [string]$OutputRoot
)
# Run with Windows PowerShell 5.1. Use the installed .NET serial driver.
$ErrorActionPreference = 'Stop'
if (!$OutputRoot) { $OutputRoot = Join-Path $PSScriptRoot '..\logs\serial' }
$ports = @([IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)
$devices = @(Get-CimInstance Win32_PnPEntity -Filter "PNPClass = 'Ports'" |
    Where-Object { $_.Present -ne $false })
$inventory = @(foreach ($name in $ports) {
    $device = $devices | Where-Object { $_.Name -like "*($name)" } | Select-Object -First 1
    [ordered]@{ port=$name; name=$device.Name; device_id=$device.PNPDeviceID }
})
if ($Action -eq 'list') {
    ConvertTo-Json -InputObject $inventory
    exit 0
}
if (!$Port) { throw 'Choose a port with -Port COMn after running list.' }
$Port = $Port.ToUpperInvariant()
$device = $inventory | Where-Object { $_.port -eq $Port }
$directory = Join-Path $OutputRoot ((Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '-' + $Port + '-' + [guid]::NewGuid().ToString('N').Substring(0,8))
$directory = [IO.Directory]::CreateDirectory($directory).FullName
$raw = Join-Path $directory 'wire.jsonl'
$stopFile = Join-Path $directory 'STOP'
$archiveHex = Join-Path $PSScriptRoot '..\cubemx\Torsor_Board\build\Debug\Torsor_Board.hex'
$localHash = if (Test-Path -LiteralPath $archiveHex -PathType Leaf) {
    (Get-FileHash -LiteralPath $archiveHex -Algorithm SHA256).Hash
}
$python = (Get-Command python -CommandType Application | Select-Object -First 1).Source
$serial = [IO.Ports.SerialPort]::new($Port,115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
$serial.Handshake = [IO.Ports.Handshake]::None
$serial.DtrEnable = $false
$serial.RtsEnable = $false
$serial.DiscardNull = $false
$serial.ParityReplace = 0
$serial.ReadTimeout = 150
$serial.WriteTimeout = 500
$writer = [IO.StreamWriter]::new($raw,$false,[Text.UTF8Encoding]::new($false))
$writer.AutoFlush = $true
$clock = [Diagnostics.Stopwatch]::StartNew()
function Write-Event([string]$kind, [hashtable]$fields) {
    $row = [ordered]@{ time=[DateTimeOffset]::Now.ToString('o'); ms=$clock.ElapsedMilliseconds; event=$kind; port=$Port }
    foreach ($key in $fields.Keys) { $row[$key] = $fields[$key] }
    $writer.WriteLine((ConvertTo-Json $row -Compress -Depth 5))
}

$reason = 'interrupted'
$sent = $false
Write-Host "Raw: $raw"
Write-Host "Stop capture: create $stopFile or press Ctrl+C."
try {
    Write-Event 'session' @{ action=$Action; seconds=$Seconds; device=$device; baud=115200; data_bits=8; parity='none'; stop_bits=1; flow='none'; dtr=$false; rts=$false; local_hex=$archiveHex; local_sha256=$localHash; flashed_sha256='unknown' }
    $serial.Open()
    Write-Event 'open' @{}
    $start = $clock.ElapsedMilliseconds
    $deadline = $start + 1000L * $Seconds
    $lastRx = $start
    $checkPortAt = $start + 1000
    $buffer = [byte[]]::new(4096)
    while ($clock.ElapsedMilliseconds -lt $deadline) {
        if ([IO.File]::Exists($stopFile)) { $reason = 'stopped'; break }
        if ($clock.ElapsedMilliseconds -ge $checkPortAt) {
            if ([IO.Ports.SerialPort]::GetPortNames() -notcontains $Port) {
                throw [IO.IOException]::new("Serial device $Port disappeared during capture.")
            }
            $checkPortAt = $clock.ElapsedMilliseconds + 1000
        }
        $available = $serial.BytesToRead
        if ($available -gt 0) {
            $count = $serial.Read($buffer,0,[Math]::Min($available,$buffer.Length))
            if ($count -gt 0) {
                Write-Event 'rx' @{ hex=[BitConverter]::ToString($buffer,0,$count).Replace('-','') }
                $lastRx = $clock.ElapsedMilliseconds
            }
        } elseif ($Action -eq 'status' -and !$sent -and $clock.ElapsedMilliseconds - $lastRx -ge 300) {
            # Record write intent separately: a failed write is not verified TX.
            Write-Event 'tx_attempt' @{ hex='3F' }
            $serial.Write([byte[]]@(0x3F),0,1)
            Write-Event 'tx' @{ hex='3F' }
            $sent = $true
        } else {
            Start-Sleep -Milliseconds 15
        }
    }
    if ($reason -ne 'stopped') { $reason = 'deadline' }
} catch {
    $errorObject = $_.Exception.GetBaseException()
    $reason = 'io_error'
    Write-Event 'error' @{ type=$errorObject.GetType().FullName; message=$errorObject.Message; hresult=$errorObject.HResult }
} finally {
    try { $serial.Dispose() } catch {
        $reason = 'io_error'
        Write-Event 'error' @{ type='dispose'; message=$_.Exception.GetBaseException().Message }
    }
    try { Write-Event 'end' @{ reason=$reason } } finally { $writer.Dispose() }
    & $python -B (Join-Path $PSScriptRoot 'pr60_serial_report.py') $raw
}
exit $LASTEXITCODE
