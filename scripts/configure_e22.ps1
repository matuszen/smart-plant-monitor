[CmdletBinding()]
param(
    [ValidatePattern('^COM\d+$')]
    [string]$PortName,

    [ValidateRange(250, 10000)]
    [int]$TimeoutMs = 2000,

    [switch]$TestLink
)

$ErrorActionPreference = 'Stop'

function ConvertTo-Hex {
    param([byte[]]$Bytes)
    return (($Bytes | ForEach-Object { $_.ToString('X2') }) -join ' ')
}

function Read-Exact {
    param(
        [System.IO.Ports.SerialPort]$Port,
        [int]$Count
    )

    $bytes = [System.Collections.Generic.List[byte]]::new($Count)
    $timer = [System.Diagnostics.Stopwatch]::StartNew()

    while ($bytes.Count -lt $Count -and $timer.ElapsedMilliseconds -lt $TimeoutMs) {
        try {
            $bytes.Add([byte]$Port.ReadByte())
        }
        catch [System.TimeoutException] {
            # Keep waiting until the transaction timeout expires.
        }
    }

    if ($bytes.Count -ne $Count) {
        throw "Timeout: expected $Count byte(s), received $($bytes.Count): $(ConvertTo-Hex $bytes.ToArray())"
    }

    return $bytes.ToArray()
}

function New-E22Port {
    $port = [System.IO.Ports.SerialPort]::new(
        $PortName,
        9600,
        [System.IO.Ports.Parity]::None,
        8,
        [System.IO.Ports.StopBits]::One
    )
    $port.Handshake = [System.IO.Ports.Handshake]::None
    $port.ReadTimeout = 100
    $port.WriteTimeout = $TimeoutMs
    $port.DtrEnable = $false
    $port.RtsEnable = $false
    return $port
}

if (-not $PortName) {
    $devices = @(
        Get-PnpDevice -PresentOnly -Class Ports |
            Where-Object { $_.Status -eq 'OK' -and $_.FriendlyName -match 'CH340.*\((COM\d+)\)' }
    )

    if ($devices.Count -ne 1) {
        $ports = [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object
        throw "Could not select exactly one CH340. Available ports: $($ports -join ', '). Pass -PortName COMx."
    }

    $null = $devices[0].FriendlyName -match '\((COM\d+)\)'
    $PortName = $Matches[1]
}

if ($PortName -notin [System.IO.Ports.SerialPort]::GetPortNames()) {
    throw "Port $PortName is unavailable. Close serial terminals and detach it from usbipd."
}

Write-Host "Selected E22 port: $PortName"
Write-Host 'Switch the E22 to configuration mode: hold its button for more than 1.5 seconds and release it.'
Read-Host 'Press Enter when the LED is solid red'

[byte[]]$readCommand = 0xC1, 0x00, 0x07
[byte[]]$expected = 0xC1, 0x00, 0x07, 0x00, 0x00, 0x00, 0x62, 0x00, 0x17, 0x03

$port = New-E22Port
try {
    $port.Open()
    $port.DiscardInBuffer()

    Write-Host "TX: $(ConvertTo-Hex $readCommand)"
    $port.Write($readCommand, 0, $readCommand.Length)
    [byte[]]$response = Read-Exact $port $expected.Length
    Write-Host "RX: $(ConvertTo-Hex $response)"

    if ((ConvertTo-Hex $response) -ne (ConvertTo-Hex $expected)) {
        throw "E22 settings are not compatible. Expected: $(ConvertTo-Hex $expected)"
    }
}
finally {
    if ($port.IsOpen) {
        $port.Close()
    }
    $port.Dispose()
}

Write-Host 'E22 settings verified: 433.125 MHz, NETID 0, 9600 8N1, 2.4 kbps, transparent mode, 22 dBm.' -ForegroundColor Green

if (-not $TestLink) {
    Write-Host "Switch the LED back to green and open $PortName at 9600 8N1."
    return
}

Write-Host 'Switch the E22 back to transmission mode: hold its button for more than 1.5 seconds and release it.'
Read-Host 'Press Enter when the LED is solid green'

$port = New-E22Port
try {
    $port.Open()
    $port.DiscardInBuffer()

    $message = "PING from Windows $([DateTime]::Now.ToString('HH:mm:ss'))`r`n"
    Write-Host "Sending: $($message.Trim())"
    $port.Write($message)

    Write-Host 'Listening for 15 seconds...'
    $timer = [System.Diagnostics.Stopwatch]::StartNew()
    $received = $false

    while ($timer.ElapsedMilliseconds -lt 15000) {
        if ($port.BytesToRead -gt 0) {
            $received = $true
            Write-Host -NoNewline $port.ReadExisting()
        }
        Start-Sleep -Milliseconds 50
    }

    if (-not $received) {
        Write-Warning 'No radio data was received.'
    }
}
finally {
    if ($port.IsOpen) {
        $port.Close()
    }
    $port.Dispose()
}
