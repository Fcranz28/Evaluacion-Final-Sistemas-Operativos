/* usuarios.c - Cuentas, grupos y permisos rwx (modelo Unix). Integrante 3.
 * Todos los nombres son ficticios. */
#include "simserver.h"

Usuario g_usuarios[MAX_USUARIOS];
int g_nusuarios = 0;

void usuarios_init(void)
{
    memset(g_usuarios, 0, sizeof(g_usuarios));
    g_nusuarios = 0;
}

int usuario_crear(const char *nombre, const char *grupo, const char *extra, int admin, int compartida)
{
    Usuario *u;
    if (g_nusuarios >= MAX_USUARIOS) return 0;
    u = &g_usuarios[g_nusuarios];
    memset(u, 0, sizeof(*u));
    strncpy(u->nombre, nombre, sizeof(u->nombre) - 1);
    strncpy(u->grupo, grupo, sizeof(u->grupo) - 1);
    if (extra) strncpy(u->grupos_extra, extra, sizeof(u->grupos_extra) - 1);
    u->uid = 1000 + g_nusuarios;
    u->admin = admin;
    u->compartida = compartida;
    u->activa = 1;
    g_nusuarios++;
    return 1;
}

Usuario *usuario_buscar(const char *nombre)
{
    int i;
    for (i = 0; i < g_nusuarios; i++)
        if (!strcmp(g_usuarios[i].nombre, nombre)) return &g_usuarios[i];
    return NULL;
}

static int en_grupo(const Usuario *u, const char *grupo)
{
    char copia[48], *tok;
    if (!strcmp(u->grupo, grupo)) return 1;
    strcpy(copia, u->grupos_extra);
    for (tok = strtok(copia, ","); tok; tok = strtok(NULL, ","))
        if (!strcmp(tok, grupo)) return 1;
    return 0;
}

void usuarios_listar(void)
{
    int i;
    printf("%-10s %5s %-10s %-20s %-6s %-11s %s\n", "USUARIO", "UID", "GRUPO", "GRUPOS EXTRA", "ADMIN", "COMPARTIDA", "ESTADO");
    for (i = 0; i < g_nusuarios; i++) {
        Usuario *u = &g_usuarios[i];
        printf("%-10s %5d %-10s %-20s %-6s %-11s %s\n", u->nombre, u->uid, u->grupo, u->grupos_extra,
               u->admin ? "SI" : "no", u->compartida ? "SI" : "no", u->activa ? "activa" : "bloqueada");
    }
    printf("Administradores: %d | cuentas compartidas activas: %d | archivos con escritura para todos: %d\n",
           usuarios_contar_admins(), usuarios_contar_compartidas(), permisos_criticos());
}

int usuarios_contar_admins(void)
{
    int i, n = 0;
    for (i = 0; i < g_nusuarios; i++) if (g_usuarios[i].activa && g_usuarios[i].admin) n++;
    return n;
}

int usuarios_contar_compartidas(void)
{
    int i, n = 0;
    for (i = 0; i < g_nusuarios; i++) if (g_usuarios[i].activa && g_usuarios[i].compartida) n++;
    return n;
}

int permisos_criticos(void)
{
    int i, n = 0;
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && (g_archivos[i].permisos & 0002)) n++;
    return n;
}

int permiso_chmod(const char *ruta, int permisos)
{
    int i, n = 0;
    /* Acepta archivo exacto o carpeta (todo lo que empieza con la ruta) */
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && !strncmp(g_archivos[i].ruta, ruta, strlen(ruta))) {
            g_archivos[i].permisos = permisos;
            n++;
        }
    return n;
}

int permiso_chown(const char *ruta, const char *dueno, const char *grupo)
{
    int i, n = 0;
    for (i = 0; i < g_narchivos; i++)
        if (g_archivos[i].existe && !strncmp(g_archivos[i].ruta, ruta, strlen(ruta))) {
            strncpy(g_archivos[i].dueno, dueno, 15);
            strncpy(g_archivos[i].grupo, grupo, 15);
            n++;
        }
    return n;
}

int puede_acceder(const char *usuario, const char *ruta, char modo)
{
    Usuario *u = usuario_buscar(usuario);
    Archivo *a = archivo_buscar(ruta);
    int bit = (modo == 'w') ? 2 : 4;
    if (!u || !a || !u->activa) return 0;
    if (u->admin) return 1;                                  /* root lo puede todo */
    if (!strcmp(a->dueno, u->nombre)) return (a->permisos >> 6) & bit ? 1 : 0;
    if (en_grupo(u, a->grupo))        return (a->permisos >> 3) & bit ? 1 : 0;
    return a->permisos & bit ? 1 : 0;
}
