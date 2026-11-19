/* consola.c - Consola de administracion con comandos estilo Linux. Integrante 1. */
#include "simserver.h"

static ResultadoPlanif g_ultimo;
static int g_hay_simulacion = 0;

static void ayuda(void)
{
    printf(
    "\n--- Procesos y CPU ---------------------------------------------\n"
    "  ps                        lista procesos (estado, nice, afinidad, memoria)\n"
    "  simular [ticks]           ejecuta el planificador sobre los nucleos\n"
    "  top                       resultado de la ultima simulacion\n"
    "  kill <pid>                termina un proceso\n"
    "  renice <nice> <pid>       cambia la prioridad (-20..19)\n"
    "  afinidad <pid> <nucleo>   fija un proceso a un nucleo (-1 = cualquiera)\n"
    "  zombis                    recolecta procesos zombi\n"
    "  deadlock [solucion]       demo real de interbloqueo con hilos\n"
    "  banquero                  algoritmo del banquero (prevencion)\n"
    "--- Memoria -----------------------------------------------------\n"
    "  free                      RAM, cache y swap\n"
    "  topmem                    procesos que mas memoria usan\n"
    "  swappiness <0-100>        ajusta swappiness\n"
    "  reemplazo <fifo|lru>      algoritmo de reemplazo de paginas\n"
    "--- Disco y E/S -------------------------------------------------\n"
    "  df | du | ls [ruta]       ocupacion y archivos\n"
    "  iostat [ops]              mide E/S simulada (latencia)\n"
    "  dma                       compara E/S por interrupciones vs DMA\n"
    "  logrotate | limpiar_tmp   depuracion segura (pide respaldo previo)\n"
    "--- Usuarios y permisos -----------------------------------------\n"
    "  usuarios                  cuentas, grupos, admins, compartidas\n"
    "  chmod <octal> <ruta>      cambia permisos\n"
    "  chown <dueno> <grupo> <ruta>\n"
    "  acceso <usuario> <ruta> <r|w>  prueba si un usuario puede acceder\n"
    "--- Seguridad ---------------------------------------------------\n"
    "  ss                        puertos en escucha\n"
    "  ufw <status|enable|disable|allow N|deny N>\n"
    "  detener <servicio>        deshabilita un servicio\n"
    "  actualizar                aplica actualizaciones pendientes\n"
    "  escanear                  antimalware (firma de prueba EICAR)\n"
    "  licencias                 inventario de software y licencias\n"
    "  backup                    copia real de data/ con CRC32\n"
    "--- Medicion ----------------------------------------------------\n"
    "  real                      metricas REALES de Windows (CPU/RAM/disco)\n"
    "  bench                     bateria completa -> CSV en resultados/\n"
    "  optimizar                 aplica todas las decisiones del equipo\n"
    "  config | ayuda | salir\n\n");
}

void consola_ejecutar(void)
{
    char linea[256];
    printf("\nEscribe 'ayuda' para ver los comandos. Intranet en http://localhost:%d\n", g_cfg.puerto_web);
    for (;;) {
        char cmd[32] = "", a1[96] = "", a2[96] = "", a3[96] = "";
        printf("simserver[%s]# ", g_cfg.modo);
        fflush(stdout);
        if (!fgets(linea, sizeof(linea), stdin)) break;
        if ((unsigned char)linea[0] == 0xEF && (unsigned char)linea[1] == 0xBB && (unsigned char)linea[2] == 0xBF)
            memmove(linea, linea + 3, strlen(linea + 3) + 1);   /* quitar BOM UTF-8 */
        if (sscanf(linea, "%31s %95s %95s %95s", cmd, a1, a2, a3) < 1) continue;

        if (!strcmp(cmd, "salir") || !strcmp(cmd, "exit")) break;
        else if (!strcmp(cmd, "ayuda") || !strcmp(cmd, "help")) ayuda();
        else if (!strcmp(cmd, "config")) config_mostrar();
        /* procesos */
        else if (!strcmp(cmd, "ps")) procesos_ps();
        else if (!strcmp(cmd, "simular")) {
            int t = a1[0] ? atoi(a1) : g_cfg.ticks_simulacion;
            planificador_simular(t, &g_ultimo);
            g_hay_simulacion = 1;
            planificador_top(&g_ultimo);
        }
        else if (!strcmp(cmd, "top")) {
            if (g_hay_simulacion) planificador_top(&g_ultimo);
            else printf("Primero ejecuta 'simular'.\n");
        }
        else if (!strcmp(cmd, "kill"))     printf(proceso_kill(atoi(a1)) ? "OK\n" : "No existe ese pid\n");
        else if (!strcmp(cmd, "renice"))   printf(proceso_renice(atoi(a2), atoi(a1)) ? "OK\n" : "Error\n");
        else if (!strcmp(cmd, "afinidad")) printf(proceso_afinidad(atoi(a1), atoi(a2)) ? "OK\n" : "Error\n");
        else if (!strcmp(cmd, "zombis"))   printf("Zombis recolectados: %d\n", procesos_limpiar_zombis());
        else if (!strcmp(cmd, "deadlock")) concurrencia_demo_interbloqueo(!strcmp(a1, "solucion"));
        else if (!strcmp(cmd, "banquero")) concurrencia_banquero();
        /* memoria */
        else if (!strcmp(cmd, "free"))   memoria_free();
        else if (!strcmp(cmd, "topmem")) memoria_top_procesos(10);
        else if (!strcmp(cmd, "swappiness")) { g_cfg.swappiness = atoi(a1); printf("swappiness=%d\n", g_cfg.swappiness); }
        else if (!strcmp(cmd, "reemplazo"))  { strncpy(g_cfg.reemplazo, a1, 7); printf("reemplazo=%s\n", g_cfg.reemplazo); }
        /* disco */
        else if (!strcmp(cmd, "df")) disco_df();
        else if (!strcmp(cmd, "du")) disco_du();
        else if (!strcmp(cmd, "ls")) disco_ls(a1);
        else if (!strcmp(cmd, "iostat")) { EstadoDisco e; disco_iostat(a1[0] ? atoi(a1) : 500, &e); }
        else if (!strcmp(cmd, "dma")) disco_demo_dma();
        else if (!strcmp(cmd, "logrotate"))   printf("Liberados %ld KB\n", disco_logrotate());
        else if (!strcmp(cmd, "limpiar_tmp")) printf("Liberados %ld KB\n", disco_limpiar_tmp());
        /* usuarios */
        else if (!strcmp(cmd, "usuarios")) usuarios_listar();
        else if (!strcmp(cmd, "chmod")) printf(permiso_chmod(a2, (int)strtol(a1, NULL, 8)) ? "OK\n" : "No existe la ruta\n");
        else if (!strcmp(cmd, "chown")) printf(permiso_chown(a3, a1, a2) ? "OK\n" : "No existe la ruta\n");
        else if (!strcmp(cmd, "acceso"))
            printf("%s %s acceder a %s (%s)\n", a1, puede_acceder(a1, a2, a3[0]) ? "PUEDE" : "NO puede", a2, a3);
        /* seguridad */
        else if (!strcmp(cmd, "ss")) seguridad_ss();
        else if (!strcmp(cmd, "ufw")) seguridad_ufw(a1, atoi(a2));
        else if (!strcmp(cmd, "detener")) printf(seguridad_detener_servicio(a1) ? "OK\n" : "No existe\n");
        else if (!strcmp(cmd, "actualizar")) printf("Actualizados: %d\n", seguridad_actualizar());
        else if (!strcmp(cmd, "escanear")) printf("Amenazas en cuarentena: %d\n", seguridad_escanear());
        else if (!strcmp(cmd, "licencias")) seguridad_licencias();
        else if (!strcmp(cmd, "backup")) printf("Archivos respaldados: %d\n", backup_ejecutar());
        /* medicion */
        else if (!strcmp(cmd, "real")) metricas_reales(0);
        else if (!strcmp(cmd, "bench")) metricas_benchmark();
        else if (!strcmp(cmd, "optimizar")) escenario_optimizar();
        else printf("Comando desconocido: %s (escribe 'ayuda')\n", cmd);
    }
}
