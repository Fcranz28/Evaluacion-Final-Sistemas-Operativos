/*
 * metricas.c - Registro de metricas en CSV y lecturas REALES de Windows.
 * Integrante 1.
 *
 * Cada fila del CSV lleva: fecha, modo, condicion de carga, recurso, metrica,
 * valor, unidad y herramienta/comando (lo exige la seccion 5.2 de la consigna).
 */
#include "simserver.h"
#include <psapi.h>
#include <pdh.h>
#include <time.h>

static FILE *g_csv = NULL;
static char  g_ruta_csv[160];

void metricas_abrir(void)
{
    char sello[32];
    time_t t = time(NULL);
    strftime(sello, sizeof(sello), "%Y%m%d_%H%M%S", localtime(&t));
    CreateDirectoryA("resultados", NULL);
    snprintf(g_ruta_csv, sizeof(g_ruta_csv), "resultados/%s_%s.csv", g_cfg.modo, sello);
    g_csv = fopen(g_ruta_csv, "w");
    if (g_csv) fprintf(g_csv, "fecha,modo,condicion_carga,recurso,metrica,valor,unidad,herramienta\n");
}

void metricas_cerrar(void)
{
    if (g_csv) { fclose(g_csv); g_csv = NULL; printf("Metricas guardadas en %s\n", g_ruta_csv); }
}

void metricas_registrar(const char *recurso, const char *metrica, double valor,
                        const char *unidad, const char *herramienta)
{
    char fecha[32];
    if (!g_csv) return;
    fecha_actual(fecha, sizeof(fecha));
    fprintf(g_csv, "%s,%s,%s,%s,%s,%.3f,%s,%s\n", fecha, g_cfg.modo, config_condicion_carga(),
            recurso, metrica, valor, unidad, herramienta);
    fflush(g_csv);
}

static ULONGLONG ft64(FILETIME f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }

/* Lee CPU por nucleo (PDH = mismo origen que perfmon), RAM, archivo de
 * paginacion, memoria y fallos de pagina del propio proceso, y disco. */
void metricas_reales(int registrar)
{
    PDH_HQUERY q = NULL;
    PDH_HCOUNTER cnt = NULL;
    FILETIME c0, e0, k0, u0, c1, e1, k1, u1, t0, t1;
    ULONGLONG w0, w1;
    MEMORYSTATUSEX ms;
    PROCESS_MEMORY_COUNTERS pmc;
    ULARGE_INTEGER libre, total, libre_total;
    double cpu_proc;
    SYSTEM_INFO si;

    GetSystemInfo(&si);
    GetProcessTimes(GetCurrentProcess(), &c0, &e0, &k0, &u0);
    GetSystemTimeAsFileTime(&t0);
    w0 = ft64(t0);

    printf("\n[Windows real] Midiendo durante 1 segundo...\n");
    if (PdhOpenQueryA(NULL, 0, &q) == ERROR_SUCCESS &&
        PdhAddEnglishCounterA(q, "\\Processor(*)\\% Processor Time", 0, &cnt) == ERROR_SUCCESS) {
        PdhCollectQueryData(q);
        Sleep(1000);
        PdhCollectQueryData(q);
        {
            DWORD tam = 0, n = 0, i;
            PDH_FMT_COUNTERVALUE_ITEM_A *items;
            PdhGetFormattedCounterArrayA(cnt, PDH_FMT_DOUBLE, &tam, &n, NULL);
            items = (PDH_FMT_COUNTERVALUE_ITEM_A *)malloc(tam);
            if (items && PdhGetFormattedCounterArrayA(cnt, PDH_FMT_DOUBLE, &tam, &n, items) == ERROR_SUCCESS) {
                for (i = 0; i < n; i++) {
                    char nombre[64];
                    printf("  CPU %-7s %6.1f %%\n", items[i].szName, items[i].FmtValue.doubleValue);
                    snprintf(nombre, sizeof(nombre), "cpu_real_nucleo_%s", items[i].szName);
                    if (registrar) metricas_registrar("CPU", nombre, items[i].FmtValue.doubleValue, "%", "PDH Processor(*) (perfmon)");
                }
            }
            free(items);
        }
        PdhCloseQuery(q);
    } else {
        Sleep(1000);
    }

    GetProcessTimes(GetCurrentProcess(), &c1, &e1, &k1, &u1);
    GetSystemTimeAsFileTime(&t1);
    w1 = ft64(t1);
    cpu_proc = 100.0 * (double)((ft64(k1) - ft64(k0)) + (ft64(u1) - ft64(u0)))
             / (double)((w1 - w0) * si.dwNumberOfProcessors);
    printf("  CPU de SimServer.exe: %.1f %% del total (%lu nucleos logicos)\n",
           cpu_proc, (unsigned long)si.dwNumberOfProcessors);

    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    printf("  RAM: %lu %% en uso, %.0f MB libres de %.0f MB\n", (unsigned long)ms.dwMemoryLoad,
           ms.ullAvailPhys / 1048576.0, ms.ullTotalPhys / 1048576.0);
    printf("  Memoria comprometida (RAM+paginacion): %.0f MB libres de %.0f MB\n",
           ms.ullAvailPageFile / 1048576.0, ms.ullTotalPageFile / 1048576.0);

    memset(&pmc, 0, sizeof(pmc));
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
    printf("  SimServer.exe: %.1f MB en RAM (working set), %lu fallos de pagina\n",
           pmc.WorkingSetSize / 1048576.0, (unsigned long)pmc.PageFaultCount);

    GetDiskFreeSpaceExA(NULL, &libre, &total, &libre_total);
    printf("  Disco actual: %.1f %% ocupado (%.1f GB libres)\n",
           100.0 * (double)(total.QuadPart - libre_total.QuadPart) / (double)total.QuadPart,
           libre_total.QuadPart / 1073741824.0);

    if (registrar) {
        metricas_registrar("CPU", "cpu_real_simserver", cpu_proc, "%", "GetProcessTimes");
        metricas_registrar("Memoria", "ram_real_uso", ms.dwMemoryLoad, "%", "GlobalMemoryStatusEx");
        metricas_registrar("Memoria", "ram_real_libre", ms.ullAvailPhys / 1048576.0, "MB", "GlobalMemoryStatusEx");
        metricas_registrar("Memoria", "simserver_working_set", pmc.WorkingSetSize / 1048576.0, "MB", "GetProcessMemoryInfo");
        metricas_registrar("Memoria", "simserver_fallos_pagina", (double)pmc.PageFaultCount, "fallos", "GetProcessMemoryInfo");
        metricas_registrar("Disco", "disco_real_ocupacion",
                           100.0 * (double)(total.QuadPart - libre_total.QuadPart) / (double)total.QuadPart,
                           "%", "GetDiskFreeSpaceEx");
    }
}

/* Bateria de pruebas: SIEMPRE la misma, en modo inicial y en optimizado. */
void metricas_benchmark(void)
{
    ResultadoPlanif r;
    EstadoMemoria m;
    EstadoDisco d;
    double prom = 0, maxi = 0, p95 = 0;
    int i;
    char nombre[32];

    printf("\n================ BENCHMARK (%s) ================\n", g_cfg.modo);
    printf("Condicion de carga: %s\n", config_condicion_carga());

    /* 1) Mediciones reales de Windows mientras corre la carga */
    metricas_reales(1);

    /* 2) Procesos y CPU (simulado) */
    planificador_simular(g_cfg.ticks_simulacion, &r);
    planificador_top(&r);
    for (i = 0; i < g_cfg.nucleos; i++) {
        snprintf(nombre, sizeof(nombre), "uso_nucleo_%d", i);
        metricas_registrar("CPU", nombre, r.uso_nucleo[i], "%", "simular/top");
    }
    metricas_registrar("CPU", "uso_cpu_total", r.uso_cpu_total, "%", "simular/top");
    metricas_registrar("CPU", "carga_promedio", r.carga_promedio, "procesos", "simular/top");
    metricas_registrar("CPU", "cambios_contexto", r.cambios_contexto, "cambios", "simular/top");
    metricas_registrar("Procesos", "procesos_activos", MAX_PROC - procesos_contar(TERMINADO), "procesos", "ps");
    metricas_registrar("Procesos", "procesos_zombi", procesos_contar(ZOMBI), "procesos", "ps");
    metricas_registrar("Servicio", "resp_prom_peticiones_sim", r.resp_prom_peticiones, "ticks", "simular");
    metricas_registrar("Servicio", "resp_max_peticiones_sim", r.resp_max_peticiones, "ticks", "simular");
    metricas_registrar("Servicio", "peticiones_atendidas_sim", r.peticiones_atendidas, "peticiones", "simular");

    /* 3) Memoria (simulado) */
    memoria_estado(&m);
    memoria_free();
    metricas_registrar("Memoria", "marcos_usados", m.marcos_usados, "marcos", "free");
    metricas_registrar("Memoria", "marcos_cache", m.marcos_cache, "marcos", "free");
    metricas_registrar("Memoria", "swap_usado", m.swap_usado, "paginas", "free");
    metricas_registrar("Memoria", "fallos_pagina", (double)m.fallos_pagina, "fallos", "vmstat");
    metricas_registrar("Memoria", "swap_out", (double)m.swap_out, "paginas", "vmstat");
    metricas_registrar("Memoria", "tasa_fallos",
                       m.accesos ? 100.0 * m.fallos_pagina / m.accesos : 0, "%", "vmstat");

    /* 4) Almacenamiento y E/S (simulado) */
    disco_iostat(500, &d);
    metricas_registrar("Disco", "ocupacion", d.ocupacion_pct, "%", "df");
    metricas_registrar("Disco", "tamano_logs", d.logs_kb / 1024.0, "MB", "du");
    metricas_registrar("Disco", "tamano_temporales", d.tmp_kb / 1024.0, "MB", "du");
    metricas_registrar("Disco", "latencia_prom", d.latencia_prom_ms, "ms", "iostat");
    metricas_registrar("Disco", "lecturas", (double)d.lecturas, "ops", "iostat");
    metricas_registrar("Disco", "escrituras", (double)d.escrituras, "ops", "iostat");

    /* 5) Seguridad */
    metricas_registrar("Seguridad", "puertos_expuestos", seguridad_puertos_expuestos(), "puertos", "ss/ufw");
    metricas_registrar("Seguridad", "cuentas_admin", usuarios_contar_admins(), "cuentas", "usuarios");
    metricas_registrar("Seguridad", "cuentas_compartidas", usuarios_contar_compartidas(), "cuentas", "usuarios");
    metricas_registrar("Seguridad", "permisos_criticos", permisos_criticos(), "archivos", "ls -l");
    metricas_registrar("Seguridad", "actualizaciones_pendientes", seguridad_actualizaciones_pendientes(), "paquetes", "actualizar");
    metricas_registrar("Seguridad", "software_sin_licencia", seguridad_software_ilegitimo(), "programas", "licencias");

    /* 6) Servicio REAL: tiempo de respuesta de la intranet por TCP */
    if (web_benchmark(g_cfg.peticiones_bench, &prom, &maxi, &p95)) {
        printf("\nIntranet real (%d peticiones): promedio %.2f ms | p95 %.2f ms | max %.2f ms\n",
               g_cfg.peticiones_bench, prom, p95, maxi);
        metricas_registrar("Servicio", "web_resp_prom_real", prom, "ms", "cliente TCP (equivale a curl)");
        metricas_registrar("Servicio", "web_resp_p95_real", p95, "ms", "cliente TCP (equivale a curl)");
        metricas_registrar("Servicio", "web_resp_max_real", maxi, "ms", "cliente TCP (equivale a curl)");
    }
    printf("================ FIN BENCHMARK ================\n");
}
