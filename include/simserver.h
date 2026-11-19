/*
 * SimServer - Servidor simulado de "Distribuidora Andina S.A.C." (caso ficticio)
 * Proyecto integrador - Sistemas Operativos
 *
 * Cabecera comun: configuracion, estructuras y prototipos de todos los modulos.
 *
 * Reparto:
 *   Integrante 1: procesos.c, planificador.c, concurrencia.c, consola.c, metricas.c
 *   Integrante 2: memoria.c, disco.c
 *   Integrante 3: usuarios.c, seguridad.c, servidor_web.c, backup.c
 *   Compartido  : main.c, config.c, escenario.c, cargas.c
 */
#ifndef SIMSERVER_H
#define SIMSERVER_H

#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_NUCLEOS   8
#define MAX_PROC      256
#define MAX_USUARIOS  64
#define MAX_ARCHIVOS  128
#define MAX_SERVICIOS 16
#define MAX_SOFTWARE  16

/* ------------------------------------------------------------------ */
/* Configuracion (se lee de escenarios/inicial.cfg u optimizado.cfg)   */
/* ------------------------------------------------------------------ */
typedef struct {
    char modo[16];          /* "inicial" u "optimizado"                       */
    int  optimizar;         /* 1 = aplicar decisiones al arrancar             */
    int  semilla;           /* misma semilla => misma carga antes y despues   */

    /* CPU / planificacion */
    int  nucleos;
    int  quantum;           /* ticks por turno (Round Robin)                  */
    int  ticks_simulacion;
    int  peticiones_sim;    /* peticiones de usuarios simuladas (9:00-12:00)  */

    /* Memoria */
    int  marcos_ram;        /* marcos fisicos (1 marco = 64 KB simulados)     */
    int  paginas_swap;
    int  swappiness;        /* 0..100                                         */
    char reemplazo[8];      /* "fifo" o "lru"                                 */

    /* Disco */
    int  disco_mb;
    int  log_max_kb;
    int  dma;               /* 1 = E/S por DMA, 0 = E/S programada (PIO)      */

    /* Carga real sobre Windows (medible con Administrador de tareas) */
    int  carga_hilos_cpu;   /* hilos "desbocados" reales (max 8)              */
    int  carga_mem_mb;      /* memoria real reservada por la fuga (max 512)   */

    /* Servicio web real */
    int  puerto_web;
    int  peticiones_bench;
} Config;

extern Config g_cfg;

int  config_cargar(const char *ruta);
void config_mostrar(void);
const char *config_condicion_carga(void);   /* texto para el CSV */

/* ------------------------------------------------------------------ */
/* Procesos (Integrante 1)                                             */
/* ------------------------------------------------------------------ */
typedef enum { NUEVO, LISTO, EJECUCION, BLOQUEADO, ZOMBI, TERMINADO } EstadoProc;
typedef enum { SERVICIO, TAREA, PETICION } TipoProc;

typedef struct {
    int  pid, ppid;
    char nombre[32];
    char usuario[16];
    TipoProc tipo;
    EstadoProc estado;
    int  nice;              /* -20 (mas prioridad) .. 19 (menos)              */
    int  afinidad;          /* -1 = cualquier nucleo, n = solo nucleo n       */
    int  critico;           /* 1 = servicio critico del negocio               */
    int  necesario;         /* 0 = servicio que nadie usa                     */
    int  rafaga_restante;   /* ticks de CPU pendientes (-1 = no termina)      */
    int  prob_despertar;    /* SERVICIO: % por tick de pasar a LISTO          */
    int  memoria_kb;
    int  fuga_kb_tick;      /* fuga de memoria por tick en ejecucion          */
    int  llegada, fin, espera, ejecutado, quantum_usado, nucleo;
} PCB;

extern PCB g_procs[MAX_PROC];
extern int g_nprocs;

void procesos_init(void);
int  proceso_crear(const char *nombre, const char *usuario, TipoProc tipo, int ppid,
                   int rafaga, int memoria_kb, int critico, int necesario);
PCB *proceso_buscar(int pid);
PCB *proceso_buscar_nombre(const char *nombre);
int  proceso_kill(int pid);
int  proceso_renice(int pid, int nice);
int  proceso_afinidad(int pid, int nucleo);
int  procesos_limpiar_zombis(void);
void procesos_ps(void);
const char *estado_str(EstadoProc e);
int  procesos_contar(EstadoProc e);

/* ------------------------------------------------------------------ */
/* Planificador (Integrante 1)                                         */
/* ------------------------------------------------------------------ */
typedef struct {
    double uso_nucleo[MAX_NUCLEOS];   /* % */
    double uso_cpu_total;             /* % */
    double carga_promedio;            /* procesos listos+ejecucion promedio */
    double resp_prom_peticiones;      /* ticks */
    double resp_max_peticiones;
    int    peticiones_atendidas;
    int    peticiones_total;
    int    cambios_contexto;
} ResultadoPlanif;

void planificador_simular(int ticks, ResultadoPlanif *r);
void planificador_top(const ResultadoPlanif *r);

/* ------------------------------------------------------------------ */
/* Concurrencia e interbloqueo (Integrante 1)                          */
/* ------------------------------------------------------------------ */
void concurrencia_demo_interbloqueo(int con_solucion);
void concurrencia_banquero(void);

/* ------------------------------------------------------------------ */
/* Memoria (Integrante 2)                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    int  marcos_usados, marcos_cache, marcos_libres;
    int  swap_usado;
    long accesos, fallos_pagina, swap_out, swap_in, desalojos_cache;
} EstadoMemoria;

void memoria_init(void);
void memoria_acceso(int pid, int pagina);        /* lo llama el planificador */
int  memoria_cache_disco(int bloque);            /* lo llama disco.c; 1=acierto */
void memoria_liberar_proceso(int pid);
void memoria_estado(EstadoMemoria *m);
void memoria_free(void);
void memoria_top_procesos(int n);

/* ------------------------------------------------------------------ */
/* Disco y sistema de archivos (Integrante 2)                          */
/* ------------------------------------------------------------------ */
typedef enum { ARCH_DATOS, ARCH_LOG, ARCH_TMP, ARCH_PROGRAMA, ARCH_RESPALDO } TipoArchivo;

typedef struct {
    char ruta[96];
    char dueno[16];
    char grupo[16];
    int  permisos;          /* octal, ej. 0770 */
    long tam_kb;
    TipoArchivo tipo;
    int  eicar;             /* contiene la firma de prueba EICAR */
    int  existe;
} Archivo;

typedef struct {
    double ocupacion_pct;
    long   usado_kb, total_kb, logs_kb, tmp_kb;
    long   lecturas, escrituras;
    double latencia_prom_ms;
    long   interrupciones;
    double cpu_en_es_pct;
} EstadoDisco;

extern Archivo g_archivos[MAX_ARCHIVOS];
extern int g_narchivos;

void disco_init(void);
int  archivo_crear(const char *ruta, const char *dueno, const char *grupo,
                   int permisos, long tam_kb, TipoArchivo tipo);
Archivo *archivo_buscar(const char *ruta);
void disco_df(void);
void disco_du(void);
void disco_ls(const char *prefijo);
void disco_iostat(int operaciones, EstadoDisco *e);
long disco_logrotate(void);
long disco_limpiar_tmp(void);
void disco_estado(EstadoDisco *e);
void disco_demo_dma(void);

/* ------------------------------------------------------------------ */
/* Usuarios, grupos y permisos (Integrante 3)                          */
/* ------------------------------------------------------------------ */
typedef struct {
    char nombre[16];
    int  uid;
    char grupo[16];
    char grupos_extra[48];  /* separados por coma */
    int  admin;
    int  compartida;        /* cuenta usada por varias personas */
    int  activa;
} Usuario;

extern Usuario g_usuarios[MAX_USUARIOS];
extern int g_nusuarios;

void usuarios_init(void);
int  usuario_crear(const char *nombre, const char *grupo, const char *extra, int admin, int compartida);
Usuario *usuario_buscar(const char *nombre);
void usuarios_listar(void);
int  usuarios_contar_admins(void);
int  usuarios_contar_compartidas(void);
int  permisos_criticos(void);                 /* archivos con "otros" escritura */
int  permiso_chmod(const char *ruta, int permisos);
int  permiso_chown(const char *ruta, const char *dueno, const char *grupo);
int  puede_acceder(const char *usuario, const char *ruta, char modo); /* 'r' o 'w' */

/* ------------------------------------------------------------------ */
/* Seguridad (Integrante 3)                                            */
/* ------------------------------------------------------------------ */
typedef struct {
    char nombre[16];
    int  puerto;
    int  activo;
    int  necesario;
    int  permitido_fw;
    char version[12];
    char version_disponible[12];
} Servicio;

typedef struct {
    char nombre[32];
    char licencia[24];
    char origen[24];
    int  legitimo;
    int  instalado;
} Software;

extern Servicio g_servicios[MAX_SERVICIOS];
extern int g_nservicios;
extern int g_firewall_activo;

void seguridad_init(void);
void seguridad_ss(void);
void seguridad_ufw(const char *accion, int puerto);
int  seguridad_detener_servicio(const char *nombre);
int  seguridad_actualizar(void);
int  seguridad_escanear(void);
void seguridad_licencias(void);
int  seguridad_reemplazar_software(void);
int  seguridad_puertos_expuestos(void);
int  seguridad_actualizaciones_pendientes(void);
int  seguridad_software_ilegitimo(void);

/* ------------------------------------------------------------------ */
/* Respaldo (Integrante 3)                                             */
/* ------------------------------------------------------------------ */
int  backup_ejecutar(void);   /* copia real de data/ con CRC32, devuelve archivos */

/* ------------------------------------------------------------------ */
/* Servidor web real (Integrante 3)                                    */
/* ------------------------------------------------------------------ */
int  web_iniciar(int puerto);
void web_detener(void);
void web_subir_prioridad(void);      /* prioridad real del hilo de la intranet */
int  web_benchmark(int peticiones, double *prom_ms, double *max_ms, double *p95_ms);

/* ------------------------------------------------------------------ */
/* Carga real sobre Windows (compartido)                               */
/* ------------------------------------------------------------------ */
void cargas_iniciar(int hilos, int mem_mb);
void cargas_bajar_prioridad(void);   /* "renice" real: prioridad IDLE */
void cargas_detener(void);           /* "kill" real                  */
int  cargas_activas(void);

/* ------------------------------------------------------------------ */
/* Metricas (Integrante 1)                                             */
/* ------------------------------------------------------------------ */
void metricas_abrir(void);
void metricas_cerrar(void);
void metricas_registrar(const char *recurso, const char *metrica, double valor,
                        const char *unidad, const char *herramienta);
void metricas_reales(int registrar);   /* lecturas reales de Windows */
void metricas_benchmark(void);         /* la misma bateria antes y despues */

/* ------------------------------------------------------------------ */
/* Escenario y decisiones (compartido)                                 */
/* ------------------------------------------------------------------ */
void escenario_inicial(void);
void escenario_optimizar(void);
void decision_log(int numero, const char *texto);

/* ------------------------------------------------------------------ */
/* Consola                                                             */
/* ------------------------------------------------------------------ */
void consola_ejecutar(void);

/* utilidades */
int  rnd(int max);          /* pseudoaleatorio reproducible (usa g_cfg.semilla) */
void rnd_semilla(unsigned s);
void fecha_actual(char *buf, size_t n);

#endif
