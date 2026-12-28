# Diagnostico rapido de instalacion de Qt y compiladores para Windows 11
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Diagnostico de Herramientas para Prototipos Fase 1" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

# 1. Qt
Write-Host "1. KITS DE QT 6 DETECTADOS:" -ForegroundColor Yellow
$searchRoots = @("C:\Qt", "D:\Qt", "E:\Qt", "$env:USERPROFILE\Qt") | Where-Object { Test-Path $_ }
$allKits = @()

foreach ($root in $searchRoots) {
    $verDirs = Get-ChildItem -Path $root -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^6\.' }
    foreach ($vDir in $verDirs) {
        $kits = Get-ChildItem -Path $vDir.FullName -Directory -ErrorAction SilentlyContinue
        foreach ($k in $kits) {
            if (Test-Path (Join-Path $k.FullName "lib\cmake\Qt6\Qt6Config.cmake")) {
                $hasShaders = Test-Path (Join-Path $k.FullName "lib\cmake\Qt6ShaderTools\Qt6ShaderToolsConfig.cmake")
                $isDesktop = ($k.Name -match 'msvc|mingw') -and ($k.Name -notmatch 'android|wasm|ios')
                $allKits += [PSCustomObject]@{
                    Version = $vDir.Name
                    Kit = $k.Name
                    Desktop = if ($isDesktop) { "Si (Windows)" } else { "No (Android/Otro)" }
                    ShaderTools = if ($hasShaders) { "Si" } else { "FALTA" }
                    Path = $k.FullName
                }
            }
        }
    }
}

if ($allKits.Count -gt 0) {
    $allKits | Format-Table -Property Version, Kit, Desktop, ShaderTools -AutoSize | Out-String | Write-Host -ForegroundColor White
} else {
    Write-Host "  [X] No se encontro ninguna instalacion de Qt en C:\Qt" -ForegroundColor Red
}

# 2. Compiladores
Write-Host "2. COMPILADORES DETECTADOS:" -ForegroundColor Yellow

$vswhere = @(
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe",
    "$env:ProgramFiles\Microsoft Visual Studio\Installer\vswhere.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1

$hasMsvc = $false
if ($vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsPath -and (Test-Path (Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"))) {
        $hasMsvc = $true
        Write-Host "  [OK] Visual Studio 2022 C++: $vsPath" -ForegroundColor Green
    }
}
if (-not $hasMsvc) {
    Write-Host "  [X] Visual Studio 2022 C++: No instalado" -ForegroundColor Yellow
}

$hasMinGW = $false
$mingwCandidates = @("C:\Qt\Tools", "D:\Qt\Tools", "$env:USERPROFILE\Qt\Tools") | Where-Object { Test-Path $_ }
foreach ($t in $mingwCandidates) {
    $dirs = Get-ChildItem -Path $t -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'mingw' }
    foreach ($d in $dirs) {
        if (Test-Path (Join-Path $d.FullName "bin\g++.exe")) {
            $hasMinGW = $true
            Write-Host "  [OK] MinGW C++: $($d.FullName)" -ForegroundColor Green
            break
        }
    }
}
if (-not $hasMinGW) {
    Write-Host "  [X] MinGW C++: No instalado en C:\Qt\Tools" -ForegroundColor Yellow
}

# 3. Herramientas auxiliares
Write-Host ""
Write-Host "3. HERRAMIENTAS BUILD:" -ForegroundColor Yellow
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake -and (Test-Path "C:\Qt\Tools\CMake_64\bin\cmake.exe")) {
    $cmake = [PSCustomObject]@{ Source = "C:\Qt\Tools\CMake_64\bin\cmake.exe" }
}
if ($cmake) {
    Write-Host "  [OK] CMake: $($cmake.Source)" -ForegroundColor Green
} else {
    Write-Host "  [X] CMake: No encontrado" -ForegroundColor Red
}

$ninja = Get-Command ninja.exe -ErrorAction SilentlyContinue
if (-not $ninja -and (Test-Path "C:\Qt\Tools\Ninja\ninja.exe")) {
    $ninja = [PSCustomObject]@{ Source = "C:\Qt\Tools\Ninja\ninja.exe" }
}
if ($ninja) {
    Write-Host "  [OK] Ninja: $($ninja.Source)" -ForegroundColor Green
} else {
    Write-Host "  [!] Ninja: No encontrado (opcional)" -ForegroundColor Gray
}

# 4. Veredicto
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
$hasDesktopKit = ($allKits | Where-Object { $_.Desktop -like "Si*" }).Count -gt 0
$hasDesktopCompiler = $hasMsvc -or $hasMinGW

if ($hasDesktopKit -and $hasDesktopCompiler) {
    Write-Host "  VEREDICTO: ¡Todo listo para ejecutar P1 y P2!" -ForegroundColor Green
} else {
    Write-Host "  VEREDICTO: Falta completar la instalacion para Windows Escritorio." -ForegroundColor Yellow
    Write-Host ""
    if (-not $hasDesktopKit) {
        Write-Host "  - Tu Qt actual solo tiene componentes Android. Abre C:\Qt\MaintenanceTool.exe" -ForegroundColor White
        Write-Host "    y marca 'MSVC 2022 64-bit' (o 'MinGW 64-bit') bajo Qt 6.12.1." -ForegroundColor White
    }
    if (-not $hasDesktopCompiler) {
        Write-Host "  - Necesitas un compilador C++: instala Visual Studio 2022 Community con C++" -ForegroundColor White
        Write-Host "    o marca 'MinGW' en 'Developer Tools' desde C:\Qt\MaintenanceTool.exe." -ForegroundColor White
    }
}
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""
