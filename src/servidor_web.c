/*
 * servidor_web.c - Intranet REAL (HTTP sobre Winsock) en localhost.
 * Integrante 3.
 *
 *   GET /         -> pagina de estado del servidor
 *   GET /ventas   -> lee data/ventas.csv (datos ficticios) y totaliza por region
 *
 * Se puede medir desde PowerShell con:
 *   Measure-Command { curl.exe -s http://localhost:8080/ventas }
 */
#include "simserver.h"

static SOCKET g_escucha = INVALID_SOCKET;
static HANDLE g_hilo = NULL;
static volatile LONG g_activo = 0;

static int reporte_ventas(char *html, int max)
{
    char linea[256];
    const char *regiones[5] = { "Lima", "Arequipa", "Cusco", "Junin", "Piura" };
    double total[5] = { 0 };
    int filas = 0, i, n;
    FILE *f = fopen("data/ventas.csv", "r");
    if (!f) return snprintf(html, max, "<p>No existe data/ventas.csv</p>");
    fgets(linea, sizeof(linea), f);                  /* cabecera */
    while (fgets(linea, sizeof(linea), f)) {
        char region[32];
        int id, cant;
        double precio;
        if (sscanf(linea, "%d,%*[^,],%31[^,],%*[^,],%d,%lf", &id, region, &cant, &precio) == 4) {
            for (i = 0; i < 5; i++) if (!strcmp(region, regiones[i])) total[i] += cant * precio;
            filas++;
        }
    }
    fclose(f);
    n = snprintf(html, max, "<h1>Ventas por region</h1><p>%d registros</p><table>", filas);
    for (i = 0; i < 5 && n < max; i++)
        n += snprintf(html + n, max - n, "<tr><td>%s</td><td>S/ %.2f</td></tr>", regiones[i], total[i]);
    if (n < max) n += snprintf(html + n, max - n, "</table>");
    return n;
}

static void atender(SOCKET c)
{
    char req[1024], cuerpo[4096], resp[4600];
    int n = recv(c, req, sizeof(req) - 1, 0), largo;
    FILE *log;
    char fecha[32];
    if (n <= 0) return;
    req[n] = 0;

    if (!strncmp(req, "GET /ventas", 11)) largo = reporte_ventas(cuerpo, sizeof(cuerpo));
    else largo = snprintf(cuerpo, sizeof(cuerpo),
        "<h1>Intranet - Distribuidora Andina (ficticia)</h1><p>Modo: %s</p>"
        "<p>Procesos: %d zombis | Puertos expuestos: %d | Cortafuegos: %s</p>"
        "<p><a href='/ventas'>Reporte de ventas</a></p>",
        g_cfg.modo, procesos_contar(ZOMBI), seguridad_puertos_expuestos(),
        g_firewall_activo ? "activo" : "inactivo");
    if (largo >= (int)sizeof(cuerpo)) largo = (int)sizeof(cuerpo) - 1;

    n = snprintf(resp, sizeof(resp),
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n"
        "Connection: close\r\n\r\n%s", largo, cuerpo);
    send(c, resp, n, 0);

    /* registro de acceso real (lo que llena el disco si no se rota) */
    fecha_actual(fecha, sizeof(fecha));
    log = fopen("logs/access.log", "a");
    if (log) { fprintf(log, "%s %.60s\n", fecha, strtok(req, "\r\n")); fclose(log); }
}

static DWORD WINAPI hilo_servidor(LPVOID arg)
{
    (void)arg;
    while (g_activo) {
        SOCKET c = accept(g_escucha, NULL, NULL);
        if (c == INVALID_SOCKET) continue;
        atender(c);
        shutdown(c, SD_SEND);
        closesocket(c);
    }
    return 0;
}

int web_iniciar(int puerto)
{
    WSADATA wsa;
    struct sockaddr_in dir;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;
    CreateDirectoryA("logs", NULL);
    g_escucha = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_escucha == INVALID_SOCKET) return 0;
    memset(&dir, 0, sizeof(dir));
    dir.sin_family = AF_INET;
    dir.sin_port = htons((u_short)puerto);
    dir.sin_addr.s_addr = htonl(INADDR_LOOPBACK);     /* solo localhost: nada expuesto a la red */
    if (bind(g_escucha, (struct sockaddr *)&dir, sizeof(dir)) != 0 || listen(g_escucha, 64) != 0) {
        closesocket(g_escucha);
        g_escucha = INVALID_SOCKET;
        return 0;
    }
    g_activo = 1;
    g_hilo = CreateThread(NULL, 0, hilo_servidor, NULL, 0, NULL);
    printf("[web] Intranet escuchando en http://localhost:%d\n", puerto);
    return 1;
}

void web_subir_prioridad(void)
{
    if (g_hilo) SetThreadPriority(g_hilo, THREAD_PRIORITY_ABOVE_NORMAL);
}

void web_detener(void)
{
    if (!g_activo) return;
    g_activo = 0;
    closesocket(g_escucha);                           /* desbloquea accept() */
    if (g_hilo) { WaitForSingleObject(g_hilo, 2000); CloseHandle(g_hilo); g_hilo = NULL; }
    WSACleanup();
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* Cliente de prueba: N peticiones GET /ventas medidas con QueryPerformanceCounter */
int web_benchmark(int peticiones, double *prom, double *maxi, double *p95)
{
    LARGE_INTEGER frec, t0, t1;
    double *tiempos, suma = 0;
    int i, ok = 0;
    struct sockaddr_in dir;
    const char *req = "GET /ventas HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
    char buf[4096];

    if (!g_activo || peticiones <= 0) return 0;
    tiempos = (double *)malloc(sizeof(double) * peticiones);
    if (!tiempos) return 0;
    QueryPerformanceFrequency(&frec);
    memset(&dir, 0, sizeof(dir));
    dir.sin_family = AF_INET;
    dir.sin_port = htons((u_short)g_cfg.puerto_web);
    dir.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    for (i = 0; i < peticiones; i++) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        QueryPerformanceCounter(&t0);
        if (connect(s, (struct sockaddr *)&dir, sizeof(dir)) == 0) {
            send(s, req, (int)strlen(req), 0);
            while (recv(s, buf, sizeof(buf), 0) > 0) { }
            QueryPerformanceCounter(&t1);
            tiempos[ok] = 1000.0 * (double)(t1.QuadPart - t0.QuadPart) / (double)frec.QuadPart;
            suma += tiempos[ok];
            ok++;
        }
        closesocket(s);
    }
    if (ok == 0) { free(tiempos); return 0; }
    qsort(tiempos, ok, sizeof(double), cmp_double);
    *prom = suma / ok;
    *maxi = tiempos[ok - 1];
    *p95 = tiempos[(int)(ok * 0.95) < ok ? (int)(ok * 0.95) : ok - 1];
    free(tiempos);
    return ok;
}
