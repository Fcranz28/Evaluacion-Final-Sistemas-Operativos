/*
 * planificador.c - Planificacion por prioridades (nice) con Round Robin y
 * envejecimiento, sobre varios nucleos con afinidad. Integrante 1.
 *
 * Cada tick: llegan peticiones de usuarios, los servicios despiertan,
 * cada nucleo elige el proceso LISTO de mejor prioridad, y el que corre
 * consume CPU y accede a memoria (lo que genera fallos de pagina).
 */
#include "simserver.h"

#define MAX_LLEGADAS 2000

static int  g_desde[MAX_PROC];   /* tick en que el proceso paso a LISTO (envejecimiento) */

static int elegible(const PCB *p, int nucleo)
{
    return p->estado == LISTO && (p->afinidad < 0 || p->afinidad == nucleo);
}

/* Menor valor = mas prioridad. El envejecimiento evita la inanicion. */
static int prioridad_efectiva(int idx, int t)
{
    return g_procs[idx].nice * 4 - (t - g_desde[idx]) / 5;
}

static void pasar_a_listo(int idx, int t)
{
    g_procs[idx].estado = LISTO;
    g_desde[idx] = t;
}

void planificador_simular(int ticks, ResultadoPlanif *r)
{
    int llegadas[MAX_LLEGADAS];
    int nllegadas = g_cfg.peticiones_sim > MAX_LLEGADAS ? MAX_LLEGADAS : g_cfg.peticiones_sim;
    int corriendo[MAX_NUCLEOS];
    long ocupado[MAX_NUCLEOS];
    long suma_carga = 0, suma_resp = 0;
    int  sig_llegada = 0, t, c, i, padre;
    PCB *web = proceso_buscar_nombre("intranet");

    memset(r, 0, sizeof(*r));
    memset(ocupado, 0, sizeof(ocupado));
    for (c = 0; c < MAX_NUCLEOS; c++) corriendo[c] = -1;
    for (i = 0; i < g_nprocs; i++) {
        if (g_procs[i].estado == EJECUCION) pasar_a_listo(i, 0);
        g_procs[i].nucleo = -1;
    }
    padre = web ? web->pid : 1;

    /* Carga reproducible: misma semilla => mismas llegadas en ambos modos.
     * El 70 % llega en la hora pico (primer 40 % de la simulacion = 9:00-12:00). */
    rnd_semilla((unsigned)g_cfg.semilla + 7);
    for (i = 0; i < nllegadas; i++)
        llegadas[i] = (rnd(100) < 70) ? rnd(ticks * 4 / 10) : rnd(ticks * 9 / 10);
    for (i = 1; i < nllegadas; i++) {          /* ordenar por insercion */
        int v = llegadas[i], j = i - 1;
        while (j >= 0 && llegadas[j] > v) { llegadas[j + 1] = llegadas[j]; j--; }
        llegadas[j + 1] = v;
    }
    r->peticiones_total = nllegadas;

    for (t = 0; t < ticks; t++) {
        /* 1. Llegan peticiones de usuarios (proceso hijo de la intranet) */
        while (sig_llegada < nllegadas && llegadas[sig_llegada] <= t) {
            int pid = proceso_crear("peticion", "www", PETICION, padre, 2 + rnd(5), 256, 1, 1);
            PCB *p = proceso_buscar(pid);
            if (p) { p->llegada = t; pasar_a_listo((int)(p - g_procs), t); }
            sig_llegada++;
        }
        /* 2. Servicios bloqueados despiertan con cierta probabilidad */
        for (i = 0; i < g_nprocs; i++) {
            PCB *p = &g_procs[i];
            if (p->tipo == SERVICIO && p->estado == BLOQUEADO && rnd(100) < p->prob_despertar) {
                p->rafaga_restante = 1 + rnd(3);
                pasar_a_listo(i, t);
            }
        }
        /* 3. Cada nucleo: expropiar si termino la rafaga o el quantum, y elegir */
        for (c = 0; c < g_cfg.nucleos; c++) {
            int actual = corriendo[c], mejor = -1, mejor_prio = 0;
            if (actual >= 0) {
                PCB *p = &g_procs[actual];
                if (p->estado != EJECUCION) {
                    actual = -1;                         /* lo mataron (kill) */
                } else if (p->rafaga_restante == 0) {
                    if (p->tipo == SERVICIO) p->estado = BLOQUEADO;
                    else {
                        p->estado = TERMINADO;
                        p->fin = t;
                        memoria_liberar_proceso(p->pid);
                        if (p->tipo == PETICION) {
                            int resp = p->fin - p->llegada;
                            r->peticiones_atendidas++;
                            suma_resp += resp;
                            if (resp > r->resp_max_peticiones) r->resp_max_peticiones = resp;
                        }
                    }
                    actual = -1;
                } else if (p->quantum_usado >= g_cfg.quantum) {
                    pasar_a_listo(actual, t);            /* expropiacion Round Robin */
                    actual = -1;
                }
            }
            if (actual < 0) {
                for (i = 0; i < g_nprocs; i++) {
                    if (!elegible(&g_procs[i], c)) continue;
                    if (mejor < 0 || prioridad_efectiva(i, t) < mejor_prio) {
                        mejor = i;
                        mejor_prio = prioridad_efectiva(i, t);
                    }
                }
                if (mejor >= 0) {
                    g_procs[mejor].estado = EJECUCION;
                    g_procs[mejor].quantum_usado = 0;
                    g_procs[mejor].nucleo = c;
                    if (corriendo[c] != mejor) r->cambios_contexto++;
                }
                corriendo[c] = mejor;
            }
            /* 4. Ejecutar un tick en el nucleo */
            if (corriendo[c] >= 0) {
                PCB *p = &g_procs[corriendo[c]];
                int paginas;
                ocupado[c]++;
                p->ejecutado++;
                p->quantum_usado++;
                if (p->rafaga_restante > 0) p->rafaga_restante--;
                p->memoria_kb += p->fuga_kb_tick;
                paginas = p->memoria_kb / 64 + 1;
                /* localidad: casi siempre paginas recientes; la fuga toca paginas nuevas */
                if (p->fuga_kb_tick > 0) memoria_acceso(p->pid, paginas - 1);
                else memoria_acceso(p->pid, (p->ejecutado / 8 + rnd(3)) % paginas);
                /* los servicios criticos leen archivos: usan la cache de disco en RAM */
                if (p->critico && p->tipo == SERVICIO) memoria_cache_disco(rnd(48));
            }
        }
        /* 5. Estadisticas */
        for (i = 0; i < g_nprocs; i++) {
            if (g_procs[i].estado == LISTO) { g_procs[i].espera++; suma_carga++; }
            else if (g_procs[i].estado == EJECUCION) suma_carga++;
        }
    }

    for (c = 0; c < g_cfg.nucleos; c++) {
        r->uso_nucleo[c] = 100.0 * ocupado[c] / ticks;
        r->uso_cpu_total += r->uso_nucleo[c] / g_cfg.nucleos;
    }
    r->carga_promedio = (double)suma_carga / ticks;
    r->resp_prom_peticiones = r->peticiones_atendidas ? (double)suma_resp / r->peticiones_atendidas : 0;
}

void planificador_top(const ResultadoPlanif *r)
{
    int c, i;
    printf("\ntop - CPU total %.1f %% | carga promedio %.2f | cambios de contexto %d\n",
           r->uso_cpu_total, r->carga_promedio, r->cambios_contexto);
    for (c = 0; c < g_cfg.nucleos; c++) {
        int barras = (int)(r->uso_nucleo[c] / 5);
        printf("  Nucleo %d [", c);
        for (i = 0; i < 20; i++) putchar(i < barras ? '|' : ' ');
        printf("] %5.1f %%\n", r->uso_nucleo[c]);
    }
    printf("Peticiones atendidas %d/%d | respuesta promedio %.1f ticks | maxima %.0f ticks\n",
           r->peticiones_atendidas, r->peticiones_total, r->resp_prom_peticiones, r->resp_max_peticiones);
    printf("Procesos que mas CPU usaron:\n");
    {
        int usados[5] = { -1, -1, -1, -1, -1 }, k;
        for (k = 0; k < 5; k++) {
            int mejor = -1;
            for (i = 0; i < g_nprocs; i++) {
                int j, ya = 0;
                if (g_procs[i].tipo == PETICION || g_procs[i].estado == TERMINADO) continue;
                for (j = 0; j < k; j++) if (usados[j] == i) ya = 1;
                if (!ya && (mejor < 0 || g_procs[i].ejecutado > g_procs[mejor].ejecutado)) mejor = i;
            }
            if (mejor < 0) break;
            usados[k] = mejor;
            printf("  %5d %-18s nice %3d  %d ticks de CPU\n", g_procs[mejor].pid,
                   g_procs[mejor].nombre, g_procs[mejor].nice, g_procs[mejor].ejecutado);
        }
    }
}
