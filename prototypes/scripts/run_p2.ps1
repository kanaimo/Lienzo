# Script de compilacion y ejecucion para Prototipo P2 (Stylus UGEE 1600)
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = Split-Path -Parent $ScriptDir
$P2Dir = Join-Path $RootDir "p2_stylus_probe"
$ResultsDir = Join-Path $RootDir "results"

if (-not (Test-Path $ResultsDir)) {
    New-Item -ItemType Directory -Path $ResultsDir -Force | Out-Null
}

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Prototipo P2: Sonda de Entrada Stylus (UGEE 1600)" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

# 1. Busqueda y clasificacion de kits de Qt 6
Write-Host "1. Inspeccionando instalacion de Qt en tu equipo..." -ForegroundColor White

$searchRoots = @("C:\Qt", "D:\Qt", "E:\Qt", "$env:USERPROFILE\Qt") | Where-Object { Test-Path $_ }
$desktopKits = @()
$otherKits = @()

foreach ($root in $searchRoots) {
    $verDirs = Get-ChildItem -Path $root -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^6\.' } | Sort-Object Name -Descending
    foreach ($vDir in $verDirs) {
        $kits = Get-ChildItem -Path $vDir.FullName -Directory -ErrorAction SilentlyContinue
        foreach ($k in $kits) {
            $cmakeFile = Join-Path $k.FullName "lib\cmake\Qt6\Qt6Config.cmake"
            if (Test-Path $cmakeFile) {
                $isAndroid = ($k.Name -match 'android')
                $isWasm = ($k.Name -match 'wasm')
                $isIos = ($k.Name -match 'ios')
                $isMsvc = ($k.Name -match 'msvc')
                $isMinGW = ($k.Name -match 'mingw')
                $isDesktop = ($isMsvc -or $isMinGW) -and (-not ($isAndroid -or $isWasm -or $isIos))

                $kitObj = [PSCustomObject]@{
                    Version = $vDir.Name
                    KitName = $k.Name
                    Path = $k.FullName
                    IsMsvc = $isMsvc
                    IsMinGW = $isMinGW
                    IsDesktop = $isDesktop
                    Platform = if ($isDesktop) { "Windows Escritorio" } elseif ($isAndroid) { "Android" } else { "Otra" }
                }

                if ($isDesktop) {
                    $desktopKits += $kitObj
                } else {
                    $otherKits += $kitObj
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
    Write-Host "  -> Compilador Visual Studio 2022 C++ detectado: $vcvars" -ForegroundColor Green
}
if ($mingwGpp) {
    Write-Host "  -> Compilador MinGW C++ detectado: $mingwGpp" -ForegroundColor Green
}

# 3. Validar si existe un kit de Windows de escritorio
if ($desktopKits.Count -eq 0) {
    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Red
    Write-Host "  [ATENCION: FALTA KIT DE WINDOWS ESCRITORIO]" -ForegroundColor Red
    Write-Host "============================================================" -ForegroundColor Red
    Write-Host ""
    Write-Host "Se detecto la instalacion de Qt, pero solo con componentes para otra plataforma:" -ForegroundColor Yellow
    foreach ($k in $otherKits) {
        Write-Host "  - $($k.Version) ($($k.KitName)) [$($k.Platform)]" -ForegroundColor Gray
    }
    Write-Host ""
    Write-Host "Para compilar y probar la tableta UGEE 1600 en tu PC Windows 11" -ForegroundColor White
    Write-Host "necesitas un kit de Windows de escritorio, NO de Android." -ForegroundColor White
    Write-Host ""
    Write-Host "Como ya tienes Qt instalado en C:\Qt, solo debes agregarlo en 3 pasos:" -ForegroundColor Cyan
    Write-Host "  1. Abre: C:\Qt\MaintenanceTool.exe  (o el instalador oficial de Qt)" -ForegroundColor White
    Write-Host "  2. Inicia sesion y selecciona 'Add or remove components'." -ForegroundColor White
    Write-Host "  3. Despliega la version Qt 6.12.1 y marca UNA de estas dos opciones:" -ForegroundColor White
    Write-Host ""
    Write-Host "     OPCION A (Recomendada si usas Visual Studio):" -ForegroundColor Yellow
    Write-Host "       [X] MSVC 2022 64-bit" -ForegroundColor Yellow
    Write-Host "       (Requiere tener instalado Visual Studio Community con 'Desarrollo para C++')" -ForegroundColor Gray
    Write-Host ""
    Write-Host "     OPCION B (Si NO quieres instalar Visual Studio, todo desde Qt):" -ForegroundColor Yellow
    Write-Host "       [X] MinGW 64-bit  (bajo Qt 6.12.1)" -ForegroundColor Yellow
    Write-Host "       [X] Developer and Designer Tools > MinGW 64-bit (el compilador de Qt)" -ForegroundColor Yellow
    Write-Host ""
    Read-Host "Abre MaintenanceTool.exe, agrega el kit de escritorio y luego vuelve a ejecutar este archivo. Pulsa Enter para salir"
    exit 1
}

# Seleccionar kit
$selectedKit = $null
if ($vcvars) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMsvc } | Select-Object -First 1
}
if (-not $selectedKit -and $mingwGpp) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMinGW } | Select-Object -First 1
}
if (-not $selectedKit) {
    $selectedKit = $desktopKits | Select-Object -First 1
}

Write-Host "  -> Kit de escritorio seleccionado: $($selectedKit.Version) ($($selectedKit.KitName)) en $($selectedKit.Path)" -ForegroundColor Green

# Validar compilador para el kit seleccionado
if ($selectedKit.IsMsvc -and (-not $vcvars)) {
    Write-Host ""
    Write-Host "[FALTA COMPILADOR VISUAL STUDIO C++]" -ForegroundColor Red
    Write-Host "El kit seleccionado es MSVC ($($selectedKit.KitName)) pero no se encontro Visual Studio 2022 C++." -ForegroundColor Yellow
    Write-Host "Descarga Visual Studio 2022 Community (gratis) marcando 'Desarrollo para el escritorio con C++'." -ForegroundColor White
    Write-Host "O bien instala el kit MinGW desde C:\Qt\MaintenanceTool.exe si prefieres no usar Visual Studio." -ForegroundColor White
    Write-Host ""
    Read-Host "Pulsa Enter para salir"
    exit 1
}

if ($selectedKit.IsMinGW -and (-not $mingwGpp)) {
    Write-Host ""
    Write-Host "[FALTA COMPILADOR MINGW]" -ForegroundColor Red
    Write-Host "El kit seleccionado es MinGW ($($selectedKit.KitName)) pero no se encontro g++.exe." -ForegroundColor Yellow
    Write-Host "Abre C:\Qt\MaintenanceTool.exe y en 'Developer and Designer Tools' marca la casilla 'MinGW'." -ForegroundColor White
    Write-Host ""
    Read-Host "Pulsa Enter para salir"
    exit 1
}

# 4. Busqueda de CMake y Ninja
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
    Write-Host "[FALTA CMAKE]" -ForegroundColor Red
    Write-Host "No se encontro cmake.exe. Puedes marcarlo en C:\Qt\MaintenanceTool.exe." -ForegroundColor Yellow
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

# 5. Configuracion y Compilacion
Write-Host ""
Write-Host "4. Configurando y compilando Prototipo P2..." -ForegroundColor Cyan

$buildDir = Join-Path $P2Dir "build"
if (Test-Path $buildDir) {
    Remove-Item -Path $buildDir -Recurse -Force -ErrorAction SilentlyContinue
}

# Normalizar timestamps para evitar bucle de re-ejecucion de Ninja
Get-ChildItem -Path $P2Dir -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object {
    $_.LastWriteTime = (Get-Date).AddMinutes(-10)
}

$generator = if ($ninjaPath) { "-G Ninja" } elseif ($selectedKit.IsMinGW) { "-G `"MinGW Makefiles`"" } else { "" }
$qtPrefix = $selectedKit.Path
$suppressRegen = "-DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON"

if ($selectedKit.IsMsvc) {
    $batchLines = @(
        "@echo off",
        "call `"$vcvars`" >nul",
        "cd /d `"$P2Dir`"",
        "`"$cmakePath`" -S `"$P2Dir`" -B `"$buildDir`" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$qtPrefix`" $suppressRegen",
        "if errorlevel 1 exit /b 1",
        "`"$cmakePath`" --build `"$buildDir`" --config Release"
    )
    $tempBat = Join-Path $P2Dir "_build_temp.bat"
    Set-Content -Path $tempBat -Value $batchLines -Encoding ASCII
    cmd.exe /c "`"$tempBat`""
    $buildExitCode = $LASTEXITCODE
    Remove-Item $tempBat -Force -ErrorAction SilentlyContinue
} else {
    $mingwBin = Split-Path -Parent $mingwGpp
    $env:PATH = "$mingwBin;$env:PATH"
    & "$cmakePath" -S "$P2Dir" -B "$buildDir" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtPrefix" -DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON
    & "$cmakePath" --build "$buildDir" --config Release
    $buildExitCode = $LASTEXITCODE
}

if ($buildExitCode -ne 0) {
    Write-Host ""
    Write-Host "[ERROR DE COMPILACION]" -ForegroundColor Red
    Write-Host "Hubo un error al compilar P2. Revisa los mensajes anteriores." -ForegroundColor Yellow
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$exeCandidates = @(
    (Join-Path $buildDir "Release\p2_stylus_probe.exe"),
    (Join-Path $buildDir "p2_stylus_probe.exe")
)
$p2Exe = $exeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $p2Exe) {
    Write-Host "[ERROR] No se encontro el ejecutable compilado en $buildDir" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

Write-Host "  -> Ejecutable generado: $p2Exe" -ForegroundColor Green

# 6. Despliegue de DLLs
$windeployqt = Join-Path $selectedKit.Path "bin\windeployqt.exe"
if (Test-Path $windeployqt) {
    Write-Host "Preparando librerias de Qt con windeployqt..." -ForegroundColor White
    $qmlDir = Join-Path $P2Dir "qml"
    & "$windeployqt" --qmldir "$qmlDir" "$p2Exe" | Out-Null
}

$qtBinDir = Join-Path $selectedKit.Path "bin"
$env:PATH = "$qtBinDir;$env:PATH"

# 7. Menu interactivo para probar la UGEE 1600
while ($true) {
    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host "  Elige la ruta a probar con tu tableta UGEE 1600:" -ForegroundColor Yellow
    Write-Host "    1 - Ruta A: Windows Ink / WM_POINTER (Recomendada)" -ForegroundColor White
    Write-Host "    2 - Ruta B: Wintab (Wintab32.dll detectado en tu PC)" -ForegroundColor White
    Write-Host "    3 - Salir" -ForegroundColor White
    Write-Host "============================================================" -ForegroundColor Cyan
    $opt = Read-Host "Opcion (1/2/3)"

    if ($opt -eq "1") {
        Write-Host "Ejecutando P2 en modo Windows Ink / WM_POINTER..." -ForegroundColor Cyan
        Write-Host "Haz varios trazos en la ventana con tu stylus y presiona 'Exportar CSV/JSON' antes de salir." -ForegroundColor Yellow
        & "$p2Exe" --out "$ResultsDir"
    } elseif ($opt -eq "2") {
        Write-Host "Ejecutando P2 en modo Wintab..." -ForegroundColor Cyan
        Write-Host "Haz varios trazos en la ventana con tu stylus y presiona 'Exportar CSV/JSON' antes de salir." -ForegroundColor Yellow
        & "$p2Exe" -platform windows:nowmpointer --wintab --out "$ResultsDir"
    } elseif ($opt -eq "3") {
        break
    }
}

Write-Host ""
Write-Host "Archivos guardados en: $ResultsDir" -ForegroundColor Green
Get-ChildItem -Path $ResultsDir -Filter "p2_*" | ForEach-Object { Write-Host "  - $($_.Name)" -ForegroundColor Yellow }
Write-Host ""
