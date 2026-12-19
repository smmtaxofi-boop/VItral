$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)

function Fail([string]$Message) {
    Write-Host "ERROR: $Message" -ForegroundColor Red
    exit 1
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsRoot = if (Test-Path $vswhere) {
    & $vswhere -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
}
if (-not $vsRoot) { Fail 'No se encontraron las herramientas C++ de Visual Studio 2022.' }

$devShell = Join-Path $vsRoot 'Common7\Tools\Launch-VsDevShell.ps1'
if (-not (Test-Path $devShell)) { Fail "No se encontró el entorno de compilación en $devShell" }
& $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Host
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $cmake = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
    $env:Path = "$cmake;$env:Path"
}
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { Fail 'CMake no está instalado.' }

$buildDir = Join-Path $PWD 'build\release'
$executable = Join-Path $buildDir 'Release\Compositor.exe'
$preset = 'windows-x64-release'

$running = Get-Process -Name Compositor -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $executable }
if ($running) {
    Fail 'Guarda y cierra la vista previa antes de recompilar.'
}

if (-not (Test-Path (Join-Path $buildDir 'CMakeCache.txt'))) {
    Write-Host 'Configurando CMake...'
    & cmake --preset $preset
    if ($LASTEXITCODE -ne 0) { Fail 'La configuración de CMake falló. No se abrirá una versión anterior.' }
}

Write-Host 'Compilando...'
& cmake --build --preset $preset --target Compositor --parallel 4
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $executable)) {
    Fail 'La compilación falló. No se abrirá una versión anterior.'
}

Write-Host 'Abriendo la app...'
$workingDirectory = Split-Path $executable -Parent
$process = Start-Process -FilePath $executable -WorkingDirectory $workingDirectory -PassThru
if (-not $process) { Fail 'No se pudo iniciar la aplicación nativa.' }
Write-Host 'Vitral está abierto en su ventana nativa.'
