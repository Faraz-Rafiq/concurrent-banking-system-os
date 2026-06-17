/* ============================================================
 * scheduler.c — Scheduling Simulation + Gantt Chart Generator
 *
 * Three algorithms: FCFS, Priority (non-preemptive), Round Robin.
 * After each run, sched_gantt_html() writes an HTML Gantt chart
 * to logs/gantt_chart.html — open in any browser for the demo.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/banking.h"

static const char *ALGO_NAMES[] = {"FCFS", "Priority", "Round Robin"};
static const char *ALGO_COLORS[] = {"#378ADD", "#1D9E75", "#D85A30"};

/* ── comparators ─────────────────────────────────────────── */
static int cmp_arrival(const void *a, const void *b) {
    const Customer *ca = a, *cb = b;
    return ca->arrival_time - cb->arrival_time;
}
static int cmp_priority(const void *a, const void *b) {
    const Customer *ca = a, *cb = b;
    if (cb->priority != ca->priority) return cb->priority - ca->priority;
    return ca->arrival_time - cb->arrival_time;
}

/* ── run_fcfs ────────────────────────────────────────────── */
static void run_fcfs(Customer *cust, int n, SchedMetric *m) {
    Customer sorted[MAX_CUSTOMERS];
    memcpy(sorted, cust, n * sizeof(Customer));
    qsort(sorted, n, sizeof(Customer), cmp_arrival);

    int clock = 0;
    log_event("SCHED [FCFS] Starting — %d customers", n);

    for (int i = 0; i < n; i++) {
        Customer *c = &sorted[i];
        if (clock < c->arrival_time) clock = c->arrival_time;

        m[i].customer_id     = c->id;
        m[i].arrival_time    = c->arrival_time;
        m[i].start_time      = clock;
        m[i].finish_time     = clock + c->burst_time;
        m[i].waiting_time    = m[i].start_time  - c->arrival_time;
        m[i].turnaround_time = m[i].finish_time - c->arrival_time;
        strncpy(m[i].type_str, CUSTOMER_TYPE_STR[c->type],
                sizeof(m[i].type_str) - 1);

        log_event("SCHED [FCFS] cust=%d(%s) start=%d finish=%d wait=%d tat=%d",
                  c->id, CUSTOMER_TYPE_STR[c->type],
                  m[i].start_time, m[i].finish_time,
                  m[i].waiting_time, m[i].turnaround_time);
        clock = m[i].finish_time;
    }
}

/* ── run_priority ────────────────────────────────────────── */
static void run_priority(Customer *cust, int n, SchedMetric *m) {
    Customer sorted[MAX_CUSTOMERS];
    memcpy(sorted, cust, n * sizeof(Customer));
    qsort(sorted, n, sizeof(Customer), cmp_priority);

    int clock = 0;
    log_event("SCHED [PRIORITY] Starting — %d customers", n);

    for (int i = 0; i < n; i++) {
        Customer *c = &sorted[i];
        if (clock < c->arrival_time) clock = c->arrival_time;

        m[i].customer_id     = c->id;
        m[i].arrival_time    = c->arrival_time;
        m[i].start_time      = clock;
        m[i].finish_time     = clock + c->burst_time;
        m[i].waiting_time    = m[i].start_time  - c->arrival_time;
        m[i].turnaround_time = m[i].finish_time - c->arrival_time;
        strncpy(m[i].type_str, CUSTOMER_TYPE_STR[c->type],
                sizeof(m[i].type_str) - 1);

        log_event("SCHED [PRIORITY] cust=%d(%s) prio=%d start=%d finish=%d wait=%d tat=%d",
                  c->id, CUSTOMER_TYPE_STR[c->type], c->priority,
                  m[i].start_time, m[i].finish_time,
                  m[i].waiting_time, m[i].turnaround_time);
        clock = m[i].finish_time;
    }
}

/* ── run_rr ──────────────────────────────────────────────── */
static void run_rr(Customer *cust, int n, SchedMetric *m) {
    int remaining[MAX_CUSTOMERS];
    int started[MAX_CUSTOMERS];
    int start_tick[MAX_CUSTOMERS];

    for (int i = 0; i < n; i++) {
        remaining[i]  = cust[i].burst_time;
        started[i]    = 0;
        start_tick[i] = -1;
        m[i].customer_id   = cust[i].id;
        m[i].arrival_time  = cust[i].arrival_time;
        m[i].finish_time   = 0;
        strncpy(m[i].type_str, CUSTOMER_TYPE_STR[cust[i].type],
                sizeof(m[i].type_str) - 1);
    }

    int clock = 0, done = 0;
    log_event("SCHED [RR] Starting — %d customers quantum=%d", n, ROUND_ROBIN_QUANTUM);

    while (done < n) {
        int progress = 0;
        for (int i = 0; i < n; i++) {
            if (remaining[i] <= 0 || cust[i].arrival_time > clock) continue;
            progress = 1;
            if (!started[i]) { started[i] = 1; start_tick[i] = clock; }

            int run = (remaining[i] < ROUND_ROBIN_QUANTUM)
                      ? remaining[i] : ROUND_ROBIN_QUANTUM;

            log_event("SCHED [RR] cust=%d(%s) runs %d..%d (rem=%d)",
                      cust[i].id, CUSTOMER_TYPE_STR[cust[i].type],
                      clock, clock + run, remaining[i] - run);

            clock         += run;
            remaining[i]  -= run;

            if (remaining[i] == 0) {
                done++;
                m[i].start_time      = start_tick[i];
                m[i].finish_time     = clock;
                m[i].waiting_time    = clock - cust[i].arrival_time
                                       - cust[i].burst_time;
                m[i].turnaround_time = clock - cust[i].arrival_time;
                log_event("SCHED [RR] cust=%d DONE start=%d finish=%d wait=%d tat=%d",
                          cust[i].id, m[i].start_time, m[i].finish_time,
                          m[i].waiting_time, m[i].turnaround_time);
            }
        }
        if (!progress) clock++;
    }
}

/* ── sched_run ───────────────────────────────────────────── */
void sched_run(SchedulerAlgo algo, Customer *customers,
               int n, SchedMetric *metrics) {
    switch (algo) {
        case SCHED_FCFS:        run_fcfs(customers, n, metrics);     break;
        case SCHED_PRIORITY:    run_priority(customers, n, metrics);  break;
        case SCHED_ROUND_ROBIN: run_rr(customers, n, metrics);        break;
    }
}

/* ── sched_print_metrics ─────────────────────────────────── */
void sched_print_metrics(SchedMetric *m, int n, SchedulerAlgo algo) {
    printf("\n╔══════════════════════════════════════════════════════════╗\n");
    printf("║  Scheduling Report — %-36s║\n", ALGO_NAMES[algo]);
    printf("╠══════╦═════════╦════════╦══════════╦════════╦══════════╣\n");
    printf("║ CID  ║ Arrival ║  Start ║  Finish  ║  Wait  ║   TAT    ║\n");
    printf("╠══════╬═════════╬════════╬══════════╬════════╬══════════╣\n");

    double total_wait = 0, total_tat = 0;
    for (int i = 0; i < n; i++) {
        printf("║ %4d ║ %7d ║ %6d ║ %8d ║ %6d ║ %8d ║\n",
               m[i].customer_id, m[i].arrival_time,
               m[i].start_time,  m[i].finish_time,
               m[i].waiting_time, m[i].turnaround_time);
        total_wait += m[i].waiting_time;
        total_tat  += m[i].turnaround_time;
    }
    printf("╠══════╩═════════╩════════╩══════════╩════════╩══════════╣\n");
    printf("║  Avg Waiting Time : %6.2f ticks                        ║\n",
           total_wait / n);
    printf("║  Avg Turnaround   : %6.2f ticks                        ║\n",
           total_tat  / n);
    printf("╚══════════════════════════════════════════════════════════╝\n\n");

    log_event("SCHED METRICS [%s] avg_wait=%.2f avg_tat=%.2f",
              ALGO_NAMES[algo], total_wait / n, total_tat / n);
}

/* ── sched_gantt_html ────────────────────────────────────── */
/*
 * Generates logs/gantt_chart.html — a self-contained HTML file
 * with an SVG Gantt chart for all three algorithms side by side.
 * Open in any browser for the demo.
 */
void sched_gantt_html(SchedMetric *m, int n, SchedulerAlgo algo) {
    /* Append mode: first call creates file with header,
       subsequent calls add more charts */
    static int first_call = 1;

    FILE *fp = fopen(GANTT_FILE, first_call ? "w" : "a");
    if (!fp) { perror("[GANTT] cannot open file"); return; }

    if (first_call) {
        fprintf(fp,
            "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
            "<title>Gantt Charts — Concurrent Banking System</title>"
            "<style>"
            "body{font-family:monospace;background:#1a1a2e;color:#eee;padding:24px;margin:0}"
            "h1{color:#7ec8e3;text-align:center;font-size:20px;margin-bottom:4px}"
            "h2{color:#a8dadc;font-size:15px;margin:24px 0 8px}"
            ".bar{rx:4;opacity:0.92}"
            ".bar-label{font-size:11px;fill:#fff;dominant-baseline:middle}"
            ".axis-label{font-size:10px;fill:#999}"
            ".tick{stroke:#444;stroke-width:1}"
            "table{border-collapse:collapse;margin-top:12px;font-size:12px}"
            "th{background:#16213e;color:#7ec8e3;padding:6px 14px;text-align:left}"
            "td{padding:5px 14px;border-bottom:1px solid #333}"
            ".ok{color:#6ee7b7}.bad{color:#fca5a5}"
            "</style></head><body>"
            "<h1>Concurrent Banking System — Gantt Charts &amp; Scheduling Report</h1>\n");
        first_call = 0;
    }

    /* Find timeline extent */
    int max_time = 0;
    for (int i = 0; i < n; i++)
        if (m[i].finish_time > max_time) max_time = m[i].finish_time;

    /* SVG dimensions */
    int SVG_W   = 900;
    int ROW_H   = 32;
    int MARGIN_L = 100;
    int MARGIN_T = 40;
    int AXIS_H   = 24;
    int SVG_H   = MARGIN_T + n * ROW_H + AXIS_H + 20;
    double scale = (double)(SVG_W - MARGIN_L - 20) / max_time;

    /* Color palette per customer type */
    const char *type_colors[] = {
        "#378ADD",  /* Regular      — blue   */
        "#1D9E75",  /* Premium      — teal   */
        "#D85A30",  /* LoanApplicant— coral  */
        "#BA7517",  /* Corporate    — amber  */
        "#7F77DD"   /* VIP          — purple */
    };

    fprintf(fp, "<h2>%s Scheduling</h2>\n", ALGO_NAMES[algo]);
    fprintf(fp, "<svg width='%d' height='%d' xmlns='http://www.w3.org/2000/svg' "
                "style='background:#16213e;border-radius:8px;display:block'>\n",
            SVG_W, SVG_H);

    /* Y-axis customer labels */
    for (int i = 0; i < n; i++) {
        int y = MARGIN_T + i * ROW_H + ROW_H / 2;
        fprintf(fp,
            "<text x='%d' y='%d' text-anchor='end' class='axis-label' "
            "dominant-baseline='middle'>C%d (%s)</text>\n",
            MARGIN_L - 6, y, m[i].customer_id, m[i].type_str);
    }

    /* Grid lines and X-axis tick marks */
    for (int t = 0; t <= max_time; t += (max_time > 30 ? 5 : 1)) {
        int x = MARGIN_L + (int)(t * scale);
        fprintf(fp,
            "<line x1='%d' y1='%d' x2='%d' y2='%d' class='tick'/>\n",
            x, MARGIN_T, x, MARGIN_T + n * ROW_H);
        fprintf(fp,
            "<text x='%d' y='%d' text-anchor='middle' class='axis-label'>%d</text>\n",
            x, MARGIN_T + n * ROW_H + 14, t);
    }

    /* Gantt bars */
    for (int i = 0; i < n; i++) {
        int x = MARGIN_L + (int)(m[i].start_time * scale);
        int w = (int)((m[i].finish_time - m[i].start_time) * scale);
        if (w < 2) w = 2;
        int y     = MARGIN_T + i * ROW_H + 3;
        int bar_h = ROW_H - 6;

        /* Determine customer type from type_str to pick color */
        const char *color = ALGO_COLORS[algo];
        for (int t = 0; t < 5; t++) {
            if (strcmp(m[i].type_str, CUSTOMER_TYPE_STR[t]) == 0) {
                color = type_colors[t]; break;
            }
        }

        fprintf(fp,
            "<rect x='%d' y='%d' width='%d' height='%d' "
            "fill='%s' class='bar'/>\n",
            x, y, w, bar_h, color);

        if (w > 24)
            fprintf(fp,
                "<text x='%d' y='%d' class='bar-label'>C%d</text>\n",
                x + 4, y + bar_h / 2, m[i].customer_id);
    }

    fprintf(fp, "</svg>\n");

    /* Metrics table below chart */
    double total_wait = 0, total_tat = 0;
    fprintf(fp,
        "<table><tr><th>Customer</th><th>Type</th><th>Arrival</th>"
        "<th>Start</th><th>Finish</th><th>Wait</th><th>Turnaround</th></tr>\n");
    for (int i = 0; i < n; i++) {
        total_wait += m[i].waiting_time;
        total_tat  += m[i].turnaround_time;
        fprintf(fp,
            "<tr><td>C%d</td><td>%s</td><td>%d</td><td>%d</td>"
            "<td>%d</td><td class='%s'>%d</td><td>%d</td></tr>\n",
            m[i].customer_id, m[i].type_str, m[i].arrival_time,
            m[i].start_time, m[i].finish_time,
            m[i].waiting_time <= 5 ? "ok" : "bad",
            m[i].waiting_time, m[i].turnaround_time);
    }
    fprintf(fp,
        "<tr><td colspan='5'><b>Averages</b></td>"
        "<td><b>%.1f</b></td><td><b>%.1f</b></td></tr></table>\n",
        total_wait / n, total_tat / n);

    /* Legend */
    fprintf(fp, "<div style='margin-top:8px;font-size:11px;color:#888'>");
    for (int t = 0; t < 5; t++)
        fprintf(fp,
            "<span style='background:%s;padding:2px 8px;border-radius:3px;"
            "margin-right:6px;color:#fff'>%s</span>",
            type_colors[t], CUSTOMER_TYPE_STR[t]);
    fprintf(fp, "</div>\n");

    /* Close file with footer on last algo */
    if (algo == SCHED_ROUND_ROBIN)
        fprintf(fp, "</body></html>\n");

    fclose(fp);
    log_event("GANTT CHART   | written to %s [%s]", GANTT_FILE, ALGO_NAMES[algo]);
    printf("  [GANTT] Chart written → %s\n", GANTT_FILE);
}