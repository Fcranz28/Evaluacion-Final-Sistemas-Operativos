/*
 * seguridad.c - Servicios y puertos, cortafuegos (estilo ufw), actualizaciones,
 * antimalware con la firma de prueba EICAR (simulada, no se escribe en disco)
 * e inventario de licencias. Integrante 3.
 */
#include "simserver.h"

Servicio g_servicios[MAX_SERVICIOS];
int g_nservicios = 0;
int g_firewall_activo = 0;

static Software g_software[MAX_SOFTWARE];
static int g_nsoftware = 0;

static void servicio(const char *n, int puerto, int necesario, const char *ver, const char *ver_disp)
{
    Servicio *s = &g_servicios[g_nservicios++];
    memset(s, 0, sizeof(*s));
    strncpy(s->nombre, n, sizeof(s->nombre) - 1);
    s->puerto = puerto;
    s->activo = 1;
    s->necesario = necesario;
    strncpy(s->version, ver, sizeof(s->version) - 1);
    strncpy(s->version_disponible, ver_disp, sizeof(s->version_disponible) - 1);
}

static void software(const char *n, const char *lic, const char *origen, int legitimo)
{
    Software *s = &g_software[g_nsoftware++];
    strncpy(s->nombre, n, sizeof(s->nombre) - 1);
    strncpy(s->licencia, lic, sizeof(s->licencia) - 1);
    strncpy(s->origen, origen, sizeof(s->origen) - 1);
    s->legitimo = legitimo;
    s->instalado = 1;
}

void seguridad_init(void)
{
    g_nservicios = 0;
    g_nsoftware = 0;
    g_firewall_activo = 0;
    /* nombre = nombre del proceso que lo atiende */
    servicio("sshd",     22,   1, "8.2",    "9.6");
    servicio("ftpd",     21,   0, "3.0.3",  "3.0.5");
    servicio("telnetd",  23,   0, "0.17",   "0.17");
    servicio("intranet", 8080, 1, "1.0",    "1.0");
    servicio("smbd",     445,  1, "4.11",   "4.19");
    servicio("dbventas", 3306, 1, "8.0.20", "8.0.40");
    servicio("cupsd",    631,  0, "2.3",    "2.4");
    servicio("rdpd",     3389, 0, "0.9",    "0.10");

    software("MariaDB",             "GPL v2",         "repositorio oficial", 1);
    software("Samba",               "GPL v3",         "repositorio oficial", 1);
    software("7-Zip",               "LGPL",           "sitio oficial",       1);
    software("Office 2019 (crack)", "sin licencia",   "descarga desconocida", 0);
    software("WinRAR",              "trial vencido",  "sitio oficial",       0);
    software("Toolbar Gratis",      "desconocida",    "origen desconocido",  0);
}

static int expuesto(const Servicio *s)
{
    return s->activo && (!g_firewall_activo || s->permitido_fw);
}

void seguridad_ss(void)
{
    int i;
    printf("Cortafuegos: %s\n", g_firewall_activo ? "ACTIVO (denegar por defecto)" : "INACTIVO");
    printf("%-10s %6s %-8s %-10s %-12s %s\n", "SERVICIO", "PUERTO", "ESTADO", "EXPUESTO", "VERSION", "NOTA");
    for (i = 0; i < g_nservicios; i++) {
        Servicio *s = &g_servicios[i];
        if (!s->activo) continue;
        printf("%-10s %6d %-8s %-10s %-12s %s%s\n", s->nombre, s->puerto, "LISTEN",
               expuesto(s) ? "SI" : "no", s->version,
               s->necesario ? "" : "nadie lo usa ",
               strcmp(s->version, s->version_disponible) ? "(actualizacion pendiente)" : "");
    }
}

void seguridad_ufw(const char *accion, int puerto)
{
    int i;
    if (!strcmp(accion, "enable"))       { g_firewall_activo = 1; printf("Cortafuegos activado\n"); }
    else if (!strcmp(accion, "disable")) { g_firewall_activo = 0; printf("Cortafuegos desactivado\n"); }
    else if (!strcmp(accion, "allow") || !strcmp(accion, "deny")) {
        for (i = 0; i < g_nservicios; i++)
            if (g_servicios[i].puerto == puerto) {
                g_servicios[i].permitido_fw = !strcmp(accion, "allow");
                printf("Regla: %s %d (%s)\n", accion, puerto, g_servicios[i].nombre);
                return;
            }
        printf("No hay servicio en el puerto %d\n", puerto);
    } else {
        printf("Estado: %s\n", g_firewall_activo ? "activo" : "inactivo");
        for (i = 0; i < g_nservicios; i++)
            if (g_servicios[i].permitido_fw) printf("  ALLOW %d (%s)\n", g_servicios[i].puerto, g_servicios[i].nombre);
    }
}

int seguridad_detener_servicio(const char *nombre)
{
    int i;
    for (i = 0; i < g_nservicios; i++)
        if (!strcmp(g_servicios[i].nombre, nombre)) {
            PCB *p = proceso_buscar_nombre(nombre);
            g_servicios[i].activo = 0;
            if (p) proceso_kill(p->pid);
            return 1;
        }
    return 0;
}

int seguridad_actualizar(void)
{
    int i, n = 0;
    for (i = 0; i < g_nservicios; i++)
        if (g_servicios[i].activo && strcmp(g_servicios[i].version, g_servicios[i].version_disponible)) {
            printf("  %s %s -> %s\n", g_servicios[i].nombre, g_servicios[i].version, g_servicios[i].version_disponible);
            strcpy(g_servicios[i].version, g_servicios[i].version_disponible);
            n++;
        }
    return n;
}

int seguridad_actualizaciones_pendientes(void)
{
    int i, n = 0;
    for (i = 0; i < g_nservicios; i++)
        if (g_servicios[i].activo && strcmp(g_servicios[i].version, g_servicios[i].version_disponible)) n++;
    return n;
}

int seguridad_puertos_expuestos(void)
{
    int i, n = 0;
    for (i = 0; i < g_nservicios; i++) if (expuesto(&g_servicios[i])) n++;
    return n;
}

/* Busca la firma de prueba EICAR (archivo inofensivo, estandar de la industria). */
int seguridad_escanear(void)
{
    int i, n = 0;
    for (i = 0; i < g_narchivos; i++) {
        Archivo *a = &g_archivos[i];
        if (a->existe && a->eicar) {
            char nueva[96];
            const char *base = strrchr(a->ruta, '/');
            snprintf(nueva, sizeof(nueva), "/cuarentena%s", base ? base : a->ruta);
            printf("  DETECTADO EICAR-Test-File en %s -> %s (permisos 000)\n", a->ruta, nueva);
            strcpy(a->ruta, nueva);
            a->permisos = 0;
            a->eicar = 0;
            n++;
        }
    }
    return n;
}

void seguridad_licencias(void)
{
    int i;
    printf("%-22s %-15s %-22s %s\n", "SOFTWARE", "LICENCIA", "ORIGEN", "ESTADO");
    for (i = 0; i < g_nsoftware; i++) {
        Software *s = &g_software[i];
        if (!s->instalado) continue;
        printf("%-22s %-15s %-22s %s\n", s->nombre, s->licencia, s->origen, s->legitimo ? "OK" : "RIESGO LEGAL");
    }
}

int seguridad_software_ilegitimo(void)
{
    int i, n = 0;
    for (i = 0; i < g_nsoftware; i++) if (g_software[i].instalado && !g_software[i].legitimo) n++;
    return n;
}

/* Desinstala lo ilegitimo y lo sustituye por alternativas libres. */
int seguridad_reemplazar_software(void)
{
    int i, n = 0, total = g_nsoftware;
    for (i = 0; i < total; i++)
        if (g_software[i].instalado && !g_software[i].legitimo) {
            printf("  desinstalar %s\n", g_software[i].nombre);
            g_software[i].instalado = 0;
            n++;
        }
    if (g_nsoftware < MAX_SOFTWARE) software("LibreOffice", "MPL 2.0", "sitio oficial", 1);
    {
        Archivo *a = archivo_buscar("/opt/programas/office_2019_crack.exe");
        if (a) a->existe = 0;
        a = archivo_buscar("/opt/programas/winrar_trial.exe");
        if (a) a->existe = 0;
    }
    return n;
}
