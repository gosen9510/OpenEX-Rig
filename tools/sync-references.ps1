<#
.SYNOPSIS
    Sincroniza automáticamente los repositorios de referencia.

.DESCRIPTION
    - references/openrig-tonex-one : firmware del pedal y app (protocolo y catálogo).
    - references/tonex-rig         : otro controlador OpenRig, como referencia.
    - references/buzzy             : fork base del firmware de la placa.

    El script verifica si existen los repositorios.
    Si existen, intenta actualizar a la última versión (rama main).
    Si hay conflicto de ramas (diverging/fast-forward), borra la carpeta y la clona desde cero.
    De esta forma siempre se garantiza tener la última versión disponible.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Continue'

$root = Split-Path -Parent $PSScriptRoot

$git = (Get-Command git -ErrorAction SilentlyContinue).Source
if (-not $git) { $git = 'C:\Program Files\Git\cmd\git.exe' }
if (-not (Test-Path -LiteralPath $git)) {
    throw 'No se encontró git. Instálalo (winget install --id Git.Git) y vuelve a ejecutar.'
}

$commonArgs = @('-c', 'core.autocrlf=false', '-c', 'core.longpaths=true')

function Invoke-Git {
    param([string[]]$Arguments)
    & $git @commonArgs @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "git $($Arguments -join ' ') terminó con código $LASTEXITCODE"
    }
}

function Test-IsRepo {
    param([string]$Path)
    return (Test-Path -LiteralPath (Join-Path $Path '.git'))
}

$references = @(
    @{ Name = 'references/openrig-tonex-one'; Url = 'https://github.com/askitcommv-bit/openrig-tonex-one.git'; Branch = 'main' },
    @{ Name = 'references/tonex-rig';         Url = 'https://github.com/highway11/tonex-rig.git';                  Branch = 'main' },
    @{ Name = 'references/buzzyc';              Url = 'https://github.com/buzzyc/TonexOneController-OpenRig.git'; Branch = 'openrig' }
)

foreach ($reference in $references) {
    $path = Join-Path $root $reference.Name
    if (-not (Test-IsRepo $path)) {
        Invoke-Git @('clone', '--depth', '1', '--branch', $reference.Branch, $reference.Url, $path)
        "Clonado: $($reference.Name) en $($reference.Branch)"
        continue
    }

    $sucio = & $git @commonArgs @('-C', $path, 'status', '--porcelain')
    if ($sucio) {
        "OJO: $($reference.Name) tiene cambios locales. No se toca. Limpia manualmente si deseas actualizar."
        continue
    }

    try {
        Invoke-Git @('-C', $path, 'pull', '--ff-only')
        "Sincronizado: $($reference.Name)"
    } catch {
        "Conflicto en $($reference.Name). Borrando y clonando desde cero..."
        Remove-Item -Recurse -Force $path -ErrorAction SilentlyContinue
        Invoke-Git @('clone', '--depth', '1', '--branch', $reference.Branch, $reference.Url, $path)
        "Re-clonado: $($reference.Name) en $($reference.Branch)"
    }
}

'Listo.'
