/* procesos.c - Tabla de procesos (PCB), estados, kill, renice, afinidad, zombis.
 * Integrante 1. */
#include "simserver.h"

PCB g_procs[MAX_PROC];
int g_nprocs = 0;
static int g_siguiente_pid = 1;

const char *estado_str(EstadoProc e)
{
    static const char *n[] = { "NUEVO", "LISTO", "EJECUCION", "BLOQUEADO", "ZOMBI", "TERMINADO" };
    return n[e];
}

void procesos_init(void)
{
    memset(g_procs, 0, sizeof(g_procs));
    g_nprocs = 0;
    g_siguiente_pid = 1;
}

/* Reutiliza las entradas TERMINADO de la tabla (como hace el SO con los PCB). */
static PCB *slot_libre(void)
{
    int i;
    for (i = 0; i < g_nprocs; i++)
        if (g_procs[i].estado == TERMINADO) return &g_procs[i];
    if (g_nprocs < MAX_PROC) return &g_procs[g_nprocs++];
    return NULL;
}

int proceso_crear(const char *nombre, const char *usuario, TipoProc tipo, int ppid,
                  int rafaga, int memoria_kb, int critico, int necesario)
{
    PCB *p = slot_libre();
    if (!p) return -1;
    memset(p, 0, sizeof(*p));
    p->pid = g_siguiente_pid++;
    p->ppid = ppid;
    strncpy(p->nombre, nombre, sizeof(p->nombre) - 1);
    strncpy(p->usuario, usuario, sizeof(p->usuario) - 1);
    p->tipo = tipo;
    p->estado = (tipo == SERVICIO) ? BLOQUEADO : NUEVO;
    p->afinidad = -1;
    p->critico = critico;
    p->necesario = necesario;
    p->rafaga_restante = rafaga;
    p->memoria_kb = memoria_kb;
    p->nucleo = -1;
    return p->pid;
}

PCB *proceso_buscar(int pid)
{
    int i;
    for (i = 0; i < g_nprocs; i++)
        if (g_procs[i].pid == pid && g_procs[i].estado != TERMINADO) return &g_procs[i];
    return NULL;
}

PCB *proceso_buscar_nombre(const char *nombre)
{
    int i;
    for (i = 0; i < g_nprocs; i++)
        if (!strcmp(g_procs[i].nombre, nombre) && g_procs[i].estado != TERMINADO
            && g_procs[i].estado != ZOMBI) return &g_procs[i];
    return NULL;
}

/* Termina el proceso, libera su memoria y entrega sus hijos a init (pid 1). */
int proceso_kill(int pid)
{
    int i;
    PCB *p = proceso_buscar(pid);
    if (!p || pid == 1) return 0;
    p->estado = TERMINADO;
    p->nucleo = -1;
    memoria_liberar_proceso(pid);
    for (i = 0; i < g_nprocs; i++)
        if (g_procs[i].ppid == pid && g_procs[i].estado != TERMINADO) g_procs[i].ppid = 1;
    return 1;
}

int proceso_renice(int pid, int nice)
{
    PCB *p = proceso_buscar(pid);
    if (!p) return 0;
    if (nice < -20) nice = -20;
    if (nice > 19) nice = 19;
    p->nice = nice;
    return 1;
}

int proceso_afinidad(int pid, int nucleo)
{
    PCB *p = proceso_buscar(pid);
    if (!p || nucleo < -1 || nucleo >= g_cfg.nucleos) return 0;
    p->afinidad = nucleo;
    return 1;
}

/* Un zombi ya termino pero su padre no hizo wait(): solo ocupa una entrada
 * de la tabla. Recolectarlo = liberar esa entrada. */
int procesos_limpiar_zombis(void)
{
    int i, n = 0;
    for (i = 0; i < g_nprocs; i++)
        if (g_procs[i].estado == ZOMBI) { g_procs[i].estado = TERMINADO; n++; }
    return n;
}

int procesos_contar(EstadoProc e)
{
    int i, n = 0;
    for (i = 0; i < g_nprocs; i++) if (g_procs[i].estado == e) n++;
    if (e == TERMINADO) n += MAX_PROC - g_nprocs;   /* entradas libres */
    return n;
}

void procesos_ps(void)
{
    int i;
    printf("%5s %5s %-18s %-9s %-10s %5s %4s %8s %s\n",
           "PID", "PPID", "NOMBRE", "USUARIO", "ESTADO", "NICE", "CPU", "MEM(KB)", "NOTA");
    for (i = 0; i < g_nprocs; i++) {
        PCB *p = &g_procs[i];
        char cpu[8];
        const char *nota = "";
        if (p->estado == TERMINADO) continue;
        if (p->tipo == PETICION && p->estado != ZOMBI) continue;   /* no saturar la salida */
        if (p->afinidad < 0) strcpy(cpu, "*"); else snprintf(cpu, sizeof(cpu), "%d", p->afinidad);
        if (p->estado == ZOMBI) nota = "zombi (padre no hizo wait)";
        else if (p->rafaga_restante < 0 && p->tipo == TAREA) nota = "NO TERMINA";
        else if (p->ppid == 1 && p->tipo == TAREA) nota = "huerfano (adoptado por init)";
        else if (p->tipo == SERVICIO && !p->necesario) nota = "servicio innecesario";
        else if (p->critico) nota = "critico";
        printf("%5d %5d %-18s %-9s %-10s %5d %4s %8d %s\n", p->pid, p->ppid, p->nombre,
               p->usuario, estado_str(p->estado), p->nice, cpu, p->memoria_kb, nota);
    }
}
