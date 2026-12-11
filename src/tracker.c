/*
 * tracker.c
 *
 * Demonio que corre como servicio systemd desde el arranque hasta el
 * apagado del equipo. Cada INTERVAL segundos escribe un "heartbeat"
 * (marca de tiempo) en disco. Si el sistema se apaga limpio, el
 * SIGTERM de systemd cierra la sesion con la hora real. Si el sistema
 * se cae (corte de luz, panic, apagado forzado), al siguiente arranque
 * se recupera esa sesion usando el ultimo heartbeat como fin.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef BASE_DIR
#define BASE_DIR "/opt/UpTime"
#endif
#define STATE_DIR BASE_DIR "/state"
#define LOG_FILE  BASE_DIR "/sessions.log"
#define CUR_FILE  STATE_DIR "/current_session"
#define HB_FILE   STATE_DIR "/heartbeat"

/* Segundos entre heartbeats. Es tambien la precision maxima que se
 * puede perder si el equipo se cae de golpe (sin apagado limpio). */
#ifndef INTERVAL
#define INTERVAL 30
#endif

static volatile sig_atomic_t g_stop = 0;
static long g_start = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static void ensure_dirs(void) {
    mkdir(BASE_DIR, 0755);
    mkdir(STATE_DIR, 0755);
}

static int read_epoch_file(const char *path, long *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    long val;
    int ok = fscanf(f, "%ld", &val);
    fclose(f);
    if (ok != 1) return -1;
    *out = val;
    return 0;
}

static void write_epoch_file(const char *path, long value) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%ld\n", value);
    fclose(f);
}

static void append_session(long start, long end) {
    if (end <= start) return;
    FILE *f = fopen(LOG_FILE, "a");
    if (!f) return;
    fprintf(f, "%ld,%ld\n", start, end);
    fclose(f);
}

/* Si quedo una sesion sin cerrar de un arranque anterior (crash),
 * la cierra usando el ultimo heartbeat conocido como hora de fin. */
static void recover_previous_session(void) {
    long start;
    if (read_epoch_file(CUR_FILE, &start) == 0) {
        long end = start;
        read_epoch_file(HB_FILE, &end); /* si falla, end = start (sesion vacia, se descarta) */
        append_session(start, end);
    }
    remove(CUR_FILE);
    remove(HB_FILE);
}

static void finalize_clean(void) {
    long end = (long)time(NULL);
    append_session(g_start, end);
    remove(CUR_FILE);
    remove(HB_FILE);
}

int main(void) {
    ensure_dirs();

    FILE *flog = fopen(LOG_FILE, "a");
    if (flog) fclose(flog);

    recover_previous_session();

    g_start = (long)time(NULL);
    write_epoch_file(CUR_FILE, g_start);
    write_epoch_file(HB_FILE, g_start);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    while (!g_stop) {
        write_epoch_file(HB_FILE, (long)time(NULL));
        sleep(INTERVAL); /* una senal interrumpe el sleep de inmediato */
    }

    finalize_clean();
    return 0;
}
