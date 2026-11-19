# Genera capturas fechadas (PNG + TXT) de las herramientas de Windows y de la
# consola de SimServer, antes (inicial) y despues (optimizado), con la misma carga.
# Uso: powershell -ExecutionPolicy Bypass -File scripts\capturas.ps1
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
Set-Location $raiz
$salida = Join-Path $raiz 'evidencias\capturas'
New-Item -ItemType Directory -Force $salida | Out-Null
Add-Type -AssemblyName System.Drawing

function Save-Captura($archivo, $comando, $texto, $modo) {
    $fecha = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    $lineas = @("PS SimServer> $comando") + ($texto -split "`r?`n" | ForEach-Object { $_.TrimEnd() }) +
              @('', "Fecha: $fecha  |  Modo: $modo  |  Carga: semilla 42, 8 hilos reales, 256 MB, 50 peticiones web")
    while ($lineas.Count -gt 2 -and $lineas[1] -eq '') { $lineas = @($lineas[0]) + $lineas[2..($lineas.Count - 1)] }
    Set-Content -Path "$salida\$archivo.txt" -Value $lineas -Encoding UTF8

    $fuente = New-Object System.Drawing.Font('Consolas', 13)
    $ancho = ($lineas | Measure-Object -Property Length -Maximum).Maximum
    $w = [int](60 + $ancho * 10.2); $h = [int](52 + $lineas.Count * 20)
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.TextRenderingHint = 'ClearTypeGridFit'
    $g.Clear([System.Drawing.Color]::FromArgb(12, 12, 12))
    $barra = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(40, 40, 40))
    $g.FillRectangle($barra, 0, 0, $w, 26)
    $tit = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(200, 200, 200))
    $g.DrawString("Windows PowerShell - $modo", (New-Object System.Drawing.Font('Segoe UI', 10)), $tit, 12, 5)
    $normal = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(204, 204, 204))
    $prompt = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(97, 175, 239))
    $pie = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(229, 192, 123))
    for ($i = 0; $i -lt $lineas.Count; $i++) {
        $pincel = if ($i -eq 0) { $prompt } elseif ($i -eq $lineas.Count - 1) { $pie } else { $normal }
        $g.DrawString($lineas[$i], $fuente, $pincel, 18, 36 + $i * 20)
    }
    $bmp.Save("$salida\$archivo.png", [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  $archivo.png"
}

function Get-Barra($v) { ('#' * [math]::Round($v / 5)).PadRight(20, '.') }

foreach ($modo in 'inicial', 'optimizado') {
    Write-Host "== $modo =="
    $p = Start-Process -FilePath "$raiz\bin\simserver.exe" -ArgumentList "$modo --servir 25" `
         -WorkingDirectory $raiz -WindowStyle Hidden -PassThru
    Start-Sleep -Seconds 6

    # 1) CPU por nucleo (contadores de perfmon via CIM)
    $null = Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor
    Start-Sleep -Seconds 1
    $cpu = Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor |
           Sort-Object { if ($_.Name -eq '_Total') { 999 } else { [int]$_.Name } }
    $txt = ($cpu | ForEach-Object {
        $n = if ($_.Name -eq '_Total') { 'Total ' } else { 'CPU ' + $_.Name.PadLeft(2) }
        '{0}  {1,5:N1} %  {2}' -f $n, $_.PercentProcessorTime, (Get-Barra $_.PercentProcessorTime)
    }) -join "`n"
    Save-Captura "${modo}_1_cpu_por_nucleo" 'Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor' $txt $modo

    # 2) Proceso SimServer
    $txt = Get-Process -Id $p.Id | Select-Object Id, ProcessName,
        @{n='CPU(s)'; e={[math]::Round($_.CPU, 1)}},
        @{n='WS(MB)'; e={[math]::Round($_.WorkingSet64 / 1MB, 1)}},
        @{n='Privada(MB)'; e={[math]::Round($_.PrivateMemorySize64 / 1MB, 1)}},
        @{n='Hilos'; e={$_.Threads.Count}}, Handles, PriorityClass |
        Format-Table -AutoSize | Out-String
    Save-Captura "${modo}_2_proceso" "Get-Process -Id $($p.Id)" $txt.Trim("`r", "`n") $modo

    # 3) Memoria y disco (contadores de perfmon via CIM)
    $mem = Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory
    $pag = Get-CimInstance Win32_PerfFormattedData_PerfOS_PagingFile | Where-Object Name -eq '_Total'
    $dsk = Get-CimInstance Win32_PerfFormattedData_PerfDisk_PhysicalDisk | Where-Object Name -eq '_Total'
    $txt = @(
        'Memoria disponible (MB)            {0,10}' -f $mem.AvailableMBytes
        'Memoria comprometida en uso (%)    {0,10}' -f $mem.PercentCommittedBytesInUse
        'Paginas por segundo                {0,10}' -f $mem.PagesPersec
        'Fallos de pagina por segundo       {0,10}' -f $mem.PageFaultsPersec
        'Archivo de paginacion en uso (%)   {0,10}' -f $pag.PercentUsage
        'Tiempo de disco (%)                {0,10}' -f $dsk.PercentDiskTime
        'Transferencias de disco por seg.   {0,10}' -f $dsk.DiskTransfersPersec
    ) -join "`n"
    Save-Captura "${modo}_3_memoria_disco" 'Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory, _PagingFile, _PhysicalDisk' $txt $modo

    # 4) Tiempo de respuesta de la intranet
    # Cliente HTTP de .NET dentro de Measure-Command: no mide el arranque de un
    # proceso (curl.exe tarda ~20 ms solo en iniciar), solo la respuesta del servidor.
    $web = New-Object System.Net.WebClient
    $null = $web.DownloadString('http://localhost:8080/ventas')          # calentamiento
    $t = 1..50 | ForEach-Object { (Measure-Command { $null = $web.DownloadString('http://localhost:8080/ventas') }).TotalMilliseconds }
    $o = $t | Sort-Object
    $s = $t | Measure-Object -Average -Minimum -Maximum
    $txt = @(
        ($t | Select-Object -First 4 | ForEach-Object { 'TotalMilliseconds : {0:N2}' -f $_ })
        '...'
        ''
        'Peticiones : 50'
        'Mediana    : {0:N2} ms' -f $o[24]
        'Promedio   : {0:N2} ms' -f $s.Average
        'p95        : {0:N2} ms' -f $o[47]
        'Maximo     : {0:N2} ms' -f $s.Maximum
    ) -join "`n"
    Save-Captura "${modo}_4_respuesta_web" 'Measure-Command { (New-Object Net.WebClient).DownloadString(''http://localhost:8080/ventas'') }   # x50' $txt $modo

    # 5) Puerto en escucha
    $txt = Get-NetTCPConnection -State Listen -LocalPort 8080 |
           Select-Object LocalAddress, LocalPort, State, OwningProcess | Format-Table -AutoSize | Out-String
    Save-Captura "${modo}_5_puertos" 'Get-NetTCPConnection -State Listen -LocalPort 8080' $txt.Trim("`r", "`n") $modo

    Wait-Process -Id $p.Id -Timeout 40 -ErrorAction SilentlyContinue

    # 6) Consola de SimServer: top, free, df, ss, usuarios
    $out = "simular`nfree`ndf`nss`nusuarios`nsalir" | & "$raiz\bin\simserver.exe" $modo 2>&1 | Out-String
    $desde = $out.IndexOf('top - CPU')
    $consola = $out.Substring($desde, $out.IndexOf('Metricas guardadas') - $desde)
    $consola = ($consola -split "`r?`n" | Where-Object { $_ -notmatch 'Procesos que mas|ticks de CPU' }) -join "`n"
    $consola = $consola -replace 'simserver\[\w+\]# ', ''
    Save-Captura "${modo}_6_consola_simserver" 'simserver.exe  (simular, free, df, ss, usuarios)' $consola.Trim() $modo
}
Write-Host "Capturas en $salida"
