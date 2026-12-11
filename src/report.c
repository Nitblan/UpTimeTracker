/*
 * report.c -> se instala como el comando `UpTime`
 *
 * Lee /opt/UpTime/sessions.log y la sesion en curso (si el tracker
 * sigue corriendo) y arma el reporte: tiempo total, por dia, top 5
 * dias mas productivos, dia que mas se uso, resumen por mes, mes
 * menos/mas usado, racha mas larga de dias consecutivos y cuantos
 * dias no se uso el equipo.
 *
 * Colores: se activan solos si la salida es una terminal (se
 * desactivan si rediriges a un archivo o a un pipe). Se pueden
 * forzar con `UpTime --color` o `UpTime --no-color`, y tambien
 * respeta la variable de entorno NO_COLOR.
 */

#define _XOPEN_SOURCE 700

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef BASE_DIR
#define BASE_DIR "/opt/UpTime"
#endif
#define LOG_FILE BASE_DIR "/sessions.log"
#define CUR_FILE BASE_DIR "/state/current_session"

/* ---- Colores ANSI ---- */
#define RESET   "\x1b[0m"
#define BOLD    "\x1b[1m"
#define DIM     "\x1b[2m"
#define RED     "\x1b[31m"
#define GREEN   "\x1b[32m"
#define YELLOW  "\x1b[33m"
#define CYAN    "\x1b[36m"
#define MAGENTA "\x1b[35m"
#define GOLD    "\x1b[38;5;220m"
#define SILVER  "\x1b[38;5;252m"
#define BRONZE  "\x1b[38;5;173m"

static int g_color = 1;

/* Devuelve el codigo de color si los colores estan activos, o "" si no */
static const char *col(const char *code) {
    return g_color ? code : "";
}

typedef struct {
    char date[11]; /* "YYYY-MM-DD" */
    long secs;
} DayEntry;

typedef struct {
    char month[8]; /* "YYYY-MM" */
    long secs;
} MonthEntry;

static DayEntry *g_days = NULL;
static size_t g_days_n = 0, g_days_cap = 0;

static MonthEntry *g_months = NULL;
static size_t g_months_n = 0, g_months_cap = 0;

static void *xrealloc(void *p, size_t sz) {
    void *r = realloc(p, sz);
    if (!r) {
        fprintf(stderr, "UpTime: sin memoria\n");
        exit(1);
    }
    return r;
}

static DayEntry *get_day(const char *date) {
    for (size_t i = 0; i < g_days_n; i++) {
        if (strcmp(g_days[i].date, date) == 0) return &g_days[i];
    }
    if (g_days_n == g_days_cap) {
        g_days_cap = g_days_cap ? g_days_cap * 2 : 64;
        g_days = xrealloc(g_days, g_days_cap * sizeof(DayEntry));
    }
    DayEntry *d = &g_days[g_days_n++];
    snprintf(d->date, sizeof(d->date), "%s", date);
    d->secs = 0;
    return d;
}

static MonthEntry *get_month(const char *month) {
    for (size_t i = 0; i < g_months_n; i++) {
        if (strcmp(g_months[i].month, month) == 0) return &g_months[i];
    }
    if (g_months_n == g_months_cap) {
        g_months_cap = g_months_cap ? g_months_cap * 2 : 32;
        g_months = xrealloc(g_months, g_months_cap * sizeof(MonthEntry));
    }
    MonthEntry *m = &g_months[g_months_n++];
    snprintf(m->month, sizeof(m->month), "%s", month);
    m->secs = 0;
    return m;
}

static DayEntry *find_day(const char *date) {
    for (size_t i = 0; i < g_days_n; i++) {
        if (strcmp(g_days[i].date, date) == 0) return &g_days[i];
    }
    return NULL;
}

/* Reparte una sesion [start, end) (epoch, hora local) entre los
 * dias de calendario que cruza. */
static void add_session(long start, long end) {
    while (start < end) {
        time_t t = (time_t)start;
        struct tm tmv;
        localtime_r(&t, &tmv);

        char date[11];
        strftime(date, sizeof(date), "%Y-%m-%d", &tmv);

        struct tm next = tmv;
        next.tm_mday += 1;
        next.tm_hour = 0;
        next.tm_min = 0;
        next.tm_sec = 0;
        next.tm_isdst = -1;
        time_t next_midnight = mktime(&next);

        long seg_end = end;
        if ((long)next_midnight < seg_end) seg_end = (long)next_midnight;
        if (seg_end <= start) seg_end = end; /* salvaguarda anti-loop infinito */

        long delta = seg_end - start;
        if (delta < 0) delta = 0;

        DayEntry *d = get_day(date);
        d->secs += delta;

        char month[8];
        snprintf(month, sizeof(month), "%.7s", date);
        MonthEntry *m = get_month(month);
        m->secs += delta;

        start = seg_end;
    }
}

static void fmt_duration(long t, char *buf, size_t bufsz) {
    long d = t / 86400;
    long h = (t % 86400) / 3600;
    long m = (t % 3600) / 60;
    long s = t % 60;
    if (d > 0)      snprintf(buf, bufsz, "%ldd %ldh %ldm", d, h, m);
    else if (h > 0) snprintf(buf, bufsz, "%ldh %ldm", h, m);
    else            snprintf(buf, bufsz, "%ldm %lds", m, s);
}

static int cmp_day_date(const void *a, const void *b) {
    return strcmp(((const DayEntry *)a)->date, ((const DayEntry *)b)->date);
}

static int cmp_day_secs_desc(const void *a, const void *b) {
    long sa = ((const DayEntry *)a)->secs, sb = ((const DayEntry *)b)->secs;
    return (sb > sa) - (sb < sa);
}

static int cmp_month_name(const void *a, const void *b) {
    return strcmp(((const MonthEntry *)a)->month, ((const MonthEntry *)b)->month);
}

/* Color segun que tan usado estuvo un dia/mes respecto al maximo */
static const char *tier_color(long secs, long max_secs) {
    if (max_secs <= 0) return "";
    double ratio = (double)secs / (double)max_secs;
    if (ratio >= 0.66) return GREEN;
    if (ratio >= 0.33) return YELLOW;
    return RED;
}

static const char *medal_color(size_t rank) {
    switch (rank) {
        case 0: return GOLD;
        case 1: return SILVER;
        case 2: return BRONZE;
        default: return "";
    }
}

int main(int argc, char **argv) {
    g_color = isatty(STDOUT_FILENO) && !getenv("NO_COLOR");
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-color") == 0) g_color = 0;
        else if (strcmp(argv[i], "--color") == 0) g_color = 1;
    }

    FILE *f = fopen(LOG_FILE, "r");
    if (f) {
        long s, e;
        while (fscanf(f, "%ld,%ld", &s, &e) == 2) add_session(s, e);
        fclose(f);
    }

    /* Suma la sesion en curso para que el reporte nunca quede corto */
    FILE *fc = fopen(CUR_FILE, "r");
    if (fc) {
        long s;
        if (fscanf(fc, "%ld", &s) == 1) {
            long now = (long)time(NULL);
            if (now > s) add_session(s, now);
        }
        fclose(fc);
    }

    if (g_days_n == 0) {
        printf("Todavia no hay suficientes datos. Deja que el tracker corra un rato.\n");
        return 0;
    }

    long total = 0;
    for (size_t i = 0; i < g_days_n; i++) total += g_days[i].secs;

    char buf[64], buf2[64];

    printf("%s================ UpTime ================%s\n", col(BOLD CYAN), col(RESET));
    fmt_duration(total, buf, sizeof(buf));
    printf("Tiempo total registrado: %s%s%s\n\n", col(BOLD GREEN), buf, col(RESET));

    DayEntry *by_date = xrealloc(NULL, g_days_n * sizeof(DayEntry));
    memcpy(by_date, g_days, g_days_n * sizeof(DayEntry));
    qsort(by_date, g_days_n, sizeof(DayEntry), cmp_day_date);

    DayEntry *by_secs = xrealloc(NULL, g_days_n * sizeof(DayEntry));
    memcpy(by_secs, g_days, g_days_n * sizeof(DayEntry));
    qsort(by_secs, g_days_n, sizeof(DayEntry), cmp_day_secs_desc);

    long max_day = by_secs[0].secs;

    printf("%s---------- Por dia ----------%s\n", col(BOLD MAGENTA), col(RESET));
    for (size_t i = 0; i < g_days_n; i++) {
        fmt_duration(by_date[i].secs, buf, sizeof(buf));
        printf("%s -> %s%s%s\n", by_date[i].date,
               col(tier_color(by_date[i].secs, max_day)), buf, col(RESET));
    }
    printf("\n");

    printf("%s---------- Top 5 dias mas productivos ----------%s\n", col(BOLD MAGENTA), col(RESET));
    size_t top = g_days_n < 5 ? g_days_n : 5;
    for (size_t i = 0; i < top; i++) {
        fmt_duration(by_secs[i].secs, buf, sizeof(buf));
        printf("%s%zu) %s -> %s%s\n", col(medal_color(i)), i + 1, by_secs[i].date, buf, col(RESET));
    }
    printf("\n");

    fmt_duration(by_secs[0].secs, buf, sizeof(buf));
    printf("Dia que mas lo use: %s%s (%s)%s\n\n", col(BOLD GREEN), by_secs[0].date, buf, col(RESET));

    MonthEntry *months_sorted = xrealloc(NULL, g_months_n * sizeof(MonthEntry));
    memcpy(months_sorted, g_months, g_months_n * sizeof(MonthEntry));
    qsort(months_sorted, g_months_n, sizeof(MonthEntry), cmp_month_name);

    long max_month = 0;
    for (size_t i = 0; i < g_months_n; i++)
        if (months_sorted[i].secs > max_month) max_month = months_sorted[i].secs;

    printf("%s---------- Por mes ----------%s\n", col(BOLD MAGENTA), col(RESET));
    for (size_t i = 0; i < g_months_n; i++) {
        fmt_duration(months_sorted[i].secs, buf, sizeof(buf));
        printf("%s -> %s%s%s\n", months_sorted[i].month,
               col(tier_color(months_sorted[i].secs, max_month)), buf, col(RESET));
    }
    printf("\n");

    size_t least_i = 0, most_i = 0;
    for (size_t i = 1; i < g_months_n; i++) {
        if (months_sorted[i].secs < months_sorted[least_i].secs) least_i = i;
        if (months_sorted[i].secs > months_sorted[most_i].secs) most_i = i;
    }
    fmt_duration(months_sorted[least_i].secs, buf, sizeof(buf));
    fmt_duration(months_sorted[most_i].secs, buf2, sizeof(buf2));
    printf("Mes menos usado: %s%s (%s)%s\n", col(RED), months_sorted[least_i].month, buf, col(RESET));
    printf("Mes mas usado:   %s%s (%s)%s\n\n", col(GREEN), months_sorted[most_i].month, buf2, col(RESET));

    printf("%s---------- Racha y dias sin uso ----------%s\n", col(BOLD MAGENTA), col(RESET));
    struct tm tm_first;
    memset(&tm_first, 0, sizeof(tm_first));
    strptime(by_date[0].date, "%Y-%m-%d", &tm_first);
    tm_first.tm_hour = 12;
    tm_first.tm_isdst = -1;
    time_t cursor_epoch = mktime(&tm_first);

    time_t now_time = time(NULL);
    struct tm tm_today;
    localtime_r(&now_time, &tm_today);
    tm_today.tm_hour = 12;
    tm_today.tm_min = 0;
    tm_today.tm_sec = 0;
    tm_today.tm_isdst = -1;
    time_t today_epoch = mktime(&tm_today);

    long zero_days = 0, best_streak = 0, cur_streak = 0;

    while (cursor_epoch < today_epoch) {
        char ds[11];
        struct tm tmp;
        localtime_r(&cursor_epoch, &tmp);
        strftime(ds, sizeof(ds), "%Y-%m-%d", &tmp);

        if (find_day(ds) != NULL) {
            cur_streak++;
            if (cur_streak > best_streak) best_streak = cur_streak;
        } else {
            zero_days++;
            cur_streak = 0;
        }

        tmp.tm_mday += 1;
        tmp.tm_isdst = -1;
        cursor_epoch = mktime(&tmp);
    }

    printf("Trackeando desde: %s\n", by_date[0].date);
    printf("Dias sin usar tu Arch (desde esa fecha hasta ayer): %s%ld%s\n",
           col(zero_days > 0 ? RED : GREEN), zero_days, col(RESET));
    printf("Mejor racha de dias consecutivos: %s%ld dia(s)%s\n",
           col(BOLD CYAN), best_streak, col(RESET));
    printf("%s==========================================%s\n", col(BOLD CYAN), col(RESET));

    free(by_date);
    free(by_secs);
    free(months_sorted);
    free(g_days);
    free(g_months);
    return 0;
}
