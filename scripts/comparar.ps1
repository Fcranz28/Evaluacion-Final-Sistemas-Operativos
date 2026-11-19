# Compara el ultimo CSV "inicial" con el ultimo "optimizado" y genera
# resultados\comparacion.csv (para las tablas y graficos del informe).
$raiz = Split-Path -Parent $PSScriptRoot
$dir  = Join-Path $raiz 'resultados'

$antes   = Get-ChildItem $dir -Filter 'inicial_*.csv'    | Sort-Object LastWriteTime | Select-Object -Last 1
$despues = Get-ChildItem $dir -Filter 'optimizado_*.csv' | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $antes -or -not $despues) { Write-Host 'Faltan CSV de inicial u optimizado.'; exit 1 }

function Read-Metricas($archivo) {
    $tabla = @{}
    Import-Csv $archivo.FullName | ForEach-Object {
        $clave = "$($_.recurso)|$($_.metrica)"
        $tabla[$clave] = [pscustomobject]@{ valor = [double]$_.valor; unidad = $_.unidad; herramienta = $_.herramienta }
    }
    return $tabla
}

$a = Read-Metricas $antes
$d = Read-Metricas $despues

$filas = foreach ($clave in ($a.Keys | Sort-Object)) {
    if (-not $d.ContainsKey($clave)) { continue }
    $partes = $clave.Split('|')
    $va = $a[$clave].valor; $vd = $d[$clave].valor
    $cambio = if ($va -ne 0) { [math]::Round(100 * ($vd - $va) / [math]::Abs($va), 1) } else { $null }
    [pscustomobject]@{
        Recurso     = $partes[0]
        Metrica     = $partes[1]
        Antes       = [math]::Round($va, 2)
        Despues     = [math]::Round($vd, 2)
        Unidad      = $a[$clave].unidad
        'Cambio %'  = $cambio
        Herramienta = $a[$clave].herramienta
    }
}

$salida = Join-Path $dir 'comparacion.csv'
$filas | Export-Csv $salida -NoTypeInformation -Encoding UTF8
Write-Host "Antes:   $($antes.Name)"
Write-Host "Despues: $($despues.Name)"
$filas | Format-Table Recurso, Metrica, Antes, Despues, Unidad, 'Cambio %' -AutoSize
Write-Host "Guardado en $salida"
