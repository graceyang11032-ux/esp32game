$ports = @(
    Get-CimInstance Win32_SerialPort -ErrorAction SilentlyContinue |
        Where-Object {
            $_.DeviceID -ne 'COM1' -and
            ($_.Name -match 'CP210|CH340|USB Serial|USB-SERIAL|ESP32|UART|Silicon Labs')
        } |
        Select-Object -ExpandProperty DeviceID
)

if ($ports.Count -eq 1) {
    Write-Output $ports[0]
}
