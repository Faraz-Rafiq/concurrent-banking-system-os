/* ============================================================
 * logger.c — Thread-safe transaction logger
 * Every banking event is timestamped and written to LOG_FILE.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <string.h>
#include "../include/banking.h"

/* Global mutex declared extern in banking.h, defined here */
pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;

static FILE *g_log_fp = NULL;

/* log_init — Open the log file (append mode so runs accumulate) */
void log_init(void) {
    g_log_fp = fopen(LOG_FILE, "a");
    if (!g_log_fp) {
        perror("[LOGGER] Cannot open log file");
        exit(EXIT_FAILURE);
    }

    /* Write a session header */
    time_t now = time(NULL);
    char *ts = ctime(&now);
    ts[strlen(ts) - 1] = '\0'; /* strip trailing newline */

    fprintf(g_log_fp,
            "\n========================================\n"
            " Banking System Session Started: %s\n"
            "========================================\n", ts);
    fflush(g_log_fp);
    printf("[LOGGER] Log opened → %s\n", LOG_FILE);
}

/* log_event — Printf-style logger; prepends a timestamp */
void log_event(const char *fmt, ...) {
    if (!g_log_fp) return;

    /* Timestamp with millisecond resolution */
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm *tm_info = localtime(&ts.tv_sec);
    char time_buf[32];
    strftime(time_buf, sizeof(time_buf), "%H:%M:%S", tm_info);

    pthread_mutex_lock(&g_log_mutex);

    fprintf(g_log_fp, "[%s.%03ld] ", time_buf, ts.tv_nsec / 1000000L);

    va_list args;
    va_start(args, fmt);
    vfprintf(g_log_fp, fmt, args);
    va_end(args);

    fprintf(g_log_fp, "\n");
    fflush(g_log_fp);

    /* Mirror to stdout for live demo visibility */
    printf("[LOG %s.%03ld] ", time_buf, ts.tv_nsec / 1000000L);
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    printf("\n");

    pthread_mutex_unlock(&g_log_mutex);
}

/* log_close — Flush and close the log file */
void log_close(void) {
    if (g_log_fp) {
        fprintf(g_log_fp,
                "========================================\n"
                " Session Ended\n"
                "========================================\n");
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
}
