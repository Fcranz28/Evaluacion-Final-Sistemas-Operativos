/* config.c - Lectura de los archivos .cfg de escenarios/ (clave=valor). Compartido. */
#include "simserver.h"
#include <time.h>

Config g_cfg;

static void config_defecto(void)
{
    memset(&g_cfg, 0, sizeof(g_cfg));
    strcpy(g_cfg.modo, "inicial");
    g_cfg.semilla = 42;
    g_cfg.nucleos = 4;
    g_cfg.quantum = 4;
    g_cfg.ticks_simulacion = 2000;
    g_cfg.peticiones_sim = 200;
    g_cfg.marcos_ram = 256;
    g_cfg.paginas_swap = 512;
    g_cfg.swappiness = 60;
    strcpy(g_cfg.reemplazo, "fifo");
    g_cfg.disco_mb = 2048;
    g_cfg.log_max_kb = 10240;
    g_cfg.dma = 1;
    g_cfg.carga_hilos_cpu = 2;
    g_cfg.carga_mem_mb = 128;
    g_cfg.puerto_web = 8080;
    g_cfg.peticiones_bench = 200;
}

static void asignar(const char *k, const char *v)
{
    int n = atoi(v);
    if      (!strcmp(k, "modo"))             strncpy(g_cfg.modo, v, sizeof(g_cfg.modo) - 1);
    else if (!strcmp(k, "optimizar"))        g_cfg.optimizar = n;
    else if (!strcmp(k, "semilla"))          g_cfg.semilla = n;
    else if (!strcmp(k, "nucleos"))          g_cfg.nucleos = (n < 1) ? 1 : (n > MAX_NUCLEOS ? MAX_NUCLEOS : n);
    else if (!strcmp(k, "quantum"))          g_cfg.quantum = n > 0 ? n : 1;
    else if (!strcmp(k, "ticks_simulacion")) g_cfg.ticks_simulacion = n;
    else if (!strcmp(k, "peticiones_sim"))   g_cfg.peticiones_sim = n;
    else if (!strcmp(k, "marcos_ram"))       g_cfg.marcos_ram = n;
    else if (!strcmp(k, "paginas_swap"))     g_cfg.paginas_swap = n;
    else if (!strcmp(k, "swappiness"))       g_cfg.swappiness = n;
    else if (!strcmp(k, "reemplazo"))        strncpy(g_cfg.reemplazo, v, sizeof(g_cfg.reemplazo) - 1);
    else if (!strcmp(k, "disco_mb"))         g_cfg.disco_mb = n;
    else if (!strcmp(k, "log_max_kb"))       g_cfg.log_max_kb = n;
    else if (!strcmp(k, "dma"))              g_cfg.dma = n;
    else if (!strcmp(k, "carga_hilos_cpu"))  g_cfg.carga_hilos_cpu = n > 8 ? 8 : n;
    else if (!strcmp(k, "carga_mem_mb"))     g_cfg.carga_mem_mb = n > 512 ? 512 : n;
    else if (!strcmp(k, "puerto_web"))       g_cfg.puerto_web = n;
    else if (!strcmp(k, "peticiones_bench")) g_cfg.peticiones_bench = n;
    else printf("[config] clave desconocida: %s\n", k);
}

int config_cargar(const char *ruta)
{
    char linea[256];
    FILE *f;
    config_defecto();
    f = fopen(ruta, "r");
    if (!f) { printf("[config] no se pudo abrir %s, uso valores por defecto\n", ruta); return 0; }
    while (fgets(linea, sizeof(linea), f)) {
        char *p = linea, *eq, *fin;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == 0) continue;
        eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        fin = eq - 1;
        while (fin > p && (*fin == ' ' || *fin == '\t')) *fin-- = 0;
        eq++;
        while (*eq == ' ' || *eq == '\t') eq++;
        eq[strcspn(eq, "\r\n#")] = 0;
        fin = eq + strlen(eq) - 1;
        while (fin >= eq && (*fin == ' ' || *fin == '\t')) *fin-- = 0;
        asignar(p, eq);
    }
    fclose(f);
    return 1;
}

void config_mostrar(void)
{
    printf("Modo: %s | optimizar=%d | semilla=%d\n", g_cfg.modo, g_cfg.optimizar, g_cfg.semilla);
    printf("CPU: %d nucleos, quantum=%d, %d ticks, %d peticiones simuladas\n",
           g_cfg.nucleos, g_cfg.quantum, g_cfg.ticks_simulacion, g_cfg.peticiones_sim);
    printf("Memoria: %d marcos, %d paginas swap, swappiness=%d, reemplazo=%s\n",
           g_cfg.marcos_ram, g_cfg.paginas_swap, g_cfg.swappiness, g_cfg.reemplazo);
    printf("Disco: %d MB, log max %d KB, DMA=%d\n", g_cfg.disco_mb, g_cfg.log_max_kb, g_cfg.dma);
    printf("Carga real: %d hilos CPU, %d MB | Web: puerto %d, %d peticiones bench\n",
           g_cfg.carga_hilos_cpu, g_cfg.carga_mem_mb, g_cfg.puerto_web, g_cfg.peticiones_bench);
}

const char *config_condicion_carga(void)
{
    static char buf[160];
    snprintf(buf, sizeof(buf), "semilla=%d;peticiones_sim=%d;ticks=%d;hilos_reales=%d;mem_real=%dMB;peticiones_web=%d",
             g_cfg.semilla, g_cfg.peticiones_sim, g_cfg.ticks_simulacion,
             g_cfg.carga_hilos_cpu, g_cfg.carga_mem_mb, g_cfg.peticiones_bench);
    return buf;
}

/* Generador reproducible (LCG): misma semilla => misma carga */
static unsigned g_rnd = 42;
void rnd_semilla(unsigned s) { g_rnd = s ? s : 1; }
int rnd(int max)
{
    g_rnd = g_rnd * 1103515245u + 12345u;
    return max > 0 ? (int)((g_rnd >> 8) % (unsigned)max) : 0;
}

void fecha_actual(char *buf, size_t n)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    strftime(buf, n, "%Y-%m-%d %H:%M:%S", tm);
}
