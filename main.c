/* ============================================================
 * main.c — Concurrent Banking System: Entry Point
 *
 * Phase sequence:
 *  1. Logger + Accounts + Semaphore
 *  2. Banker's Algorithm init
 *  3. Banker UNSAFE state demonstration (test case)
 *  4. Customer init + IPC server start
 *  5. Spawn customer threads
 *  6. Join threads
 *  7. Scheduling simulation (FCFS, Priority, RR) + Gantt charts
 *  8. Per-customer memory simulation (FIFO vs LRU)
 *  9. Final account balances
 * 10. Cleanup
 *
 * Compile:  make
 * Run:      make run
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include "../include/banking.h"

/* ─── Globals defined here ──────────────────────────────── */
sem_t g_deposit_sem;

/* ─── Configuration ─────────────────────────────────────── */
#define NUM_CUSTOMERS   10
#define NUM_ACCOUNTS    10
#define OPEN_BALANCE    1000.0
#define NUM_RESOURCES   5

/* Available credit pool for Banker's Algorithm */
static int g_available_resources[NUM_RESOURCES] = {10, 10, 10, 10, 10};

/* Maximum demand per customer */
static int g_max_resources[MAX_CUSTOMERS][MAX_RESOURCES];

/* ─── Helpers ────────────────────────────────────────────── */
static void section(const char *title) {
    printf("\n\033[1;36m");
    printf("╔══════════════════════════════════════════════════════╗\n");
    printf("║  %-52s║\n", title);
    printf("╚══════════════════════════════════════════════════════╝\n");
    printf("\033[0m");
    log_event("=== %s ===", title);
}

/* ─── Phase 1: Accounts ──────────────────────────────────── */
static void phase_accounts(void) {
    section("PHASE 1 — Account Initialisation & Synchronisation");

    sem_init(&g_deposit_sem, 0, MAX_DEPOSIT_THREADS);
    printf("  [SYNC] Deposit semaphore initialised (limit=%d)\n",
           MAX_DEPOSIT_THREADS);

    for (int i = 0; i < NUM_ACCOUNTS; i++)
        account_init(i, OPEN_BALANCE);

    printf("  [OK] %d accounts ready, balance=%.2f each\n",
           NUM_ACCOUNTS, OPEN_BALANCE);
}

/* ─── Phase 2: Banker's Algorithm Init ──────────────────── */
static void phase_banker_init(void) {
    section("PHASE 2 — Banker's Algorithm Initialisation");

    for (int i = 0; i < NUM_CUSTOMERS; i++)
        for (int j = 0; j < NUM_RESOURCES; j++)
            g_max_resources[i][j] = (i % 5 == LOAN_APPLICANT) ? 4 : 2;

    banker_init(NUM_CUSTOMERS, NUM_RESOURCES,
                g_available_resources, g_max_resources);

    printf("  [OK] Banker state ready — %d customers, %d resource types\n",
           NUM_CUSTOMERS, NUM_RESOURCES);
    printf("  [OK] Available pool: ");
    for (int j = 0; j < NUM_RESOURCES; j++) printf("%d ", g_available_resources[j]);
    printf("\n");
}

/* ─── Phase 3: Banker's UNSAFE State Demonstration ─────── */
/*
 * This phase proves the Banker's Algorithm correctly DENIES
 * a request that would lead to an unsafe (deadlock-prone) state.
 *
 * Setup: temporary 3-customer, 1-resource scenario
 *   Available = 1 unit
 *   Customer A: max=7, allocated=5, need=2   (needs 2 more)
 *   Customer B: max=3, allocated=2, need=1   (needs 1 more)
 *   Customer C: max=9, allocated=3, need=6   (needs 6 more)
 *
 * Request: Customer C asks for 1 unit.
 *   After tentative grant: available = 0, C.need = 5
 *   Safety check: B can finish (need=1 ≤ avail=0? NO)
 *                 A can finish (need=2 ≤ avail=0? NO)
 *                 C can finish (need=5 ≤ avail=0? NO)
 *   → UNSAFE STATE → request DENIED ✓
 */
static void phase_banker_unsafe_demo(void) {
    section("PHASE 3 — Banker's Algorithm: Safe vs Unsafe State Demo");

    printf("\n  Scenario: 3 customers, 1 resource type, 1 unit available\n");
    printf("  ┌──────────┬──────────┬───────────┬──────────┐\n");
    printf("  │ Customer │ Max Need │ Allocated │   Need   │\n");
    printf("  ├──────────┼──────────┼───────────┼──────────┤\n");
    printf("  │    A(0)  │    7     │     5     │    2     │\n");
    printf("  │    B(1)  │    3     │     2     │    1     │\n");
    printf("  │    C(2)  │    9     │     3     │    6     │\n");
    printf("  └──────────┴──────────┴───────────┴──────────┘\n");
    printf("  Available = 1\n\n");

    /* Build a separate temporary Banker state for the demo */
    BankerState demo;
    memset(&demo, 0, sizeof(demo));
    pthread_mutex_init(&demo.lock, NULL);
    demo.num_customers = 3;
    demo.num_resources = 1;
    demo.available[0]       = 1;
    demo.maximum[0][0]      = 7; demo.allocation[0][0] = 5; demo.need[0][0] = 2;
    demo.maximum[1][0]      = 3; demo.allocation[1][0] = 2; demo.need[1][0] = 1;
    demo.maximum[2][0]      = 9; demo.allocation[2][0] = 3; demo.need[2][0] = 6;

    /* Temporarily swap global banker state */
    BankerState real_banker = g_banker;
    g_banker = demo;

    /* ── Test 1: SAFE request — Customer B asks for 1 unit ── */
    printf("  TEST 1: Customer B requests 1 unit (should be GRANTED)\n");
    int req_safe[MAX_RESOURCES] = {1, 0, 0, 0, 0};
    int r1 = banker_request(1, req_safe);
    if (r1 == 0) {
        printf("  \033[1;32m  → GRANTED ✓  Safe sequence exists\033[0m\n\n");
        log_event("BANKER DEMO   | safe request GRANTED as expected");
        /* Release it back so state is clean for next test */
        banker_release(1, req_safe);
    } else {
        printf("  \033[1;31m  → DENIED (unexpected)\033[0m\n\n");
    }

    /* ── Test 2: UNSAFE request — Customer C asks for 1 unit ── */
    printf("  TEST 2: Customer C requests 1 unit (should be DENIED)\n");
    printf("          After grant: available=0, no process can complete\n");
    int req_unsafe[MAX_RESOURCES] = {1, 0, 0, 0, 0};
    int r2 = banker_request(2, req_unsafe);
    if (r2 != 0) {
        printf("  \033[1;32m  → DENIED  ✓  Unsafe state prevented — deadlock avoided!\033[0m\n\n");
        log_event("BANKER DEMO   | unsafe request DENIED as expected — deadlock prevented");
    } else {
        printf("  \033[1;31m  → GRANTED (unexpected — logic error)\033[0m\n\n");
        banker_release(2, req_unsafe);
    }

    /* Restore real banker state */
    pthread_mutex_destroy(&demo.lock);
    g_banker = real_banker;

    printf("  [OK] Safe vs Unsafe demonstration complete\n");
}

/* ─── Phase 4: Customers + IPC ──────────────────────────── */
static void phase_customers_and_ipc(void) {
    section("PHASE 4 — Customer Init & IPC Server (Bidirectional Pipes)");

    customer_init_all(NUM_CUSTOMERS);
    ipc_server_start();

    printf("  [OK] %d customers initialised with req+res pipe pairs\n",
           NUM_CUSTOMERS);
    printf("  [OK] IPC server thread running (request → response)\n");
}

/* ─── Phase 5: Spawn Threads ─────────────────────────────── */
static void phase_spawn_threads(void) {
    section("PHASE 5 — Multithreading: Spawning Customer Threads");

    for (int i = 0; i < NUM_CUSTOMERS; i++) {
        if (pthread_create(&g_customers[i].thread, NULL,
                           customer_thread_fn, &g_customers[i]) != 0) {
            perror("pthread_create");
            exit(EXIT_FAILURE);
        }
        printf("  [THREAD] Customer %d (%s) spawned\n",
               i, CUSTOMER_TYPE_STR[g_customers[i].type]);
    }
}

/* ─── Phase 6: Join Threads ──────────────────────────────── */
static void phase_join_threads(void) {
    section("PHASE 6 — Joining Customer Threads");

    for (int i = 0; i < NUM_CUSTOMERS; i++) {
        pthread_join(g_customers[i].thread, NULL);
        printf("  [JOIN] Customer %d joined\n", i);
        log_event("THREAD JOINED | cust=%d", i);
    }
    usleep(150000);   /* let IPC server drain last messages */
}

/* ─── Phase 7: Scheduling + Gantt ───────────────────────── */
static void phase_scheduling(void) {
    section("PHASE 7 — Scheduling Simulation + Gantt Charts");

    /* Remove stale gantt file so we start fresh */
    remove(GANTT_FILE);

    SchedMetric metrics[MAX_CUSTOMERS];

    const SchedulerAlgo algos[] = {SCHED_FCFS, SCHED_PRIORITY, SCHED_ROUND_ROBIN};
    const char *names[]         = {"FCFS", "Priority", "Round Robin"};

    for (int a = 0; a < 3; a++) {
        printf("\n  Running %s...\n", names[a]);
        memset(metrics, 0, sizeof(metrics));
        sched_run(algos[a], g_customers, NUM_CUSTOMERS, metrics);
        sched_print_metrics(metrics, NUM_CUSTOMERS, algos[a]);
        sched_gantt_html(metrics, NUM_CUSTOMERS, algos[a]);
    }

    printf("\n  [OK] Open \033[1;33m%s\033[0m in a browser to view Gantt charts\n",
           GANTT_FILE);
}

/* ─── Phase 8: Per-Customer Memory Simulation ───────────── */
/*
 * Each customer logged its virtual page accesses during execution
 * (stored in c->page_log[]). We now replay those logs through
 * FIFO and LRU to get realistic, customer-specific page stats.
 */
static void phase_memory(void) {
    section("PHASE 8 — Memory Management: Per-Customer FIFO vs LRU");

    printf("\n  %-14s %-16s %8s %8s %8s   %8s %8s %8s\n",
           "Customer", "Type",
           "FIFO-F", "FIFO-H", "FIFO%",
           "LRU-F",  "LRU-H",  "LRU%");
    printf("  %s\n",
           "──────────────────────────────────────────────────────────────────────");

    long total_fifo_f = 0, total_fifo_h = 0;
    long total_lru_f  = 0, total_lru_h  = 0;

    for (int i = 0; i < NUM_CUSTOMERS; i++) {
        Customer *c = &g_customers[i];

        if (c->page_log_len == 0) {
            printf("  C%-2d %-16s  (no page refs)\n",
                   c->id, CUSTOMER_TYPE_STR[c->type]);
            continue;
        }

        PageTable fifo_pt, lru_pt;
        memory_init(&fifo_pt, PHYSICAL_FRAMES / 2);   /* 4 frames */
        memory_init(&lru_pt,  PHYSICAL_FRAMES / 2);

        for (int r = 0; r < c->page_log_len; r++) {
            memory_access_fifo(&fifo_pt, c->page_log[r]);
            memory_access_lru (&lru_pt,  c->page_log[r]);
        }

        long ff = fifo_pt.page_faults, fh = fifo_pt.page_hits;
        long lf = lru_pt.page_faults,  lh = lru_pt.page_hits;
        double fp_ratio = (ff + fh) ? (double)fh / (ff + fh) * 100.0 : 0;
        double lp_ratio = (lf + lh) ? (double)lh / (lf + lh) * 100.0 : 0;

        printf("  C%-2d %-16s %6ld %8ld %7.1f%%   %6ld %8ld %7.1f%%\n",
               c->id, CUSTOMER_TYPE_STR[c->type],
               ff, fh, fp_ratio, lf, lh, lp_ratio);

        total_fifo_f += ff; total_fifo_h += fh;
        total_lru_f  += lf; total_lru_h  += lh;

        log_event("MEM CUST %d [FIFO] faults=%ld hits=%ld | [LRU] faults=%ld hits=%ld",
                  c->id, ff, fh, lf, lh);
    }

    /* Totals */
    long tf = total_fifo_f + total_fifo_h;
    long tl = total_lru_f  + total_lru_h;
    double fifo_total_ratio = tf ? (double)total_fifo_h / tf * 100.0 : 0;
    double lru_total_ratio  = tl ? (double)total_lru_h  / tl * 100.0 : 0;

    printf("  %s\n",
           "──────────────────────────────────────────────────────────────────────");
    printf("  %-16s %6ld %8ld %7.1f%%   %6ld %8ld %7.1f%%\n",
           "TOTALS",
           total_fifo_f, total_fifo_h, fifo_total_ratio,
           total_lru_f,  total_lru_h,  lru_total_ratio);

    const char *winner = (total_lru_f <= total_fifo_f) ? "LRU" : "FIFO";
    printf("\n  ✓ %s had fewer total page faults across all customers.\n", winner);
    log_event("MEM TOTAL | FIFO_faults=%ld LRU_faults=%ld winner=%s",
              total_fifo_f, total_lru_f, winner);
}

/* ─── Phase 9: Final Balances ────────────────────────────── */
static void phase_final_balances(void) {
    section("PHASE 9 — Final Account Balances");

    printf("\n  ┌──────────────────────────────┐\n");
    printf("  │  Account  │    Balance ($)   │\n");
    printf("  ├───────────┼──────────────────┤\n");
    for (int i = 0; i < NUM_ACCOUNTS; i++)
        printf("  │    %4d   │  %14.2f  │\n", i, account_balance(i));
    printf("  └──────────────────────────────┘\n");
}

/* ─── Cleanup ────────────────────────────────────────────── */
static void cleanup(void) {
    section("CLEANUP — Destroying Synchronisation Primitives");

    sem_destroy(&g_deposit_sem);
    for (int i = 0; i < NUM_ACCOUNTS; i++)
        pthread_mutex_destroy(&g_accounts[i].lock);
    pthread_mutex_destroy(&g_banker.lock);
    pthread_mutex_destroy(&g_log_mutex);

    for (int i = 0; i < NUM_CUSTOMERS; i++) {
        pthread_mutex_destroy(&g_customers[i].page_log_lock);
        if (g_customers[i].req_pipe[0] >= 0) close(g_customers[i].req_pipe[0]);
        if (g_customers[i].res_pipe[0] >= 0) close(g_customers[i].res_pipe[0]);
    }

    printf("  [OK] All primitives destroyed.\n");
    log_event("CLEANUP COMPLETE");
}

/* ═══════════════════════════════════════════════════════════
 * main
 * ═══════════════════════════════════════════════════════════ */
int main(void) {
    printf("\n\033[1;33m");
    printf("  ╔══════════════════════════════════════════════════════╗\n");
    printf("  ║        CONCURRENT BANKING SYSTEM — OS PROJECT        ║\n");
    printf("  ║   Threads | Sync | Deadlock | IPC | Memory Mgmt      ║\n");
    printf("  ╚══════════════════════════════════════════════════════╝\n");
    printf("\033[0m\n");

    log_init();

    phase_accounts();           /* 1. accounts + semaphore          */
    phase_banker_init();        /* 2. banker state                  */
    phase_banker_unsafe_demo(); /* 3. safe vs unsafe test cases     */
    phase_customers_and_ipc();  /* 4. customers + bidirectional IPC */
    phase_spawn_threads();      /* 5. spawn pthreads                */
    phase_join_threads();       /* 6. join all threads              */
    phase_scheduling();         /* 7. FCFS/Priority/RR + Gantt      */
    phase_memory();             /* 8. per-customer FIFO vs LRU      */
    phase_final_balances();     /* 9. final balances                */
    cleanup();                  /* 10. destroy primitives           */

    log_close();

    printf("\n\033[1;32m  [DONE] All phases complete.\033[0m\n");
    printf("  Log  → %s\n", LOG_FILE);
    printf("  Gantt → %s  (open in browser)\n\n", GANTT_FILE);
    return EXIT_SUCCESS;
}