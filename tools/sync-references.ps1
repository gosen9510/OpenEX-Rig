<#
.SYNOPSIS
    Clona (o actualiza, si se pide) los repositorios de referencia y el firmware base.

.DESCRIPTION
    - references/openrig-tonex-one : firmware del pedal y app (protocolo y catálogo).
    - references/tonex-rig         : otro controlador OpenRig, como referencia.
    - firmware                     : fork buzzyc/TonexOneController-OpenRig (rama openrig),
                                     en modo sparse para no traer los binarios de Releases/.

    Sin modificadores solo comprueba que los clones existen y en qué etiqueta está el de OpenRig;
    no cambia nada.

    Con -UpdateReferences, el clon de OpenRig NO se mueve a main: se mueve a la etiqueta fijada
    en tools/openrig-upstream.json (o a la que se pase con -Tag). El de tonex-rig sí sigue main.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1 -UpdateReferences
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1 -UpdateReferences -Tag v1.6.0
#>
[CmdletBinding()]
param(
    [switch]$UpdateReferences,
    [switch]$UpdateFirmware,
    # Etiqueta de OpenRig a la que moverse. Por defecto, la fijada en tools/openrig-upstream.json.
    [string]$Tag
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

# La etiqueta que manda es la fijada: el clon puede estar en main (más nueva) sin que pase nada.
$pin = Get-Content (Join-Path $root 'tools\openrig-upstream.json') -Raw | ConvertFrom-Json
if (-not $Tag) { $Tag = $pin.tag }

$git = (Get-Command git -ErrorAction SilentlyContinue).Source
if (-not $git) { $git = 'C:\Program Files\Git\cmd\git.exe' }
if (-not (Test-Path -LiteralPath $git)) {
    throw 'No se encontró git. Instálalo (winget install --id Git.Git) y vuelve a ejecutar.'
}

# autocrlf=false evita que los scripts y Makefiles del proyecto lleguen con saltos de línea de Windows.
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
    @{ Name = 'references/tonex-rig';         Url = 'https://github.com/highway11/tonex-rig.git';                  Branch = 'main'; Pin = $false }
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
        if ($UpdateReferences) {
            Invoke-Git @('-C', $path, 'pull', '--ff-only')
            "Actualizado: $($reference.Name)"
        }
        else {
            "Sin cambios: $($reference.Name)"
        }
        continue
    }
    # El de OpenRig no se mueve solo: el árbol de trabajo puede ir por delante de la etiqueta fijada.
    $actual = (& $git @commonArgs @('-C', $path, 'describe', '--tags', '--always')) -join ''
    if ($actual -eq $Tag) {
        "Sin cambios: $($reference.Name) ya está en $Tag"
        continue
    }
    if (-not $UpdateReferences) {
        "OJO: $($reference.Name) está en $actual y la etiqueta fijada es $Tag. Con -UpdateReferences -Tag $Tag se mueve."
        continue
    }
    $sucio = & $git @commonArgs @('-C', $path, 'status', '--porcelain')
    if ($sucio) {
        throw "$($reference.Name) tiene cambios locales: no se toca. Limpia el árbol antes."
    }
    Invoke-Git @('-C', $path, 'fetch', '--depth', '1', 'origin', 'tag', $Tag)
    Invoke-Git @('-C', $path, 'checkout', '--detach', 'FETCH_HEAD')
    "Movido: $($reference.Name) a $Tag"
}

$firmwarePath = Join-Path $root 'firmware'
$firmwareUrl = 'https://github.com/buzzyc/TonexOneController-OpenRig.git'
$upstreamUrl = 'https://github.com/Builty/TonexOneController.git'
$sparsePaths = @('source', 'tests', 'docs', 'skins_png', 'minimidi', 'locator')

if (Test-IsRepo $firmwarePath) {
    if ($UpdateFirmware) {
        Invoke-Git @('-C', $firmwarePath, 'pull', '--ff-only')
        Invoke-Git @('-C', $firmwarePath, 'fetch', '--filter=blob:none', '--depth', '1', 'upstream', 'main')
        'Actualizado: firmware'
    }
    else {
        'Sin cambios: firmware'
    }
}
else {
    Invoke-Git @('clone', '--filter=blob:none', '--no-checkout', '--depth', '1', '--branch', 'openrig', $firmwareUrl, $firmwarePath)
    Invoke-Git @('-C', $firmwarePath, 'sparse-checkout', 'init', '--cone')
    Invoke-Git (@('-C', $firmwarePath, 'sparse-checkout', 'set') + $sparsePaths)
    Invoke-Git @('-C', $firmwarePath, 'checkout')
    Invoke-Git @('-C', $firmwarePath, 'remote', 'add', 'upstream', $upstreamUrl)
    Invoke-Git @('-C', $firmwarePath, 'fetch', '--filter=blob:none', '--depth', '1', 'upstream', 'main')
    'Clonado: firmware'
}

'Listo.'
