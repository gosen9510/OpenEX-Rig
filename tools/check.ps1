# Compila el firmware y pasa los dos tests de host. Un solo comando antes de dar algo por hecho.
#   tools\check.ps1            build + tests
#   tools\check.ps1 -NoBuild   solo los tests

param([switch]$NoBuild)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$main = Join-Path $root 'firmware\source\main'
$tests = Join-Path $root 'firmware\tests'
$log = Join-Path $env:TEMP 'openrig-build.log'
$failed = 0

function Say($text) { Write-Output ("[{0}] {1}" -f (Get-Date -Format 'HH:mm:ss'), $text) }

if (-not $NoBuild) {
    Say 'Compilando (build incremental)...'
    if (Test-Path $log) { Remove-Item $log -Force }
    $started = Get-Date
    $job = Start-Process -FilePath 'cmd.exe' -WorkingDirectory $root `
        -ArgumentList "/c tools\build-fork-fast.bat > `"$log`" 2>&1" -WindowStyle Hidden -PassThru
    while (-not $job.HasExited) { Start-Sleep -Seconds 5 }
    $job.WaitForExit()
    $text = Get-Content $log -Raw -ErrorAction SilentlyContinue
    Say ("Build terminado en {0} s" -f [int]((Get-Date) - $started).TotalSeconds)
    if ($text -notmatch 'Project build complete') {
        Write-Output $text
        Say 'BUILD FALLIDO'
        exit 1
    }
}

# Los tests de host no necesitan hardware: protocolo y sesion, en C puro.
$targets = @(
    @{ name = 'protocolo'; out = 'openrig_protocol_test'; src = @('openrig_protocol_test.c', 'openex/openrig_protocol.c', 'openex/openrig_caps.c', 'openex/openrig_catalog.c') },
    @{ name = 'sesion';    out = 'openrig_session_test';  src = @('openrig_session_test.c', 'openex/openrig_session.c', 'openex/openrig_protocol.c') },
    @{ name = 'pulsacion'; out = 'openrig_press_test';    src = @('openrig_press_test.c', 'openex/openrig_press.c') },
    @{ name = 'unidades';  out = 'openrig_units_test';    src = @('openrig_units_test.c', 'openex/openrig_units.c', 'openex/openrig_catalog.c') },
    @{ name = 'codec';     out = 'orl_codec_test';        src = @('orl_codec_test.c', '..\components\openrig_link\orl_codec.c') }
)

foreach ($target in $targets) {
    $exe = Join-Path $env:TEMP ($target.out + '.exe')
    $sources = $target.src | ForEach-Object {
        if ($_ -like '*_test.c') { Join-Path $tests $_ } else { Join-Path $main $_ }
    }
    $cc = @('-m', 'ziglang', 'cc', '-std=c11', '-Wall', '-Wextra', '-o', $exe) + $sources + @("-I$main", "-I$main\..\components\openrig_link\include")
    Say ("Test de {0}..." -f $target.name)
    & python @cc
    if ($LASTEXITCODE -ne 0) {
        Say ("El test de {0} no compila" -f $target.name)
        $failed++
        continue
    }
    & $exe
    if ($LASTEXITCODE -ne 0) {
        Say ("El test de {0} falla" -f $target.name)
        $failed++
    }
}

# La compatibilidad con el firmware del pedal: lee de la etiqueta fijada, no del árbol de trabajo.
Say 'Comprobando la compatibilidad con el firmware del pedal...'
& python (Join-Path $root 'tools\check_compat.py')
if ($LASTEXITCODE -ne 0) {
    Say 'COMPATIBILIDAD: la etiqueta rompe algo que la placa da por hecho'
    exit 1
}

if ($failed -gt 0) {
    Say ("{0} comprobacion(es) fallida(s)" -f $failed)
    exit 1
}
Say 'Todo en verde'
exit 0
