# Recopilación objetiva de hardware y controladores en Windows 11
# Ejecutar en PowerShell (no requiere permisos de administrador para lectura básica)
# Uso: powershell -ExecutionPolicy Bypass -File .\collect_windows_hw.ps1

$ErrorActionPreference = "SilentlyContinue"
$outDir = Join-Path $PSScriptRoot "..\results"
if (-not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}

$os = Get-CimInstance Win32_OperatingSystem
$cs = Get-CimInstance Win32_ComputerSystem
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$gpus = Get-CimInstance Win32_VideoController | ForEach-Object {
    [PSCustomObject]@{
        Name                 = $_.Name
        AdapterCompatibility = $_.AdapterCompatibility
        DriverVersion        = $_.DriverVersion
        DriverDate           = if ($_.DriverDate) { $_.DriverDate.ToString("yyyy-MM-dd") } else { $null }
        AdapterRAMBytes      = $_.AdapterRAM
        CurrentRefreshRate   = $_.CurrentRefreshRate
        MaxRefreshRate       = $_.MaxRefreshRate
        MinRefreshRate       = $_.MinRefreshRate
        HorizontalRes        = $_.CurrentHorizontalResolution
        VerticalRes          = $_.CurrentVerticalResolution
        VideoModeDescription = $_.VideoModeDescription
        PNPDeviceID          = $_.PNPDeviceID
    }
}

$monitors = Get-CimInstance -Namespace root\wmi -ClassName WmiMonitorBasicDisplayParams | ForEach-Object {
    [PSCustomObject]@{
        InstanceName     = $_.InstanceName
        MaxHorizSizeCm   = $_.MaxHorizontalImageSize
        MaxVertSizeCm    = $_.MaxVerticalImageSize
    }
}

# Dispositivos HID / USB / Pen relacionados con UGEE o tabletas digitalizadoras
$tabletDevices = Get-CimInstance Win32_PnPEntity | Where-Object {
    $_.Name -match "UGEE|Tablet|Pen|Stylus|Digitizer|Wacom|Huion|XP-Pen|Hanvon" -or
    $_.Manufacturer -match "UGEE|Hanvon|Ugee" -or
    ($_.HardwareID -join " ") -match "VID_28BD|VID_256C|VID_056A"
} | ForEach-Object {
    [PSCustomObject]@{
        Name         = $_.Name
        Manufacturer = $_.Manufacturer
        Status       = $_.Status
        PNPClass     = $_.PNPClass
        DeviceID     = $_.DeviceID
        HardwareID   = $_.HardwareID
    }
}

$tabletDrivers = Get-CimInstance Win32_PnPSignedDriver | Where-Object {
    $_.DeviceName -match "UGEE|Tablet|Pen|Stylus|Digitizer" -or
    $_.Manufacturer -match "UGEE|Hanvon|Ugee"
} | ForEach-Object {
    [PSCustomObject]@{
        DeviceName    = $_.DeviceName
        Manufacturer  = $_.Manufacturer
        DriverVersion = $_.DriverVersion
        DriverDate    = if ($_.DriverDate) { $_.DriverDate.ToString("yyyy-MM-dd") } else { $null }
        InfName       = $_.InfName
        DeviceID      = $_.DeviceID
    }
}

$wintabDllSystem = Test-Path "$env:WINDIR\System32\Wintab32.dll"
$wintabDllSysWow = Test-Path "$env:WINDIR\SysWOW64\Wintab32.dll"

$profile = [PSCustomObject]@{
    CapturedAtIso = (Get-Date).ToString("o")
    OS = [PSCustomObject]@{
        Caption     = $os.Caption
        Version     = $os.Version
        BuildNumber = $os.BuildNumber
        Architecture = $os.OSArchitecture
    }
    Memory = [PSCustomObject]@{
        TotalPhysicalMB = [math]::Round($cs.TotalPhysicalMemory / 1MB, 2)
        FreePhysicalMB  = [math]::Round($os.FreePhysicalMemory / 1KB, 2)
    }
    CPU = [PSCustomObject]@{
        Name                    = $cpu.Name.Trim()
        Manufacturer            = $cpu.Manufacturer
        NumberOfCores           = $cpu.NumberOfCores
        NumberOfLogicalProcessors = $cpu.NumberOfLogicalProcessors
        MaxClockSpeedMHz        = $cpu.MaxClockSpeed
    }
    GPUs = @($gpus)
    MonitorsWMI = @($monitors)
    TabletPnPDevices = @($tabletDevices)
    TabletSignedDrivers = @($tabletDrivers)
    Wintab32PresentSystem32 = $wintabDllSystem
    Wintab32PresentSysWOW64 = $wintabDllSysWow
}

$jsonPath = Join-Path $outDir "hardware_profile.json"
$txtPath = Join-Path $outDir "hardware_profile.txt"

$profile | ConvertTo-Json -Depth 6 | Out-File -FilePath $jsonPath -Encoding utf8

$lines = @()
$lines += "=== PERFIL DE HARDWARE Y CONTROLADORES (WINDOWS 11) ==="
$lines += "Fecha captura: $($profile.CapturedAtIso)"
$lines += "SO: $($profile.OS.Caption) | Versión $($profile.OS.Version) (Build $($profile.OS.BuildNumber)) $($profile.OS.Architecture)"
$lines += "RAM Total: $($profile.Memory.TotalPhysicalMB) MB | RAM Libre: $($profile.Memory.FreePhysicalMB) MB"
$lines += "CPU: $($profile.CPU.Name) ($($profile.CPU.NumberOfCores) núcleos / $($profile.CPU.NumberOfLogicalProcessors) hilos, Max $($profile.CPU.MaxClockSpeedMHz) MHz)"
$lines += ""
$lines += "--- GPUs ---"
foreach ($g in $profile.GPUs) {
    $lines += "GPU: $($g.Name) | Driver: $($g.DriverVersion) ($($g.DriverDate)) | Modo: $($g.VideoModeDescription) | Hz actual: $($g.CurrentRefreshRate) (Max $($g.MaxRefreshRate)) | PNP: $($g.PNPDeviceID)"
}
$lines += ""
$lines += "--- Wintab32.dll ---"
$lines += "System32\Wintab32.dll: $($profile.Wintab32PresentSystem32) | SysWOW64\Wintab32.dll: $($profile.Wintab32PresentSysWOW64)"
$lines += ""
$lines += "--- Dispositivos Tableta / Pen detectados ---"
if ($profile.TabletPnPDevices.Count -eq 0) {
    $lines += "(No se detectaron dispositivos coincidentes; verifica conexión USB o nombre en Administrador de dispositivos)"
} else {
    foreach ($t in $profile.TabletPnPDevices) {
        $lines += "Nombre: $($t.Name) | Fab: $($t.Manufacturer) | Estado: $($t.Status) | IDs: $($t.HardwareID -join '; ')"
    }
}
$lines += ""
$lines += "--- Controladores firmados Tableta / Pen ---"
foreach ($d in $profile.TabletSignedDrivers) {
    $lines += "Driver: $($d.DeviceName) | Versión: $($d.DriverVersion) ($($d.DriverDate)) | INF: $($d.InfName)"
}

$lines -join "`r`n" | Out-File -FilePath $txtPath -Encoding utf8

Write-Host "Perfil guardado en:"
Write-Host "  $jsonPath"
Write-Host "  $txtPath"
