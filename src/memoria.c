/*
 * memoria.c - Memoria virtual paginada: marcos fisicos, area de swap,
 * cache de disco, reemplazo FIFO/LRU y swappiness. Integrante 2.
 *
 * 1 marco = 64 KB simulados. Cada marco puede tener:
 *   - una pagina anonima de un proceso (pid >= 1)
 *   - un bloque de la cache de disco (pid = CACHE)
 *   - nada (LIBRE)
 * swappiness (0..100) decide a quien desalojar cuando falta RAM:
 *   alto -> se prefiere mandar paginas de procesos a swap
 *   bajo -> se prefiere descartar cache de disco (mas barato)
 */
#include "simserver.h"

#define LIBRE  0
#define CACHE -2
#define MAX_MARCOS 4096
#define MAX_SWAP   8192

typedef struct { int pid, pagina; long cargado, usado; } Marco;
typedef struct { int pid, pagina; } EntradaSwap;

static Marco       g_marcos[MAX_MARCOS];
static EntradaSwap g_swap[MAX_SWAP];
static long        g_reloj = 0;
static EstadoMemoria g_est;

static int nmarcos(void) { return g_cfg.marcos_ram > MAX_MARCOS ? MAX_MARCOS : g_cfg.marcos_ram; }
static int nswap(void)   { return g_cfg.paginas_swap > MAX_SWAP ? MAX_SWAP : g_cfg.paginas_swap; }

void memoria_init(void)
{
    memset(g_marcos, 0, sizeof(g_marcos));
    memset(g_swap, 0, sizeof(g_swap));
    memset(&g_est, 0, sizeof(g_est));
    g_reloj = 0;
}

static int buscar_marco(int pid, int pagina)
{
    int i;
    for (i = 0; i < nmarcos(); i++)
        if (g_marcos[i].pid == pid && g_marcos[i].pagina == pagina) return i;
    return -1;
}

static int buscar_swap(int pid, int pagina)
{
    int i;
    for (i = 0; i < nswap(); i++)
        if (g_swap[i].pid == pid && g_swap[i].pagina == pagina) return i;
    return -1;
}

/* Victima segun FIFO (el que se cargo primero) o LRU (el menos usado recientemente) */
static int victima(int de_cache)
{
    int i, v = -1, lru = !strcmp(g_cfg.reemplazo, "lru");
    for (i = 0; i < nmarcos(); i++) {
        Marco *m = &g_marcos[i];
        if (m->pid == LIBRE) continue;
        if (de_cache != (m->pid == CACHE)) continue;
        if (v < 0 || (lru ? m->usado < g_marcos[v].usado : m->cargado < g_marcos[v].cargado)) v = i;
    }
    return v;
}

static int conseguir_marco(void)
{
    int i, v, hay_cache = 0;
    for (i = 0; i < nmarcos(); i++) {
        if (g_marcos[i].pid == LIBRE) return i;
        if (g_marcos[i].pid == CACHE) hay_cache = 1;
    }
    /* RAM llena: swappiness decide si se descarta cache o se hace swap-out */
    if (hay_cache && rnd(100) >= g_cfg.swappiness) {
        v = victima(1);
        g_est.desalojos_cache++;
        return v;
    }
    v = victima(0);
    if (v < 0) { v = victima(1); g_est.desalojos_cache++; return v; }
    for (i = 0; i < nswap(); i++)
        if (g_swap[i].pid == LIBRE) {
            g_swap[i].pid = g_marcos[v].pid;
            g_swap[i].pagina = g_marcos[v].pagina;
            break;
        }
    g_est.swap_out++;
    return v;
}

void memoria_acceso(int pid, int pagina)
{
    int m, s;
    g_reloj++;
    g_est.accesos++;
    m = buscar_marco(pid, pagina);
    if (m >= 0) { g_marcos[m].usado = g_reloj; return; }

    g_est.fallos_pagina++;                     /* fallo de pagina */
    s = buscar_swap(pid, pagina);
    if (s >= 0) { g_swap[s].pid = LIBRE; g_est.swap_in++; }
    m = conseguir_marco();
    g_marcos[m].pid = pid;
    g_marcos[m].pagina = pagina;
    g_marcos[m].cargado = g_marcos[m].usado = g_reloj;
}

int memoria_cache_disco(int bloque)
{
    int m;
    g_reloj++;
    m = buscar_marco(CACHE, bloque);
    if (m >= 0) { g_marcos[m].usado = g_reloj; return 1; }
    m = conseguir_marco();
    g_marcos[m].pid = CACHE;
    g_marcos[m].pagina = bloque;
    g_marcos[m].cargado = g_marcos[m].usado = g_reloj;
    return 0;
}

void memoria_liberar_proceso(int pid)
{
    int i;
    for (i = 0; i < nmarcos(); i++) if (g_marcos[i].pid == pid) g_marcos[i].pid = LIBRE;
    for (i = 0; i < nswap(); i++)   if (g_swap[i].pid == pid)   g_swap[i].pid = LIBRE;
}

void memoria_estado(EstadoMemoria *e)
{
    int i;
    g_est.marcos_usados = g_est.marcos_cache = g_est.marcos_libres = g_est.swap_usado = 0;
    for (i = 0; i < nmarcos(); i++) {
        if (g_marcos[i].pid == LIBRE) g_est.marcos_libres++;
        else if (g_marcos[i].pid == CACHE) g_est.marcos_cache++;
        else g_est.marcos_usados++;
    }
    for (i = 0; i < nswap(); i++) if (g_swap[i].pid != LIBRE) g_est.swap_usado++;
    *e = g_est;
}

void memoria_free(void)
{
    EstadoMemoria e;
    memoria_estado(&e);
    printf("\n%-8s %10s %10s %10s %10s\n", "", "total(MB)", "usada", "cache", "libre");
    printf("%-8s %10.1f %10.1f %10.1f %10.1f\n", "RAM:", nmarcos() * 64 / 1024.0,
           e.marcos_usados * 64 / 1024.0, e.marcos_cache * 64 / 1024.0, e.marcos_libres * 64 / 1024.0);
    printf("%-8s %10.1f %10.1f\n", "Swap:", nswap() * 64 / 1024.0, e.swap_usado * 64 / 1024.0);
    printf("Accesos %ld | fallos de pagina %ld (%.1f %%) | swap-out %ld | swap-in %ld\n",
           e.accesos, e.fallos_pagina, e.accesos ? 100.0 * e.fallos_pagina / e.accesos : 0,
           e.swap_out, e.swap_in);
    printf("Reemplazo=%s swappiness=%d\n", g_cfg.reemplazo, g_cfg.swappiness);
}

void memoria_top_procesos(int n)
{
    int usados[MAX_PROC] = { 0 }, k, i;
    printf("%5s %-18s %10s %8s\n", "PID", "NOMBRE", "MEM(KB)", "FUGA");
    for (k = 0; k < n; k++) {
        int mejor = -1;
        for (i = 0; i < g_nprocs; i++) {
            if (usados[i] || g_procs[i].estado == TERMINADO || g_procs[i].estado == ZOMBI) continue;
            if (mejor < 0 || g_procs[i].memoria_kb > g_procs[mejor].memoria_kb) mejor = i;
        }
        if (mejor < 0) break;
        usados[mejor] = 1;
        printf("%5d %-18s %10d %8s\n", g_procs[mejor].pid, g_procs[mejor].nombre,
               g_procs[mejor].memoria_kb, g_procs[mejor].fuga_kb_tick ? "SI" : "");
    }
}
