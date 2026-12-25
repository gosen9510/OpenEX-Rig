<#
.SYNOPSIS
    Sincroniza automáticamente los repositorios de referencia.

.DESCRIPTION
    - references/openrig-tonex-one : firmware del pedal y app (protocolo y catálogo).
    - references/tonex-rig         : otro controlador OpenRig, como referencia.
    - references/buzzy             : fork base del firmware de la placa.

    El script verifica si existen los repositorios. Si no existen, los clona.
    Si existen, verifica si hay actualizaciones disponibles respecto a la etiqueta
    fijada en tools/openrig-upstream.json y actualiza automáticamente.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1
#>
[CmdletBinding()]
param(
    [string]$Tag
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

if (-not $Tag) {
    $pin = Get-Content (Join-Path $root 'tools\openrig-upstream.json') -Raw | ConvertFrom-Json
    $Tag = $pin.tag
}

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
    @{ Name = 'references/openrig-tonex-one'; Url = 'https://github.com/askitcommv-bit/openrig-tonex-one.git'; Branch = 'main'; Pin = $true },
    @{ Name = 'references/tonex-rig';         Url = 'https://github.com/highway11/tonex-rig.git';                  Branch = 'main'; Pin = $false },
    @{ Name = 'references/buzzy';              Url = 'https://github.com/buzzyc/TonexOneController-OpenRig.git'; Branch = 'main'; Pin = $false }
)

foreach ($reference in $references) {
    $path = Join-Path $root $reference.Name
    if (-not (Test-IsRepo $path)) {
        $branch = if ($reference.Pin) { $Tag } else { $reference.Branch }
        Invoke-Git @('clone', '--depth', '1', '--branch', $branch, $reference.Url, $path)
        "Clonado: $($reference.Name) en $branch"
        continue
    }

    if (-not $reference.Pin) {
        Invoke-Git @('-C', $path, 'pull', '--ff-only')
        "Sincronizado: $($reference.Name)"
        continue
    }

    $actual = (& $git @commonArgs @('-C', $path, 'describe', '--tags', '--always')) -join ''
    if ($actual -eq $Tag) {
        "Sin cambios: $($reference.Name) ya está en $Tag"
        continue
    }

    $sucio = & $git @commonArgs @('-C', $path, 'status', '--porcelain')
    if ($sucio) {
        throw "$($reference.Name) tiene cambios locales: no se toca. Limpia el árbol antes."
    }

    Invoke-Git @('-C', $path, 'fetch', '--depth', '1', 'origin', 'tag', $Tag)
    Invoke-Git @('-C', $path, 'checkout', '--detach', 'FETCH_HEAD')
    "Actualizado: $($reference.Name) movido a $Tag"
}

'Listo.'
