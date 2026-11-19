/*
 * escenario.c - Construye la situacion problematica del caso y aplica las
 * decisiones de optimizacion (las mismas filas de la matriz de decisiones).
 * Compartido por los 3 integrantes.
 */
#include "simserver.h"

/* Crea data/ventas.csv con datos FICTICIOS (si no existe) */
static void crear_datos_ficticios(void)
{
    const char *regiones[5] = { "Lima", "Arequipa", "Cusco", "Junin", "Piura" };
    const char *productos[6] = { "Arroz 50kg", "Aceite 1L", "Azucar 50kg", "Fideos 5kg", "Leche caja", "Atun lata" };
    FILE *f;
    int i;
    CreateDirectoryA("data", NULL);
    f = fopen("data/ventas.csv", "r");
    if (f) { fclose(f); return; }
    f = fopen("data/ventas.csv", "w");
    if (!f) return;
    rnd_semilla(2024);
    fprintf(f, "id,fecha,region,producto,cantidad,precio\n");
    for (i = 1; i <= 5000; i++)
        fprintf(f, "%d,2026-%02d-%02d,%s,%s,%d,%.2f\n", i, 1 + rnd(12), 1 + rnd(28),
                regiones[rnd(5)], productos[rnd(6)], 1 + rnd(40), 5.0 + rnd(20000) / 100.0);
    fclose(f);
    f = fopen("data/clientes.csv", "w");
    if (f) {
        fprintf(f, "id,razon_social,ruc\n");
        for (i = 1; i <= 300; i++) fprintf(f, "%d,Cliente Ficticio %03d SAC,20%09d\n", i, i, 100000000 + i);
        fclose(f);
    }
}

static int servicio_proc(const char *n, int prob, int mem, int critico, int necesario)
{
    int pid = proceso_crear(n, "root", SERVICIO, 1, 0, mem, critico, necesario);
    PCB *p = proceso_buscar(pid);
    if (p) p->prob_despertar = prob;
    return pid;
}

void escenario_inicial(void)
{
    int pid_intranet, pid_cron, i;
    PCB *p;

    procesos_init();
    memoria_init();
    disco_init();
    usuarios_init();
    seguridad_init();
    crear_datos_ficticios();
    rnd_semilla((unsigned)g_cfg.semilla);

    /* --- Procesos y servicios --- */
    proceso_crear("init", "root", SERVICIO, 0, 0, 512, 1, 1);
    servicio_proc("sshd",     3,  1024, 0, 1);
    servicio_proc("ftpd",     12, 2048, 0, 0);
    servicio_proc("telnetd",  6,  1024, 0, 0);
    pid_intranet = servicio_proc("intranet", 20, 4096, 1, 1);
    servicio_proc("smbd",     20, 4096, 1, 1);
    servicio_proc("dbventas", 30, 8192, 1, 1);
    servicio_proc("cupsd",    10, 2048, 0, 0);
    servicio_proc("rdpd",     8,  2048, 0, 0);
    servicio_proc("toolbar_update", 25, 3072, 0, 0);   /* software de origen desconocido */

    /* Proceso padre ya terminado -> sus hijos quedan huerfanos (adoptados por init) */
    pid_cron = proceso_crear("cron_reporte", "admin", TAREA, 1, 0, 0, 0, 1);
    for (i = 0; i < 2; i++) {
        int pid = proceso_crear("reporte_ventas", "admin", TAREA, pid_cron, -1, 6144, 0, 1);
        p = proceso_buscar(pid);
        if (p) { p->estado = LISTO; p->fuga_kb_tick = 16; }   /* no termina y pierde memoria */
    }
    proceso_kill(pid_cron);

    /* Hijos que terminaron pero la intranet nunca hizo wait() -> zombis */
    for (i = 0; i < 4; i++) {
        int pid = proceso_crear("intranet_hijo", "www", TAREA, pid_intranet, 0, 0, 0, 1);
        p = proceso_buscar(pid);
        if (p) p->estado = ZOMBI;
    }

    /* --- Sistema de archivos al ~95 % --- */
    archivo_crear("/usr/sistema",                     "root",    "root",     0755, 350L * 1024, ARCH_PROGRAMA);
    archivo_crear("/var/log/syslog",                  "root",    "adm",      0666, 500L * 1024, ARCH_LOG);
    archivo_crear("/var/log/intranet/access.log",     "www",     "www",      0666, 400L * 1024, ARCH_LOG);
    archivo_crear("/var/log/dbventas/consultas.log",  "mysql",   "mysql",    0666, 250L * 1024, ARCH_LOG);
    for (i = 1; i <= 8; i++) {
        char ruta[64];
        snprintf(ruta, sizeof(ruta), "/tmp/export_%02d.tmp", i);
        archivo_crear(ruta, "admin", "admin", 0777, 25L * 1024, ARCH_TMP);
    }
    archivo_crear("/var/lib/dbventas/ventas.db",       "mysql",   "mysql",    0777,  20L * 1024, ARCH_DATOS);
    archivo_crear("/srv/compartido/ventas/clientes.db","admin",   "admin",    0777,  90L * 1024, ARCH_DATOS);
    archivo_crear("/srv/compartido/rrhh/planilla.xlsx","admin",   "admin",    0777,  15L * 1024, ARCH_DATOS);
    archivo_crear("/srv/compartido/gerencia/estados.pdf","admin", "admin",    0777,  10L * 1024, ARCH_DATOS);
    archivo_crear("/srv/www/intranet",                 "www",     "www",      0777,  30L * 1024, ARCH_DATOS);
    archivo_crear("/opt/programas/office_2019_crack.exe","admin", "admin",    0777,  75L * 1024, ARCH_PROGRAMA);
    archivo_crear("/opt/programas/winrar_trial.exe",   "admin",   "admin",    0777,   5L * 1024, ARCH_PROGRAMA);
    archivo_crear("/opt/programas/descargas/toolbar_setup.exe", "admin", "admin", 0777, 5L * 1024, ARCH_PROGRAMA);
    {
        Archivo *a = archivo_buscar("/opt/programas/descargas/toolbar_setup.exe");
        if (a) a->eicar = 1;              /* firma de prueba EICAR (inofensiva) */
    }

    /* --- Usuarios (ficticios) --- */
    usuario_crear("admin",    "sistemas",  "",         1, 1);   /* la usan todos */
    usuario_crear("ventas",   "ventas",    "",         0, 1);   /* cuenta compartida */
    usuario_crear("invitado", "invitados", "",         0, 1);
    usuario_crear("sysadmin", "sistemas",  "",         1, 0);
    usuario_crear("jperez",   "ventas",    "",         1, 0);
    usuario_crear("cflores",  "ventas",    "",         1, 0);
    usuario_crear("mquispe",  "logistica", "",         1, 0);
    usuario_crear("avargas",  "logistica", "",         0, 0);
    usuario_crear("lrojas",   "gerencia",  "",         1, 0);
    usuario_crear("rhuaman",  "rrhh",      "",         0, 0);

    printf("[escenario] Estado inicial cargado: CPU saturada, RAM con fuga, disco ~95 %%,\n"
           "            permisos 777, cuentas compartidas, puertos abiertos, sin cortafuegos.\n");
}

void decision_log(int numero, const char *texto)
{
    char fecha[32];
    FILE *f;
    fecha_actual(fecha, sizeof(fecha));
    printf("\n[D%d] %s\n", numero, texto);
    CreateDirectoryA("resultados", NULL);
    f = fopen("resultados/decisiones.log", "a");
    if (f) { fprintf(f, "%s,D%d,%s\n", fecha, numero, texto); fclose(f); }
}

void escenario_optimizar(void)
{
    PCB *p;
    int i;

    printf("\n================ APLICANDO DECISIONES ================\n");

    decision_log(1, "Respaldo previo de data/ antes de cualquier cambio");
    backup_ejecutar();

    decision_log(2, "Finalizar procesos que no terminan, recolectar zombis y quitar software desconocido");
    while ((p = proceso_buscar_nombre("reporte_ventas")) != NULL) proceso_kill(p->pid);
    if ((p = proceso_buscar_nombre("toolbar_update")) != NULL) proceso_kill(p->pid);
    printf("  zombis recolectados: %d\n", procesos_limpiar_zombis());
    cargas_detener();                               /* carga real de Windows */

    decision_log(3, "Prioridad: dbventas nice -10 en nucleo 0, intranet nice -5 (y prioridad real del hilo web)");
    if ((p = proceso_buscar_nombre("dbventas")) != NULL) { proceso_renice(p->pid, -10); proceso_afinidad(p->pid, 0); }
    if ((p = proceso_buscar_nombre("intranet")) != NULL) proceso_renice(p->pid, -5);
    if ((p = proceso_buscar_nombre("smbd")) != NULL) proceso_renice(p->pid, -5);
    web_subir_prioridad();

    decision_log(4, "Memoria virtual: swappiness 60 -> 10 y reemplazo FIFO -> LRU");
    g_cfg.swappiness = 10;
    strcpy(g_cfg.reemplazo, "lru");

    decision_log(5, "Almacenamiento: rotar logs (max 10 MB), borrar temporales, cuotas");
    g_cfg.log_max_kb = 10240;
    printf("  logs: %ld KB liberados\n", disco_logrotate());
    printf("  temporales: %ld KB liberados\n", disco_limpiar_tmp());

    decision_log(6, "Minimo privilegio: bloquear cuentas compartidas, un solo admin, carpetas 770 por grupo");
    for (i = 0; i < g_nusuarios; i++) {
        if (g_usuarios[i].compartida) g_usuarios[i].activa = 0;
        if (strcmp(g_usuarios[i].nombre, "sysadmin")) g_usuarios[i].admin = 0;
    }
    {
        Usuario *u = usuario_buscar("lrojas");
        if (u) strcpy(u->grupos_extra, "ventas");    /* gerencia puede consultar ventas */
    }
    permiso_chown("/srv/compartido/ventas",   "jperez",  "ventas");
    permiso_chown("/srv/compartido/rrhh",     "rhuaman", "rrhh");
    permiso_chown("/srv/compartido/gerencia", "lrojas",  "gerencia");
    permiso_chown("/var/lib/dbventas",        "mysql",   "mysql");
    permiso_chmod("/srv/compartido", 0770);
    permiso_chmod("/var/lib/dbventas", 0660);
    permiso_chmod("/srv/www", 0755);
    permiso_chmod("/var/log", 0640);
    permiso_chmod("/opt/programas", 0755);

    decision_log(7, "Red: detener ftpd, telnetd, cupsd, rdpd; cortafuegos denegar por defecto; actualizar");
    seguridad_detener_servicio("ftpd");
    seguridad_detener_servicio("telnetd");
    seguridad_detener_servicio("cupsd");
    seguridad_detener_servicio("rdpd");
    seguridad_ufw("allow", 22);
    seguridad_ufw("allow", 8080);
    seguridad_ufw("allow", 445);
    seguridad_ufw("enable", 0);
    printf("  actualizaciones aplicadas: %d\n", seguridad_actualizar());

    decision_log(8, "Antimalware y licencias: cuarentena EICAR y reemplazo por software libre");
    printf("  amenazas en cuarentena: %d\n", seguridad_escanear());
    printf("  programas sin licencia desinstalados: %d\n", seguridad_reemplazar_software());

    printf("================ DECISIONES APLICADAS ================\n");
}
