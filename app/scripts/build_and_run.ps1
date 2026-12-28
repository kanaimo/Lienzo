# Script incremental de compilacion y ejecucion para Fase 4 (art_studio)
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$AppDir = Split-Path -Parent $ScriptDir

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Taller de Dibujo 2D - Fase 4 (Compilacion incremental)" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

# 1. Buscar Qt 6 Escritorio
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

# 2. Detectar compiladores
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
        if (Test-Path $candidate) { $vcvars = $candidate }
    }
}

$mingwGpp = $null
$mingwTools = @("C:\Qt\Tools", "D:\Qt\Tools", "$env:USERPROFILE\Qt\Tools") | Where-Object { Test-Path $_ }
foreach ($t in $mingwTools) {
    $dirs = Get-ChildItem -Path $t -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'mingw' }
    foreach ($d in $dirs) {
        $candidate = Join-Path $d.FullName "bin\g++.exe"
        if (Test-Path $candidate) { $mingwGpp = $candidate; break }
    }
    if ($mingwGpp) { break }
}
if (-not $mingwGpp) {
    $gppCmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($gppCmd) { $mingwGpp = $gppCmd.Source }
}

if ($desktopKits.Count -eq 0) {
    Write-Host "[ERROR] No se encontro ningun kit de Qt 6 para Windows." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$selectedKit = $null
if ($vcvars) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMsvc -and $_.HasShaderTools } | Select-Object -First 1
    if (-not $selectedKit) { $selectedKit = $desktopKits | Where-Object { $_.IsMsvc } | Select-Object -First 1 }
}
if (-not $selectedKit -and $mingwGpp) {
    $selectedKit = $desktopKits | Where-Object { $_.IsMinGW -and $_.HasShaderTools } | Select-Object -First 1
    if (-not $selectedKit) { $selectedKit = $desktopKits | Where-Object { $_.IsMinGW } | Select-Object -First 1 }
}
if (-not $selectedKit) { $selectedKit = $desktopKits | Select-Object -First 1 }

Write-Host "  Kit Qt: $($selectedKit.Version) ($($selectedKit.KitName))" -ForegroundColor Green

if (-not $selectedKit.HasShaderTools) {
    Write-Host "[FALTA QT SHADER TOOLS] Agrega Qt Shader Tools en MaintenanceTool.exe." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

if ($selectedKit.IsMsvc -and -not $vcvars) {
    Write-Host "[ERROR] Kit Qt MSVC seleccionado, pero no se encontro vcvars64.bat de Visual Studio (C++ Desktop)." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}
if ($selectedKit.IsMinGW -and -not $mingwGpp) {
    Write-Host "[ERROR] Kit Qt MinGW seleccionado, pero no se encontro g++.exe." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

# 3. Buscar CMake y Ninja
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
    Write-Host "[ERROR] No se encontro cmake.exe. Instala CMake desde Qt MaintenanceTool o cmake.org." -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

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
    $ninjaDir = Split-Path -Parent $ninjaPath
    $env:PATH = "$ninjaDir;$env:PATH"
}

$buildDir = Join-Path $AppDir "build"
$cacheFile = Join-Path $buildDir "CMakeCache.txt"
$cmakeListFile = Join-Path $AppDir "CMakeLists.txt"
$minizMarker = Join-Path $buildDir "_deps\miniz\miniz.c"

# Si la cache pertenece a otra ruta (p. ej. tras reclonar el repo) limpiar app\build
if (Test-Path $cacheFile) {
    $homeLine = Select-String -Path $cacheFile -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($homeLine) {
        $cachedSrc = $homeLine.Matches[0].Groups[1].Value.Trim().Replace('\', '/').TrimEnd('/')
        $curSrc = $AppDir.Replace('\', '/').TrimEnd('/')
        if ($cachedSrc -ine $curSrc) {
            Write-Host "  Detectada cache de otra carpeta ($cachedSrc). Limpiando app\build..." -ForegroundColor Yellow
            Remove-Item -Path $buildDir -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

$genArgs = @()
$batGenerator = ""
if ($ninjaPath) {
    $genArgs = @("-G", "Ninja")
    $batGenerator = "-G Ninja"
} elseif ($selectedKit.IsMinGW) {
    $genArgs = @("-G", "MinGW Makefiles")
    $batGenerator = "-G `"MinGW Makefiles`""
}

$qtPrefix = $selectedKit.Path
$script:buildExitCode = 1

function Invoke-StudioBuild([bool]$forceClean) {
    if ($forceClean -and (Test-Path $buildDir)) {
        Write-Host "  Limpiando app\build y reconfigurando desde cero..." -ForegroundColor Yellow
        Remove-Item -Path $buildDir -Recurse -Force -ErrorAction SilentlyContinue
    }

    $needConfigure = (-not (Test-Path $cacheFile)) -or (-not (Test-Path $minizMarker))
    if (-not $needConfigure -and (Test-Path $cmakeListFile)) {
        if ((Get-Item $cmakeListFile).LastWriteTimeUtc -gt (Get-Item $cacheFile).LastWriteTimeUtc) {
            $needConfigure = $true
        }
    }

    if ($selectedKit.IsMsvc) {
        $cfgLine = if ($needConfigure) {
            "`"$cmakePath`" -S `"$AppDir`" -B `"$buildDir`" $batGenerator -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$qtPrefix`" -DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON"
        } else {
            "rem CMakeCache existente: compilacion incremental directa"
        }
        $batchLines = @(
            "@echo off",
            "call `"$vcvars`" >nul",
            "cd /d `"$AppDir`"",
            $cfgLine,
            "if errorlevel 1 exit /b 1",
            "`"$cmakePath`" --build `"$buildDir`" --config Release --parallel"
        )
        $tempBat = Join-Path $AppDir "_build_temp.bat"
        Set-Content -Path $tempBat -Value $batchLines -Encoding ASCII
        cmd.exe /c "`"$tempBat`""
        $script:buildExitCode = $LASTEXITCODE
        Remove-Item $tempBat -Force -ErrorAction SilentlyContinue
    } else {
        $mingwBin = Split-Path -Parent $mingwGpp
        $env:PATH = "$mingwBin;$env:PATH"
        $code = 0
        if ($needConfigure) {
            Write-Host "  Configurando CMake ($($genArgs -join ' '))..." -ForegroundColor Cyan
            & "$cmakePath" -S "$AppDir" -B "$buildDir" @genArgs -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtPrefix" -DCMAKE_SUPPRESS_REGENERATION=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON
            $code = $LASTEXITCODE
        }
        if ($code -eq 0) {
            & "$cmakePath" --build "$buildDir" --config Release --parallel
            $code = $LASTEXITCODE
        }
        $script:buildExitCode = $code
    }
}

Write-Host "  Compilando de forma incremental (solo archivos modificados)..." -ForegroundColor White
$hadExistingBuild = Test-Path $cacheFile
Invoke-StudioBuild $false

if ($script:buildExitCode -ne 0 -and $hadExistingBuild) {
    Write-Host ""
    Write-Host "  La compilacion incremental fallo con una cache previa; reintentando compilacion limpia..." -ForegroundColor Yellow
    Invoke-StudioBuild $true
}

if ($script:buildExitCode -ne 0) {
    Write-Host ""
    Write-Host "[ERROR DE COMPILACION] Codigo de salida: $($script:buildExitCode)" -ForegroundColor Red
    Write-Host "  Revisa las lineas de error de CMake/C++ mostradas justo arriba y copialas si persiste." -ForegroundColor Yellow
    Read-Host "Pulsa Enter para salir"
    exit 1
}

# 4. Ejecutar pruebas del nucleo puro
$testExe = @(
    (Join-Path $buildDir "Release\studio_core_tests.exe"),
    (Join-Path $buildDir "studio_core_tests.exe")
) | Where-Object { Test-Path $_ } | Select-Object -First 1

if ($testExe) {
    Write-Host ""
    Write-Host "  Verificando pruebas automaticas del nucleo (studio_core_tests)..." -ForegroundColor Cyan
    & "$testExe"
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[ERROR] Fallo en studio_core_tests (codigo: $LASTEXITCODE)." -ForegroundColor Red
        Read-Host "Pulsa Enter para salir"
        exit 1
    }
}

# 5. Desplegar DLLs Qt si falta Qt6Core.dll y lanzar aplicacion
$appExe = @(
    (Join-Path $buildDir "Release\art_studio.exe"),
    (Join-Path $buildDir "art_studio.exe")
) | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $appExe) {
    Write-Host "[ERROR] No se encontro art_studio.exe en $buildDir" -ForegroundColor Red
    Read-Host "Pulsa Enter para salir"
    exit 1
}

$exeDir = Split-Path -Parent $appExe
$qtCoreDll = Join-Path $exeDir "Qt6Core.dll"
$windeployqt = Join-Path $selectedKit.Path "bin\windeployqt.exe"
if ((Test-Path $windeployqt) -and (-not (Test-Path $qtCoreDll))) {
    Write-Host "  Preparando dependencias Qt (primera vez)..." -ForegroundColor White
    $qmlDir = Join-Path $AppDir "modules\ui"
    & "$windeployqt" --qmldir "$qmlDir" "$appExe" | Out-Null
}

Write-Host ""
Write-Host "============================================================" -ForegroundColor Green
Write-Host "  Abriendo Taller de Dibujo 2D (Fase 4)!" -ForegroundColor Green
Write-Host "============================================================" -ForegroundColor Green

$qtBinDir = Join-Path $selectedKit.Path "bin"
$env:PATH = "$qtBinDir;$env:PATH"
& "$appExe"
