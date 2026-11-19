# SimServer — Proyecto integrador de Sistemas Operativos

Servidor de la empresa **Distribuidora Andina S.A.C.** (caso ficticio), escrito en C sobre Windows y sin usar ninguna distro Linux.
Todos los datos (clientes, ventas, usuarios) son **ficticios**.

## Qué es real y qué es simulado

| Parte | Tipo | Cómo se mide |
|---|---|---|
| Intranet web (`localhost:8080`) | **Real** (Winsock) | `curl`, `Measure-Command`, cliente interno con `QueryPerformanceCounter` |
| Proceso desbocado (hilos al 100 % + fuga de memoria) | **Real** | Administrador de tareas, Monitor de recursos, perfmon, comando `real` |
| Respaldo de `data/` con CRC32 | **Real** | carpeta `backups/` + `MANIFIESTO.txt` |
| Interbloqueo con hilos y mutex | **Real** | comando `deadlock` |
| Procesos, planificador, 4 núcleos | Simulado | `ps`, `simular`, `top` |
| Memoria paginada, swap, FIFO/LRU, swappiness | Simulado | `free`, `topmem` |
| Sistema de archivos, logs, E/S, DMA | Simulado | `df`, `du`, `iostat`, `dma` |
| Usuarios, grupos, permisos rwx | Simulado | `usuarios`, `ls`, `acceso` |
| Puertos, cortafuegos, EICAR, licencias | Simulado | `ss`, `ufw`, `escanear`, `licencias` |

## Compilar

Hace falta **MinGW-w64 (gcc)**:
```
winget install BrechtSanders.WinLibs.POSIX.UCRT
```
Después, desde la carpeta `SimServer`:
```
scripts\compilar.bat
```

## Usar

```
bin\simserver.exe inicial        (consola, servidor con los problemas del caso)
bin\simserver.exe optimizado     (consola, con las decisiones del equipo aplicadas)
scripts\benchmark.bat            (mide antes y después y genera resultados\comparacion.csv)
powershell -ExecutionPolicy Bypass -File scripts\capturas.ps1
                                 (capturas PNG fechadas de perfmon, Get-Process, Measure-Command y la consola,
                                  antes y después, en evidencias\capturas\)
bin\simserver.exe inicial --servir 25   (servidor activo 25 s, sin consola, para medirlo desde fuera)
```
Mientras la consola está abierta, desde otra terminal:
```
Measure-Command { curl.exe -s http://localhost:8080/ventas }
```

## Misma carga antes y después (sección 5.2)

`escenarios/inicial.cfg` y `escenarios/optimizado.cfg` son **idénticos** salvo `modo` y `optimizar`.
Los dos arrancan del mismo estado problemático (`escenario_inicial`) con la misma semilla.
El modo optimizado además aplica las decisiones D1–D8 (`escenario_optimizar`), que quedan registradas en `resultados/decisiones.log`.
Cada fila del CSV lleva la fecha, la condición de carga y la herramienta usada.

## Reparto

| Integrante | Archivos |
|---|---|
| 1 – Procesos y CPU | `procesos.c`, `planificador.c`, `concurrencia.c`, `consola.c`, `metricas.c` |
| 2 – Memoria, disco y E/S | `memoria.c`, `disco.c` |
| 3 – Servicios, usuarios y seguridad | `usuarios.c`, `seguridad.c`, `servidor_web.c`, `backup.c` |
| Compartido | `main.c`, `config.c`, `escenario.c`, `cargas.c` |

## Decisiones aplicadas (base de la matriz C)

1. Respaldo previo de `data/` antes de cualquier cambio.
2. Finalizar `reporte_ventas` (no termina y tiene fuga de memoria), recolectar zombis y quitar `toolbar_update`.
3. `renice`: dbventas −10 con afinidad al núcleo 0, intranet −5, smbd −5; además se sube la prioridad real del hilo web.
4. swappiness 60 → 10 y reemplazo FIFO → LRU.
5. Rotación de logs (máximo 10 MB) y borrado de temporales.
6. Mínimo privilegio: cuentas compartidas bloqueadas, un solo administrador y carpetas 770 por grupo.
7. Detener ftpd, telnetd, cupsd y rdpd; cortafuegos con política de denegar por defecto; actualizaciones.
8. Cuarentena del archivo EICAR (simulado) y reemplazo del software sin licencia por software libre.

## Licencias de herramientas (para el registro D)

- gcc / MinGW-w64: GPL v3 con excepción de runtime
- WinLibs: distribución de Brecht Sanders
- Windows API / Winsock / PDH: Microsoft
- Declarar también el uso de IA generativa (Claude) en el registro de fuentes.
