# Script de compilacion y ejecucion para Prototipo P3 (Motor de Pincel Propio + QSGRenderNode)
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = Split-Path -Parent $ScriptDir
$P3Dir = Join-Path $RootDir "p3_brush_bench"
$ResultsDir = Join-Path $RootDir "results"

if (-not (Test-Path $ResultsDir)) {
    New-Item -ItemType Directory -Path $ResultsDir -Force | Out-Null
}

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Prototipo P3: Motor de Pincel Propio + 400 Hz WM_POINTER" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

# 1. Busqueda y clasificacion de kits de Qt 6
Write-Host "1. Inspeccionando instalacion de Qt en tu equipo..." -ForegroundColor White

$searchRoots = @("C:\Qt", "D:\Qt", "E:\Qt", "$env:USERPROFILE\Qt") | Where-Object { Test-Path $_ }
$desktopKits = @()

foreach ($root in $searchRoots) {
    $verDirs = Get-ChildItem -Path $root -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^6\.' } | Sort-Object Name -Descending
    foreach ($vDir in $verDirs) {
        $kits = Get-ChildItem -Path $vDir.FullName -Directory -ErrorAction SilentlyContinue
        foreach ($k in $kits) {
            $cmakeFile = Join-Path $k.FullName "lib\cmake\Qt6\Qt6Config.cmake"
            if (Test-Path $cmakeFile) {
                $shaderFile = Join-Path $k.FullName "lib\cmake\Qt6ShaderTools\Qt6ShaderToolsConfig.cmake"
                $isAndroid = ($k.Name -match 'android')
                $isWasm = ($k.Name -match 'wasm')
                $isIos = ($k.Name -match 'ios')
                $isMsvc = ($k.Name -match 'msvc')
                $isMinGW = ($k.Name -match 'mingw')
                $isDesktop = ($isMsvc -or $isMinGW) -and (-not ($isAndroid -or $isWasm -or $isIos))

                if ($isDesktop) {
                    $desktopKits += [PSCustomObject]@{
                        Version = $vDir.Name
                        KitName = $k.Name
                        Path = $k.FullName
                        HasShaderTools = (Test-Path $shaderFile)
                        IsMsvc = $isMsvc
                        IsMinGW = $isMinGW
                    }
                }
            }
        }
    }
}

# 2. Deteccion de compiladores en el sistema
Write-Host "2. Buscando compiladores C++ en el sistema..." -ForegroundColor White

$vcvars = $null
$vsInstallPath = $null
$vswherePaths = @(
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe",
    "$env:ProgramFiles\Microsoft Visual Studio\Installer\vswhere.exe"
)
$vswhere = $vswherePaths | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($vswhere) {
    $vsInstallPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsInstallPath) {
        $candidate = Join-Path $vsInstallPath "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $candidate) {
            $vcvars = $candidate
        }
    }
}

$mingwGpp = $null
$mingwTools = @("C:\Qt\Tools", "D:\Qt\Tools", "$env:USERPROFILE\Qt\Tools") | Where-Object { Test-Path $_ }
foreach ($t in $mingwTools) {
    $dirs = Get-ChildItem -Path $t -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'mingw' }
    foreach ($d in $dirs) {
        $candidate = Join-Path $d.FullName "bin\g++.exe"
        if (Test-Path $candidate) {
            $mingwGpp = $candidate
            break
        }
    }
    if ($mingwGpp) { break }
}
if (-not $mingwGpp) {
    $gppCmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($gppCmd) { $mingwGpp = $gppCmd.Source }
}

if ($vcvars) {
    Write-Host "  -> Compilador Visual Studio C++ detectado: $vcvars" -ForegroundColor Green
}
if ($mingwGpp) {
    Write-Host "  -> Compilador MinGW C++ detectado: $mingwGpp" -ForegroundColor Green
}

if ($desktopKits.Count -eq 0) {
    Write-Host "[ERROR] No se encontro ningun kit de Qt 6 para Windows Escritorio." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$selectedKit = $null
if ($vcvars) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMsvc -and $_.HasShaderTools } | Select-Object -First 1
    if (-not $selectedKit) {
        $selectedKit = $desktopKits | Where-Object { $_.IsMsvc } | Select-Object -First 1
    }
}
if (-not $selectedKit -and $mingwGpp) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMinGW -and $_.HasShaderTools } | Select-Object -First 1
    if (-not $selectedKit) {
        $selectedKit = $desktopKits | Where-Object { $_.IsMinGW } | Select-Object -First 1
    }
}
if (-not $selectedKit) {
    $selectedKit = $desktopKits | Select-Object -First 1
}

Write-Host "  -> Kit de escritorio seleccionado: $($selectedKit.Version) ($($selectedKit.KitName)) en $($selectedKit.Path)" -ForegroundColor Green

if (-not $selectedKit.HasShaderTools) {
    Write-Host "[FALTA QT SHADER TOOLS] Agrega Qt Shader Tools al kit $($selectedKit.KitName) en MaintenanceTool.exe." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

if ($selectedKit.IsMsvc -and (-not $vcvars)) {
    Write-Host "[FALTA COMPILADOR VISUAL STUDIO C++]" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

if ($selectedKit.IsMinGW -and (-not $mingwGpp)) {
    Write-Host "[FALTA COMPILADOR MINGW]" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

# 3. Busqueda de CMake y Ninja
Write-Host "3. Buscando CMake y Ninja..." -ForegroundColor White

$cmakePath = $null
$cmakeCmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
if ($cmakeCmd) {
    $cmakePath = $cmakeCmd.Source
} else {
    $cmakeCandidates = @(
        "C:\Qt\Tools\CMake_64\bin\cmake.exe",
        "D:\Qt\Tools\CMake_64\bin\cmake.exe",
        "$env:USERPROFILE\Qt\Tools\CMake_64\bin\cmake.exe",
        "$env:ProgramFiles\CMake\bin\cmake.exe"
    )
    if ($vsInstallPath) {
        $cmakeCandidates += (Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe")
    }
    $cmakePath = $cmakeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}

if (-not $cmakePath) {
    Write-Host "[FALTA CMAKE] No se encontro cmake.exe." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}
Write-Host "  -> CMake detectado: $cmakePath" -ForegroundColor Green

$ninjaPath = $null
$ninjaCmd = Get-Command ninja.exe -ErrorAction SilentlyContinue
if ($ninjaCmd) {
    $ninjaPath = $ninjaCmd.Source
} else {
    $ninjaCandidates = @(
        "C:\Qt\Tools\Ninja\ninja.exe",
        "D:\Qt\Tools\Ninja\ninja.exe",
        "$env:USERPROFILE\Qt\Tools\Ninja\ninja.exe"
    )
    if ($vsInstallPath) {
        $ninjaCandidates += (Join-Path $vsInstallPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe")
    }
    $ninjaPath = $ninjaCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if ($ninjaPath) {
    Write-Host "  -> Ninja detectado: $ninjaPath" -ForegroundColor Green
    $ninjaDir = Split-Path -Parent $ninjaPath
    $env:PATH = "$ninjaDir;$env:PATH"
}

# 4. Configuracion y Compilacion
Write-Host ""
Write-Host "4. Configurando y compilando Prototipo P3..." -ForegroundColor Cyan

$buildDir = Join-Path $P3Dir "build"
if (Test-Path $buildDir) {
    Remove-Item -Path $buildDir -Recurse -Force -ErrorAction SilentlyContinue
}

# Normalizar timestamps para evitar bucle de re-ejecucion de Ninja
Get-ChildItem -Path $P3Dir -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object {
    $_.LastWriteTime = (Get-Date).AddMinutes(-10)
}

$generator = if ($ninjaPath) { "-G Ninja" } elseif ($selectedKit.IsMinGW) { "-G `"MinGW Makefiles`"" } else { "" }
$qtPrefix = $selectedKit.Path
$suppressRegen = "-DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON"

if ($selectedKit.IsMsvc) {
    $batchLines = @(
        "@echo off",
        "call `"$vcvars`" >nul",
        "cd /d `"$P3Dir`"",
        "`"$cmakePath`" -S `"$P3Dir`" -B `"$buildDir`" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$qtPrefix`" $suppressRegen",
        "if errorlevel 1 exit /b 1",
        "`"$cmakePath`" --build `"$buildDir`" --config Release"
    )
    $tempBat = Join-Path $P3Dir "_build_temp.bat"
    Set-Content -Path $tempBat -Value $batchLines -Encoding ASCII
    cmd.exe /c "`"$tempBat`""
    $buildExitCode = $LASTEXITCODE
    Remove-Item $tempBat -Force -ErrorAction SilentlyContinue
} else {
    $mingwBin = Split-Path -Parent $mingwGpp
    $env:PATH = "$mingwBin;$env:PATH"
    & "$cmakePath" -S "$P3Dir" -B "$buildDir" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtPrefix" -DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON
    $buildExitCode = $LASTEXITCODE
    if ($buildExitCode -eq 0) {
        & "$cmakePath" --build "$buildDir" --config Release
        $buildExitCode = $LASTEXITCODE
    }
}

if ($buildExitCode -ne 0) {
    Write-Host ""
    Write-Host "[ERROR DE COMPILACION]" -ForegroundColor Red
    Write-Host "Hubo un error al compilar P3. Revisa los mensajes anteriores." -ForegroundColor Yellow
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$exeCandidates = @(
    (Join-Path $buildDir "Release\p3_brush_bench.exe"),
    (Join-Path $buildDir "p3_brush_bench.exe")
)
$p3Exe = $exeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $p3Exe) {
    Write-Host "[ERROR] No se encontro el ejecutable compilado en $buildDir" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

Write-Host "  -> Ejecutable generado: $p3Exe" -ForegroundColor Green

# 5. Despliegue de DLLs de Qt con windeployqt
$windeployqt = Join-Path $selectedKit.Path "bin\windeployqt.exe"
if (Test-Path $windeployqt) {
    Write-Host "Preparando librerias de Qt con windeployqt..." -ForegroundColor White
    $qmlDir = Join-Path $P3Dir "qml"
    & "$windeployqt" --qmldir "$qmlDir" "$p3Exe" | Out-Null
}

# 6. Ejecucion interactiva + Suite automatica inicial
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Abriendo Prototipo P3 (Motor de Pincel Propio)" -ForegroundColor Yellow
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  1. Al abrirse, ejecutara automaticamente la suite de 7 pruebas." -ForegroundColor White
Write-Host "  2. Prueba los 4 pinceles con tu UGEE 1600:" -ForegroundColor White
Write-Host "     - Entintado, Lapiz 2B, Aerografo y Mezcla (sobre las Franjas)." -ForegroundColor White
Write-Host "  3. Prueba a girar el lienzo (Rot) o hacer zoom y dibujar encima." -ForegroundColor White
Write-Host "  4. Pulsa 'Exportar P3' o cierra la ventana para guardar resultados." -ForegroundColor White
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

$qtBinDir = Join-Path $selectedKit.Path "bin"
$env:PATH = "$qtBinDir;$env:PATH"
& "$p3Exe" --out "$ResultsDir"

Write-Host ""
Write-Host "============================================================" -ForegroundColor Green
Write-Host "  Prototipo P3 finalizado!" -ForegroundColor Green
Write-Host "============================================================" -ForegroundColor Green
Write-Host "Resultados guardados en:" -ForegroundColor White
Write-Host "  $ResultsDir" -ForegroundColor Cyan
Write-Host ""
Write-Host "Archivos generados:" -ForegroundColor White
Get-ChildItem -Path $ResultsDir -Filter "p3_*" | ForEach-Object { Write-Host "  - $($_.Name)" -ForegroundColor Yellow }
Write-Host ""
