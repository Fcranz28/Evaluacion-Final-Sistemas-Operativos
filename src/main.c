/*
 * main.c - Punto de entrada de SimServer.
 *
 * Uso:
 *   simserver.exe inicial            -> consola con el servidor en su estado problematico
 *   simserver.exe optimizado         -> consola con las decisiones del equipo aplicadas
 *   simserver.exe inicial --bench    -> mide todo y guarda el CSV (sin consola)
 */
#include "simserver.h"

int main(int argc, char **argv)
{
    char ruta[128];
    const char *modo = (argc > 1) ? argv[1] : "inicial";
    int bench = (argc > 2 && !strcmp(argv[2], "--bench"));

    snprintf(ruta, sizeof(ruta), "escenarios/%s.cfg", modo);
    config_cargar(ruta);

    printf("==============================================================\n");
    printf(" SimServer - Distribuidora Andina S.A.C. (caso ficticio)\n");
    printf("==============================================================\n");
    config_mostrar();

    rnd_semilla((unsigned)g_cfg.semilla);
    metricas_abrir();

    /* 1. Se construye siempre el mismo estado problematico */
    escenario_inicial();

    /* 2. Servicios reales: intranet web + carga real (proceso desbocado) */
    if (!web_iniciar(g_cfg.puerto_web))
        printf("[web] no se pudo iniciar la intranet en el puerto %d\n", g_cfg.puerto_web);
    cargas_iniciar(g_cfg.carga_hilos_cpu, g_cfg.carga_mem_mb);

    /* 3. En modo optimizado se aplican las decisiones de la matriz */
    if (g_cfg.optimizar) escenario_optimizar();

    if (bench) metricas_benchmark();
    else       consola_ejecutar();

    cargas_detener();
    web_detener();
    metricas_cerrar();
    return 0;
}
