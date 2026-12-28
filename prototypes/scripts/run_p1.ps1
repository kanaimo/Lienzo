# Script de compilacion y ejecucion para Prototipo P1 (Renderizado QRhi)
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = Split-Path -Parent $ScriptDir
$P1Dir = Join-Path $RootDir "p1_render_bench"
$ResultsDir = Join-Path $RootDir "results"

if (-not (Test-Path $ResultsDir)) {
    New-Item -ItemType Directory -Path $ResultsDir -Force | Out-Null
}

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Prototipo P1: Renderizado QRhi (QQuickRhiItem vs RenderNode)" -ForegroundColor Cyan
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
                $shaderFile = Join-Path $k.FullName "lib\cmake\Qt6ShaderTools\Qt6ShaderToolsConfig.cmake"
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
                    HasShaderTools = (Test-Path $shaderFile)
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

# 2. Deteccion de compiladores en el sistema (MSVC y MinGW)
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

# 3. Validar si existe un kit de Windows de escritorio adecuado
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
    Write-Host "Para compilar y probar en tu PC Windows 11 (con graficos Intel Xe y tableta UGEE 1600)" -ForegroundColor White
    Write-Host "necesitas un kit de Windows de escritorio, NO de Android." -ForegroundColor White
    Write-Host ""
    Write-Host "Como ya tienes Qt instalado en C:\Qt, solo debes agregarlo en 3 pasos:" -ForegroundColor Cyan
    Write-Host "  1. Abre: C:\Qt\MaintenanceTool.exe  (o el instalador oficial de Qt)" -ForegroundColor White
    Write-Host "  2. Inicia sesion y selecciona 'Add or remove components'." -ForegroundColor White
    Write-Host "  3. Despliega la version Qt 6.12.1 y marca UNA de estas dos opciones:" -ForegroundColor White
    Write-Host ""
    Write-Host "     OPCION A (Recomendada si usas Visual Studio):" -ForegroundColor Yellow
    Write-Host "       [X] MSVC 2022 64-bit" -ForegroundColor Yellow
    Write-Host "       [X] Additional Libraries > Qt Shader Tools" -ForegroundColor Yellow
    Write-Host "       (Requiere tener instalado Visual Studio Community con 'Desarrollo para C++')" -ForegroundColor Gray
    Write-Host ""
    Write-Host "     OPCION B (Si NO quieres instalar Visual Studio, todo desde Qt):" -ForegroundColor Yellow
    Write-Host "       [X] MinGW 64-bit  (bajo Qt 6.12.1)" -ForegroundColor Yellow
    Write-Host "       [X] Additional Libraries > Qt Shader Tools" -ForegroundColor Yellow
    Write-Host "       [X] Developer and Designer Tools > MinGW 64-bit (el compilador de Qt)" -ForegroundColor Yellow
    Write-Host ""
    Read-Host "Abre MaintenanceTool.exe, agrega el kit de escritorio y luego vuelve a ejecutar este archivo. Pulsa Enter para salir"
    exit 1
}

# Seleccionar el mejor kit de escritorio disponible que coincida con los compiladores instalados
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

# Validar Qt Shader Tools
if (-not $selectedKit.HasShaderTools) {
    Write-Host ""
    Write-Host "[FALTA QT SHADER TOOLS]" -ForegroundColor Red
    Write-Host "El kit $($selectedKit.KitName) no tiene instalado el componente Qt Shader Tools." -ForegroundColor Yellow
    Write-Host "Abre C:\Qt\MaintenanceTool.exe, ve a 'Add or remove components' y marca:"
    Write-Host "  Qt > $($selectedKit.Version) > Additional Libraries > Qt Shader Tools"
    Write-Host ""
    Read-Host "Pulsa Enter para salir y completa ese componente"
    exit 1
}

# Validar compilador para el kit seleccionado
if ($selectedKit.IsMsvc -and (-not $vcvars)) {
    Write-Host ""
    Write-Host "[FALTA COMPILADOR VISUAL STUDIO C++]" -ForegroundColor Red
    Write-Host "El kit seleccionado es MSVC ($($selectedKit.KitName)) pero no se encontro Visual Studio 2022 C++." -ForegroundColor Yellow
    Write-Host "Descarga Visual Studio 2022 Community (gratis) y marca la casilla:" -ForegroundColor White
    Write-Host "  'Desarrollo para el escritorio con C++' ('Desktop development with C++')" -ForegroundColor White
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
    Write-Host "No se encontro cmake.exe. Puedes marcarlo en C:\Qt\MaintenanceTool.exe (Developer Tools > CMake)." -ForegroundColor Yellow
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
Write-Host "4. Configurando y compilando Prototipo P1..." -ForegroundColor Cyan

$buildDir = Join-Path $P1Dir "build"
if (Test-Path $buildDir) {
    Remove-Item -Path $buildDir -Recurse -Force -ErrorAction SilentlyContinue
}

# Normalizar timestamps para evitar bucle de re-ejecucion de Ninja
Get-ChildItem -Path $P1Dir -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object {
    $_.LastWriteTime = (Get-Date).AddMinutes(-10)
}

$generator = if ($ninjaPath) { "-G Ninja" } elseif ($selectedKit.IsMinGW) { "-G `"MinGW Makefiles`"" } else { "" }
$qtPrefix = $selectedKit.Path
$suppressRegen = "-DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON"

if ($selectedKit.IsMsvc) {
    $batchLines = @(
        "@echo off",
        "call `"$vcvars`" >nul",
        "cd /d `"$P1Dir`"",
        "`"$cmakePath`" -S `"$P1Dir`" -B `"$buildDir`" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$qtPrefix`" $suppressRegen",
        "if errorlevel 1 exit /b 1",
        "`"$cmakePath`" --build `"$buildDir`" --config Release"
    )
    $tempBat = Join-Path $P1Dir "_build_temp.bat"
    Set-Content -Path $tempBat -Value $batchLines -Encoding ASCII
    cmd.exe /c "`"$tempBat`""
    $buildExitCode = $LASTEXITCODE
    Remove-Item $tempBat -Force -ErrorAction SilentlyContinue
} else {
    $mingwBin = Split-Path -Parent $mingwGpp
    $env:PATH = "$mingwBin;$env:PATH"
    & "$cmakePath" -S "$P1Dir" -B "$buildDir" $generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtPrefix" -DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON
    & "$cmakePath" --build "$buildDir" --config Release
    $buildExitCode = $LASTEXITCODE
}

if ($buildExitCode -ne 0) {
    Write-Host ""
    Write-Host "[ERROR DE COMPILACION]" -ForegroundColor Red
    Write-Host "Hubo un error al compilar P1. Revisa los mensajes anteriores." -ForegroundColor Yellow
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$exeCandidates = @(
    (Join-Path $buildDir "Release\p1_render_bench.exe"),
    (Join-Path $buildDir "p1_render_bench.exe")
)
$p1Exe = $exeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $p1Exe) {
    Write-Host "[ERROR] No se encontro el ejecutable compilado en $buildDir" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

Write-Host "  -> Ejecutable generado: $p1Exe" -ForegroundColor Green

# 6. Despliegue de DLLs de Qt con windeployqt
$windeployqt = Join-Path $selectedKit.Path "bin\windeployqt.exe"
if (Test-Path $windeployqt) {
    Write-Host "Preparando librerias de Qt con windeployqt..." -ForegroundColor White
    $qmlDir = Join-Path $P1Dir "qml"
    & "$windeployqt" --qmldir "$qmlDir" "$p1Exe" | Out-Null
}

# 7. Ejecucion de la suite automatica
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Ejecutando suite automatica de pruebas P1" -ForegroundColor Yellow
Write-Host "  (Durara aproximadamente 1 minuto. No cierres la ventana que se abrira)" -ForegroundColor Yellow
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

$qtBinDir = Join-Path $selectedKit.Path "bin"
$env:PATH = "$qtBinDir;$env:PATH"
& "$p1Exe" --run-suite --seconds 4 --out "$ResultsDir"

Write-Host ""
Write-Host "============================================================" -ForegroundColor Green
Write-Host "  Pruebas P1 finalizadas con exito!" -ForegroundColor Green
Write-Host "============================================================" -ForegroundColor Green
Write-Host "Resultados guardados en:" -ForegroundColor White
Write-Host "  $ResultsDir" -ForegroundColor Cyan
Write-Host ""
Write-Host "Archivos generados:" -ForegroundColor White
Get-ChildItem -Path $ResultsDir -Filter "p1_*" | ForEach-Object { Write-Host "  - $($_.Name)" -ForegroundColor Yellow }
Write-Host ""
