/*
 * backup.c - Copia de seguridad REAL de la carpeta data/ hacia
 * backups/AAAAMMDD_HHMMSS/, con verificacion CRC32 y manifiesto. Integrante 3.
 */
#include "simserver.h"
#include <time.h>

static unsigned long crc32_buf(unsigned long crc, const unsigned char *b, size_t n)
{
    size_t i;
    int k;
    crc = ~crc;
    for (i = 0; i < n; i++) {
        crc ^= b[i];
        for (k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1)));
    }
    return ~crc & 0xFFFFFFFFUL;
}

static unsigned long crc32_archivo(const char *ruta, long *bytes)
{
    unsigned char buf[8192];
    unsigned long crc = 0;
    size_t n;
    FILE *f = fopen(ruta, "rb");
    *bytes = 0;
    if (!f) return 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) { crc = crc32_buf(crc, buf, n); *bytes += (long)n; }
    fclose(f);
    return crc;
}

int backup_ejecutar(void)
{
    char sello[32], dir[96], patron[] = "data\\*.*", manifiesto[128];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    FILE *man;
    int n = 0, errores = 0;
    long total = 0;
    DWORD t0 = GetTickCount();
    time_t t = time(NULL);

    strftime(sello, sizeof(sello), "%Y%m%d_%H%M%S", localtime(&t));
    CreateDirectoryA("backups", NULL);
    snprintf(dir, sizeof(dir), "backups\\%s", sello);
    CreateDirectoryA(dir, NULL);
    snprintf(manifiesto, sizeof(manifiesto), "%s\\MANIFIESTO.txt", dir);
    man = fopen(manifiesto, "w");
    if (man) fprintf(man, "archivo,bytes,crc32_origen,crc32_copia,estado\n");

    h = FindFirstFileA(patron, &fd);
    if (h == INVALID_HANDLE_VALUE) { printf("No hay archivos en data/\n"); if (man) fclose(man); return 0; }
    do {
        char origen[MAX_PATH], destino[MAX_PATH];
        unsigned long c1, c2;
        long b1, b2;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        snprintf(origen, sizeof(origen), "data\\%s", fd.cFileName);
        snprintf(destino, sizeof(destino), "%s\\%s", dir, fd.cFileName);
        c1 = crc32_archivo(origen, &b1);
        CopyFileA(origen, destino, FALSE);
        c2 = crc32_archivo(destino, &b2);
        if (c1 != c2) errores++;
        if (man) fprintf(man, "%s,%ld,%08lx,%08lx,%s\n", fd.cFileName, b1, c1, c2, c1 == c2 ? "OK" : "ERROR");
        printf("  %-20s %8ld bytes  crc32 %08lx  %s\n", fd.cFileName, b1, c1, c1 == c2 ? "verificado" : "ERROR");
        total += b1;
        n++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    if (man) fclose(man);

    printf("Respaldo en %s (%d archivos, %.1f KB, %d errores, %lu ms)\n",
           dir, n, total / 1024.0, errores, (unsigned long)(GetTickCount() - t0));
    metricas_registrar("Respaldo", "archivos_respaldados", n, "archivos", "backup");
    metricas_registrar("Respaldo", "tiempo_respaldo", (double)(GetTickCount() - t0), "ms", "backup");
    return n;
}
