/*
 * disco.c - Sistema de archivos simulado (arbol tipo Linux con dueno, grupo
 * y permisos), ocupacion, E/S con latencia, interrupciones vs DMA,
 * rotacion de logs y depuracion de temporales. Integrante 2.
 */
#include "simserver.h"

Archivo g_archivos[MAX_ARCHIVOS];
int g_narchivos = 0;
static long g_lecturas = 0, g_escrituras = 0, g_interrupciones = 0;
static double g_lat_total = 0;

void disco_init(void)
{
    memset(g_archivos, 0, sizeof(g_archivos));
    g_narchivos = 0;
    g_lecturas = g_escrituras = g_interrupciones = 0;
    g_lat_total = 0;
}

int archivo_crear(const char *ruta, const char *dueno, const char *grupo,
                  int permisos, long tam_kb, TipoArchivo tipo)
{
    Archivo *a;
    int i;
    for (i = 0; i < g_narchivos; i++) if (!g_archivos[i].existe) break;
    if (i == g_narchivos) { if (g_narchivos >= MAX_ARCHIVOS) return 0; g_narchivos++; }
    a = &g_archivos[i];
    memset(a, 0, sizeof(*a));
    strncpy(a->ruta, ruta, sizeof(a->ruta) - 1);
    strncpy(a->dueno, dueno, sizeof(a->dueno) - 1);
    strncpy(a->grupo, grupo, sizeof(a->grupo) - 1);
    a->permisos = permisos;
    a->tam_kb = tam_kb;
    a->tipo = tipo;
    a->existe = 1;
    return 1;
}

Archivo *archivo_buscar(const char *ruta)
{
    int i;
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && !strcmp(g_archivos[i].ruta, ruta)) return &g_archivos[i];
    return NULL;
}

void disco_estado(EstadoDisco *e)
{
    int i;
    memset(e, 0, sizeof(*e));
    e->total_kb = (long)g_cfg.disco_mb * 1024;
    for (i = 0; i < g_narchivos; i++) {
        Archivo *a = &g_archivos[i];
        if (!a->existe) continue;
        e->usado_kb += a->tam_kb;
        if (a->tipo == ARCH_LOG) e->logs_kb += a->tam_kb;
        if (a->tipo == ARCH_TMP) e->tmp_kb += a->tam_kb;
    }
    e->ocupacion_pct = 100.0 * e->usado_kb / e->total_kb;
    e->lecturas = g_lecturas;
    e->escrituras = g_escrituras;
    e->interrupciones = g_interrupciones;
    e->latencia_prom_ms = (g_lecturas + g_escrituras) ? g_lat_total / (g_lecturas + g_escrituras) : 0;
}

void disco_df(void)
{
    EstadoDisco e;
    disco_estado(&e);
    printf("Sistema de archivos  Tamano(MB)  Usado(MB)  Libre(MB)  Uso%%  Montado en\n");
    printf("/dev/sda1 (ext4)     %10.0f %10.0f %10.0f %5.1f%%  /\n", e.total_kb / 1024.0,
           e.usado_kb / 1024.0, (e.total_kb - e.usado_kb) / 1024.0, e.ocupacion_pct);
}

static void du_prefijo(const char *pre)
{
    long kb = 0;
    int i;
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && !strncmp(g_archivos[i].ruta, pre, strlen(pre))) kb += g_archivos[i].tam_kb;
    printf("%10.1f MB  %s\n", kb / 1024.0, pre);
}

void disco_du(void)
{
    du_prefijo("/usr");
    du_prefijo("/var/log");
    du_prefijo("/var/lib");
    du_prefijo("/tmp");
    du_prefijo("/srv");
    du_prefijo("/opt");
    du_prefijo("/cuarentena");
}

static void permisos_str(int p, char *s)
{
    const char *rwx = "rwxrwxrwx";
    int i;
    s[0] = '-';
    for (i = 0; i < 9; i++) s[i + 1] = (p & (0400 >> i)) ? rwx[i] : '-';
    s[10] = 0;
}

void disco_ls(const char *prefijo)
{
    int i;
    char p[11];
    for (i = 0; i < g_narchivos; i++) {
        Archivo *a = &g_archivos[i];
        if (!a->existe || (prefijo && *prefijo && strncmp(a->ruta, prefijo, strlen(prefijo)))) continue;
        permisos_str(a->permisos, p);
        printf("%s %-9s %-10s %9ld KB  %s%s\n", p, a->dueno, a->grupo, a->tam_kb, a->ruta,
               (a->permisos & 0002) ? "   <- escritura para TODOS" : "");
    }
}

/* Modelo de latencia de una operacion de E/S (ms):
 *  - acierto en cache de disco (RAM): 0.1 ms
 *  - fallo: 5 ms base + penalizacion por fragmentacion si el disco pasa del 85 %
 *  - E/S programada (sin DMA): la CPU copia cada palabra -> 1 interrupcion por
 *    cada 4 bytes; con DMA hay 1 sola interrupcion al terminar el bloque. */
static double operacion_es(int bloque, int escritura, double ocupacion)
{
    double lat;
    if (!escritura && memoria_cache_disco(bloque)) lat = 0.1;
    else {
        lat = 5.0;
        if (ocupacion > 85) lat += (ocupacion - 85) * 0.8;
        if (escritura) memoria_cache_disco(bloque);
    }
    if (g_cfg.dma) { g_interrupciones += 1; }
    else           { g_interrupciones += 4096 / 4; lat += 0.5; }
    if (escritura) g_escrituras++; else g_lecturas++;
    g_lat_total += lat;
    return lat;
}

void disco_iostat(int operaciones, EstadoDisco *e)
{
    EstadoDisco antes;
    int i;
    disco_estado(&antes);
    g_lecturas = g_escrituras = g_interrupciones = 0;
    g_lat_total = 0;
    rnd_semilla((unsigned)g_cfg.semilla + 99);     /* misma secuencia de E/S */
    for (i = 0; i < operaciones; i++) {
        int bloque = (rnd(100) < 80) ? rnd(64) : 64 + rnd(2000);  /* 80 % datos calientes */
        operacion_es(bloque, rnd(100) < 30, antes.ocupacion_pct);
    }
    disco_estado(e);
    e->cpu_en_es_pct = 100.0 * (e->interrupciones * 0.002) / (g_lat_total > 0 ? g_lat_total : 1);
    printf("\niostat - %d operaciones | lecturas %ld | escrituras %ld\n", operaciones, e->lecturas, e->escrituras);
    printf("  latencia promedio %.2f ms | interrupciones %ld | ocupacion %.1f %%\n",
           e->latencia_prom_ms, e->interrupciones, e->ocupacion_pct);
}

void disco_demo_dma(void)
{
    int dma_original = g_cfg.dma;
    EstadoDisco con, sin;
    g_cfg.dma = 0; disco_iostat(200, &sin);
    g_cfg.dma = 1; disco_iostat(200, &con);
    g_cfg.dma = dma_original;
    printf("\nSin DMA (E/S programada): %ld interrupciones, la CPU copia cada palabra.\n", sin.interrupciones);
    printf("Con DMA                 : %ld interrupciones, el controlador copia el bloque\n", con.interrupciones);
    printf("                          y avisa con UNA interrupcion al terminar.\n");
}

/* Rotacion: el log se comprime (gzip ~10 %) y se empieza uno nuevo. */
long disco_logrotate(void)
{
    int i, n = g_narchivos;
    long liberado = 0;
    printf("Los logs rotados se conservan comprimidos (.1.gz); no se pierde historial.\n");
    for (i = 0; i < n; i++) {
        Archivo *a = &g_archivos[i];
        if (a->existe && a->tipo == ARCH_LOG && a->tam_kb > g_cfg.log_max_kb) {
            char ruta[96];
            long comprimido = a->tam_kb / 10;
            snprintf(ruta, sizeof(ruta), "%.88s.1.gz", a->ruta);
            liberado += a->tam_kb - comprimido;
            printf("  %s: %ld KB -> %s (%ld KB)\n", a->ruta, a->tam_kb, ruta, comprimido);
            archivo_crear(ruta, a->dueno, a->grupo, 0640, comprimido, ARCH_RESPALDO);
            a = &g_archivos[i];               /* el arreglo no se mueve, pero por claridad */
            a->tam_kb = 0;
            a->permisos = 0640;
        }
    }
    return liberado;
}

long disco_limpiar_tmp(void)
{
    int i;
    long liberado = 0;
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && g_archivos[i].tipo == ARCH_TMP) {
            liberado += g_archivos[i].tam_kb;
            printf("  rm %s\n", g_archivos[i].ruta);
            g_archivos[i].existe = 0;
        }
    return liberado;
}
