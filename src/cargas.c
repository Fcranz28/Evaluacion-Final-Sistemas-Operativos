/*
 * cargas.c - Carga REAL sobre Windows que reproduce el "proceso desbocado"
 * del caso: hilos que consumen CPU al 100 % y una fuga de memoria.
 * Se ve en el Administrador de tareas / Monitor de recursos.
 * Limites de seguridad: maximo 8 hilos y 512 MB. Compartido.
 */
#include "simserver.h"

#define MAX_HILOS 8

static HANDLE g_hilos[MAX_HILOS];
static int g_nhilos = 0;
static volatile LONG g_correr = 0;
static char *g_fuga = NULL;

static DWORD WINAPI hilo_desbocado(LPVOID arg)
{
    volatile unsigned long x = (unsigned long)(size_t)arg;
    while (g_correr) x = x * 1664525UL + 1013904223UL;   /* bucle que nunca termina */
    return 0;
}

void cargas_iniciar(int hilos, int mem_mb)
{
    int i;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    if (hilos <= 0) hilos = (int)si.dwNumberOfProcessors;     /* 0 = todos los nucleos */
    if (hilos > MAX_HILOS) hilos = MAX_HILOS;
    if (mem_mb > 512) mem_mb = 512;

    g_correr = 1;
    for (i = 0; i < hilos; i++) {
        g_hilos[i] = CreateThread(NULL, 0, hilo_desbocado, (LPVOID)(size_t)(i + 1), 0, NULL);
        if (g_hilos[i]) g_nhilos++;
    }
    if (mem_mb > 0) {
        size_t bytes = (size_t)mem_mb * 1024 * 1024, k;
        g_fuga = (char *)malloc(bytes);
        if (g_fuga) for (k = 0; k < bytes; k += 4096) g_fuga[k] = 1;   /* tocar cada pagina */
    }
    printf("[carga real] %d hilos de CPU y %d MB de memoria retenida (proceso 'reporte_ventas')\n",
           g_nhilos, g_fuga ? mem_mb : 0);
}

void cargas_bajar_prioridad(void)
{
    int i;
    for (i = 0; i < g_nhilos; i++) SetThreadPriority(g_hilos[i], THREAD_PRIORITY_IDLE);
}

void cargas_detener(void)
{
    int i;
    if (!g_correr && !g_fuga) return;
    g_correr = 0;
    for (i = 0; i < g_nhilos; i++) { WaitForSingleObject(g_hilos[i], 2000); CloseHandle(g_hilos[i]); }
    g_nhilos = 0;
    free(g_fuga);
    g_fuga = NULL;
}

int cargas_activas(void) { return g_correr ? g_nhilos : 0; }
