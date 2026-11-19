/*
 * concurrencia.c - Interbloqueo REAL con hilos de Windows y algoritmo del
 * banquero. Integrante 1.
 *
 * Escenario: el proceso "reporte" bloquea la tabla VENTAS y luego pide
 * INVENTARIO; el proceso "facturacion" hace lo contrario. Se cumplen las 4
 * condiciones de Coffman -> interbloqueo. Se DETECTA con un tiempo limite
 * de espera y se PREVIENE imponiendo un orden global de bloqueo.
 */
#include "simserver.h"

static HANDLE g_mx_ventas, g_mx_inventario;
static int g_con_orden;

typedef struct { const char *nombre; int invertido; int resultado; } ArgHilo;

static DWORD WINAPI hilo_transaccion(LPVOID arg)
{
    ArgHilo *a = (ArgHilo *)arg;
    HANDLE primero = g_mx_ventas, segundo = g_mx_inventario;
    const char *n1 = "VENTAS", *n2 = "INVENTARIO";

    if (a->invertido && !g_con_orden) {          /* sin orden: cada uno a su manera */
        primero = g_mx_inventario; segundo = g_mx_ventas;
        n1 = "INVENTARIO"; n2 = "VENTAS";
    }
    WaitForSingleObject(primero, INFINITE);
    printf("  [%s] bloqueo %s\n", a->nombre, n1);
    Sleep(200);                                   /* trabaja con la primera tabla */
    printf("  [%s] pide %s...\n", a->nombre, n2);
    if (WaitForSingleObject(segundo, 2000) == WAIT_TIMEOUT) {
        printf("  [%s] ESPERA > 2 s por %s -> INTERBLOQUEO DETECTADO, libera %s y aborta\n",
               a->nombre, n2, n1);
        a->resultado = 0;
        ReleaseMutex(primero);
        return 0;
    }
    printf("  [%s] obtuvo %s, completa la transaccion\n", a->nombre, n2);
    Sleep(100);
    ReleaseMutex(segundo);
    ReleaseMutex(primero);
    a->resultado = 1;
    return 0;
}

void concurrencia_demo_interbloqueo(int con_solucion)
{
    ArgHilo a = { "reporte", 0, 0 }, b = { "facturacion", 1, 0 };
    HANDLE h[2];
    DWORD t0 = GetTickCount();

    g_con_orden = con_solucion;
    g_mx_ventas = CreateMutexA(NULL, FALSE, NULL);
    g_mx_inventario = CreateMutexA(NULL, FALSE, NULL);

    printf("\n%s\n", con_solucion
        ? "Con PREVENCION: todos bloquean en el mismo orden (VENTAS -> INVENTARIO)"
        : "SIN prevencion: cada hilo bloquea las tablas en distinto orden");
    h[0] = CreateThread(NULL, 0, hilo_transaccion, &a, 0, NULL);
    h[1] = CreateThread(NULL, 0, hilo_transaccion, &b, 0, NULL);
    WaitForMultipleObjects(2, h, TRUE, INFINITE);

    printf("Resultado: reporte=%s, facturacion=%s (%lu ms)\n",
           a.resultado ? "OK" : "abortado", b.resultado ? "OK" : "abortado",
           (unsigned long)(GetTickCount() - t0));
    if (!con_solucion)
        printf("Condiciones de Coffman: exclusion mutua, retencion y espera, no expropiacion,\n"
               "espera circular. Se rompe la espera circular con 'deadlock solucion'.\n");
    metricas_registrar("Procesos", con_solucion ? "interbloqueo_con_orden_ok" : "interbloqueo_sin_orden_ok",
                       a.resultado + b.resultado, "transacciones", "deadlock");
    CloseHandle(h[0]); CloseHandle(h[1]);
    CloseHandle(g_mx_ventas); CloseHandle(g_mx_inventario);
}

/* Algoritmo del banquero: 5 procesos del servidor, 3 tipos de recurso. */
#define NP 5
#define NR 3
static int estado_seguro(int disp[NR], int asig[NP][NR], int nec[NP][NR], int sec[NP])
{
    int trabajo[NR], fin[NP] = { 0 }, k = 0, i, j, avanzo;
    memcpy(trabajo, disp, sizeof(trabajo));
    do {
        avanzo = 0;
        for (i = 0; i < NP; i++) {
            int puede = !fin[i];
            for (j = 0; j < NR && puede; j++) if (nec[i][j] > trabajo[j]) puede = 0;
            if (puede) {
                for (j = 0; j < NR; j++) trabajo[j] += asig[i][j];
                fin[i] = 1; sec[k++] = i; avanzo = 1;
            }
        }
    } while (avanzo);
    return k == NP;
}

void concurrencia_banquero(void)
{
    const char *proc[NP] = { "dbventas", "intranet", "smbd", "backup", "reporte" };
    const char *rec[NR] = { "conexiones_BD", "buffers_E/S", "hilos" };
    int maximo[NP][NR] = { {7,5,3}, {3,2,2}, {9,0,2}, {2,2,2}, {4,3,3} };
    int asig[NP][NR]   = { {0,1,0}, {2,0,0}, {3,0,2}, {2,1,1}, {0,0,2} };
    int disp[NR] = { 3, 3, 2 };
    int nec[NP][NR], sec[NP], i, j;

    for (i = 0; i < NP; i++) for (j = 0; j < NR; j++) nec[i][j] = maximo[i][j] - asig[i][j];

    printf("\nAlgoritmo del banquero (recursos: %s, %s, %s) disponibles = (%d,%d,%d)\n",
           rec[0], rec[1], rec[2], disp[0], disp[1], disp[2]);
    printf("%-10s  asignado  necesita\n", "proceso");
    for (i = 0; i < NP; i++)
        printf("%-10s  (%d,%d,%d)   (%d,%d,%d)\n", proc[i], asig[i][0], asig[i][1], asig[i][2],
               nec[i][0], nec[i][1], nec[i][2]);

    if (estado_seguro(disp, asig, nec, sec)) {
        printf("Estado SEGURO. Secuencia: ");
        for (i = 0; i < NP; i++) printf("%s%s", proc[sec[i]], i < NP - 1 ? " -> " : "\n");
    } else printf("Estado INSEGURO\n");

    /* Solicitud de "reporte": (3,3,0). Se simula y se evalua antes de concederla. */
    {
        int req[NR] = { 3, 3, 0 }, d2[NR], a2[NP][NR], n2[NP][NR];
        memcpy(d2, disp, sizeof(d2)); memcpy(a2, asig, sizeof(a2)); memcpy(n2, nec, sizeof(n2));
        for (j = 0; j < NR; j++) { d2[j] -= req[j]; a2[4][j] += req[j]; n2[4][j] -= req[j]; }
        printf("Solicitud de 'reporte' (3,3,0): %s\n",
               estado_seguro(d2, a2, n2, sec) ? "se concede (sigue seguro)"
                                              : "se DENIEGA: llevaria a un estado inseguro (posible interbloqueo)");
    }
}
